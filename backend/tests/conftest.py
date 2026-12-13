import io
import wave

import pytest
from fastapi.testclient import TestClient

from mindink.app import create_app
from mindink.config import Settings
from mindink.models import Answer, AudioNote, NotePlan

KEY = "test-only-key-32-characters-long!!"


class FakeGemini:
    def __init__(self):
        self.fail = None
        self.plan = NotePlan(
            folder="Знання/Ідеї",
            is_new_folder=True,
            title="Їжак і ґанок",
            tags=["ідея"],
            markdown_body="Ключі лежать на ґанку.",
        )
        self.answer_value = Answer(supported=True, text="Ключі лежать на ґанку.")
        self.calls = []

    def check(self, call):
        self.calls.append(call)
        if self.fail == call:
            raise RuntimeError("private upstream error must not be exposed")

    async def audio_note(self, data, mime, folders, context=None):
        self.check("audio_note")
        return AudioNote(transcript="Запам'ятай: ключі лежать на ґанку.", plan=self.plan)

    async def transcribe(self, data, mime, language_hint="uk", allow_silence=False):
        self.check("transcribe")
        return "Запам'ятай: ключі лежать на ґанку."

    async def organize(self, transcript, folders, context=None):
        self.check("organize")
        return self.plan

    async def embed(self, texts, query=False):
        self.check("embed")
        return [[1.0, 0.0, 0.0] for _ in texts]

    async def answer(self, query, notes):
        self.check("answer")
        return self.answer_value

    async def close(self):
        pass


@pytest.fixture
def settings(tmp_path):
    return Settings(
        _env_file=None,
        gemini_api_key="fake",
        api_key=KEY,
        vault_path=tmp_path / "vault",
        chroma_path=tmp_path / "chroma",
        queue_path=tmp_path / "queue",
        books_path=tmp_path / "books",
        workers_enabled=False,
        rate_limit=1000,
        embedding_dimensions=3,
        retry_interval=1,
    )


@pytest.fixture
def ai():
    return FakeGemini()


@pytest.fixture
def client(settings, ai):
    with TestClient(create_app(settings, ai)) as client:
        client.headers["X-API-Key"] = KEY
        yield client


@pytest.fixture
def wav():
    stream = io.BytesIO()
    with wave.open(stream, "wb") as audio:
        audio.setparams((1, 2, 16000, 0, "NONE", "not compressed"))
        audio.writeframes(b"\x00\x00" * 1600)
    return stream.getvalue()
