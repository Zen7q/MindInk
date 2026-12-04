"""Explicit OFFLINE demo with fake Gemini; binds loopback and uses an isolated vault."""

from pathlib import Path

import uvicorn
from mindink.app import create_app
from mindink.config import Settings
from mindink.models import Answer, AudioNote, NotePlan


class DemoGemini:
    async def audio_note(self, data, mime, folders, context=None):
        transcript = await self.transcribe(data, mime)
        return AudioNote(
            transcript=transcript,
            plan=await self.organize(transcript, folders, context),
        )

    async def transcribe(self, data, mime, language_hint="uk"):
        return "Ключі лежать на ґанку."

    async def organize(self, transcript, folders, context=None):
        return NotePlan(
            folder="Демо",
            is_new_folder=True,
            title="Ключі",
            tags=["демо"],
            markdown_body=transcript,
        )

    async def embed(self, texts, query=False):
        return [[1.0, 0.0, 0.0] for _ in texts]

    async def answer(self, query, notes):
        return Answer(supported=True, text="ДЕМО: ключі лежать на ґанку.")

    async def close(self):
        pass


if __name__ == "__main__":
    root = Path("data/offline-demo")
    config = Settings(
        _env_file=None,
        gemini_api_key="offline-demo",
        api_key="offline-demo-key-32-characters!!",
        vault_path=root / "vault",
        chroma_path=root / "chroma",
        queue_path=root / "queue",
        books_path=root / "books",
        embedding_dimensions=3,
        embedding_model="offline-demo",
    )
    print("OFFLINE DEMO — Gemini is mocked, responses are fixed. Port: 8001")
    uvicorn.run(create_app(config, DemoGemini()), host="127.0.0.1", port=8001)
