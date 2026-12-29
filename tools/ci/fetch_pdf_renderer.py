#!/usr/bin/env python3
"""Fetch + stage the bundled pdftoppm (Poppler) for Windows CI.

Source: oschwartz10612/poppler-windows prebuilt release (the de-facto
Windows Poppler build), pinned version + sha256. Layout: ocr/poppler/bin/pdftoppm.exe + its DLL
closure, plus ocr/share/poppler/ data (cMap/cidToUnicode/
nameToUnicode/unicodeMap). Poppler looks for its language packs in
(<exe-dir> minus trailing bin)/../share/poppler; the old flat
ocr/pdftoppm.exe layout looked in <app>/share/poppler, found
nothing, and silently dropped all Chinese glyphs when rendering
Illustrator subset-font sheets (no ToUnicode) -- verified
2026-12-29 under Wine with Let's Praise.pdf: flat and ocr/bin
layouts = Chinese missing, ocr/poppler/bin + ocr/share = full
page.
Other poppler utils are left out. COPYING* become
ocr/LICENSE-poppler*.txt (GPL/BSD; pdftoppm is a separate process,
not linked into the app). VC runtime DLLs are copied from ocr/
root (build_paddle_windows.ps1 put them there) into ocr/bin/,
since the loader does not search ocr/ from ocr/poppler/bin/.

macOS does not use this script: build_pdf_renderer_macos.sh builds
the same Poppler version from pinned source, statically, universal.
"""
import argparse
import hashlib
import os
import shutil
import sys
import time
import urllib.request
import zipfile
from pathlib import Path

POPPLER_VERSION = os.environ.get("PDF_RENDERER_VERSION", "24.08.0")
POPPLER_WIN_SHA256 = os.environ.get(
    "PDF_RENDERER_WIN_SHA256",
    "58a6f9ae269756231d2f9aa6cba39d75fec6deacaf3c4a50683383b5f3d5a527")
ASSET = f"Release-{POPPLER_VERSION}-0.zip"
URL = (f"https://github.com/oschwartz10612/poppler-windows/releases/"
       f"download/v{POPPLER_VERSION}-0/{ASSET}")


def download(url):
    last = None
    for attempt in range(3):
        try:
            req = urllib.request.Request(
                url, headers={"User-Agent": "ProPagesToolNative-CI"})
            with urllib.request.urlopen(req, timeout=300) as resp:
                return resp.read()
        except Exception as exc:  # noqa: BLE001
            last = exc
            print(f"  retry {attempt + 1}/3 after error: {exc}")
            time.sleep(5 * (attempt + 1))
    raise RuntimeError(f"download failed: {url}: {last}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--dest", default="ocr")
    parser.add_argument("--work", required=True)
    args = parser.parse_args()
    dest, work = Path(args.dest), Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    dest.mkdir(parents=True, exist_ok=True)

    data = download(URL)
    digest = hashlib.sha256(data).hexdigest()
    print(f"pdf-renderer {ASSET}: {len(data)} B sha256={digest} <- {URL}")
    if digest != POPPLER_WIN_SHA256:
        print(f"fetch_pdf_renderer: sha256 mismatch, expected "
              f"{POPPLER_WIN_SHA256} (pinned asset changed; re-verify "
              "before bumping the pin)", file=sys.stderr)
        return 1
    pkg = work / ASSET
    pkg.write_bytes(data)

    staged = []
    with zipfile.ZipFile(pkg) as zf:
        names = zf.namelist()
        bin_members = [n for n in names
                       if "/Library/bin/" in n
                       and (n.lower().endswith(".dll")
                            or n.endswith("/pdftoppm.exe"))]
        if not any(n.endswith("/pdftoppm.exe") for n in bin_members):
            print("fetch_pdf_renderer: pdftoppm.exe not in package",
                  file=sys.stderr)
            return 1
        bin_dir = dest / "poppler" / "bin"
        bin_dir.mkdir(parents=True, exist_ok=True)
        for name in bin_members:
            out = bin_dir / Path(name).name
            out.write_bytes(zf.read(name))
            staged.append(out)
        # Language-pack data: <pkg>/share/poppler/{cMap,cidToUnicode,
        # nameToUnicode,unicodeMap} -> ocr/share/poppler/... (see
        # header: without it rendering drops Chinese glyphs).
        data_members = [
            n for n in names
            if "/share/poppler/" in n and not n.endswith("/")
            and any(f"/share/poppler/{d}/" in n for d in
                    ("cMap", "cidToUnicode", "nameToUnicode",
                     "unicodeMap"))]
        if not any(n.endswith("/cidToUnicode/Adobe-CNS1")
                   for n in data_members):
            print("fetch_pdf_renderer: poppler language-pack data "
                  "(cidToUnicode/Adobe-CNS1) not in package; refusing "
                  "to bundle a renderer that drops Chinese",
                  file=sys.stderr)
            return 1
        for name in data_members:
            rel = name.split("/share/poppler/", 1)[1]
            out = dest / "share" / "poppler" / rel
            out.parent.mkdir(parents=True, exist_ok=True)
            out.write_bytes(zf.read(name))
        print(f"pdf-renderer staged {len(data_members)} data files "
              f"under {dest / 'share' / 'poppler'}")
        copying = [n for n in names if n.endswith("/share/poppler/COPYING")]
        if not copying:
            print("fetch_pdf_renderer: COPYING license not in package; "
                  "refusing to bundle Poppler without its license",
                  file=sys.stderr)
            return 1
        lic = dest / "LICENSE-poppler.txt"
        lic.write_bytes(zf.read(copying[0]))
        staged.append(lic)
        for extra in ("COPYING.adobe", "COPYING.gpl2"):
            hits = [n for n in names
                    if n.endswith(f"/share/poppler/{extra}")]
            if hits:
                out = dest / f"LICENSE-poppler-{extra.split('.', 1)[1]}.txt"
                out.write_bytes(zf.read(hits[0]))
                staged.append(out)
        # VC runtime beside pdftoppm.exe (loader does not search ocr/).
        for dll in ("msvcp140.dll", "vcruntime140.dll",
                    "vcruntime140_1.dll"):
            src_dll = dest / dll
            if src_dll.is_file():
                shutil.copy2(src_dll, bin_dir / dll)
                staged.append(bin_dir / dll)
    for path in sorted(staged):
        print(f"pdf-renderer staged {path}: {path.stat().st_size} B "
              f"sha256={hashlib.sha256(path.read_bytes()).hexdigest()}")
    # Prune ocr/poppler/bin DLLs to pdftoppm's import closure (poppler-only
    # extras cairo/glib/cpp wrappers dropped). Tesseract DLLs in
    # ocr/ root were pruned by their own staging step.
    pe_deps = Path(__file__).with_name("pe_deps.py")
    import subprocess
    rc = subprocess.call([sys.executable, str(pe_deps),
                          str(dest / "poppler" / "bin"),
                          "--roots", "pdftoppm.exe"])
    if rc != 0:
        print("fetch_pdf_renderer: pe_deps prune failed", file=sys.stderr)
        return rc
    if not (dest / "poppler" / "bin" / "pdftoppm.exe").is_file():
        print("fetch_pdf_renderer: pdftoppm.exe lost in prune",
              file=sys.stderr)
        return 1
    if not (dest / "share" / "poppler" / "cidToUnicode"
            / "Adobe-CNS1").is_file():
        print("fetch_pdf_renderer: Adobe-CNS1 data lost in staging",
              file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
