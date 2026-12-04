import io
import json
import sqlite3
import wave
from concurrent.futures import ThreadPoolExecutor
from uuid import uuid4

import pytest
import yaml

from mindink.jobs import IdentityConflict, JobStore
from mindink.models import Answer


def send(client, wav, key, metadata=None, asynchronous=False):
    return client.post(
        "/api/v1/voice-note",
        files={"audio": ("note.wav", wav, "audio/wav")},
        data={"metadata": json.dumps(metadata or {}, ensure_ascii=False)},
        headers={"Idempotency-Key": key, **({"Prefer": "respond-async"} if asynchronous else {})},
    )


def test_identity_retry_and_conflict(client, wav, settings):
    key = str(uuid4())
    first = send(client, wav, key)
    assert first.status_code == 200
    assert send(client, wav, key).json() == first.json()
    assert len(list(settings.vault_path.rglob("*.md"))) == 1
    assert send(client, wav, key, {"device_id": "changed"}).status_code == 409
    assert send(client, wav, "invalid").status_code == 422
    assert (
        send(
            client, wav, str(uuid4()), {"reading_context": {"title": "Book", "page": -1}}
        ).status_code
        == 422
    )


def test_immediate_accept_and_poll(client, wav):
    response = send(client, wav, str(uuid4()), asynchronous=True)
    assert response.status_code == 202
    key = response.json()["job_id"]
    assert client.app.state.processor.store.get(key)["attempts"] == 0
    result = client.portal.call(client.app.state.processor.process, key)
    assert {"transcript", "saved_path", "type", "answer", "sources", "status"} <= result.keys()
    assert client.get("/api/v1/jobs/" + key).json()["result"] == result


@pytest.mark.parametrize("use_book", [False, True])
def test_reading_context_is_always_attached(client, wav, settings, ai, use_book):
    ai.plan.use_reading_context = use_book
    ai.plan.folder = "Список покупок"
    meta = {
        "timestamp": "2026-10-21T14:00:00Z",
        "device_id": "test-device",
        "firmware_version": "1.0.0",
        "reading_context": {
            "title": "Atomic Habits",
            "author": "James Clear",
            "chapter": "One",
            "page": 4,
            "progress": 5,
        },
    }
    r = send(client, wav, str(uuid4()), meta)
    assert r.status_code == 200, r.text
    path = settings.vault_path / r.json()["saved_path"]
    front = yaml.safe_load(path.read_text().split("---")[1])
    assert front["source_device"] == "test-device"
    assert front["category"] == "Список покупок"
    assert r.json()["category"] == "Список покупок"
    assert front["book"] == "Atomic Habits"
    assert front["author"] == "James Clear"
    assert "Джерело:" in path.read_text()
    assert r.json()["transcript"]


def test_voice_question_returns_sources_without_new_note(client, wav, ai, settings):
    assert send(client, wav, str(uuid4())).status_code == 200
    client.portal.call(client.app.state.processor.index_pending)
    ai.plan.type = "question"
    ai.answer_value = Answer(supported=True, text="На ґанку.")
    r = send(client, wav, str(uuid4()))
    assert r.json()["status"] == "answered"
    assert r.json()["type"] == "question"
    assert r.json()["answer"] == "На ґанку."
    assert r.json()["sources"][0]["path"].endswith(".md")
    assert len(list(settings.vault_path.rglob("*.md"))) == 1


def test_identity_concurrent_and_restart(tmp_path):
    store = JobStore(tmp_path, 10)
    identity = uuid4().hex
    with ThreadPoolExecutor(max_workers=4) as pool:
        keys = list(
            pool.map(
                lambda _: store.create("note", b"audio", "audio/wav", note_id=identity), range(4)
            )
        )
    assert len(set(keys)) == 1
    assert JobStore(tmp_path, 10).create("note", b"audio", "audio/wav", note_id=identity) == keys[0]
    with pytest.raises(IdentityConflict):
        store.create("note", b"different", "audio/wav", note_id=identity)


def test_existing_database_migration(tmp_path):
    path = tmp_path / "jobs.sqlite3"
    with sqlite3.connect(path) as db:
        db.execute(
            'CREATE TABLE jobs(id TEXT PRIMARY KEY, kind TEXT, audio BLOB, mime TEXT, text TEXT, created TEXT, transcript TEXT, plan TEXT, saved_path TEXT, status TEXT DEFAULT "pending", attempts INTEGER DEFAULT 0, next_at REAL DEFAULT 0, result TEXT, error TEXT)'
        )
    store = JobStore(tmp_path, 10)
    assert store.get(store.create("note", b"audio"))["metadata"] == "{}"


def test_sixty_second_wav(client):
    stream = io.BytesIO()
    with wave.open(stream, "wb") as audio:
        audio.setparams((1, 2, 16000, 0, "NONE", "not compressed"))
        audio.writeframes(b"\0\0" * 16000 * 60)
    assert send(client, stream.getvalue(), str(uuid4()), asynchronous=True).status_code == 202


