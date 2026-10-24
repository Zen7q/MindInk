import asyncio
import hashlib
import json
import re
import sqlite3
import time
from contextlib import contextmanager
from pathlib import Path
from uuid import uuid4

from loguru import logger

from .models import NotePlan
from .vault import utc_now


class IdentityConflict(Exception):
    pass


class QueueFull(Exception):
    pass


class JobStore:
    """SQLite WAL stores audio and checkpoint state in the same durable transaction."""

    def __init__(self, path: Path, capacity: int):
        path.mkdir(parents=True, exist_ok=True, mode=0o700)
        self.path = path / "jobs.sqlite3"
        self.capacity = capacity
        with self.connect() as db:
            db.execute("PRAGMA journal_mode=WAL")
            db.execute("""CREATE TABLE IF NOT EXISTS jobs (
                id TEXT PRIMARY KEY, kind TEXT NOT NULL, audio BLOB, mime TEXT, text TEXT,
                created TEXT, transcript TEXT, plan TEXT, saved_path TEXT,
                status TEXT DEFAULT 'pending', attempts INTEGER DEFAULT 0,
                next_at REAL DEFAULT 0, result TEXT, error TEXT)""")
            columns = {row[1] for row in db.execute("PRAGMA table_info(jobs)")}
            for name in ("note_id", "request_hash", "metadata"):
                if name not in columns:
                    db.execute(f"ALTER TABLE jobs ADD COLUMN {name} TEXT")
            db.execute("CREATE UNIQUE INDEX IF NOT EXISTS jobs_note_id ON jobs(note_id)")
        self.path.chmod(0o600)

    @contextmanager
    def connect(self):
        db = sqlite3.connect(self.path, timeout=5)
        db.row_factory = sqlite3.Row
        try:
            with db:
                yield db
        finally:
            db.close()

    def create(
        self, kind: str, audio=None, mime=None, text=None, note_id=None, metadata=None
    ) -> str:
        key = uuid4().hex
        serialized = json.dumps(metadata or {}, sort_keys=True, ensure_ascii=False)
        fingerprint = hashlib.sha256(
            (audio or b"") + json.dumps([kind, mime, text, serialized], ensure_ascii=False).encode()
        ).hexdigest()
        with self.connect() as db:
            db.execute("BEGIN IMMEDIATE")
            if note_id:
                previous = db.execute(
                    "SELECT id,request_hash FROM jobs WHERE note_id=?", (note_id,)
                ).fetchone()
                if previous:
                    if previous["request_hash"] != fingerprint:
                        raise IdentityConflict()
                    return previous["id"]
            count = db.execute("SELECT count(*) FROM jobs WHERE status!='done'").fetchone()[0]
            if count >= self.capacity:
                raise QueueFull()
            db.execute(
                "INSERT INTO jobs(id,kind,audio,mime,text,created,note_id,request_hash,metadata) VALUES(?,?,?,?,?,?,?,?,?)",
                (key, kind, audio, mime, text, utc_now(), note_id, fingerprint, serialized),
            )
        return key

    def get(self, key: str) -> dict | None:
        with self.connect() as db:
            row = db.execute("SELECT * FROM jobs WHERE id=?", (key,)).fetchone()
        return dict(row) if row else None

    def update(self, key: str, **fields):
        allowed = {
            "transcript",
            "plan",
            "saved_path",
            "status",
            "attempts",
            "next_at",
            "result",
            "error",
            "audio",
        }
        if not fields or not fields.keys() <= allowed:
            raise ValueError("Invalid job update")
        with self.connect() as db:
            db.execute(
                "UPDATE jobs SET " + ",".join(f"{k}=?" for k in fields) + " WHERE id=?",
                [*fields.values(), key],
            )

    def pending(self) -> list[str]:
        with self.connect() as db:
            return [
                r[0]
                for r in db.execute(
                    "SELECT id FROM jobs WHERE status='pending' AND next_at<=? ORDER BY created LIMIT 8",
                    (time.time(),),
                )
            ]


def plain_answer(text: str) -> str:
    text = re.sub(r"!?\[([^\]]*)\]\([^)]*\)", r"\1", text)
    text = re.sub(r"(?m)^\s*(?:#{1,6}|[-*+]|\d+\.)\s+", "", text)
    text = re.sub(r"[*_`>#~]", "", text)
    text = " ".join(text.split())
    return text[:598].rstrip() or "Нічого релевантного не знайдено."


