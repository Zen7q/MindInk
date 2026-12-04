import asyncio
import json

import pytest
import yaml
from fastapi.testclient import TestClient

from mindink.app import create_app
from mindink.models import Answer


def post(client, wav, multipart=False):
    if multipart:
        return client.post("/api/v1/voice-note", files={"audio": ("note.wav", wav, "audio/wav")})
    return client.post("/api/v1/voice-note", content=wav, headers={"Content-Type": "audio/wav"})


def test_note_raw_and_multipart_collisions(client, wav, settings):
    for multipart in (False, True):
        response = post(client, wav, multipart)
        assert response.status_code == 200, response.text
        assert response.json()["status"] == "saved"
        assert response.json()["folder"] == "Знання/Ідеї"
    notes = list(settings.vault_path.rglob("*.md"))
    assert len(notes) == 2
    front = yaml.safe_load(notes[0].read_text().split("---")[1])
    assert front["source"] == "voice"
    assert front["title"] == "Їжак і ґанок"
    assert "created" in front
    assert client.get("/api/v1/jobs/" + response.json()["job_id"]).json()["status"] == "done"


def test_query_audio_and_text(client, wav, ai):
    assert post(client, wav).status_code == 200
    client.portal.call(client.app.state.processor.index_pending)
    for kwargs in (
        {"json": {"text": "Де ключі?"}},
        {"files": {"audio": ("question.wav", wav, "audio/wav")}},
        {"content": "Де ключі?".encode(), "headers": {"Content-Type": "text/plain"}},
    ):
        response = client.post("/api/v1/query", **kwargs)
        assert response.status_code == 200, response.text
        assert response.json() == {"response": "Ключі лежать на ґанку."}
    ai.answer_value = Answer(supported=True, text="**На ґанку.**\n# Двері")
    assert "*" not in client.post("/api/v1/query", json={"text": "Де?"}).json()["response"]
    ai.answer_value = Answer(supported=False, text="Untrusted unsupported output")
    assert "релевантного" in client.post("/api/v1/query", json={"text": "Де?"}).json()["response"]


def test_empty_index_no_hallucination(client, ai):
    response = client.post("/api/v1/query", json={"text": "Where are my keys?"})
    assert "No relevant" in response.json()["response"]
    assert "answer" not in ai.calls


def test_auth_health_validation(client, wav):
    assert client.get("/health", headers={"X-API-Key": "wrong"}).json() == {"status": "ok"}
    assert (
        client.post("/api/v1/voice-note", content=wav, headers={"X-API-Key": "wrong"}).status_code
        == 401
    )
    assert client.get("/api/v1/books", headers={"X-API-Key": "ї".encode().hex()}).status_code == 401
    assert client.post("/api/v1/query", json={"text": " "}).status_code == 422
    assert (
        client.post(
            "/api/v1/query", content=b"{", headers={"Content-Type": "application/json"}
        ).status_code
        == 422
    )
    assert post(client, b"not audio").status_code == 415
    assert post(client, wav[:-10]).status_code == 422
    assert client.get("/api/v1/jobs/not-a-uuid").status_code == 404
    assert client.get("/api/v1/books/" + "f" * 64).status_code == 404
    assert client.get("/api/v1/jobs/" + "f" * 32).status_code == 404


def test_rate_limit(settings, ai):
    settings.rate_limit = 1
    with TestClient(
        create_app(settings, ai), headers={"X-API-Key": settings.api_key.get_secret_value()}
    ) as c:
        assert c.get("/api/v1/books").status_code == 200
        assert c.get("/api/v1/books").status_code == 429
        assert c.get("/health").status_code == 200


def test_upload_limits_chunked_and_multipart(client, wav):
    limit = 2 * 1024 * 1024
    response = client.post(
        "/api/v1/voice-note", files={"audio": ("x.wav", b"x" * (limit + 1), "audio/wav")}
    )
    assert response.status_code == 413
    # No Content-Length: middleware must count bytes, not trust headers.
    response = client.post("/api/v1/voice-note", content=iter([b"x" * limit, b"x" * 20000]))
    assert response.status_code == 413
    assert (
        client.post(
            "/api/v1/voice-note", files=[("audio", ("x", wav)), ("audio", ("y", wav))]
        ).status_code
        == 422
    )


