#!/usr/bin/env python3
"""Generate the Ukrainian test book and SD layout; never access a physical card."""
import argparse
import html
import io
import shutil
import zipfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[1]
TEXT = (
    "Іван їде до Євгена. Ґанок освітлює м'яке жовтневе сонце. "
    "Українська абетка: Аа Бб Вв Гг Ґґ Дд Ее Єє Жж Зз Ии Іі Її Йй Кк Лл Мм "
    "Нн Оо Пп Рр Сс Тт Уу Фф Хх Цц Чч Шш Щщ Ьь Юю Яя. "
    "«Читати — це мандрувати», — каже Олена. 0123456789, № 7; 50%."
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "dist/ws397/sd-card")
    args = parser.parse_args()
    out = args.output.resolve()
    font = ROOT / "ports/ws397/fonts/NotoSerif-Regular.ttf"
    cmap = TTFont(font).getBestCmap()
    missing = sorted({c for c in TEXT if not c.isspace() and ord(c) not in cmap})
    if missing:
        raise SystemExit(f"Missing test glyphs: {missing}")
    (out / "fonts/NotoSerif").mkdir(parents=True, exist_ok=True)
    (out / "Books").mkdir(exist_ok=True)
    shutil.copyfile(font, out / "fonts/NotoSerif/NotoSerif-Regular.ttf")
    shutil.copyfile(ROOT / "ports/ws397/fonts/OFL.txt", out / "fonts/NotoSerif/OFL.txt")
    (out / "Books/Український тест — і ї є ґ.txt").write_text(
        "Український тест\n\n" + "\n\n".join(f"Розділ {i}\n" + (TEXT + "\n") * 12 for i in range(1, 5)),
        encoding="utf-8",
    )
    cover = Image.new("RGB", (480, 800), "white")
    draw = ImageDraw.Draw(cover)
    draw.rectangle((15, 15, 464, 784), outline="black", width=4)
    face = ImageFont.truetype(str(font), 34)
    draw.multiline_text((40, 220), "Українська\nчитанка\n\nІ і  Ї ї\nЄ є  Ґ ґ", font=face, fill="black", spacing=20)
    buf = io.BytesIO()
    cover.save(buf, format="PNG")
    image = Image.new("RGB", (320, 160), "white")
    draw = ImageDraw.Draw(image)
    for i in range(4):
        draw.rectangle((i * 80, 0, i * 80 + 79, 159), fill=(i * 85,) * 3)
    illustration = io.BytesIO()
    image.save(illustration, format="PNG")
    title = "Українська читанка — і ї є ґ"
    chapters = []
    for i in range(1, 5):
        paragraphs = "".join(f"<p>{html.escape(TEXT)}</p>" for _ in range(20))
        chapters.append(f'''<?xml version="1.0" encoding="utf-8"?>
<html xmlns="http://www.w3.org/1999/xhtml" lang="uk"><head><title>Розділ {i}</title></head>
<body><h1>Розділ {i}: Тиха подорож</h1>{paragraphs}<p><img src="image.png" alt="Чотири відтінки"/></p></body></html>''')
    manifest = ''.join(f'<item id="c{i}" href="c{i}.xhtml" media-type="application/xhtml+xml"/>' for i in range(1, 5))
    spine = ''.join(f'<itemref idref="c{i}"/>' for i in range(1, 5))
    nav = ''.join(f'<navPoint id="n{i}" playOrder="{i}"><navLabel><text>Розділ {i}</text></navLabel><content src="c{i}.xhtml"/></navPoint>' for i in range(1, 5))
    entries = {
        "mimetype": "application/epub+zip",
        "META-INF/container.xml": '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles></container>',
        "OEBPS/content.opf": f'''<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="2.0" unique-identifier="bookid"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:identifier id="bookid">urn:crosspoint:ws397:uk-test</dc:identifier><dc:title>{title}</dc:title><dc:creator>CrossPoint port test</dc:creator><dc:language>uk</dc:language><meta name="cover" content="cover-image"/></metadata><manifest><item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/><item id="cover-image" href="cover.png" media-type="image/png"/><item id="image" href="image.png" media-type="image/png"/><item id="cover-page" href="cover.xhtml" media-type="application/xhtml+xml"/>{manifest}</manifest><spine toc="ncx"><itemref idref="cover-page"/>{spine}</spine><guide><reference type="cover" title="Обкладинка" href="cover.xhtml"/></guide></package>''',
        "OEBPS/toc.ncx": f'<?xml version="1.0" encoding="utf-8"?><ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1"><head><meta name="dtb:uid" content="urn:crosspoint:ws397:uk-test"/><meta name="dtb:depth" content="1"/><meta name="dtb:totalPageCount" content="0"/><meta name="dtb:maxPageNumber" content="0"/></head><docTitle><text>{title}</text></docTitle><navMap>{nav}</navMap></ncx>',
        "OEBPS/cover.xhtml": '<html xmlns="http://www.w3.org/1999/xhtml"><head><title>Обкладинка</title></head><body><img src="cover.png" alt="Обкладинка"/></body></html>',
        "OEBPS/cover.png": buf.getvalue(),
        "OEBPS/image.png": illustration.getvalue(),
    }
    entries.update({f"OEBPS/c{i}.xhtml": chapter for i, chapter in enumerate(chapters, 1)})
    target = out / "Books/Українська читанка — і ї є ґ.epub"
    with zipfile.ZipFile(target, "w") as book:
        for name, data in entries.items():
            info = zipfile.ZipInfo(name, date_time=(2026, 10, 21, 0, 0, 0))
            info.compress_type = zipfile.ZIP_STORED if name == "mimetype" else zipfile.ZIP_DEFLATED
            book.writestr(info, data)
    (out / "README.txt").write_text("Copy Books/ and fonts/ to an existing FAT32 TF card; do not format it.\nSelect NotoSerif in Settings > Reader > Font Family before checking Ukrainian titles and text.\nTest files are original test content, not a rendering verification on hardware.\n", encoding="utf-8")
    print(f"SD layout: {out}; all {len(set(TEXT))} test characters covered by Noto Serif")


if __name__ == "__main__":
    main()
