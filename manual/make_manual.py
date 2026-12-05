#!/usr/bin/env python3
"""Builds the user manual as EPUB 3, one file per language.

Usage: python3 manual/make_manual.py [outdir]   (default: build/)
The text lives in manual/<lang>.txt: "# " starts a chapter, "## " a section,
"- " a list item, a blank line ends a paragraph. *word* is bold.
"""
import html
import os
import re
import sys
import uuid
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
TITLES = {"de": "MTG-Lebenszähler – Anleitung", "en": "MTG Life Counter – Manual"}
CONTENTS = {"de": "Inhalt", "en": "Contents"}


def inline(text):
    return re.sub(r"\*(.+?)\*", r"<b>\1</b>", html.escape(text, quote=False))


def chapters(path):
    """[(title, xhtml body)] from the simple text format."""
    out, title, body, para, items = [], None, [], [], []

    def flush():
        if para:
            body.append("<p>" + inline(" ".join(para)) + "</p>")
            para.clear()
        if items:
            body.append("<ul>" + "".join("<li>" + inline(i) + "</li>" for i in items) + "</ul>")
            items.clear()

    for raw in open(path, encoding="utf-8"):
        line = raw.rstrip()
        if line.startswith("# "):
            flush()
            if title:
                out.append((title, "\n".join(body)))
            title, body = line[2:], []
        elif line.startswith("## "):
            flush()
            body.append("<h2>" + inline(line[3:]) + "</h2>")
        elif line.startswith("- "):
            if para:
                flush()
            items.append(line[2:])
        elif line.startswith("  ") and items:
            items[-1] += " " + line.strip()
        elif not line:
            flush()
        else:
            if items:
                flush()
            para.append(line)
    flush()
    if title:
        out.append((title, "\n".join(body)))
    return out


def page(lang, title, body):
    return (
        '<?xml version="1.0" encoding="utf-8"?>\n<!DOCTYPE html>\n'
        f'<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops" lang="{lang}" xml:lang="{lang}">\n'
        f"<head><meta charset=\"utf-8\"/><title>{html.escape(title)}</title></head>\n"
        f"<body>\n<h1>{html.escape(title)}</h1>\n{body}\n</body>\n</html>\n"
    )


def build(lang, outdir):
    chs = chapters(os.path.join(HERE, lang + ".txt"))
    title = TITLES[lang]
    # stable id per language, so re-built files count as the same book
    book_id = "urn:uuid:" + str(uuid.uuid5(uuid.NAMESPACE_URL, "seed/app-mtg/manual/" + lang))
    files = [(f"ch{i + 1}.xhtml", t, b) for i, (t, b) in enumerate(chs)]
    nav = "".join(f'<li><a href="{f}">{html.escape(t)}</a></li>' for f, t, _ in files)
    nav_doc = page(lang, CONTENTS[lang], f'<nav epub:type="toc" id="toc"><ol>{nav}</ol></nav>')
    manifest = '<item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>\n' + "".join(
        f'<item id="c{i}" href="{f}" media-type="application/xhtml+xml"/>\n' for i, (f, _, _) in enumerate(files)
    )
    spine = "".join(f'<itemref idref="c{i}"/>' for i in range(len(files)))
    opf = f"""<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="bookid" xml:lang="{lang}">
<metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
<dc:identifier id="bookid">{book_id}</dc:identifier>
<dc:title>{html.escape(title)}</dc:title>
<dc:language>{lang}</dc:language>
<dc:creator>seed</dc:creator>
<meta property="dcterms:modified">2026-12-05T00:00:00Z</meta>
</metadata>
<manifest>
{manifest}</manifest>
<spine>{spine}</spine>
</package>
"""
    container = """<?xml version="1.0" encoding="utf-8"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
<rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles>
</container>
"""
    path = os.path.join(outdir, f"mtg-manual-{lang}.epub")
    with zipfile.ZipFile(path, "w") as z:
        z.writestr(zipfile.ZipInfo("mimetype"), "application/epub+zip", zipfile.ZIP_STORED)  # first, uncompressed
        z.writestr("META-INF/container.xml", container, zipfile.ZIP_DEFLATED)
        z.writestr("OEBPS/content.opf", opf, zipfile.ZIP_DEFLATED)
        z.writestr("OEBPS/nav.xhtml", nav_doc, zipfile.ZIP_DEFLATED)
        for f, t, b in files:
            z.writestr("OEBPS/" + f, page(lang, t, b), zipfile.ZIP_DEFLATED)
    print(path, f"({len(files)} chapters)")


if __name__ == "__main__":
    outdir = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "build")
    os.makedirs(outdir, exist_ok=True)
    for lang in TITLES:
        build(lang, outdir)
