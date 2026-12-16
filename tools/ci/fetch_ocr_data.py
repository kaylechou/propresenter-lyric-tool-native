#!/usr/bin/env python3
"""Fetch pinned tessdata language packs + OCR license files into ocr/.

Shared by the Windows and macOS CI jobs (see OCR_PACKAGING.md).
Everything is pinned: tessdata_fast by commit, tesseract/leptonica by
release tag. Each file's size and sha256 are printed to the CI log so
the first CI run records the hashes (docs get backfilled from there).
Required files failing to download or validate fail the job; the
image-codec licenses are best-effort (warn only) because their paths
differ per upstream repo and they are not the gating requirement.
"""
import argparse
import hashlib
import os
import sys
import time
import urllib.request
from pathlib import Path

TESSERACT_VERSION = os.environ.get("OCR_TESSERACT_VERSION", "5.5.3")
LEPTONICA_VERSION = os.environ.get("OCR_LEPTONICA_VERSION", "1.87.0")
TESSDATA_COMMIT = os.environ.get(
    "OCR_TESSDATA_COMMIT", "87416418657359cb625c412a48b6e1d6d41c29bd")

RAW = "https://raw.githubusercontent.com"

# (relative path under ocr/, url, min size, required substring or None)
REQUIRED = [
    ("tessdata/chi_sim.traineddata",
     f"{RAW}/tesseract-ocr/tessdata_fast/{TESSDATA_COMMIT}/chi_sim.traineddata",
     500_000, None),
    ("tessdata/eng.traineddata",
     f"{RAW}/tesseract-ocr/tessdata_fast/{TESSDATA_COMMIT}/eng.traineddata",
     500_000, None),
    ("LICENSE-tesseract.txt",
     f"{RAW}/tesseract-ocr/tesseract/{TESSERACT_VERSION}/LICENSE",
     1_000, "Apache License"),
    ("LICENSE-leptonica.txt",
     f"{RAW}/DanBloomberg/leptonica/{LEPTONICA_VERSION}/leptonica-license.txt",
     200, "Leptonica"),
    ("LICENSE-tessdata.txt",
     f"{RAW}/tesseract-ocr/tessdata_fast/{TESSDATA_COMMIT}/LICENSE",
     1_000, "Apache License"),
]

# Image codec licenses for the statically linked (macOS) / DLL-bundled
# (Windows) codecs. Best-effort: a moved path warns, never fails CI.
OPTIONAL = [
    ("LICENSE-libpng.txt",
     f"{RAW}/pnggroup/libpng/v{os.environ.get('OCR_LIBPNG_VERSION', '1.6.44')}/LICENSE"),
    ("LICENSE-libjpeg-turbo.txt",
     f"{RAW}/libjpeg-turbo/libjpeg-turbo/{os.environ.get('OCR_LIBJPEG_TURBO_VERSION', '3.0.4')}/LICENSE.md"),
    ("LICENSE-libtiff.txt",
     f"https://gitlab.com/libtiff/libtiff/-/raw/v{os.environ.get('OCR_LIBTIFF_VERSION', '4.7.0')}/LICENSE.md"),
    ("LICENSE-libwebp.txt",
     f"{RAW}/webmproject/libwebp/v{os.environ.get('OCR_LIBWEBP_VERSION', '1.4.0')}/COPYING"),
]


def download(url):
    last = None
    for attempt in range(3):
        try:
            req = urllib.request.Request(
                url, headers={"User-Agent": "ProPagesToolNative-CI"})
            with urllib.request.urlopen(req, timeout=120) as resp:
                return resp.read()
        except Exception as exc:  # noqa: BLE001 - retry any fetch failure
            last = exc
            print(f"  retry {attempt + 1}/3 after error: {exc}")
            time.sleep(5 * (attempt + 1))
    raise RuntimeError(f"download failed: {url}: {last}")


def fetch(dest_root, rel, url, min_size, needle):
    data = download(url)
    if len(data) < min_size:
        raise RuntimeError(f"{rel}: suspiciously small ({len(data)} B) from {url}")
    if needle and needle.encode() not in data:
        raise RuntimeError(f"{rel}: expected {needle!r} in license text from {url}")
    out = dest_root / rel
    out.parent.mkdir(parents=True, exist_ok=True)
    tmp = out.with_suffix(out.suffix + ".tmp")
    tmp.write_bytes(data)
    tmp.replace(out)
    digest = hashlib.sha256(data).hexdigest()
    print(f"ocr-data {rel}: {len(data)} B sha256={digest} <- {url}")
    return digest


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--dest", default="ocr",
                        help="ocr/ directory in the source tree")
    args = parser.parse_args()
    dest = Path(args.dest)
    dest.mkdir(parents=True, exist_ok=True)
    print(f"tesseract={TESSERACT_VERSION} leptonica={LEPTONICA_VERSION} "
          f"tessdata_fast commit={TESSDATA_COMMIT}")
    for rel, url, min_size, needle in REQUIRED:
        fetch(dest, rel, url, min_size, needle)
    for rel, url in OPTIONAL:
        try:
            fetch(dest, rel, url, 200, None)
        except Exception as exc:  # noqa: BLE001 - best-effort only
            print(f"::warning::optional license {rel} not fetched: {exc}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
