import os
import re
import unicodedata
from datetime import datetime
from pathlib import Path
from uuid import UUID, uuid4

import yaml

from .models import NotePlan, safe_folder


class UnsafePath(ValueError):
    pass


class Vault:
    def __init__(self, root: Path):
        root.mkdir(parents=True, exist_ok=True)
        self.root = root.resolve()

    def inside(self, path: Path) -> Path:
        # Reject symlinks even when they currently point inside the vault.
        try:
            relative = path.relative_to(self.root)
        except ValueError as exc:
            raise UnsafePath("Outside vault") from exc
        cursor = self.root
        for part in relative.parts:
            cursor /= part
            if cursor.is_symlink():
                raise UnsafePath("Symlinks are not allowed")
        if not path.resolve().is_relative_to(self.root):
            raise UnsafePath("Outside vault")
        return path

    def folders(self) -> list[str]:
        result = [""]
        for parent, dirs, _ in os.walk(self.root, followlinks=False):
            path = Path(parent)
            depth = len(path.relative_to(self.root).parts)
            dirs[:] = (
                sorted(d for d in dirs if not d.startswith(".") and not (path / d).is_symlink())
                if depth < 2
                else []
            )
            for name in dirs:
                relative = (path / name).relative_to(self.root).as_posix()
                try:
                    safe_folder(relative)
                except ValueError:
                    continue
                result.append(relative)
        return sorted(set(result))

    def save(self, plan: NotePlan, job_id: str, created: str, context=None) -> str:
        safe_folder(plan.folder)
        existing = plan.folder in self.folders()
        if not existing and not plan.is_new_folder:
            raise UnsafePath("Model selected nonexistent existing folder")
        UUID(job_id)
        slug = re.sub(r"[^A-Za-z\u0400-\u04ff0-9 _-]", "", unicodedata.normalize("NFC", plan.title))
        slug = slug.strip(" _-")[:72] or "Note"
        filename = f"{slug}-{job_id}.md"
        front = dict(
            title=plan.title,
            category=plan.category,
            tags=plan.tags,
            created=created,
            source="voice",
            job_id=job_id,
        )
        source_line = ""
        if context:
            front["source_device"] = context.get("device_id", "")
            front["device_timestamp"] = context.get("timestamp", "")
            book = context.get("reading_context")
            if book:
                front.update(
                    book=book.get("title", ""),
                    author=book.get("author", ""),
                    chapter=book.get("chapter", ""),
                    page=book.get("page", 0),
                )
                title = " ".join(str(book.get("title", "")).split())
                chapter = " ".join(str(book.get("chapter", "")).split())
                source_line = f"\n\nДжерело: {title}; {chapter}; p. {book.get('page', 0)}."
        text = "---\n" + yaml.safe_dump(front, allow_unicode=True, sort_keys=False) + "---\n\n"
        text += plan.markdown_body + source_line + "\n"
        # Walk via directory descriptors: concurrent symlink substitution cannot redirect writes.
        directory = os.open(self.root, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
        temporary = f".mindink-{uuid4().hex}.tmp"
        try:
            for part in plan.folder.split("/") if plan.folder else []:
                try:
                    os.mkdir(part, mode=0o700, dir_fd=directory)
                except FileExistsError:
                    pass
                next_directory = os.open(
                    part, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=directory
                )
                os.close(directory)
                directory = next_directory
            fd = os.open(
                temporary,
                os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW,
                0o600,
                dir_fd=directory,
            )
            with os.fdopen(fd, "w", encoding="utf-8") as stream:
                stream.write(text)
                stream.flush()
                os.fsync(stream.fileno())
            try:
                # Atomic publication with no overwrite, including after a process crash.
                os.link(
                    temporary,
                    filename,
                    src_dir_fd=directory,
                    dst_dir_fd=directory,
                    follow_symlinks=False,
                )
            except FileExistsError:
                old_fd = os.open(filename, os.O_RDONLY | os.O_NOFOLLOW, dir_fd=directory)
                with os.fdopen(old_fd, encoding="utf-8") as stream:
                    old = stream.read(1_000_001)
                if self.frontmatter(old).get("job_id") != job_id:
                    raise UnsafePath("Refusing to overwrite existing file")
            os.fsync(directory)
        except OSError as exc:
            raise UnsafePath("Unsafe or unavailable vault directory") from exc
        finally:
            try:
                os.unlink(temporary, dir_fd=directory)
            except FileNotFoundError:
                pass
            os.close(directory)
        path = self.root / plan.folder / filename
        return path.relative_to(self.root).as_posix()

    @staticmethod
    def frontmatter(text: str) -> dict:
        if text.startswith("---\n"):
            head, sep, _ = text[4:].partition("\n---\n")
            if sep:
                try:
                    value = yaml.safe_load(head)
                    return value if isinstance(value, dict) else {}
                except yaml.YAMLError:
                    pass
        return {}

    def read(self, path: Path) -> str | None:
        try:
            self.inside(path)
            if any(p.startswith(".") for p in path.relative_to(self.root).parts):
                return None
            if path.stat().st_size > 1_000_000:
                return None
            return path.read_text(encoding="utf-8")
        except (OSError, UnicodeError, UnsafePath):
            return None

    def snapshot(self) -> dict[str, str]:
        result = {}
        for parent, dirs, files in os.walk(self.root, followlinks=False):
            path = Path(parent)
            dirs[:] = [d for d in dirs if not d.startswith(".") and not (path / d).is_symlink()]
            for name in files:
                if name.startswith(".") or not name.lower().endswith(".md"):
                    continue
                file = path / name
                text = self.read(file)
                if text is not None:
                    result[file.relative_to(self.root).as_posix()] = text
        return result


def utc_now() -> str:
    from datetime import UTC

    return datetime.now(UTC).isoformat()
