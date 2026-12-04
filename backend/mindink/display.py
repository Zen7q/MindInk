"""Bounded UTF-8 device projection; full note bodies travel in separate chunks."""

import json

CHUNK_CHARS = 2048
MAX_BODY_CHARS = 65536
MAX_BODY_BYTES = 262144


def markdown_body(content: str) -> str:
    if content.startswith("---\n"):
        _, separator, body = content[4:].partition("\n---\n")
        if separator:
            return body.strip()
    return content.strip()


def body_text(result: dict) -> str:
    body = result.get("note_body") or result.get("answer") or result.get("transcript") or ""
    if len(body) > MAX_BODY_CHARS or len(body.encode("utf-8")) > MAX_BODY_BYTES or "\x00" in body:
        raise ValueError("Device note body exceeds validated bounds")
    return body


def projection(result: dict, recorded_at: str = "", inline: bool = False) -> dict:
    ready = result.get("display_version", 1) >= 2
    body = body_text(result)
    fields = {
        key: result.get(key, "")
        for key in ("status", "type", "title", "folder", "category", "job_id")
    }
    projected = dict(
        fields,
        recorded_at=recorded_at,
        body_preview=body[:240],
        body_chars=len(body) if ready else 0,
        body_bytes=len(body.encode("utf-8")) if ready else 0,
        display_version=3 if ready else 1,
    )
    if inline and ready and len(body.encode("utf-8")) <= 4096:
        candidate = {**projected, "body_inline": body}
        if len(json.dumps(candidate, ensure_ascii=False).encode("utf-8")) <= 8192:
            return candidate
    return projected


def chunk(result: dict, offset: int) -> dict:
    body = body_text(result)
    if not 0 <= offset <= len(body):
        raise ValueError("Invalid note offset")
    end = min(offset + CHUNK_CHARS, len(body))
    return {"text": body[offset:end], "next_offset": end}
