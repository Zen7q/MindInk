import asyncio
import json
import os
import subprocess
import tarfile
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import AsyncMock

import httpx
import pytest
from fastapi.testclient import TestClient

from mindink.appliance import Supervisor, create_appliance
from mindink.appliance_config import ApplianceSettings, ApplianceStore
from mindink.jobs import JobStore

GEMINI_KEY = "test-only-gemini-key-1234567890"


class FakeSupervisor:
    def __init__(self, store):
        self.store = store
        self.process = None
        self.closed = False
        self.restarts = 0

    async def start(self):
        pass

    async def restart(self, config=None):
        if config:
            self.store.save(config)
        self.process = SimpleNamespace(returncode=None)
        self.restarts += 1

    async def close(self):
        self.closed = True


def portal(tmp_path, probe=None):
    return create_appliance(tmp_path, supervisor_factory=FakeSupervisor, probe=probe)


def test_first_run_auth_no_secret_leak(tmp_path):
    app = portal(tmp_path)
    with TestClient(app) as c:
        assert c.get("/").status_code == 200
        assert "Ключ Gemini" in c.get("/").text
        assert c.get("/ui/app.js").status_code == 200
        assert c.get("/ui/other.txt").status_code == 404
        assert "frame-ancestors 'none'" in c.get("/").headers["content-security-policy"]
        assert c.get("/health").json() == {"status": "ok"}
        assert c.get("/manage/status").status_code == 401
        c.headers["X-Admin-Key"] = app.state.store.admin_key
        status = c.get("/manage/status").json()
        assert not status["configured"] and not status["running"]
        assert app.state.store.device_key not in json.dumps(status)
        assert app.state.store.admin_key not in c.get("/").text
        assert c.get("/manage/device-key").json()["api_key"] == app.state.store.device_key
        assert c.get("/manage/jobs/../bad").status_code == 404
    assert app.state.supervisor.closed


def test_settings_save_preserve_restart(tmp_path):
    app = portal(tmp_path)
    with TestClient(app, headers={"X-Admin-Key": app.state.store.admin_key}) as c:
        assert c.post("/manage/settings", json={}).status_code == 422
        response = c.post(
            "/manage/settings", json={"gemini_api_key": GEMINI_KEY, "vault_folder": "Особисте"}
        )
        assert response.status_code == 200
        assert app.state.store.load().gemini_api_key.get_secret_value() == GEMINI_KEY
        assert GEMINI_KEY not in c.get("/manage/status").text
        assert (
            GEMINI_KEY
            not in c.post("/manage/settings", json={"gemini_api_key": "key\nsecret"}).text
        )
        assert c.post("/manage/settings", json={"vault_folder": "Особисте"}).status_code == 200
        assert app.state.store.load().gemini_api_key.get_secret_value() == GEMINI_KEY
        assert app.state.supervisor.restarts == 2
        assert c.post("/manage/settings", json={"vault_folder": "../../escape"}).status_code == 422
        assert (
            c.post("/manage/settings", json={"gemini_model": "file:///etc/passwd"}).status_code
            == 422
        )
    persisted = ApplianceStore(tmp_path)
    assert persisted.admin_key == app.state.store.admin_key
    assert persisted.device_key == app.state.store.device_key
    assert persisted.load().vault_folder == "Особисте"
    assert persisted.backend_settings().vault_path == tmp_path / "vault" / "Особисте"
    assert os.stat(persisted.file).st_mode & 0o777 == 0o600


def test_real_check_with_mock_probe(tmp_path):
    probe = AsyncMock()
    app = portal(tmp_path, probe)
    with TestClient(app, headers={"X-Admin-Key": app.state.store.admin_key}) as c:
        assert c.post("/manage/check", json={}).status_code == 422
        assert c.post("/manage/check", json={"gemini_api_key": GEMINI_KEY}).status_code == 200
        assert probe.await_count == 1
        # Checking credentials does not save them implicitly.
        assert not app.state.store.load().gemini_api_key.get_secret_value()
        probe.side_effect = RuntimeError(GEMINI_KEY)
        response = c.post("/manage/check", json={"gemini_api_key": GEMINI_KEY})
        assert response.status_code == 502
        assert GEMINI_KEY not in response.text


