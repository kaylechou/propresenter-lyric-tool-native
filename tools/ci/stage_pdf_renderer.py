#!/usr/bin/env python3
"""Stage a bundled pdftoppm (Poppler) into ocr/ before CMake configure.

The Qt install used by CI (install-qt, modules=qtmultimedia) has no
QtPdf, so scanned-PDF rendering uses a bundled pdftoppm-class tool
(resolved at runtime by lyriccore::resolvePdfRenderer, bundled first,
system PATH second). This script copies a *prebuilt, pinned* Poppler
build into the ocr/ tree that app/CMakeLists.txt installs wholesale:

  Windows: <src>/pdftoppm.exe + *.dll        -> ocr/pdftoppm.exe + ocr/*.dll
  macOS:   <src>/bin/pdftoppm + lib/*.dylib  -> ocr/bin/pdftoppm + ocr/lib/
           (flat <src>/pdftoppm + *.dylib is also accepted)

Licenses are mandatory: at least one LICENSE*/COPYING* file must be
present in <src> and is copied as LICENSE-poppler.txt (plus any other
license files verbatim). Anything else in <src> is refused, so a stray
staging/backup tree can never leak into the package. The Poppler
version/source pin lives with whoever produces <src> (CI env
PDF_RENDERER_* in .github/workflows/build.yml); this script records
file sizes + sha256 to the log for the release notes.

Usage: stage_pdf_renderer.py --src <poppler-dir> --dest ocr
"""
import argparse
import hashlib
import shutil
import sys
from pathlib import Path


def fail(msg):
    print(f"stage_pdf_renderer: {msg}", file=sys.stderr)
    return 1


def copy(src, dst):
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)
    data = dst.read_bytes()
    print(f"pdf-renderer {dst}: {len(data)} B "
          f"sha256={hashlib.sha256(data).hexdigest()}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--src", required=True,
                        help="prebuilt Poppler dir (pdftoppm + libs + license)")
    parser.add_argument("--dest", default="ocr",
                        help="ocr/ directory in the source tree")
    args = parser.parse_args()
    src, dest = Path(args.src), Path(args.dest)
    if not src.is_dir():
        return fail(f"--src not a directory: {src}")

    licenses = sorted(p for p in src.iterdir()
                      if p.is_file() and (p.name.upper().startswith("LICENSE")
                                          or p.name.upper().startswith("COPYING")))
    if not licenses:
        return fail("no LICENSE*/COPYING* in --src; refusing to bundle "
                    "Poppler without its license")

    win_exe = src / "pdftoppm.exe"
    mac_exe = src / "bin" / "pdftoppm"
    flat_exe = src / "pdftoppm"
    if win_exe.is_file():
        copy(win_exe, dest / "pdftoppm.exe")
        for dll in sorted(src.glob("*.dll")):
            copy(dll, dest / dll.name)
    elif mac_exe.is_file() or flat_exe.is_file():
        exe = mac_exe if mac_exe.is_file() else flat_exe
        copy(exe, dest / "bin" / "pdftoppm")
        (dest / "bin" / "pdftoppm").chmod(0o755)
        lib_dir = src / "lib" if (src / "lib").is_dir() else src
        for dylib in sorted(lib_dir.glob("*.dylib")):
            if dylib.is_symlink():
                # Keep the symlink structure (versioned dylibs); a
                # followed copy bloats and breaks install names.
                target = dest / "lib" / dylib.name
                target.parent.mkdir(parents=True, exist_ok=True)
                if target.exists() or target.is_symlink():
                    target.unlink()
                target.symlink_to(dylib.readlink())
                print(f"pdf-renderer {target} -> {dylib.readlink()}")
            else:
                copy(dylib, dest / "lib" / dylib.name)
    else:
        return fail("pdftoppm not found in --src "
                    "(expected pdftoppm.exe, bin/pdftoppm, or pdftoppm)")

    copy(licenses[0], dest / "LICENSE-poppler.txt")
    for extra in licenses[1:]:
        copy(extra, dest / extra.name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