def test_retry_failed_identity_reuses_job_and_note(client, wav, settings):
    identity = uuid4().hex
    accepted = send(client, wav, identity, asynchronous=True).json()
    store = client.app.state.processor.store
    store.update(accepted["job_id"], status="failed", attempts=10, error="TimeoutError")
    retried = send(client, wav, identity, asynchronous=True)
    assert retried.status_code == 202
    assert retried.json()["job_id"] == accepted["job_id"]
    assert store.get(accepted["job_id"])["attempts"] == 0
    client.portal.call(client.app.state.processor.process, accepted["job_id"])
    assert send(client, wav, identity).json()["status"] == "saved"
    assert len(list(settings.vault_path.rglob("*.md"))) == 1


def test_card_fields_and_legacy_enrichment(client, wav, settings, ai):
    ai.plan.folder = "Список покупок"
    ai.plan.markdown_body = "Купити молоко та хліб."
    r = send(client, wav, str(uuid4()))
    assert r.status_code == 200
    result = r.json()
    assert result["category"] == "Список покупок"
    assert result["note_body"] == ai.plan.markdown_body
    assert result["display_version"] == 2
    path = settings.vault_path / result["saved_path"]
    original = path.read_bytes()
    store = client.app.state.processor.store
    legacy = {
        k: v for k, v in result.items() if k not in {"category", "note_body", "display_version"}
    }
    store.update(result["job_id"], result=json.dumps(legacy, ensure_ascii=False))
    assert result["job_id"] in store.pending_display()
    client.portal.call(client.app.state.processor.enrich_display, result["job_id"])
    enriched = client.get("/api/v1/jobs/" + result["job_id"]).json()["result"]
    assert enriched["category"] == "Список покупок"
    assert "Купити молоко" in enriched["note_body"]
    assert path.read_bytes() == original
    assert result["job_id"] not in store.pending_display()


def test_long_card_body_is_not_a_transcript_preview(client, wav, ai):
    body = "Довга нотатка з усіма подробицями.\n" * 100
    ai.plan.markdown_body = body
    result = send(client, wav, str(uuid4())).json()
    assert result["note_body"] == body.strip()
    assert len(json.dumps(result, ensure_ascii=False).encode()) < 16384


def test_display_migration_skips_query_jobs_and_corrupt_results(client, wav):
    store = client.app.state.processor.store
    key = store.create("query", text="Where are keys?")
    store.update(key, status="done", result='{"response":"Here"}')
    assert key not in store.pending_display()
    key = store.create("note", wav, "audio/wav")
    store.update(key, status="done", result="invalid-json")
    assert key not in store.pending_display()


def test_category_cannot_disagree_with_folder(client, wav, ai):
    from mindink.models import NotePlan

    ai.plan.category = "Lista zakupów"
    result = send(client, wav, str(uuid4())).json()
    assert result["category"] == "Ідеї"
    with pytest.raises(ValueError):
        NotePlan(
            category="Lista zakupów",
            folder="Zakupów",
            is_new_folder=True,
            title="Zakupy",
            tags=[],
            markdown_body="Chleb",
        )


def test_legacy_cached_plan_gets_a_real_category(client, wav, ai):
    store = client.app.state.processor.store
    key = store.create("note", wav, "audio/wav")
    legacy = ai.plan.model_dump()
    legacy.pop("category")
    store.update(key, transcript="Купити хліб", plan=json.dumps(legacy, ensure_ascii=False))
    ai.plan.folder = "Список покупок"
    result = client.portal.call(client.app.state.processor.process, key)
    assert "organize" not in ai.calls
    assert result["category"] == "Ідеї"


def test_legacy_done_post_does_not_seal_empty_card_body(client, wav):
    identity = str(uuid4())
    result = send(client, wav, identity).json()
    store = client.app.state.processor.store
    for name in ("display_version", "category", "note_body"):
        result.pop(name, None)
    store.update(result["job_id"], result=json.dumps(result, ensure_ascii=False))
    retry = send(client, wav, identity).json()
    assert retry["display_version"] == 1
    display = client.get("/api/v1/jobs/" + result["job_id"] + "?display=1").json()["result"]
    assert display["display_version"] == 1
    assert display["body_preview"]


def test_legacy_frontmatter_fences_and_body_rules_stay_separate(client, wav, ai, settings):
    ai.plan.title = "x --- y"
    ai.plan.tags = ["---"]
    ai.plan.markdown_body = "Before\n\n---\n\nAfter"
    result = send(client, wav, str(uuid4())).json()
    store = client.app.state.processor.store
    original = (settings.vault_path / result["saved_path"]).read_bytes()
    legacy = {
        k: v for k, v in result.items() if k not in {"category", "note_body", "display_version"}
    }
    store.update(result["job_id"], result=json.dumps(legacy, ensure_ascii=False))
    client.portal.call(client.app.state.processor.enrich_display, result["job_id"])
    display = client.get("/api/v1/jobs/" + result["job_id"]).json()["result"]
    assert display["note_body"] == "Before\n\n---\n\nAfter"
    assert (settings.vault_path / result["saved_path"]).read_bytes() == original


