from pathlib import Path

from pydantic import Field, SecretStr
from pydantic_settings import BaseSettings, SettingsConfigDict


class Settings(BaseSettings):
    model_config = SettingsConfigDict(env_file=".env", extra="ignore")
    gemini_api_key: SecretStr
    api_key: SecretStr = Field(min_length=24)
    vault_path: Path = Path("data/vault")
    chroma_path: Path = Path("data/chroma")
    queue_path: Path = Path("data/queue")
    books_path: Path = Path("data/books")
    port: int = Field(default=8000, ge=1, le=65535)
    gemini_model: str = "gemini-2.5-flash"
    embedding_model: str = "gemini-embedding-001"
    embedding_dimensions: int = 768
    request_timeout: float = Field(default=120, ge=1, le=180)
    foreground_timeout: float = Field(default=25, ge=0.01, le=60)
    retry_interval: float = Field(default=30, ge=1)
    retry_max_attempts: int = Field(default=10, ge=1)
    queue_max_jobs: int = Field(default=1000, ge=1)
    reconcile_interval: float = Field(default=60, ge=0.1)
    rate_limit: int = Field(default=30, ge=1)
    rag_max_distance: float = Field(default=0.45, ge=0, le=2)
    workers_enabled: bool = True
    max_upload_bytes: int = 2 * 1024 * 1024
