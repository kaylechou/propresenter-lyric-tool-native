#!/usr/bin/env python3
"""Write a minimal 1-page PDF for the bundled pdftoppm CI smoke.

No third-party deps. The page has a text line (Helvetica) so the
renderer exercises font handling too, but the smoke only asserts a
PNG comes out -- scanned/image PDFs are the real use case and need
no display fonts.
Usage: make_pdf_smoke.py <out.pdf>
"""
import sys

objs = [
    b"<< /Type /Catalog /Pages 2 0 R >>",
    b"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
    b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 300 200] "
    b"/Contents 4 0 R /Resources << /Font << /F1 5 0 R >> >> >>",
    None,
    b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
]
stream = b"BT /F1 24 Tf 40 120 Td (HELLO PDF) Tj ET"
objs[3] = b"<< /Length %d >>\nstream\n%s\nendstream" % (len(stream), stream)

out = b"%PDF-1.4\n"
offsets = []
for i, obj in enumerate(objs, 1):
    offsets.append(len(out))
    out += b"%d 0 obj\n%s\nendobj\n" % (i, obj)
xref = len(out)
out += b"xref\n0 6\n0000000000 65535 f \n"
for off in offsets:
    out += b"%010d 00000 n \n" % off
out += b"trailer << /Size 6 /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF" % xref

with open(sys.argv[1], "wb") as f:
    f.write(out)
print(f"wrote {sys.argv[1]}: {len(out)} B")
