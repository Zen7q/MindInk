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
def test_context_decision_is_model_driven(client, wav, settings, ai, use_book):
    ai.plan.use_reading_context = use_book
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
    assert ("book" in front) == use_book
    assert ("Джерело:" in path.read_text()) == use_book
    assert r.json()["transcript"]


def test_voice_question_returns_sources_without_new_note(client, wav, ai, settings):
    assert send(client, wav, str(uuid4())).status_code == 200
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
