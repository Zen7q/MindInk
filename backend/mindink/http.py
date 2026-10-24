import asyncio
import hmac
import io
import json
import time
import wave
from collections import deque

from fastapi import HTTPException, Request
from starlette.datastructures import UploadFile


class Guard:
    """Authenticate and rate-limit before reading; bound even chunked request bodies."""

    def __init__(self, app, settings):
        self.app, self.settings = app, settings
        self.hits = deque()

    async def __call__(self, scope, receive, send):
        if scope["type"] != "http" or not scope["path"].startswith("/api/"):
            return await self.app(scope, receive, send)
        headers = dict(scope["headers"])
        expected = self.settings.api_key.get_secret_value().encode()
        if not hmac.compare_digest(headers.get(b"x-api-key", b""), expected):
            return await self.error(send, 401, "Invalid API key")
        now = time.monotonic()
        while self.hits and self.hits[0] <= now - 60:
            self.hits.popleft()
        if len(self.hits) >= self.settings.rate_limit:
            return await self.error(send, 429, "Rate limit exceeded", [(b"retry-after", b"60")])
        self.hits.append(now)
        # Multipart overhead is bounded separately from the 2 MiB audio/book payload.
        maximum = self.settings.max_upload_bytes + 16384
        try:
            declared = int(headers.get(b"content-length", b"0"))
            if declared < 0:
                raise ValueError()
        except ValueError:
            return await self.error(send, 400, "Invalid Content-Length")
        if declared > maximum:
            return await self.error(send, 413, "Upload exceeds 2 MiB plus multipart envelope")
        body = bytearray()
        try:
            async with asyncio.timeout(30):
                while True:
                    message = await receive()
                    if message["type"] == "http.disconnect":
                        return
                    body.extend(message.get("body", b""))
                    if len(body) > maximum:
                        return await self.error(send, 413, "Upload exceeds limit")
                    if not message.get("more_body", False):
                        break
        except TimeoutError:
            return await self.error(send, 408, "Upload timed out")
        delivered = False

        async def replay():
            nonlocal delivered
            if not delivered:
                delivered = True
                return {"type": "http.request", "body": bytes(body), "more_body": False}
            return await receive()

        return await self.app(scope, replay, send)

    @staticmethod
    async def error(send, status: int, detail: str, headers=None):
        await send(
            {
                "type": "http.response.start",
                "status": status,
                "headers": [(b"content-type", b"application/json"), *(headers or [])],
            }
        )
        await send({"type": "http.response.body", "body": json.dumps({"detail": detail}).encode()})


async def upload(request: Request, limit: int) -> tuple[bytes, str, str]:
    mime = request.headers.get("content-type", "application/octet-stream").split(";", 1)[0].lower()
    filename = ""
    if mime == "multipart/form-data":
        try:
            async with request.form(max_files=1, max_fields=1) as form:
                files = [v for _, v in form.multi_items() if isinstance(v, UploadFile)]
                if len(files) != 1:
                    raise HTTPException(422, "Supply exactly one file field (audio or file)")
                metadata = form.get("metadata", "{}")
                if not isinstance(metadata, str) or len(metadata.encode()) > 4096:
                    raise HTTPException(422, "Invalid metadata")
                request.state.voice_metadata = metadata
                file = files[0]
                data, mime, filename = (
                    await file.read(limit + 1),
                    file.content_type or "",
                    file.filename or "",
                )
        except HTTPException:
            raise
        except Exception as exc:
            raise HTTPException(422, "Invalid multipart upload") from exc
    else:
        data = await request.body()
        filename = request.headers.get("x-filename", "")
    if len(data) > limit:
        raise HTTPException(413, "Maximum payload is 2 MiB")
    if not data:
        raise HTTPException(422, "Empty upload")
    return data, mime.lower(), filename


def audio_mime(data: bytes, mime: str) -> str:
    if data.startswith(b"RIFF") and data[8:12] == b"WAVE":
        try:
            with wave.open(io.BytesIO(data)) as wav:
                if (wav.getframerate(), wav.getsampwidth(), wav.getnchannels()) != (16000, 2, 1):
                    raise ValueError("Expected PCM 16kHz/16-bit/mono")
                if not 0 < wav.getnframes() <= 60 * 16000:
                    raise ValueError("Expected 0-60 seconds")
                if len(wav.readframes(wav.getnframes())) != wav.getnframes() * 2:
                    raise ValueError("Truncated WAV")
        except (ValueError, wave.Error, EOFError) as exc:
            raise HTTPException(
                422, "WAV must be complete PCM 16kHz/16-bit/mono, at most 60s"
            ) from exc
        return "audio/wav"
    signatures = {
        "audio/mpeg": data.startswith(b"ID3")
        or data[:2] in (b"\xff\xfb", b"\xff\xf3", b"\xff\xf2"),
        "audio/ogg": data.startswith(b"OggS"),
        "audio/flac": data.startswith(b"fLaC"),
    }
    if signatures.get(mime):
        return mime
    raise HTTPException(415, "Expected WAV, MP3, Ogg or FLAC audio")
