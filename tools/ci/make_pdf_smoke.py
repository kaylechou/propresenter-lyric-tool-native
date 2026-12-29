#!/usr/bin/env python3
"""Write a minimal 1-page PDF for the bundled pdftoppm CI smoke.

No third-party deps. The page has a Helvetica line plus an
Adobe-CNS1 CID line (no ToUnicode, like Illustrator subset-font
sheets): rendering must not warn "Missing language pack for
'Adobe-CNS1'", which proves the bundled poppler language-pack
data (ocr/share/poppler) is where the renderer looks. Without
it Chinese glyphs silently vanish from the rendered page.
Usage: make_pdf_smoke.py <out.pdf>
"""
import sys

objs = [
    b"<< /Type /Catalog /Pages 2 0 R >>",
    b"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
    b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 300 200] "
    b"/Contents 4 0 R /Resources << /Font << /F1 5 0 R /C0 6 0 R >> >> >>",
    None,
    b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
    b"<< /Type /Font /Subtype /Type0 /BaseFont /AdobeMingStd-Light "
    b"/Encoding /Identity-H /DescendantFonts [7 0 R] >>",
    b"<< /Type /Font /Subtype /CIDFontType0 "
    b"/BaseFont /AdobeMingStd-Light /CIDSystemInfo "
    b"<< /Registry (Adobe) /Ordering (CNS1) /Supplement 6 >> /DW 1000 >>",
]
stream = (b"BT /F1 24 Tf 40 150 Td (HELLO PDF) Tj ET "
          b"BT /C0 24 Tf 40 100 Td <0253039D0538175407D5> Tj ET")
objs[3] = b"<< /Length %d >>\nstream\n%s\nendstream" % (len(stream), stream)

out = b"%PDF-1.4\n"
offsets = []
for i, obj in enumerate(objs, 1):
    offsets.append(len(out))
    out += b"%d 0 obj\n%s\nendobj\n" % (i, obj)
xref = len(out)
out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1)
for off in offsets:
    out += b"%010d 00000 n \n" % off
out += b"trailer << /Size 6 /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF" % xref

with open(sys.argv[1], "wb") as f:
    f.write(out)
print(f"wrote {sys.argv[1]}: {len(out)} B")
