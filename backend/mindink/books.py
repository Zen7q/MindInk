import hashlib
import io
import json
import os
import posixpath
import tempfile
import zipfile
from pathlib import Path, PurePosixPath

from bs4 import BeautifulSoup
from defusedxml import ElementTree as ET

MAX_EXPANDED = 16 * 1024 * 1024


def xml(data: bytes):
    return ET.fromstring(data, forbid_dtd=True, forbid_entities=True, forbid_external=True)


def local(tag: str) -> str:
    return tag.rsplit("}", 1)[-1]


def paragraphs(node) -> str:
    soup = BeautifulSoup(node, "html.parser")
    for element in soup(["script", "style", "nav"]):
        element.decompose()
    for element in soup.find_all(["p", "div", "h1", "h2", "h3", "br", "li"]):
        element.insert_after("\n")
    return "\n".join(
        " ".join(line.split()) for line in soup.get_text().splitlines() if line.strip()
    )


def safe_member(name: str) -> str:
    path = PurePosixPath(name)
    if not name or path.is_absolute() or ".." in path.parts or "\\" in name:
        raise ValueError("Unsafe EPUB path")
    return name


def epub(data: bytes) -> tuple[str, list[tuple[str, str]]]:
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        entries = archive.infolist()
        if len(entries) > 1000 or sum(e.file_size for e in entries) > MAX_EXPANDED:
            raise ValueError("EPUB expansion limit exceeded")
        if len({e.filename for e in entries}) != len(entries):
            raise ValueError("Duplicate EPUB entries")
        for entry in entries:
            safe_member(entry.filename)
            if entry.flag_bits & 1:
                raise ValueError("Encrypted EPUB is unsupported")
        container = xml(archive.read("META-INF/container.xml"))
        rootfile = next(e for e in container.iter() if local(e.tag) == "rootfile")
        package_name = safe_member(rootfile.attrib["full-path"])
        package = xml(archive.read(package_name))
        title = next((e.text for e in package.iter() if local(e.tag) == "title" and e.text), "Book")
        manifest = {e.attrib["id"]: e.attrib for e in package.iter() if local(e.tag) == "item"}
        chapters = []
        for ref in (e for e in package.iter() if local(e.tag) == "itemref"):
            item = manifest[ref.attrib["idref"]]
            if item.get("media-type") not in {"application/xhtml+xml", "text/html"}:
                continue
            href = safe_member(item["href"].split("#", 1)[0])
            target = safe_member(posixpath.join(posixpath.dirname(package_name), href))
            raw = archive.read(target)
            text = paragraphs(raw)
            if text:
                soup = BeautifulSoup(raw, "html.parser")
                heading = soup.find(["h1", "h2", "title"])
                chapters.append(
                    (
                        heading.get_text(" ", strip=True)
                        if heading
                        else f"Chapter {len(chapters) + 1}",
                        text,
                    )
                )
        return title, chapters


def fb2(data: bytes) -> tuple[str, list[tuple[str, str]]]:
    root = xml(data)
    if local(root.tag) != "FictionBook":
        raise ValueError("Not an FB2 book")
    title = next((e.text for e in root.iter() if local(e.tag) == "book-title" and e.text), "Book")
    chapters = []
    for body in (e for e in root if local(e.tag) == "body"):
        for section in body:
            if local(section.tag) not in {"section", "title", "p"}:
                continue
            lines = [
                " ".join("".join(e.itertext()).split())
                for e in section.iter()
                if local(e.tag) in {"p", "v", "subtitle", "text-author"}
            ]
            text = "\n".join(line for line in lines if line)
            heading = next(
                (
                    " ".join("".join(e.itertext()).split())
                    for e in section
                    if local(e.tag) == "title"
                ),
                f"Chapter {len(chapters) + 1}",
            )
            if text:
                chapters.append((heading, text))
    return title, chapters


def atomic_write(path: Path, data: bytes):
    fd, temp = tempfile.mkstemp(dir=path.parent)
    try:
        with os.fdopen(fd, "wb") as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temp, path)
    finally:
        Path(temp).unlink(missing_ok=True)


class Books:
    def __init__(self, root: Path):
        self.root = root.resolve()
        self.root.mkdir(parents=True, exist_ok=True)

    def convert(self, data: bytes, filename: str) -> dict:
        suffix = Path(filename).suffix.lower()
        if suffix not in {".epub", ".fb2"}:
            raise ValueError("Only EPUB and uncompressed FB2 are supported")
        title, chapters = epub(data) if suffix == ".epub" else fb2(data)
        if not chapters:
            raise ValueError("Book has no readable chapters (DRM is unsupported)")
        key = hashlib.sha256(data).hexdigest()
        buffer, entries = bytearray(), []
        for heading, text in chapters:
            chapter = text.encode("utf-8")
            entries.append(dict(title=heading[:200], offset=len(buffer), length=len(chapter)))
            buffer.extend(chapter)
            buffer.extend(b"\n\f\n")
        if len(buffer) > MAX_EXPANDED:
            raise ValueError("Converted book too large")
        meta = dict(
            id=key,
            title=title[:200],
            format="mindink-text-v1",
            encoding="utf-8",
            size=len(buffer),
            sha256=hashlib.sha256(buffer).hexdigest(),
            chapters=entries,
        )
        atomic_write(self.root / f"{key}.txt", bytes(buffer))
        atomic_write(self.root / f"{key}.json", json.dumps(meta, ensure_ascii=False).encode())
        return meta

    def metadata(self, key: str) -> dict:
        if len(key) != 64 or any(c not in "0123456789abcdef" for c in key):
            raise FileNotFoundError()
        path = self.root / f"{key}.json"
        if path.is_symlink() or (self.root / f"{key}.txt").is_symlink():
            raise FileNotFoundError()
        return json.loads(path.read_text(encoding="utf-8"))

    def list(self) -> list[dict]:
        result = []
        for path in sorted(self.root.glob("*.json")):
            try:
                result.append(self.metadata(path.stem))
            except (OSError, ValueError):
                continue
        return result
