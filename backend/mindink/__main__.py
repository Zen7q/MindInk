import uvicorn

from .app import create_app
from .config import Settings

settings = Settings()
uvicorn.run(create_app(settings), host="0.0.0.0", port=settings.port, workers=1)
