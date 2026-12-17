#!/usr/bin/env python3
"""Prune ocr/*.dll to the transitive PE import closure of tesseract.exe.

The official Windows installer ships training tools too; copying every
DLL beside tesseract.exe pulls in ICU data (33 MB), pango/cairo/glib
etc. that the OCR CLI never loads (104 MB uncompressed, CI-measured).
This walks the import table (normal + delay-load) of tesseract.exe
and, recursively, of each kept DLL present in the same directory,
then deletes DLLs outside the closure. System DLLs (not in dir)
are ignored. Usage: pe_deps.py <ocr-dir> [--dry-run]
       [--roots tesseract.exe,pdftoppm.exe]  (default tesseract.exe;
       pass every exe sharing the dir or their DLLs get pruned)
"""
import os
import struct
import sys


def imports_of(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:2] != b"MZ":
        return []
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        return []
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    opt_size = struct.unpack_from("<H", data, pe + 20)[0]
    opt = pe + 24
    magic = struct.unpack_from("<H", data, opt)[0]
    dd = opt + (112 if magic == 0x20B else 96)  # data directories
    sections = []
    for i in range(nsec):
        s = opt + opt_size + i * 40
        vsize, vaddr, raw_size, raw_ptr = struct.unpack_from("<IIII", data, s + 8)
        sections.append((vaddr, max(vsize, raw_size), raw_ptr))

    def rva2off(rva):
        for vaddr, vsize, raw_ptr in sections:
            if vaddr <= rva < vaddr + vsize:
                return raw_ptr + (rva - vaddr)
        return None

    def cstr(off):
        end = data.find(b"\0", off)
        return data[off:end].decode("ascii", "replace")

    names = []
    # directory 1 = imports (20-byte descriptors), 13 = delay imports (32-byte)
    for idx, desc_size, name_off in ((1, 20, 12), (13, 32, 4)):
        rva, _size = struct.unpack_from("<II", data, dd + idx * 8)
        if not rva:
            continue
        off = rva2off(rva)
        if off is None:
            continue
        while True:
            desc = data[off:off + desc_size]
            if len(desc) < desc_size or desc == b"\0" * desc_size:
                break
            name_rva = struct.unpack_from("<I", desc, name_off)[0]
            noff = rva2off(name_rva)
            if noff is not None:
                names.append(cstr(noff))
            off += desc_size
    return names


def main():
    ocr = sys.argv[1]
    dry = "--dry-run" in sys.argv
    roots = ["tesseract.exe"]
    for i, arg in enumerate(sys.argv):
        if arg == "--roots" and i + 1 < len(sys.argv):
            roots = [r for r in sys.argv[i + 1].split(",") if r]
    files = {n.lower(): n for n in os.listdir(ocr)
             if n.lower().endswith(".dll")}
    keep, queue = set(), list(roots)
    seen = set()
    while queue:
        cur = queue.pop()
        if cur.lower() in seen:
            continue
        seen.add(cur.lower())
        for dep in imports_of(os.path.join(ocr, cur)):
            low = dep.lower()
            if low in files and low not in keep:
                keep.add(low)
                queue.append(files[low])
    removed = 0
    for low, name in sorted(files.items()):
        path = os.path.join(ocr, name)
        if low in keep:
            print(f"keep {name} {os.path.getsize(path)} B")
        else:
            print(f"prune {name} {os.path.getsize(path)} B")
            removed += os.path.getsize(path)
            if not dry:
                os.remove(path)
    print(f"kept {len(keep)}/{len(files)} DLLs, pruned {removed} B"
          + (" (dry-run)" if dry else ""))
    if not keep:
        print("::warning::no DLLs in import closure (static build?)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
