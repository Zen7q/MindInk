"""Browser setup portal and supervised real backend. No Docker socket is mounted."""

import asyncio
import hmac
import os
import sys
import time
from collections import deque
from contextlib import asynccontextmanager, closing
from pathlib import Path

import httpx
import uvicorn
from fastapi import FastAPI, HTTPException, Request
from fastapi.responses import FileResponse, HTMLResponse, JSONResponse
from loguru import logger
from pydantic import BaseModel, SecretStr, ValidationError

from .appliance_config import ApplianceSettings, ApplianceStore
from .gemini import Gemini
from .http import audio_mime, upload
from .models import TextQuery


class Supervisor:
    def __init__(self, store: ApplianceStore):
        self.store = store
        self.process = None
        self.lock = asyncio.Lock()
        self.monitor = None
        self.stopping = False
        self.failures = 0

    async def start(self):
        if self.store.load().gemini_api_key.get_secret_value():
            await self.restart()
        self.monitor = asyncio.create_task(self.watch())

    async def spawn(self):
        env = os.environ.copy()
        env["MINDINK_DATA_DIR"] = str(self.store.root)
        self.process = await asyncio.create_subprocess_exec(
            sys.executable,
            "-m",
            "mindink.appliance_backend",
            env=env,
        )
        logger.info("Backend started")

    async def stop_child(self):
        if self.process and self.process.returncode is None:
            try:
                self.process.terminate()
            except ProcessLookupError:
                pass
            try:
                await asyncio.wait_for(self.process.wait(), 30)
            except TimeoutError:
                self.process.kill()
                await self.process.wait()
        self.process = None

    async def restart(self, config: ApplianceSettings | None = None):
        async with self.lock:
            await self.stop_child()
            if config is not None:
                await asyncio.to_thread(self.store.save, config)
            if not self.stopping and self.store.load().gemini_api_key.get_secret_value():
                await self.spawn()
            self.failures = 0

    async def watch(self):
        while True:
            await asyncio.sleep(min(60, 2 ** min(self.failures, 6)))
            async with self.lock:
                if self.stopping:
                    return
                configured = self.store.load().gemini_api_key.get_secret_value()
                if configured and (not self.process or self.process.returncode is not None):
                    self.failures += 1
                    logger.warning("Backend unavailable; restarting")
                    try:
                        await self.spawn()
                    except OSError as exc:
                        logger.warning("Backend restart deferred ({})", type(exc).__name__)

    async def close(self):
        self.stopping = True
        if self.monitor:
            self.monitor.cancel()
            await asyncio.gather(self.monitor, return_exceptions=True)
        async with self.lock:
            await self.stop_child()


class AdminGuard:
    """Separate admin credential; bounded request bodies and login rate limiting."""

    def __init__(self, app, store):
        self.app, self.store = app, store
        self.failures = deque()

    async def __call__(self, scope, receive, send):
        if scope["type"] != "http" or not scope["path"].startswith("/manage/"):
            return await self.app(scope, receive, send)
        headers = dict(scope["headers"])
        now = time.monotonic()
        while self.failures and self.failures[0] < now - 60:
            self.failures.popleft()
        if not hmac.compare_digest(headers.get(b"x-admin-key", b""), self.store.admin_key.encode()):
            self.failures.append(now)
            while len(self.failures) > 10:
                self.failures.popleft()
            return await self.error(
                send, 429 if len(self.failures) >= 10 else 401, "Неправильний код керування."
            )
        body = bytearray()
        limit = 2 * 1024 * 1024 + 16384 if scope["path"] == "/manage/voice-note" else 16384
        try:
            async with asyncio.timeout(30):
                while True:
                    message = await receive()
                    if message["type"] == "http.disconnect":
                        return
                    body.extend(message.get("body", b""))
                    if len(body) > limit:
                        return await self.error(send, 413, "Завеликий запит.")
                    if not message.get("more_body"):
                        break
        except TimeoutError:
            return await self.error(send, 408, "Час завантаження минув.")
        delivered = False

        async def replay():
            nonlocal delivered
            if not delivered:
                delivered = True
                return {"type": "http.request", "body": bytes(body), "more_body": False}
            return await receive()

        return await self.app(scope, replay, send)

    @staticmethod
    async def error(send, status, message):
        response = JSONResponse({"detail": message}, status_code=status)
        await response({"type": "http"}, None, send)


