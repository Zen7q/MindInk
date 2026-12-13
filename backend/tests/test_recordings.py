import io
import wave
from uuid import uuid4

from mindink.recordings import PART_BYTES, Recordings


def audio(pcm):
    out = io.BytesIO()
    with wave.open(out, "wb") as w:
        w.setparams((1, 2, 16000, 0, "NONE", "not compressed"))
        w.writeframes(pcm)
    return out.getvalue()


def post(client, key, part, total, data, **kwargs):
    return client.post(
        f"/api/v1/recordings/{key}/parts/{part}?bytes={total}",
        files={"audio": ("part.wav", data, "audio/wav")},
        data={"metadata": '{"language_hint":"uk"}'},
        **kwargs,
    )


def test_long_note_is_one_job_and_replay_skips_received_parts(client, ai):
    key = uuid4().hex
    first, last = audio(b"\x01\x00" * (PART_BYTES // 2)), audio(b"\x02\x00" * 16000)
    total = PART_BYTES + 32000
    assert post(client, key, 0, total, first).json() == {"status": "part", "next_part": 1}
    result = post(client, key, 1, total, last)
    assert result.status_code == 200 and result.json()["status"] == "saved"
    job = result.json()["job_id"]
    assert ai.calls.count("transcribe") == 2 and ai.calls.count("organize") == 1
    assert ai.calls.count("audio_note") == 0
    replay = post(client, key, 0, total, first)
    assert replay.status_code == 200 and replay.json()["job_id"] == job
    assert ai.calls.count("transcribe") == 2
    assert client.app.state.processor.recordings.part(key, 0)["audio"] is None


def test_recording_parts_reject_gaps_identity_changes_and_wrong_lengths(client):
    key, total = uuid4().hex, PART_BYTES + 32000
    first = audio(b"\x01\x00" * (PART_BYTES // 2))
    assert post(client, key, 1, total, audio(b"\0\0" * 16000)).status_code == 422
    assert post(client, key, 0, total, first).status_code == 200
    assert post(client, key, 0, total, audio(b"\x02\x00" * (PART_BYTES // 2))).status_code == 409
    assert post(client, key, 0, total + 2, first).status_code == 409
    assert post(client, key, 1, total, audio(b"\0\0" * 100)).status_code == 422


def test_long_transcription_resumes_after_partial_failure(client, ai):
    key, total = uuid4().hex, PART_BYTES + 32000
    first, last = audio(b"\x01\x00" * (PART_BYTES // 2)), audio(b"\x02\x00" * 16000)
    post(client, key, 0, total, first)
    original = ai.transcribe
    count = 0

    async def flaky(*args, **kwargs):
        nonlocal count
        count += 1
        if count == 2:
            raise RuntimeError("temporary")
        return await original(*args, **kwargs)

    ai.transcribe = flaky
    result = post(client, key, 1, total, last)
    assert result.status_code == 202
    assert client.app.state.processor.recordings.part(key, 0)["transcript"]
    store = client.app.state.processor.store
    store.update(result.json()["job_id"], next_at=0)
    retry = post(client, key, 0, total, first)
    assert retry.status_code == 200
    assert count == 3  # First minute was checkpointed and never sent to Gemini again.


def test_parts_survive_store_restart(settings):
    settings.queue_path.mkdir()
    store = Recordings(settings.queue_path, 1)
    key, total = uuid4().hex, PART_BYTES + 32000
    first = audio(b"\x01\x00" * (PART_BYTES // 2))
    assert store.put(key, 0, total, first, {}) == (1, None)
    reopened = Recordings(settings.queue_path, 1)
    assert reopened.put(key, 0, total, first, {}) == (1, None)
    assert reopened.part(key, 0)["audio"] == first


def test_abandoned_upload_expires_but_replay_refreshes_it(settings, monkeypatch):
    import pytest

    import mindink.recordings as module
    from mindink.jobs import QueueFull

    settings.queue_path.mkdir()
    now = [0]
    monkeypatch.setattr(module.time, "time", lambda: now[0])
    store = Recordings(settings.queue_path, 1)
    a, b = uuid4().hex, uuid4().hex
    first, total = audio(b"\0\0" * (PART_BYTES // 2)), PART_BYTES + 32000
    store.put(a, 0, total, first, {})
    now[0] = 6 * 86400
    store.put(a, 0, total, first, {})
    now[0] = 8 * 86400
    with pytest.raises(QueueFull):
        store.put(b, 0, total, first, {})
    now[0] = 14 * 86400
    assert store.put(b, 0, total, first, {}) == (1, None)
    assert store.count(a) == 0


def test_submitted_recording_never_expires(settings, monkeypatch):
    import pytest

    import mindink.recordings as module
    from mindink.jobs import QueueFull

    settings.queue_path.mkdir()
    key, other = uuid4().hex, uuid4().hex
    now = [0]
    monkeypatch.setattr(module.time, "time", lambda: now[0])
    store = Recordings(settings.queue_path, 1, submitted=lambda candidate: candidate == key)
    first, total = audio(b"\0\0" * (PART_BYTES // 2)), PART_BYTES + 32000
    store.put(key, 0, total, first, {})
    now[0] = 30 * 86400
    with pytest.raises(QueueFull):
        store.put(other, 0, total, first, {})
    assert store.part(key, 0)["audio"] == first
