import pytest

from mindink.models import NotePlan, safe_folder
from mindink.vault import UnsafePath, Vault, utc_now


@pytest.mark.parametrize(
    "path",
    [
        "../escape",
        "/tmp/escape",
        "A/../B",
        "A/B/C",
        "A//B",
        "A\\B",
        ".obsidian",
        "A.",
        " A",
        "A ",
        "A/",
        "A\x00B",
        "A%2fB",
        "A／B",
        "A/..",
        "-",
        "a" * 65,
        "І\u0308",
    ],
)
def test_invalid_folders(path):
    with pytest.raises(ValueError):
        safe_folder(path)


@pytest.mark.parametrize("path", ["", "Ідеї", "Їжа/Ґанок", "Projects_2/Book notes", "2026"])
def test_valid_folders(path):
    assert safe_folder(path) == path


def test_symlinks_hidden_and_depth(tmp_path):
    vault = Vault(tmp_path / "vault")
    outside = tmp_path / "outside"
    outside.mkdir()
    (outside / "secret.md").write_text("secret")
    (vault.root / "Escape").symlink_to(outside)
    (vault.root / ".obsidian").mkdir()
    (vault.root / ".obsidian" / "private.md").write_text("secret")
    (vault.root / "Good" / "Two" / "Three").mkdir(parents=True)
    assert "Good/Two" in vault.folders()
    assert "Good/Two/Three" not in vault.folders()
    assert "Escape" not in vault.folders()
    plan = NotePlan(
        folder="Escape", is_new_folder=True, title="Test", tags=[], markdown_body="test"
    )
    with pytest.raises(UnsafePath):
        vault.save(plan, "a" * 32, utc_now())
    assert not vault.snapshot()
    with pytest.raises(UnsafePath):
        vault.inside(vault.root / ".." / "outside" / "secret.md")


def test_collision_and_manual_edit_preserved(tmp_path):
    vault = Vault(tmp_path)
    plan = NotePlan(
        folder="",
        is_new_folder=False,
        title="../.obsidian/evil\nTitle",
        tags=[],
        markdown_body="Hello",
    )
    path = vault.root / vault.save(plan, "a" * 32, utc_now())
    original = path.read_text()
    path.write_text(original + "\nEdited by hand")
    vault.save(plan, "a" * 32, utc_now())
    assert path.read_text().endswith("Edited by hand")
    assert path.parent == vault.root
    path.write_text("Unrelated existing file")
    with pytest.raises(UnsafePath):
        vault.save(plan, "a" * 32, utc_now())


def test_prompt_injection_folder_is_rejected(client, wav, ai, settings):
    ai.plan = NotePlan.model_construct(
        folder="../../escape", is_new_folder=True, title="bad", tags=[], markdown_body="bad"
    )
    result = client.post("/api/v1/voice-note", content=wav)
    assert result.status_code == 202
    assert not list(settings.vault_path.rglob("*.md"))
