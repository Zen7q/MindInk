import io
import zipfile

import pytest

from mindink.books import epub


def epub_bytes():
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w") as archive:
        archive.writestr(
            "META-INF/container.xml",
            '<container><rootfiles><rootfile full-path="OEBPS/book.opf"/></rootfiles></container>',
        )
        archive.writestr(
            "OEBPS/book.opf",
            '<package><metadata><title>Книга</title></metadata><manifest><item id="b" href="b.xhtml" media-type="application/xhtml+xml"/><item id="a" href="a.xhtml" media-type="application/xhtml+xml"/></manifest><spine><itemref idref="a"/><itemref idref="b"/></spine></package>',
        )
        archive.writestr(
            "OEBPS/a.xhtml",
            "<html><body><h1>Перший</h1><p>Їжак і ґанок.</p><script>evil()</script></body></html>",
        )
        archive.writestr("OEBPS/b.xhtml", "<html><body><p>Second chapter.</p></body></html>")
    return buffer.getvalue()


def test_epub_conversion_spine_and_offsets(client):
    response = client.post(
        "/api/v1/books", files={"file": ("book.epub", epub_bytes(), "application/epub+zip")}
    )
    assert response.status_code == 201, response.text
    meta = response.json()
    assert meta["title"] == "Книга"
    data = client.get("/api/v1/books/" + meta["id"]).content
    assert "Їжак" in data.decode("utf-8")
    assert b"evil" not in data
    assert data.index("Перший".encode()) < data.index(b"Second")
    for chapter in meta["chapters"]:
        data[chapter["offset"] : chapter["offset"] + chapter["length"]].decode("utf-8")
    assert client.get("/api/v1/books").json()["books"] == [meta]
    assert client.get("/api/v1/books/" + meta["id"] + "/metadata").json() == meta


def test_fb2_and_invalid_files(client):
    fb2 = '<FictionBook xmlns="http://www.gribuser.ru/xml/fictionbook/2.0"><description><title-info><book-title>Тест</book-title></title-info></description><body><section><title><p>Глава</p></title><p>Український текст.</p></section></body></FictionBook>'.encode()
    response = client.post("/api/v1/books", files={"file": ("test.fb2", fb2)})
    assert response.status_code == 201
    assert "Український" in client.get("/api/v1/books/" + response.json()["id"]).text
    for name, content in [
        ("x.epub", b"broken"),
        ("x.fb2", b"broken"),
        ("x.zip", b"x"),
        (
            "x.fb2",
            b'<!DOCTYPE x [<!ENTITY x SYSTEM "file:///etc/passwd">]><FictionBook>&x;</FictionBook>',
        ),
    ]:
        assert client.post("/api/v1/books", files={"file": (name, content)}).status_code == 422


def test_zip_traversal_and_expansion():
    for name, data in [
        ("../escape", b"x"),
        ("/absolute", b"x"),
        ("bomb", b"x" * (17 * 1024 * 1024)),
    ]:
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w", zipfile.ZIP_DEFLATED) as archive:
            archive.writestr(name, data)
        with pytest.raises(ValueError):
            epub(buffer.getvalue())