def test_check_uses_background_request_budget(tmp_path, monkeypatch):
    from mindink import appliance

    budgets = []
    real_timeout = asyncio.timeout
    ai = SimpleNamespace(generate=AsyncMock(), embed=AsyncMock(), close=AsyncMock())
    received = []

    def timeout(seconds):
        budgets.append(seconds)
        return real_timeout(seconds)

    def make_gemini(settings):
        received.append(settings)
        return ai

    monkeypatch.setattr(appliance.asyncio, "timeout", timeout)
    monkeypatch.setattr(appliance, "Gemini", make_gemini)
    app = portal(tmp_path)
    with TestClient(app, headers={"X-Admin-Key": app.state.store.admin_key}) as client:
        response = client.post("/manage/check", json={"gemini_api_key": GEMINI_KEY})
        assert response.status_code == 200
        budget = app.state.store.backend_settings().request_timeout
        assert budget == 120
        assert received[0].request_timeout == budget
        assert 2 * budget + 5 in budgets
        ai.generate.assert_awaited_once()
        ai.embed.assert_awaited_once()
        ai.close.assert_awaited_once()


def test_admin_body_limits_and_auth(tmp_path):
    app = portal(tmp_path)
    with TestClient(app) as c:
        for _ in range(9):
            assert c.get("/manage/status").status_code == 401
        assert c.get("/manage/status").status_code == 429
        c.headers["X-Admin-Key"] = app.state.store.admin_key
        assert c.get("/manage/status").status_code == 200
        assert c.post("/manage/settings", content=iter([b"x" * 20000])).status_code == 413
        assert c.post("/manage/settings", content=b"{").status_code == 422
        assert c.post("/manage/voice-note", content=iter([b"x" * 2200000])).status_code == 413
        assert c.post("/manage/query", json={"text": "q"}).status_code == 409


def test_pending_jobs_block_folder_change(tmp_path):
    app = portal(tmp_path)
    app.state.store.save(ApplianceSettings(gemini_api_key=GEMINI_KEY))
    jobs = JobStore(tmp_path / "queue", 10)
    key = jobs.create("query", text="q")
    with TestClient(app, headers={"X-Admin-Key": app.state.store.admin_key}) as c:
        assert c.post("/manage/settings", json={"vault_folder": "Other"}).status_code == 409
        jobs.update(key, status="done")
        assert c.post("/manage/settings", json={"vault_folder": "Other"}).status_code == 200


def test_proxy_uses_device_key_and_fixed_routes(tmp_path, wav):
    app = portal(tmp_path)
    app.state.store.save(ApplianceSettings(gemini_api_key=GEMINI_KEY))
    requests = []

    def handler(request):
        requests.append(request)
        if request.url.path == "/health":
            return httpx.Response(200, json={"status": "ok"})
        if "voice-note" in request.url.path:
            return httpx.Response(202, json={"status": "queued", "job_id": "a" * 32})
        if "/jobs/" in request.url.path:
            return httpx.Response(200, json={"status": "done", "result": {"response": "answer"}})
        return httpx.Response(200, json={"response": "answer"})

    with TestClient(app, headers={"X-Admin-Key": app.state.store.admin_key}) as c:

        async def replace_http():
            await app.state.http.aclose()
            app.state.http = httpx.AsyncClient(transport=httpx.MockTransport(handler))

        c.portal.call(replace_http)
        assert c.post("/manage/query", json={"text": "Where?"}).json() == {"response": "answer"}
        assert (
            c.post("/manage/voice-note", files={"audio": ("a.wav", wav, "audio/wav")}).status_code
            == 202
        )
        assert c.get("/manage/jobs/" + "a" * 32).json()["status"] == "done"
        assert all(r.headers["X-API-Key"] == app.state.store.device_key for r in requests)
        assert all(r.url.host == "127.0.0.1" for r in requests)


@pytest.mark.asyncio
async def test_supervisor_starts_only_configured_and_stops(tmp_path, monkeypatch):
    store = ApplianceStore(tmp_path)
    supervisor = Supervisor(store)
    fake_process = SimpleNamespace(
        returncode=None, terminate=lambda: None, wait=AsyncMock(return_value=0)
    )
    spawn = AsyncMock(return_value=fake_process)
    monkeypatch.setattr(asyncio, "create_subprocess_exec", spawn)
    await supervisor.start()
    assert spawn.await_count == 0
    await supervisor.restart(ApplianceSettings(gemini_api_key=GEMINI_KEY))
    assert spawn.await_count == 1
    assert spawn.call_args.args[1:] == ("-m", "mindink.appliance_backend")
    assert spawn.call_args.kwargs["env"]["MINDINK_DATA_DIR"] == str(tmp_path)
    await supervisor.close()
    fake_process.wait.assert_awaited()
    assert supervisor.process is None


