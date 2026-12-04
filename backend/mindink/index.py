import asyncio
import hashlib
import json

import chromadb
from chromadb.config import Settings as ChromaSettings
from loguru import logger

from .vault import Vault


def digest(text: str) -> str:
    return hashlib.sha256(text.encode()).hexdigest()


class Index:
    def __init__(self, settings, gemini, vault: Vault):
        self.gemini, self.vault = gemini, vault
        self.threshold = settings.rag_max_distance
        self.lock = asyncio.Lock()
        self.client = chromadb.PersistentClient(
            path=str(settings.chroma_path),
            settings=ChromaSettings(anonymized_telemetry=False),
        )
        # Different models/dimensions must not mix vectors.
        name = digest(f"{settings.embedding_model}:{settings.embedding_dimensions}")[:16]
        self.collection = self.client.get_or_create_collection(
            f"notes-{name}",
            embedding_function=None,
            metadata={"hnsw:space": "cosine"},
        )

    async def upsert(self, path: str, text: str):
        async with self.lock:
            old = await asyncio.to_thread(self.collection.get, where={"path": path})
            fingerprint = digest(text)
            if old["ids"] and all(m.get("hash") == fingerprint for m in old["metadatas"]):
                return
            chunks = [
                text[i : i + 4000] for i in range(0, len(text), 3800) if text[i : i + 4000].strip()
            ]
            ids = [f"{digest(path)}:{fingerprint}:{i}" for i in range(len(chunks))]
            if chunks:
                embeddings = await self.gemini.embed(chunks)
                front = self.vault.frontmatter(text)
                metadata = dict(
                    path=path,
                    date=str(front.get("created", "")),
                    tags=json.dumps(front.get("tags", []), ensure_ascii=False),
                    hash=fingerprint,
                )
                await asyncio.to_thread(
                    self.collection.upsert,
                    ids=ids,
                    documents=chunks,
                    embeddings=embeddings,
                    metadatas=[metadata] * len(chunks),
                )
            stale = list(set(old["ids"]) - set(ids))
            if stale:
                await asyncio.to_thread(self.collection.delete, ids=stale)

    async def reconcile(self, skip_paths=(), should_pause=lambda: False):
        snapshot = await asyncio.to_thread(self.vault.snapshot)
        for path, text in snapshot.items():
            if should_pause():
                return
            if path in skip_paths:
                continue
            try:
                await self.upsert(path, text)
            except Exception as exc:
                logger.warning("Index retry needed ({})", type(exc).__name__)
        async with self.lock:
            current = await asyncio.to_thread(self.collection.get, include=["metadatas"])
            stale = [
                key
                for key, meta in zip(current["ids"], current["metadatas"])
                if meta["path"] not in snapshot
            ]
            if stale:
                await asyncio.to_thread(self.collection.delete, ids=stale)

    async def search(self, text: str) -> list[dict]:
        async with self.lock:
            count = await asyncio.to_thread(self.collection.count)
            if not count:
                return []
            vector = (await self.gemini.embed([text], query=True))[0]
            result = await asyncio.to_thread(
                self.collection.query,
                query_embeddings=[vector],
                n_results=min(5, count),
                include=["documents", "metadatas", "distances"],
            )
        notes = []
        for document, meta, distance in zip(
            result["documents"][0], result["metadatas"][0], result["distances"][0]
        ):
            # Do not answer from deleted files while a watcher event is still pending.
            current = await asyncio.to_thread(self.vault.read, self.vault.root / meta["path"])
            if (
                current is not None
                and digest(current) == meta["hash"]
                and distance <= self.threshold
            ):
                notes.append(
                    {
                        "path": meta["path"],
                        "title": str(self.vault.frontmatter(current).get("title", meta["path"])),
                        "text": document,
                    }
                )
        return notes
