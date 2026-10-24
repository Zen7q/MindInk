import re
import unicodedata
from typing import Literal

from pydantic import BaseModel, ConfigDict, Field, field_validator

# Deliberately excludes punctuation, combining marks, slash lookalikes and other scripts.
SEGMENT = re.compile(r"[A-Za-z\u0400-\u04ff0-9 _-]{1,64}\Z")


def safe_segment(value: str) -> bool:
    return bool(SEGMENT.fullmatch(value)) and all(
        ord(c) < 128 or unicodedata.category(c).startswith("L") for c in value
    )


def safe_folder(value: str) -> str:
    if value != unicodedata.normalize("NFC", value) or len(value) > 129:
        raise ValueError("Invalid folder normalization or length")
    if value == "":
        return value  # Vault root is an existing folder.
    parts = value.split("/")
    if len(parts) > 2 or any(
        not safe_segment(p) or p != p.strip() or not p.strip(" _-") for p in parts
    ):
        raise ValueError("Invalid folder: at most two safe path components")
    return value


class NotePlan(BaseModel):
    model_config = ConfigDict(extra="forbid", strict=True)
    type: Literal["note", "question"] = "note"
    use_reading_context: bool = False
    folder: str
    is_new_folder: bool
    title: str = Field(min_length=1, max_length=160)
    tags: list[str] = Field(max_length=12)
    markdown_body: str = Field(min_length=1, max_length=60000)

    @field_validator("folder")
    @classmethod
    def folder_is_safe(cls, v: str) -> str:
        return safe_folder(v)

    @field_validator("title", "markdown_body")
    @classmethod
    def not_blank(cls, v: str) -> str:
        if not v.strip() or "\x00" in v:
            raise ValueError("Blank or NUL text")
        return v.strip()

    @field_validator("tags")
    @classmethod
    def valid_tags(cls, tags: list[str]) -> list[str]:
        if any(not safe_segment(tag) for tag in tags):
            raise ValueError("Invalid tag")
        return list(dict.fromkeys(tags))


class Answer(BaseModel):
    supported: bool
    text: str = Field(min_length=1, max_length=599)


class TextQuery(BaseModel):
    text: str = Field(min_length=1, max_length=4000)


class Saved(BaseModel):
    status: Literal["saved", "answered"] = "saved"
    type: Literal["note", "question"] = "note"
    transcript: str = ""
    saved_path: str = ""
    answer: str = ""
    sources: list[dict[str, str]] = Field(default_factory=list)
    folder: str
    title: str
    job_id: str


class Queued(BaseModel):
    status: Literal["queued"] = "queued"
    job_id: str


class QueryReply(BaseModel):
    response: str


class ReadingContext(BaseModel):
    model_config = ConfigDict(extra="forbid")
    title: str = Field(max_length=200)
    author: str = Field(default="", max_length=160)
    chapter: str = Field(default="", max_length=160)
    page: int = Field(default=0, ge=0, le=1000000)
    progress: int = Field(default=0, ge=0, le=100)


class VoiceMetadata(BaseModel):
    model_config = ConfigDict(extra="forbid")
    timestamp: str = Field(default="", max_length=40)
    device_id: str = Field(default="", max_length=64)
    firmware_version: str = Field(default="", max_length=32)
    language_hint: str = Field(default="uk", max_length=12)
    reading_context: ReadingContext | None = None