def test_full_unicode_body_delivered_in_bounded_chunks(client, wav, ai):
    body = "Українська 🙂\n" * 4000
    ai.plan.markdown_body = body
    result = send(client, wav, str(uuid4())).json()
    job = result["job_id"]
    display_response = client.get("/api/v1/jobs/" + job + "?display=1")
    assert len(display_response.content) < 16384
    display = display_response.json()["result"]
    assert display["display_version"] == 3
    assert "transcript" not in display and "note_body" not in display
    assert display["body_bytes"] == len(body.strip().encode())
    text, offset = "", 0
    for _ in range(32):
        piece = client.get(f"/api/v1/jobs/{job}/body?offset={offset}")
        assert len(piece.content) < 16384
        value = piece.json()
        text += value["text"]
        assert value["next_offset"] > offset
        offset = value["next_offset"]
        if offset == display["body_chars"]:
            break
    assert text == body.strip()
    assert client.get(f"/api/v1/jobs/{job}/body?offset=-1").status_code == 422
    assert client.get(f"/api/v1/jobs/{job}/body", headers={"X-API-Key": "wrong"}).status_code == 401


def test_chunk_worst_case_json_escaping_fits_wire_budget():
    from mindink.display import chunk, projection

    result = dict(note_body="\x01" * 60000, display_version=2)
    assert len(json.dumps(chunk(result, 0)).encode()) < 16384
    assert len(json.dumps(projection(result)).encode()) < 16384


def test_cached_legacy_plan_with_existing_file_does_not_rewrite_vault(client, wav, ai, settings):
    result = send(client, wav, str(uuid4())).json()
    store = client.app.state.processor.store
    job = store.get(result["job_id"])
    plan = json.loads(job["plan"])
    plan.pop("category")
    original = (settings.vault_path / result["saved_path"]).read_bytes()
    store.update(
        job["id"], status="pending", result=None, plan=json.dumps(plan, ensure_ascii=False)
    )
    ai.plan.category = "Lista zakupów"
    updated = client.portal.call(client.app.state.processor.process, job["id"])
    assert updated["category"] == "Ідеї"
    assert (settings.vault_path / result["saved_path"]).read_bytes() == original


def test_body_endpoint_requires_completed_enrichment(client, wav):
    queued = send(client, wav, str(uuid4()), asynchronous=True).json()
    assert client.get("/api/v1/jobs/" + queued["job_id"] + "/body").status_code == 409


@pytest.mark.parametrize("existing", [True, False])
def test_folder_categories_are_supplied_and_saved(client, wav, settings, ai, existing):
    from mindink.models import NotePlan

    (settings.vault_path / "Особисте").mkdir()
    if existing:
        (settings.vault_path / "Список покупок").mkdir()
    captured = []

    async def organize(data, mime, folders, context=None):
        from mindink.models import AudioNote

        captured.append((folders, context))
        return AudioNote(
            transcript="Купити хліб.",
            plan=NotePlan(
                folder="Список покупок",
                category="Помилкова окрема категорія",
                is_new_folder=not existing,
                title="Купити хліб",
                tags=[],
                markdown_body="Купити хліб.",
            ),
        )

    ai.audio_note = organize
    result = send(
        client, wav, str(uuid4()), {"reading_context": {"title": "Інша тема", "page": 7}}
    ).json()
    folders, context = captured[0]
    assert "Особисте" in folders
    assert ("Список покупок" in folders) is existing
    assert context["reading_context"]["page"] == 7
    assert result["category"] == result["folder"] == "Список покупок"
    assert (settings.vault_path / result["saved_path"]).is_file()


@pytest.mark.parametrize("language", ["uk", "pl"])
def test_recording_language_hint_reaches_transcriber(client, wav, ai, language):
    observed = []

    original = ai.audio_note

    async def transcribe(data, mime, folders, context=None):
        observed.append(context.get("language_hint", "uk"))
        return await original(data, mime, folders, context)

    ai.audio_note = transcribe
    assert send(client, wav, str(uuid4()), {"language_hint": language}).status_code == 200
    assert observed == [language]


def test_missing_device_clock_gets_server_acceptance_date(client, wav):
    result = send(client, wav, str(uuid4())).json()
    store = client.app.state.processor.store
    display = client.get(f"/api/v1/jobs/{result['job_id']}?display=1").json()["result"]
    assert display["recorded_at"] == store.get(result["job_id"])["created"]
