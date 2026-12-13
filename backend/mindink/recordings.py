"""Durable, idempotent minute-sized audio parts; never load the full recording."""

import hashlib
import json
import shutil
import sqlite3
import time
from contextlib import contextmanager

from .jobs import IdentityConflict, QueueFull

PART_BYTES = 60 * 16000 * 2
MAX_PCM_BYTES = 0xFFFFFFC0  # Reader RIFF/FAT32 bound, not a duration policy.


class Recordings:
    def __init__(self, path, capacity, submitted=lambda key: False):
        self.path = path / "recordings.sqlite3"
        self.capacity = capacity
        self.submitted = submitted
        with self.connect() as db:
            db.execute("PRAGMA journal_mode=WAL")
            db.execute("""CREATE TABLE IF NOT EXISTS recordings (
                id TEXT PRIMARY KEY, total INTEGER, metadata TEXT, created REAL)""")
            db.execute("""CREATE TABLE IF NOT EXISTS parts (
                id TEXT, ordinal INTEGER, digest TEXT, audio BLOB, transcript TEXT,
                PRIMARY KEY(id,ordinal))""")
        self.path.chmod(0o600)

    @contextmanager
    def connect(self):
        db = sqlite3.connect(self.path, timeout=5)
        db.row_factory = sqlite3.Row
        try:
            with db:
                yield db
        finally:
            db.close()

    def put(self, key, ordinal, total, audio, metadata):
        if not PART_BYTES < total <= MAX_PCM_BYTES or total % 2:
            raise ValueError("Invalid recording length")
        count = (total + PART_BYTES - 1) // PART_BYTES
        if not 0 <= ordinal < count:
            raise ValueError("Invalid part number")
        expected = min(PART_BYTES, total - ordinal * PART_BYTES)
        if len(audio) != expected + 44:
            raise ValueError("Invalid part length")
        serialized = json.dumps(metadata, sort_keys=True, ensure_ascii=False)
        digest = hashlib.sha256(audio).hexdigest()
        with self.connect() as db:
            db.execute("BEGIN IMMEDIATE")
            now = time.time()
            stale = db.execute(
                "SELECT id FROM recordings WHERE created<?", (now - 7 * 86400,)
            ).fetchall()
            for row in stale:
                if not self.submitted(row["id"]):
                    db.execute("DELETE FROM parts WHERE id=?", (row["id"],))
                    db.execute("DELETE FROM recordings WHERE id=?", (row["id"],))
            existing = db.execute("SELECT * FROM recordings WHERE id=?", (key,)).fetchone()
            if existing and (existing["total"] != total or existing["metadata"] != serialized):
                raise IdentityConflict()
            if not existing:
                active = db.execute(
                    "SELECT count(DISTINCT id) FROM parts WHERE audio IS NOT NULL"
                ).fetchone()[0]
                if active >= self.capacity:
                    raise QueueFull()
                if ordinal != 0:
                    raise ValueError("First part missing")
                db.execute(
                    "INSERT INTO recordings VALUES(?,?,?,?)", (key, total, serialized, time.time())
                )
            previous = db.execute(
                "SELECT digest FROM parts WHERE id=? AND ordinal=?", (key, ordinal)
            ).fetchone()
            have = db.execute("SELECT count(*) FROM parts WHERE id=?", (key,)).fetchone()[0]
            if previous:
                if previous["digest"] != digest:
                    raise IdentityConflict()
            elif ordinal != have:
                raise ValueError("Previous part missing")
            else:
                if shutil.disk_usage(self.path.parent).free < 2 * len(audio) + 32 * 1024 * 1024:
                    raise QueueFull()
                db.execute("INSERT INTO parts VALUES(?,?,?,?,NULL)", (key, ordinal, digest, audio))
                have += 1
            if have < count:
                db.execute("UPDATE recordings SET created=? WHERE id=?", (now, key))
                return have, None
            db.execute("UPDATE recordings SET created=? WHERE id=?", (now, key))
            hashes = (
                r[0]
                for r in db.execute("SELECT digest FROM parts WHERE id=? ORDER BY ordinal", (key,))
            )
            return have, hashlib.sha256("".join(hashes).encode()).hexdigest()

    def count(self, key):
        with self.connect() as db:
            return db.execute("SELECT count(*) FROM parts WHERE id=?", (key,)).fetchone()[0]

    def part(self, key, ordinal):
        with self.connect() as db:
            return dict(
                db.execute(
                    "SELECT audio,transcript FROM parts WHERE id=? AND ordinal=?", (key, ordinal)
                ).fetchone()
            )

    def checkpoint(self, key, ordinal, transcript):
        with self.connect() as db:
            db.execute(
                "UPDATE parts SET transcript=?,audio=NULL WHERE id=? AND ordinal=?",
                (transcript, key, ordinal),
            )
