"""Isolated API worker started by the appliance supervisor, never by the installer."""

import os
from pathlib import Path

import uvicorn

from .app import create_app
from .appliance_config import ApplianceStore

if __name__ == "__main__":
    store = ApplianceStore(Path(os.environ["MINDINK_DATA_DIR"]))
    uvicorn.run(
        create_app(store.backend_settings()),
        host="0.0.0.0",
        port=8000,
        workers=1,
        timeout_graceful_shutdown=25,
        access_log=False,
    )
