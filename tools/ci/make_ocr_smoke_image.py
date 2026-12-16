#!/usr/bin/env python3
"""Write a tiny deterministic OCR smoke image (binary PGM, "HELLO").

No PIL dependency: a 5x7 bitmap font scaled up, black on white with a
wide quiet border. PGM/PNM is read natively by leptonica on both
platforms, so the CI smoke test exercises the bundled tesseract +
tessdata without needing a PNG encoder.
"""
import sys

GLYPHS = {
    "H": ["10001", "10001", "10001", "11111", "10001", "10001", "10001"],
    "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "L": ["10000", "10000", "10000", "10000", "10000", "10000", "11111"],
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
}
TEXT = "HELLO"
SCALE = 14          # each font pixel becomes SCALE x SCALE
SPACING = 2         # font pixels between letters
BORDER = 60         # white quiet zone, px


def main():
    out_path = sys.argv[1] if len(sys.argv) > 1 else "ocr-smoke.pgm"
    cols = len(TEXT) * 5 + (len(TEXT) - 1) * SPACING
    width = cols * SCALE + 2 * BORDER
    height = 7 * SCALE + 2 * BORDER
    pixels = bytearray([255]) * (width * height)
    for i, ch in enumerate(TEXT):
        glyph = GLYPHS[ch]
        x0 = BORDER + i * (5 + SPACING) * SCALE
        for row, line in enumerate(glyph):
            for col, bit in enumerate(line):
                if bit != "1":
                    continue
                for dy in range(SCALE):
                    base = (BORDER + row * SCALE + dy) * width + x0 + col * SCALE
                    pixels[base:base + SCALE] = b"\x00" * SCALE
    with open(out_path, "wb") as fh:
        fh.write(f"P5\n{width} {height}\n255\n".encode("ascii"))
        fh.write(pixels)
    print(f"wrote {out_path}: {width}x{height} PGM, text={TEXT}")


if __name__ == "__main__":
    main()
