"""Build an allowlisted installation archive: never include local data, .env or keys."""

import hashlib
import tarfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "dist" / "mindink-pi.tar.gz"


def package(output=OUTPUT):
    files = [
        ROOT / name
        for name in (
            "install.sh",
            ".dockerignore",
            "INSTALL_PI.md",
            "deploy/install.sh",
            "deploy/compose.pi.yml",
            "backend/Dockerfile",
            "backend/requirements.lock",
        )
    ]
    files += sorted((ROOT / "backend" / "mindink").rglob("*.py"))
    files += sorted((ROOT / "backend" / "mindink" / "web").glob("*"))
    output.parent.mkdir(parents=True, exist_ok=True)
    with tarfile.open(output, "w:gz") as archive:
        for file in files:
            if not file.is_file() or file.is_symlink():
                raise ValueError(f"Missing or unsafe distribution file: {file.name}")
            archive.add(
                file, arcname="mindink-pi/" + file.relative_to(ROOT).as_posix(), recursive=False
            )
    checksum = hashlib.sha256(output.read_bytes()).hexdigest()
    output.with_suffix(output.suffix + ".sha256").write_text(f"{checksum}  {output.name}\n")
    return output


if __name__ == "__main__":
    print(package())
