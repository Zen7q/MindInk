import asyncio
import json
from contextlib import asynccontextmanager
from uuid import UUID

from fastapi import FastAPI, HTTPException, Query, Request
from fastapi.responses import FileResponse, JSONResponse
from loguru import logger
from pydantic import ValidationError

from .books import Books
from .config import Settings
from .display import chunk as display_chunk
from .display import projection as display_projection
from .gemini import Gemini
from .http import Guard, audio_mime, upload
from .index import Index
from .jobs import IdentityConflict, JobStore, Processor, QueueFull
from .models import QueryReply, Queued, Saved, TextQuery, VoiceMetadata
from .vault import Vault
from .watch import Workers


def create_app(settings: Settings | None = None, gemini=None) -> FastAPI:
    settings = settings or Settings()

    @asynccontextmanager
    async def lifespan(app):
        ai = gemini or Gemini(settings)
        vault = await asyncio.to_thread(Vault, settings.vault_path)
        index = await asyncio.to_thread(Index, settings, ai, vault)
        store = await asyncio.to_thread(JobStore, settings.queue_path, settings.queue_max_jobs)
        books = await asyncio.to_thread(Books, settings.books_path)
        processor = Processor(settings, store, ai, vault, index)
        app.state.processor, app.state.books = processor, books
        workers = Workers(settings, processor, index, vault) if settings.workers_enabled else None
        if workers:
            workers.start()
        logger.info("MindInk started (one worker)")
        try:
            yield
        finally:
            if workers:
                await workers.close()
            await ai.close()

    app = FastAPI(title="MindInk", version="0.1.0", lifespan=lifespan)
    app.add_middleware(Guard, settings=settings)

    @app.get("/health")
    async def health():
        return {"status": "ok"}  # Liveness only, deliberately does not spend Gemini quota.

    @app.post("/api/v1/voice-note", response_model=Saved | Queued)
    async def note(request: Request):
        data, mime, _ = await upload(request, settings.max_upload_bytes)
        mime = audio_mime(data, mime)
        try:
            raw = getattr(
                request.state, "voice_metadata", request.headers.get("X-Note-Metadata", "{}")
            )
            if len(raw.encode()) > 4096:
                raise ValueError()
            value = VoiceMetadata.model_validate_json(raw)
            metadata = value.model_dump(mode="json", exclude_defaults=True, exclude_none=True)
            note_id = request.headers.get("Idempotency-Key")
            if note_id:
                note_id = UUID(note_id).hex
        except (ValueError, ValidationError):
            raise HTTPException(422, "Invalid metadata or idempotency UUID") from None
        return await submit(request, "note", data, mime, note_id=note_id, metadata=metadata)

    @app.post("/api/v1/recordings/{note_id}/parts/{ordinal}")
    async def recording_part(
        note_id: str, ordinal: int, request: Request, total: int = Query(alias="bytes")
    ):
        data, mime, _ = await upload(request, settings.max_upload_bytes)
        if audio_mime(data, mime) != "audio/wav":
            raise HTTPException(422, "Recording parts must be PCM WAV")
        try:
            note_id = UUID(note_id).hex
            raw = getattr(request.state, "voice_metadata", "{}")
            value = VoiceMetadata.model_validate_json(raw)
            metadata = value.model_dump(mode="json", exclude_defaults=True, exclude_none=True)
            next_part, digest = await asyncio.to_thread(
                request.app.state.processor.recordings.put, note_id, ordinal, total, data, metadata
            )
        except IdentityConflict:
            raise HTTPException(409, "Recording identity conflict") from None
        except QueueFull:
            raise HTTPException(503, "Recording queue full") from None
        except (ValueError, ValidationError):
            raise HTTPException(422, "Invalid recording part or metadata") from None
        if digest is None:
            return {"status": "part", "next_part": next_part}
        metadata["_recording"] = note_id
        metadata["_recording_hash"] = digest
        return await submit(request, "note", mime="audio/wav", note_id=note_id, metadata=metadata)

    @app.post("/api/v1/query", response_model=QueryReply | Queued)
    async def query(request: Request):
        content_type = request.headers.get("content-type", "").split(";", 1)[0]
        if content_type in {"application/json", "text/plain"}:
            if len(await request.body()) > 16384:
                raise HTTPException(413, "Text query too large")
            try:
                value = (
                    await request.json()
                    if content_type == "application/json"
                    else {"text": (await request.body()).decode("utf-8")}
                )
                text = TextQuery.model_validate(value).text.strip()
                if not text:
                    raise ValueError()
            except (ValidationError, ValueError, UnicodeError) as exc:
                raise HTTPException(
                    422, "Expected a nonempty text query (max 4000 characters)"
                ) from exc
            return await submit(request, "query", text=text)
        data, mime, _ = await upload(request, settings.max_upload_bytes)
        return await submit(request, "query", data, audio_mime(data, mime))

    async def submit(request, kind, data=None, mime=None, text=None, note_id=None, metadata=None):
        processor = request.app.state.processor
        try:
            key = await asyncio.to_thread(
                processor.store.create, kind, data, mime, text, note_id, metadata
            )
        except IdentityConflict as exc:
            raise HTTPException(409, "Note ID already used for a different payload") from exc
        except QueueFull as exc:
            raise HTTPException(503, "Queue full; retry later") from exc
        result = None
        previous = await asyncio.to_thread(processor.store.get, key)
        if previous["status"] == "done":
            result = json.loads(previous["result"])
            return (
                JSONResponse(
                    display_projection(
                        result, previous["created"], request.query_params.get("inline") == "1"
                    )
                )
                if request.query_params.get("display") == "1"
                else result
            )
        if previous["status"] == "failed":
            await asyncio.to_thread(
                processor.store.update, key, status="pending", attempts=0, next_at=0, error=None
            )
        processor.wake.set()
        if request.headers.get("Prefer") == "respond-async":
            return JSONResponse({"status": "queued", "job_id": key}, status_code=202)
        try:
            async with asyncio.timeout(settings.foreground_timeout):
                result = await processor.process(key, respect_schedule=True)
        except TimeoutError:
            pass  # Durable pending job survives cancellation; background worker resumes it.
        if result is None:
            return JSONResponse({"status": "queued", "job_id": key}, status_code=202)
        return (
            JSONResponse(
                display_projection(
                    result, previous["created"], request.query_params.get("inline") == "1"
                )
            )
            if request.query_params.get("display") == "1"
            else result
        )

    @app.get("/api/v1/jobs/{key}")
    async def job_status(key: str, request: Request, display: bool = False, inline: bool = False):
        try:
            UUID(key)
        except ValueError as exc:
            raise HTTPException(404, "Job not found") from exc
        job = await asyncio.to_thread(request.app.state.processor.store.get, key)
        if job is None:
            raise HTTPException(404, "Job not found")
        result = json.loads(job["result"]) if job["result"] else None
        if display and result is not None:
            try:
                result = display_projection(result, job["created"], inline)
            except ValueError:
                raise HTTPException(413, "Note exceeds device display bounds") from None
        return {
            "job_id": key,
            "status": job["status"],
            "attempts": job["attempts"],
            "result": result,
            "error": job["error"],
        }

    @app.get("/api/v1/jobs/{key}/body")
    async def note_body_chunk(key: str, request: Request, offset: int = Query(default=0, ge=0)):
        try:
            UUID(key)
        except ValueError:
            raise HTTPException(404, "Job not found") from None
        job = await asyncio.to_thread(request.app.state.processor.store.get, key)
        if not job:
            raise HTTPException(404, "Job not found")
        result = json.loads(job["result"]) if job["result"] else {}
        if job["status"] != "done" or result.get("display_version", 1) < 2:
            raise HTTPException(409, "Display data not ready")
        try:
            return display_chunk(result, offset)
        except ValueError:
            raise HTTPException(413, "Invalid display body or offset") from None

    @app.post("/api/v1/books", status_code=201)
    async def book_upload(request: Request):
        data, _, filename = await upload(request, settings.max_upload_bytes)
        try:
            return await asyncio.to_thread(request.app.state.books.convert, data, filename)
        except Exception as exc:
            logger.warning("Book rejected ({})", type(exc).__name__)
            raise HTTPException(
                422, "Invalid, oversized, encrypted or unsupported EPUB/FB2"
            ) from exc

    @app.get("/api/v1/books")
    async def books(request: Request):
        return {"books": await asyncio.to_thread(request.app.state.books.list)}

    async def metadata(key: str, request: Request):
        try:
            return await asyncio.to_thread(request.app.state.books.metadata, key)
        except (OSError, ValueError) as exc:
            raise HTTPException(404, "Book not found") from exc

    @app.get("/api/v1/books/{key}/metadata")
    async def book_metadata(key: str, request: Request):
        return await metadata(key, request)

    @app.get("/api/v1/books/{key}")
    async def book_download(key: str, request: Request):
        await metadata(key, request)
        return FileResponse(
            request.app.state.books.root / f"{key}.txt",
            media_type="text/plain; charset=utf-8",
            filename=f"{key}.txt",
        )

    return app