def test_installation_archive_excludes_secrets(tmp_path):
    import importlib.util

    root = Path(__file__).resolve().parents[2]
    spec = importlib.util.spec_from_file_location("package_pi", root / "scripts/package_pi.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    output = module.package(tmp_path / "pi.tar.gz")
    with tarfile.open(output) as archive:
        paths = archive.getnames()
        assert "mindink-pi/install.sh" in paths
        assert "mindink-pi/.dockerignore" in paths
        assert "mindink-pi/backend/mindink/web/index.html" in paths
        assert "mindink-pi/backend/requirements.lock" in paths
        assert all(not (".env" in p or "/data/" in p or "admin-key" in p) for p in paths)
    assert subprocess.run(["bash", "-n", str(root / "deploy/install.sh")]).returncode == 0


def test_requeue_failed_from_panel(tmp_path):
    app = portal(tmp_path)
    app.state.store.save(ApplianceSettings(gemini_api_key=GEMINI_KEY))
    store = JobStore(tmp_path / "queue", 10)
    key = store.create("query", text="q")
    store.update(key, status="failed", attempts=10, error="TestError")
    with TestClient(app, headers={"X-Admin-Key": app.state.store.admin_key}) as c:
        assert c.get("/manage/status").json()["queue"]["failed"] == 1
        assert c.post("/manage/retry-failed").json()["count"] == 1
        job = store.get(key)
        assert job["status"] == "pending" and job["attempts"] == 0 and job["error"] is None
        assert c.post("/manage/retry-failed").json()["count"] == 0


@pytest.mark.asyncio
async def test_real_backend_process_starts_restarts_and_stops(tmp_path):
    """Real process + Chroma + watchdog. Empty vault means NO Gemini network calls."""
    import socket

    with socket.socket() as listener:
        try:
            listener.bind(("127.0.0.1", 8000))
        except OSError:
            pytest.skip("Port 8000 belongs to an existing user service")
    store = ApplianceStore(tmp_path)
    config = ApplianceSettings(gemini_api_key=GEMINI_KEY)
    store.save(config)
    supervisor = Supervisor(store)

    async def ready():
        async with httpx.AsyncClient(trust_env=False) as http:
            async with asyncio.timeout(15):
                while True:
                    try:
                        if (
                            await http.get("http://127.0.0.1:8000/health", timeout=1)
                        ).status_code == 200:
                            return
                    except httpx.HTTPError:
                        pass
                    await asyncio.sleep(0.1)

    try:
        await supervisor.start()
        await ready()
        first = supervisor.process
        await supervisor.restart(config)
        assert first.returncode is not None
        await ready()
        assert supervisor.process.pid != first.pid
    finally:
        await supervisor.close()
    assert supervisor.process is None


@pytest.mark.parametrize("key", ["AIza" + "a" * 35, "AQ." + "aB0_-" * 100])
def test_standard_and_authorization_keys_check_and_save(tmp_path, key):
    probe = AsyncMock()
    app = portal(tmp_path, probe)
    with TestClient(app, headers={"X-Admin-Key": app.state.store.admin_key}) as client:
        checked = client.post("/manage/check", json={"gemini_api_key": key})
        assert checked.status_code == 200
        assert probe.await_args.args[0].gemini_api_key.get_secret_value() == key
        assert key not in checked.text
        assert not app.state.store.load().gemini_api_key.get_secret_value()
        assert client.post("/manage/settings", json={"gemini_api_key": key}).status_code == 200
        assert app.state.store.load().gemini_api_key.get_secret_value() == key
        assert key not in client.get("/manage/status").text


@pytest.mark.parametrize(
    "key",
    [
        "AQ." + "x" * 4094,
        "AQ." + "x" * 20 + "\r\nheader",
        "AQ." + "x" * 20 + " space",
        "AQ." + "ї" * 20,
    ],
)
def test_unsafe_keys_rejected_before_probe_without_leak(tmp_path, key):
    probe = AsyncMock()
    app = portal(tmp_path, probe)
    with TestClient(app, headers={"X-Admin-Key": app.state.store.admin_key}) as client:
        response = client.post("/manage/check", json={"gemini_api_key": key})
        assert response.status_code == 422
        assert key not in response.text
        probe.assert_not_awaited()