class CheckSettings(BaseModel):
    gemini_api_key: SecretStr = SecretStr("")
    gemini_model: str = "gemini-2.5-flash"
    embedding_model: str = "gemini-embedding-001"


def create_appliance(root: Path | None = None, supervisor_factory=Supervisor, probe=None):
    store = ApplianceStore(root or Path(os.getenv("MINDINK_DATA_DIR", "data/appliance")))
    supervisor = supervisor_factory(store)

    @asynccontextmanager
    async def lifespan(app):
        app.state.http = httpx.AsyncClient(timeout=60, trust_env=False)
        await supervisor.start()
        try:
            yield
        finally:
            await supervisor.close()
            await app.state.http.aclose()

    app = FastAPI(
        title="MindInk керування",
        docs_url=None,
        redoc_url=None,
        openapi_url=None,
        lifespan=lifespan,
    )
    app.state.store, app.state.supervisor = store, supervisor
    app.add_middleware(AdminGuard, store=store)
    check_lock = asyncio.Lock()

    @app.middleware("http")
    async def browser_headers(request, call_next):
        response = await call_next(request)
        response.headers["Cache-Control"] = "no-store"
        response.headers["X-Content-Type-Options"] = "nosniff"
        response.headers["Referrer-Policy"] = "no-referrer"
        response.headers["Content-Security-Policy"] = (
            "default-src 'self'; script-src 'self'; style-src 'self'; "
            "frame-ancestors 'none'; base-uri 'none'; form-action 'self'"
        )
        return response

    web = Path(__file__).parent / "web"

    @app.get("/", response_class=HTMLResponse)
    async def home():
        return (web / "index.html").read_text()

    @app.get("/ui/{asset}")
    async def asset(asset: str):
        if asset not in {"app.js", "style.css"}:
            raise HTTPException(404)
        return FileResponse(
            web / asset, media_type="text/javascript" if asset.endswith(".js") else "text/css"
        )

    @app.get("/health")
    async def health():
        return {"status": "ok"}

    async def backend_ready():
        if not supervisor.process or supervisor.process.returncode is not None:
            return False
        try:
            return (
                await app.state.http.get("http://127.0.0.1:8000/health", timeout=2)
            ).status_code == 200
        except httpx.HTTPError:
            return False

    @app.get("/manage/status")
    async def status():
        config = store.load()
        ready = await backend_ready()
        counts = await asyncio.to_thread(queue_counts, store)
        return {
            "configured": bool(config.gemini_api_key.get_secret_value()),
            "running": ready,
            "queue": counts,
            "vault": str(store.root / "vault" / config.vault_folder),
            "settings": {
                k: v for k, v in config.model_dump(mode="json").items() if k != "gemini_api_key"
            },
        }

    @app.post("/manage/settings")
    async def save_settings(request: Request):
        # Do not return Pydantic errors with input values (which can contain API secrets).
        try:
            config = ApplianceSettings.model_validate(await request.json())
        except (ValidationError, ValueError):
            raise HTTPException(
                422, "Перевірте ключ, назви моделей і папку (до двох рівнів)."
            ) from None
        if not config.gemini_api_key.get_secret_value():
            config.gemini_api_key = store.load().gemini_api_key
        if not config.gemini_api_key.get_secret_value():
            raise HTTPException(422, "Спочатку вставте ключ Gemini.")
        current = store.load()
        if config.vault_folder != current.vault_folder and await asyncio.to_thread(
            unfinished_jobs, store
        ):
            raise HTTPException(409, "Спочатку завершіть завдання у черзі, потім змінюйте папку.")
        await supervisor.restart(config)
        return {"status": "saved"}

    async def probe_gemini(config):
        if probe:
            return await probe(config)
        settings = store.backend_settings().model_copy(
            update={
                "gemini_api_key": config.gemini_api_key,
                "gemini_model": config.gemini_model,
                "embedding_model": config.embedding_model,
            }
        )
        ai = Gemini(settings)
        try:
            # Two sequential calls, each with the same deadline as background jobs.
            async with asyncio.timeout(2 * settings.request_timeout + 5):
                await ai.generate("Reply only OK.", "Connection test")
                await ai.embed(["MindInk connection test"])
        finally:
            await ai.close()

    @app.post("/manage/check")
    async def check(request: Request):
        try:
            values = CheckSettings.model_validate(await request.json())
            config = ApplianceSettings(**values.model_dump())
        except (ValidationError, ValueError):
            raise HTTPException(422, "Неправильний формат ключа або моделі.") from None
        if not config.gemini_api_key.get_secret_value():
            config.gemini_api_key = store.load().gemini_api_key
        if not config.gemini_api_key.get_secret_value():
            raise HTTPException(422, "Вставте ключ Gemini.")
        if check_lock.locked():
            raise HTTPException(409, "Перевірка вже триває.")
        async with check_lock:
            try:
                await probe_gemini(config)
            except Exception as exc:
                logger.warning("Gemini connection check failed ({})", type(exc).__name__)
                raise HTTPException(
                    502, "Gemini недоступний. Перевірте ключ, назви моделей, квоту та інтернет."
                ) from None
        return {"status": "ok", "message": "Gemini та пошук доступні."}

    @app.post("/manage/retry-failed")
    async def retry_failed():
        if not store.load().gemini_api_key.get_secret_value():
            raise HTTPException(409, "Спочатку збережіть налаштування.")
        count = await asyncio.to_thread(requeue_failed, store)
        return {"status": "queued", "count": count}

    @app.get("/manage/device-key")
    async def device_key():
        return {"api_key": store.device_key}

    async def forward(path: str, content: bytes, content_type: str):
        if not store.load().gemini_api_key.get_secret_value():
            raise HTTPException(409, "Спочатку збережіть налаштування.")
        try:
            result = await app.state.http.post(
                "http://127.0.0.1:8000" + path,
                content=content,
                headers={"X-API-Key": store.device_key, "Content-Type": content_type},
            )
        except httpx.HTTPError:
            raise HTTPException(503, "Бекенд запускається. Спробуйте за кілька секунд.") from None
        return JSONResponse(result.json(), status_code=result.status_code)

    @app.post("/manage/query")
    async def query(request: Request):
        try:
            value = TextQuery.model_validate(await request.json())
        except (ValidationError, ValueError):
            raise HTTPException(422, "Введіть запит до 4000 символів.") from None
        return await forward("/api/v1/query", value.model_dump_json().encode(), "application/json")

    @app.post("/manage/voice-note")
    async def note(request: Request):
        data, mime, _ = await upload(request, 2 * 1024 * 1024)
        return await forward("/api/v1/voice-note", data, audio_mime(data, mime))

    @app.get("/manage/jobs/{key}")
    async def job(key: str):
        if not re_job_id(key):
            raise HTTPException(404)
        try:
            result = await app.state.http.get(
                f"http://127.0.0.1:8000/api/v1/jobs/{key}", headers={"X-API-Key": store.device_key}
            )
        except httpx.HTTPError:
            raise HTTPException(503, "Бекенд запускається.") from None
        return JSONResponse(result.json(), status_code=result.status_code)

    return app


