#!/usr/bin/env python3
"""Fetch pinned PaddleOCR (ONNX) models + ONNX Runtime for bundling.

Honest provenance: this is NOT the full PaddlePaddle runtime (too big /
no clean universal macOS packaging). It is the official PaddleOCR
PP-OCRv4 mobile model weights in the ONNX conversion published by
RapidOCR (Apache-2.0), run by Microsoft ONNX Runtime via our own
tools/ci/paddle_ocr.cpp CLI (DBNet/CTC post-processing, axis-aligned
boxes). Everything is pinned by version + sha256; a changed upstream
asset fails CI loudly instead of silently shipping different weights.

Layout produced (models/licenses; the paddle_ocr binary itself is
compiled by build_paddle_windows.ps1 / build_paddle_macos.sh):
  <dest>/paddle/models/ch_PP-OCRv4_det_infer.onnx
  <dest>/paddle/models/ch_PP-OCRv4_rec_infer.onnx
  <dest>/paddle/models/ppocr_keys_v1.txt
  <dest>/LICENSE-paddleocr.txt / LICENSE-rapidocr.txt /
         LICENSE-onnxruntime.txt
  <work>/onnxruntime-<platform>-<ver>/  (headers + lib for compiling)
  <work>/stb_image.h                    (pinned single-header decoder)

Pins can be overridden by env (build.yml env.PADDLE_* / ORT_*), but
the sha256 defaults below match the default versions; bump both
together. Verified locally 2026-12-17: det/rec sha256 match two
independent mirrors, CLI reads HELLO + Chinese sample lines offline.
"""
import argparse
import hashlib
import os
import sys
import tarfile
import time
import urllib.request
import zipfile
from pathlib import Path

ORT_VERSION = os.environ.get("ORT_VERSION", "1.20.1")
ORT_SHA256 = {
    "windows": os.environ.get(
        "ORT_WIN_SHA256",
        "78d447051e48bd2e1e778bba378bec4ece11191c9e538cf7b2c4a4565e8f5581"),
    "macos": os.environ.get(
        "ORT_OSX_SHA256",
        "da4349e01a7e997f5034563183c7183d069caadc1d95f499b560961787813efd"),
}
ORT_ASSET = {
    "windows": f"onnxruntime-win-x64-{ORT_VERSION}.zip",
    "macos": f"onnxruntime-osx-universal2-{ORT_VERSION}.tgz",
}
HF = "https://huggingface.co/SWHL/RapidOCR/resolve/main/PP-OCRv4"
RAW = "https://raw.githubusercontent.com"
# (dest rel path, url, sha256, min size)
MODELS = [
    ("paddle/models/ch_PP-OCRv4_det_infer.onnx",
     f"{HF}/ch_PP-OCRv4_det_infer.onnx",
     os.environ.get("PADDLE_DET_SHA256",
                    "d2a7720d45a54257208b1e13e36a8479894cb74155a5efe29462512d42f49da9"),
     1_000_000),
    ("paddle/models/ch_PP-OCRv4_rec_infer.onnx",
     f"{HF}/ch_PP-OCRv4_rec_infer.onnx",
     os.environ.get("PADDLE_REC_SHA256",
                    "48fc40f24f6d2a207a2b1091d3437eb3cc3eb6b676dc3ef9c37384005483683b"),
     1_000_000),
    ("paddle/models/ppocr_keys_v1.txt",
     f"{RAW}/PaddlePaddle/PaddleOCR/v2.7.0/ppocr/utils/ppocr_keys_v1.txt",
     os.environ.get("PADDLE_KEYS_SHA256",
                    "28b2362ad4ab2dc38769aa72feb535e3a9ddb3fd2a7585a05920e6393b1dc7f7"),
     10_000),
]
LICENSES = [
    ("LICENSE-paddleocr.txt",
     f"{RAW}/PaddlePaddle/PaddleOCR/v2.7.0/LICENSE", "Apache License"),
    ("LICENSE-rapidocr.txt",
     f"{RAW}/RapidAI/RapidOCR/main/LICENSE", "Apache License"),
]
STB_URL = f"{RAW}/nothings/stb/master/stb_image.h"
STB_SHA256 = os.environ.get(
    "STB_IMAGE_SHA256",
    "dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020")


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


def write_checked(path, data, sha256, min_size, label):
    if len(data) < min_size:
        raise RuntimeError(f"{label}: suspiciously small ({len(data)} B)")
    digest = hashlib.sha256(data).hexdigest()
    if sha256 and digest != sha256:
        raise RuntimeError(
            f"{label}: sha256 mismatch got {digest} expected {sha256} "
            "(pinned asset changed; re-verify before bumping the pin)")
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_bytes(data)
    tmp.replace(path)
    print(f"paddle {label}: {len(data)} B sha256={digest}")
    return digest


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--dest", default="ocr")
    parser.add_argument("--work", required=True,
                        help="scratch dir for ORT package + stb_image.h")
    parser.add_argument("--platform", choices=["windows", "macos"],
                        required=True)
    args = parser.parse_args()
    dest, work = Path(args.dest), Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    dest.mkdir(parents=True, exist_ok=True)

    for rel, url, sha, min_size in MODELS:
        write_checked(dest / rel, download(url), sha, min_size, rel)
    for rel, url, needle in LICENSES:
        data = download(url)
        if needle.encode() not in data:
            raise RuntimeError(f"{rel}: expected {needle!r} in license text")
        write_checked(dest / rel, data, "", 500, rel)

    write_checked(work / "stb_image.h", download(STB_URL), STB_SHA256,
                  100_000, "stb_image.h (work)")

    asset = ORT_ASSET[args.platform]
    url = (f"https://github.com/microsoft/onnxruntime/releases/download/"
           f"v{ORT_VERSION}/{asset}")
    pkg = work / asset
    write_checked(pkg, download(url), ORT_SHA256[args.platform],
                  1_000_000, asset)
    if asset.endswith(".zip"):
        # zipfile 无 filter 参数：逐成员校验目标路径不逃逸 work 再解压
        # （防 ../ 与绝对路径成员；包本身已 sha256 钉版，此为纵深防御）。
        work_resolved = work.resolve()
        with zipfile.ZipFile(pkg) as zf:
            for member in zf.infolist():
                target = (work_resolved / member.filename).resolve()
                if target != work_resolved and \
                        work_resolved not in target.parents:
                    raise RuntimeError(
                        f"zip member escapes dest: {member.filename!r}")
            zf.extractall(work)
    else:
        # filter="data"：拒绝绝对路径/.. 逃逸/指向 dest 外的链接与
        # 设备文件等危险成员（PEP 706，Python 3.12+ / 安全回移植版）。
        with tarfile.open(pkg) as tf:
            tf.extractall(work, filter="data")
    roots = [p for p in work.iterdir()
             if p.is_dir() and p.name.startswith("onnxruntime-")]
    if len(roots) != 1:
        raise RuntimeError(f"expected 1 onnxruntime dir in {work}, got {roots}")
    ort_root = roots[0]
    lic = ort_root / "LICENSE"
    if not lic.is_file():
        raise RuntimeError("onnxruntime package has no LICENSE")
    write_checked(dest / "LICENSE-onnxruntime.txt", lic.read_bytes(), "",
                  500, "LICENSE-onnxruntime.txt")
    # Machine-readable hand-off for the build scripts.
    (work / "ort-root.txt").write_text(str(ort_root.resolve()))
    print(f"onnxruntime root: {ort_root}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