@pytest.mark.parametrize("stage", ["audio_note"])
def test_durable_retry_without_duplicate(client, wav, settings, ai, stage):
    ai.fail = stage
    response = post(client, wav)
    assert response.status_code == 202
    key = response.json()["job_id"]
    store = client.app.state.processor.store
    assert store.get(key)["audio"] == wav
    ai.fail = None
    result = client.portal.call(client.app.state.processor.process, key)
    assert result["status"] == "saved"
    client.portal.call(client.app.state.processor.process, key)
    assert len(list(settings.vault_path.rglob("*.md"))) == 1
    assert store.get(key)["audio"] is None
    assert "private" not in json.dumps(client.get("/api/v1/jobs/" + key).json())


def test_query_failure_queued(client, wav, ai):
    post(client, wav)
    client.portal.call(client.app.state.processor.index_pending)
    ai.fail = "answer"
    response = client.post("/api/v1/query", files={"audio": ("q.wav", wav, "audio/wav")})
    assert response.status_code == 202
    ai.fail = None
    result = client.portal.call(client.app.state.processor.process, response.json()["job_id"])
    assert "response" in result


def test_queue_capacity_and_dead_letter(client, wav, ai, settings):
    processor = client.app.state.processor
    processor.store.capacity = 1
    settings.retry_max_attempts = 1
    ai.fail = "audio_note"
    response = post(client, wav)
    key = response.json()["job_id"]
    assert processor.store.get(key)["status"] == "failed"
    assert processor.store.pending() == []
    assert post(client, wav).status_code == 503


def test_restart_recovery(settings, ai, wav):
    ai.fail = "audio_note"
    with TestClient(
        create_app(settings, ai), headers={"X-API-Key": settings.api_key.get_secret_value()}
    ) as c:
        key = post(c, wav).json()["job_id"]
    ai.fail = None
    with TestClient(
        create_app(settings, ai), headers={"X-API-Key": settings.api_key.get_secret_value()}
    ) as c:
        assert c.portal.call(c.app.state.processor.process, key)["status"] == "saved"
    assert len(list(settings.vault_path.rglob("*.md"))) == 1


def test_watch_reconcile_edit_move_delete(client, settings, ai):
    vault = settings.vault_path
    file = vault / "manual.md"
    file.write_text("Старий запис", encoding="utf-8")
    index = client.app.state.processor.index
    client.portal.call(index.reconcile)
    assert index.collection.count() == 1
    file.write_text("Новий запис", encoding="utf-8")
    client.portal.call(index.reconcile)
    assert index.collection.get()["documents"] == ["Новий запис"]
    file.rename(vault / "moved.md")
    client.portal.call(index.reconcile)
    assert index.collection.get()["metadatas"][0]["path"] == "moved.md"
    (vault / "moved.md").unlink()
    client.portal.call(index.reconcile)
    assert index.collection.count() == 0


def test_stale_or_irrelevant_results_rejected(client, settings):
    file = settings.vault_path / "manual.md"
    file.write_text("Known", encoding="utf-8")
    index = client.app.state.processor.index
    client.portal.call(index.reconcile)
    index.threshold = -1
    assert client.portal.call(index.search, "query") == []
    index.threshold = 2
    file.unlink()
    assert client.portal.call(index.search, "query") == []


def test_real_watcher_and_retry_worker(settings, ai, wav):
    settings.workers_enabled = True
    settings.reconcile_interval = 0.2
    with TestClient(
        create_app(settings, ai), headers={"X-API-Key": settings.api_key.get_secret_value()}
    ) as c:
        ai.fail = "audio_note"
        key = post(c, wav).json()["job_id"]
        ai.fail = None
        store = c.app.state.processor.store
        store.update(key, next_at=0)

        async def wait_done():
            async with asyncio.timeout(10):
                while store.get(key)["status"] != "done":
                    await asyncio.sleep(0.05)

        c.portal.call(wait_done)
        manual = settings.vault_path / "watch.md"
        manual.write_text("Watcher test", encoding="utf-8")

        async def wait_index():
            async with asyncio.timeout(10):
                while c.app.state.processor.index.collection.count() != 2:
                    await asyncio.sleep(0.05)

        c.portal.call(wait_index)


def test_foreground_deadline_leaves_durable_job(client, settings, ai, wav):
    settings.foreground_timeout = 0.02
    original = ai.audio_note

    async def slow(*args):
        await asyncio.sleep(1)
        return await original(*args)

    ai.audio_note = slow
    response = post(client, wav)
    assert response.status_code == 202
    key = response.json()["job_id"]
    assert client.app.state.processor.store.get(key)["status"] == "pending"
    ai.audio_note = original
    assert client.portal.call(client.app.state.processor.process, key)["status"] == "saved"