def requeue_failed(store):
    import sqlite3

    path = store.root / "queue" / "jobs.sqlite3"
    if not path.exists():
        return 0
    try:
        with closing(sqlite3.connect(path.as_uri() + "?mode=rw", uri=True, timeout=2)) as db:
            with db:
                return db.execute(
                    "UPDATE jobs SET status='pending', attempts=0, next_at=0, "
                    "error=NULL WHERE status='failed'"
                ).rowcount
    except sqlite3.Error:
        raise HTTPException(503, "Не вдалося оновити чергу. Спробуйте пізніше.") from None


def re_job_id(value):
    return len(value) == 32 and all(c in "0123456789abcdef" for c in value)


def unfinished_jobs(store):
    return sum(queue_counts(store).values())


def queue_counts(store):
    import sqlite3

    path = store.root / "queue" / "jobs.sqlite3"
    if not path.exists():
        return {"pending": 0, "failed": 0}
    try:
        with closing(sqlite3.connect(path.as_uri() + "?mode=ro", uri=True, timeout=2)) as db:
            return {
                **{"pending": 0, "failed": 0},
                **dict(
                    db.execute(
                        "SELECT status,count(*) FROM jobs WHERE status!='done' GROUP BY status"
                    )
                ),
            }
    except sqlite3.Error:
        raise HTTPException(503, "Не вдалося прочитати чергу. Спробуйте пізніше.") from None


if __name__ == "__main__":
    uvicorn.run(
        create_appliance(),
        host="0.0.0.0",
        port=8080,
        workers=1,
        access_log=False,
        timeout_graceful_shutdown=35,
    )