def nothing_found(query: str) -> str:
    return (
        "Нічого релевантного у нотатках не знайдено."
        if re.search(r"[\u0400-\u04ff]", query)
        else "No relevant information was found in your notes."
    )


class Processor:
    def __init__(self, settings, store, gemini, vault, index):
        self.settings, self.store, self.gemini = settings, store, gemini
        self.vault, self.index = vault, index
        self.lock = (
            asyncio.Lock()
        )  # One process/worker: bounded Gemini concurrency and replay safety.

    async def process(self, key: str) -> dict | None:
        async with self.lock:
            job = await asyncio.to_thread(self.store.get, key)
            if job["status"] == "done":
                return json.loads(job["result"])
            try:
                transcript = job["transcript"] or job["text"]
                if not transcript:
                    transcript = await self.gemini.transcribe(job["audio"], job["mime"])
                    await asyncio.to_thread(self.store.update, key, transcript=transcript)
                metadata = json.loads(job["metadata"] or "{}")
                if job["kind"] == "note":
                    if job["plan"]:
                        plan = NotePlan.model_validate_json(job["plan"])
                    else:
                        folders = await asyncio.to_thread(self.vault.folders)
                        plan = (
                            await self.gemini.organize(transcript, folders, metadata)
                            if metadata
                            else await self.gemini.organize(transcript, folders)
                        )
                        # Validate even if a test/custom adapter returns a constructed object.
                        plan = NotePlan.model_validate_json(plan.model_dump_json())
                        await asyncio.to_thread(self.store.update, key, plan=plan.model_dump_json())
                    if plan.type == "question":
                        answer, sources = await self.query_answer(transcript)
                        result = dict(
                            status="answered",
                            type="question",
                            transcript=transcript,
                            saved_path="",
                            answer=answer,
                            sources=sources,
                            folder="",
                            title=plan.title,
                            job_id=key,
                        )
                    else:
                        path = job["saved_path"]
                        if not path:
                            context = metadata
                            path = await asyncio.to_thread(
                                self.vault.save, plan, key, job["created"], context
                            )
                            await asyncio.to_thread(self.store.update, key, saved_path=path)
                        content = await asyncio.to_thread(self.vault.read, self.vault.root / path)
                        if content is None:
                            raise ValueError("Saved note missing or unreadable")
                        await self.index.upsert(path, content)
                        result = dict(
                            status="saved",
                            type="note",
                            transcript=transcript,
                            saved_path=path,
                            answer="",
                            sources=[],
                            folder=plan.folder,
                            title=plan.title,
                            job_id=key,
                        )
                else:
                    notes = await self.index.search(transcript)
                    if notes:
                        answer = await self.gemini.answer(transcript, notes)
                        response = (
                            plain_answer(answer.text)
                            if answer.supported
                            else nothing_found(transcript)
                        )
                    else:
                        response = nothing_found(transcript)
                    result = dict(response=response)
                await asyncio.to_thread(
                    self.store.update,
                    key,
                    status="done",
                    audio=None,
                    result=json.dumps(result, ensure_ascii=False),
                    error=None,
                )
                return result
            except Exception as exc:
                attempts = job["attempts"] + 1
                delay = min(3600, self.settings.retry_interval * 2 ** min(attempts - 1, 7))
                await asyncio.to_thread(
                    self.store.update,
                    key,
                    attempts=attempts,
                    status="failed" if attempts >= self.settings.retry_max_attempts else "pending",
                    next_at=time.time() + delay,
                    error=type(exc).__name__,
                )
                # Never log transcript, audio, request bodies, tokens, or exception messages.
                logger.warning("Job {} deferred ({})", key, type(exc).__name__)
                return None

    async def query_answer(self, transcript):
        notes = await self.index.search(transcript)
        if not notes:
            return nothing_found(transcript), []
        answer = await self.gemini.answer(transcript, notes)
        if not answer.supported:
            return nothing_found(transcript), []
        sources = list(
            {
                n["path"]: {"path": n["path"], "title": n.get("title", n["path"])} for n in notes
            }.values()
        )
        return plain_answer(answer.text), sources
