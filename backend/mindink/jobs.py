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

from .display import markdown_body
from .models import AudioNote, NotePlan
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
            db.execute("""CREATE TABLE IF NOT EXISTS index_queue (
                path TEXT PRIMARY KEY, attempts INTEGER NOT NULL DEFAULT 0,
                next_at REAL NOT NULL DEFAULT 0)""")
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

    def recording_job_exists(self, note_id: str) -> bool:
        with self.connect() as db:
            return (
                db.execute(
                    "SELECT 1 FROM jobs WHERE note_id=? AND json_valid(metadata) "
                    "AND json_extract(metadata,'$._recording')=?",
                    (note_id, note_id),
                ).fetchone()
                is not None
            )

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
                    "SELECT id FROM jobs WHERE status='pending' AND next_at<=? ORDER BY (attempts=0) DESC, created DESC, rowid DESC LIMIT 8",
                    (time.time(),),
                )
            ]

    def complete(self, key: str, result: dict, index_path: str | None = None):
        # The visible result and indexing outbox commit together, before audio deletion.
        with self.connect() as db:
            db.execute(
                "UPDATE jobs SET status='done', audio=NULL, result=?, error=NULL WHERE id=?",
                (json.dumps(result, ensure_ascii=False), key),
            )
            if index_path:
                db.execute(
                    "INSERT INTO index_queue(path) VALUES(?) ON CONFLICT(path) DO NOTHING",
                    (index_path,),
                )

    def index_paths(self) -> set[str]:
        with self.connect() as db:
            return {row[0] for row in db.execute("SELECT path FROM index_queue")}

    def pending_index(self) -> list[dict]:
        with self.connect() as db:
            return [
                dict(row)
                for row in db.execute(
                    "SELECT * FROM index_queue WHERE next_at<=? ORDER BY rowid LIMIT 8",
                    (time.time(),),
                )
            ]

    def finish_index(self, path: str):
        with self.connect() as db:
            db.execute("DELETE FROM index_queue WHERE path=?", (path,))

    def defer_index(self, path: str, attempts: int, delay: float):
        with self.connect() as db:
            db.execute(
                "UPDATE index_queue SET attempts=?,next_at=? WHERE path=?",
                (attempts, time.time() + delay, path),
            )

    def pending_display(self) -> list[str]:
        with self.connect() as db:
            return [
                row[0]
                for row in db.execute(
                    "SELECT id FROM jobs WHERE status='done' AND kind='note' "
                    "AND CASE WHEN json_valid(result) THEN COALESCE(json_extract(result,'$.display_version'),1)<2 ELSE 0 END ORDER BY created DESC LIMIT 2"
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
        from .recordings import Recordings

        self.settings, self.store, self.gemini = settings, store, gemini
        self.recordings = Recordings(
            settings.queue_path, settings.queue_max_jobs, store.recording_job_exists
        )
        self.vault, self.index = vault, index
        self.wake = asyncio.Event()
        self.index_wake = asyncio.Event()
        self.lock = (
            asyncio.Lock()
        )  # One process/worker: bounded Gemini concurrency and replay safety.

    async def process(self, key: str, respect_schedule: bool = False) -> dict | None:
        async with self.lock:
            job = await asyncio.to_thread(self.store.get, key)
            if job["status"] == "done":
                return json.loads(job["result"])
            if respect_schedule and (job["status"] != "pending" or job["next_at"] > time.time()):
                return None  # Another caller may have already deferred this job while we waited.
            try:
                metadata = json.loads(job["metadata"] or "{}")
                transcript = job["transcript"] or job["text"]
                recording = metadata.pop("_recording", None)
                metadata.pop("_recording_hash", None)
                if recording and not transcript:
                    # Checkpoint each minute before proceeding; retries never retranscribe completed parts.
                    count = await asyncio.to_thread(self.recordings.count, recording)
                    texts = []
                    for ordinal in range(count):
                        part = await asyncio.to_thread(self.recordings.part, recording, ordinal)
                        text = part["transcript"]
                        if text is None:
                            text = await self.gemini.transcribe(
                                part["audio"],
                                "audio/wav",
                                language_hint=metadata.get("language_hint", "uk"),
                                allow_silence=True,
                            )
                            await asyncio.to_thread(
                                self.recordings.checkpoint, recording, ordinal, text
                            )
                        texts.append(text)
                    transcript = "\n".join(texts)
                    if not transcript.strip():
                        raise ValueError("No speech in recording")
                    await asyncio.to_thread(self.store.update, key, transcript=transcript)
                if job["kind"] == "note" and not transcript and not job["plan"]:
                    folders = await asyncio.to_thread(self.vault.folders)
                    organized = await self.gemini.audio_note(
                        job["audio"], job["mime"], folders, metadata
                    )
                    organized = AudioNote.model_validate_json(organized.model_dump_json())
                    transcript = organized.transcript
                    job["plan"] = organized.plan.model_dump_json()
                    await asyncio.to_thread(
                        self.store.update, key, transcript=transcript, plan=job["plan"]
                    )
                elif not transcript:
                    transcript = await self.gemini.transcribe(
                        job["audio"], job["mime"], language_hint=metadata.get("language_hint", "uk")
                    )
                    await asyncio.to_thread(self.store.update, key, transcript=transcript)
                index_path = None
                if job["kind"] == "note":
                    if job["plan"]:
                        cached_plan = json.loads(job["plan"])
                        plan = NotePlan.model_validate(cached_plan)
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
                            category=plan.category,
                            note_body=answer,
                            display_version=2,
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
                        index_path = path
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
                            category=plan.category,
                            note_body=markdown_body(content),
                            display_version=2,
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
                await asyncio.to_thread(self.store.complete, key, result, index_path)
                if index_path:
                    self.index_wake.set()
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
                logger.warning(
                    "Job {} deferred ({}; HTTP {})",
                    key,
                    type(exc).__name__,
                    exc.code if isinstance(getattr(exc, "code", None), int) else "unknown",
                )
                return None

    async def index_pending(self):
        # A durable outbox survives restart; errors never demote an already saved note.
        for item in await asyncio.to_thread(self.store.pending_index):
            if self.lock.locked() or await asyncio.to_thread(self.store.pending):
                return
            async with self.lock:
                try:
                    content = await asyncio.to_thread(
                        self.vault.read, self.vault.root / item["path"]
                    )
                    if content is not None:
                        await self.index.upsert(item["path"], content)
                    await asyncio.to_thread(self.store.finish_index, item["path"])
                except Exception as exc:
                    attempts = item["attempts"] + 1
                    delay = min(3600, self.settings.retry_interval * 2 ** min(attempts - 1, 7))
                    await asyncio.to_thread(self.store.defer_index, item["path"], attempts, delay)
                    logger.warning("Indexing deferred ({})", type(exc).__name__)

    async def enrich_display(self, key: str):
        # Upgrade the device cache only. Existing Markdown files remain untouched.
        async with self.lock:
            job = await asyncio.to_thread(self.store.get, key)
            if not job or job["status"] != "done":
                return
            result = json.loads(job["result"])
            if result.get("display_version") == 2:
                return
            try:
                folder = result.get("saved_path", "").rpartition("/")[0]
                category = folder.rsplit("/", 1)[-1] if folder else "Загальне"
                body = result.get("answer", "")
                if result.get("saved_path"):
                    content = await asyncio.to_thread(
                        self.vault.read, self.vault.root / result["saved_path"]
                    )
                    if content is None:
                        return
                    body = markdown_body(content)
                result.update(category=category, note_body=body, display_version=2)
                await asyncio.to_thread(
                    self.store.update, key, result=json.dumps(result, ensure_ascii=False)
                )
            except Exception as exc:
                logger.warning("Note display enrichment deferred ({})", type(exc).__name__)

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
