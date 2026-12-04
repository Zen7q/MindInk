import asyncio
import json

import httpx
import pytest
from google import genai
from google.genai import types

from mindink.gemini import Gemini
from mindink.jobs import JobStore
from mindink.models import AudioNote
from mindink.watch import Workers


@pytest.mark.asyncio
async def test_combined_audio_uses_one_real_sdk_request(settings, wav, ai):
    seen = []
    result = AudioNote(transcript="Купити молоко.", plan=ai.plan)

    def handler(request):
        seen.append(json.loads(request.content))
        return httpx.Response(
            200, json={"candidates": [{"content": {"parts": [{"text": result.model_dump_json()}]}}]}
        )

    gemini = Gemini(settings)
    await gemini.close()
    gemini.client = genai.Client(
        api_key="fake",
        http_options=types.HttpOptions(
            httpx_async_client=httpx.AsyncClient(transport=httpx.MockTransport(handler))
        ),
    )
    try:
        note = await gemini.audio_note(
            wav, "audio/wav", ["Список покупок"], {"language_hint": "uk", "book_title": "Книга"}
        )
        assert note.transcript == "Купити молоко."
        assert len(seen) == 1
        parts = seen[0]["contents"][0]["parts"]
        inline = parts[0]["inlineData"]
        assert inline.get("mimeType", inline.get("mime_type")) == "audio/wav"
        assert "Список покупок" in parts[1]["text"]
        assert "Ukrainian" in json.dumps(seen[0])
        assert seen[0]["generationConfig"]["responseMimeType"] == "application/json"
    finally:
        await gemini.close()


@pytest.mark.parametrize("transcript", [" ", "[NO_SPEECH]", "a\x00b"])
def test_combined_audio_rejects_empty_or_silent_output(ai, transcript):
    with pytest.raises(ValueError):
        AudioNote(transcript=transcript, plan=ai.plan)


def test_saved_note_does_not_wait_for_embedding_and_outbox_survives_restart(
    client, wav, ai, settings
):
    ai.fail = "embed"
    response = client.post("/api/v1/voice-note", content=wav, headers={"Content-Type": "audio/wav"})
    assert response.status_code == 200
    result = response.json()
    assert ai.calls == ["audio_note"]
    store = JobStore(settings.queue_path, 100)
    assert store.index_paths() == {result["saved_path"]}
    client.portal.call(client.app.state.processor.index_pending)
    assert store.get(result["job_id"])["status"] == "done"
    assert store.get(result["job_id"])["audio"] is None
    assert store.pending_index() == []  # Backoff applies only to indexing.
    with store.connect() as db:
        db.execute("UPDATE index_queue SET next_at=0")
    ai.fail = None
    client.portal.call(client.app.state.processor.index_pending)
    assert store.index_paths() == set()
    assert ai.calls.count("audio_note") == 1
    assert len(list(settings.vault_path.rglob("*.md"))) == 1


def test_deleted_note_not_recreated_by_index_outbox(client, wav, settings, ai):
    result = client.post(
        "/api/v1/voice-note", content=wav, headers={"Content-Type": "audio/wav"}
    ).json()
    (settings.vault_path / result["saved_path"]).unlink()
    client.portal.call(client.app.state.processor.index_pending)
    assert not client.app.state.processor.store.index_paths()
    assert "embed" not in ai.calls
    assert not list(settings.vault_path.rglob("*.md"))


def test_new_jobs_precede_retries_and_older_unattempted_jobs(settings):
    store = JobStore(settings.queue_path, 100)
    retry = store.create("note")
    store.update(retry, attempts=1)
    older = store.create("note")
    newest = store.create("note")
    assert store.pending() == [newest, older, retry]


@pytest.mark.asyncio
async def test_worker_wakes_without_waiting_for_retry_interval(client, settings, wav):
    settings.retry_interval = 3600
    processor = client.app.state.processor
    workers = Workers(settings, processor, processor.index, processor.vault)
    task = asyncio.create_task(workers.retry_loop())
    try:
        await asyncio.sleep(0.05)  # Worker reaches its idle wait.
        key = processor.store.create("note", audio=wav, mime="audio/wav")
        processor.wake.set()
        async with asyncio.timeout(2):
            while processor.store.get(key)["status"] != "done":
                await asyncio.sleep(0.01)
    finally:
        task.cancel()
        await asyncio.gather(task, return_exceptions=True)
