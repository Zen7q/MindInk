"""Persistent appliance settings, deliberately independent of the developer .env."""

import json
import os
import re
import secrets
import tempfile
from pathlib import Path

from pydantic import BaseModel, ConfigDict, Field, SecretStr, field_validator

from .config import Settings
from .models import safe_folder


class ApplianceSettings(BaseModel):
    model_config = ConfigDict(extra="forbid")
    gemini_api_key: SecretStr = SecretStr("")
    gemini_model: str = "gemini-2.5-flash"
    embedding_model: str = "gemini-embedding-001"
    vault_folder: str = ""
    rag_max_distance: float = Field(default=0.45, ge=0, le=2)

    @field_validator("gemini_model", "embedding_model")
    @classmethod
    def model_name(cls, value):
        if not re.fullmatch(r"[A-Za-z0-9._-]{1,100}", value):
            raise ValueError("Invalid model name")
        return value

    @field_validator("gemini_api_key")
    @classmethod
    def key_format(cls, value):
        raw = value.get_secret_value().strip()
        if raw and (not 16 <= len(raw) <= 4096 or not re.fullmatch(r"[A-Za-z0-9._-]+", raw)):
            raise ValueError("Invalid Gemini key format")
        return SecretStr(raw)

    @field_validator("vault_folder")
    @classmethod
    def folder_format(cls, value):
        return safe_folder(value)


class ApplianceStore:
    def __init__(self, root: Path):
        self.root = root.resolve()
        self.config_dir = self.root / "config"
        self.config_dir.mkdir(mode=0o700, parents=True, exist_ok=True)
        self.file = self.config_dir / "settings.json"
        self.admin_key = self._secret("admin-key")
        self.device_key = self._secret("device-key")

    def _secret(self, filename: str) -> str:
        path = self.config_dir / filename
        try:
            fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600)
        except FileExistsError:
            if path.is_symlink():
                raise ValueError("Secret must not be a symlink")
            value = path.read_text().strip()
            if not re.fullmatch(r"[A-Za-z0-9_-]{32,128}", value):
                raise ValueError("Invalid stored secret")
            return value
        value = secrets.token_urlsafe(32)
        with os.fdopen(fd, "w") as stream:
            stream.write(value + "\n")
            stream.flush()
            os.fsync(stream.fileno())
        return value

    def load(self) -> ApplianceSettings:
        if not self.file.exists():
            return ApplianceSettings()
        if self.file.is_symlink():
            raise ValueError("Settings must not be a symlink")
        return ApplianceSettings.model_validate_json(self.file.read_text())

    def save(self, settings: ApplianceSettings):
        values = settings.model_dump(mode="json")
        values["gemini_api_key"] = settings.gemini_api_key.get_secret_value()
        fd, temporary = tempfile.mkstemp(dir=self.config_dir, prefix=".settings-")
        try:
            with os.fdopen(fd, "w") as stream:
                json.dump(values, stream, ensure_ascii=False)
                stream.flush()
                os.fsync(stream.fileno())
            os.replace(temporary, self.file)
            directory = os.open(self.config_dir, os.O_RDONLY | os.O_DIRECTORY)
            try:
                os.fsync(directory)
            finally:
                os.close(directory)
        finally:
            Path(temporary).unlink(missing_ok=True)

    def backend_settings(self) -> Settings:
        config = self.load()
        vault = self.root / "vault" / config.vault_folder
        if not vault.resolve().is_relative_to((self.root / "vault").resolve()):
            raise ValueError("Vault folder escapes storage root")
        return Settings(
            _env_file=None,
            gemini_api_key=config.gemini_api_key,
            api_key=self.device_key,
            gemini_model=config.gemini_model,
            embedding_model=config.embedding_model,
            vault_path=vault,
            chroma_path=self.root / "chroma",
            queue_path=self.root / "queue",
            books_path=self.root / "books",
            port=8000,
            rag_max_distance=config.rag_max_distance,
        )
