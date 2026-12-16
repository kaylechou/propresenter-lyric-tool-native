#!/usr/bin/env python3
"""从用户 LOGO 生成 Qt 版应用图标尺寸集（不改品牌图本身，只缩放）。

产物（本目录）：
  app-<size>.png  16/32/48/64/128/256/512/1024
  app.ico         Windows：16/32/48/64/128 为 BMP/DIB 条目（最大兼容），
                  256 为 PNG 条目（ICO 格式上限 256，512/1024 进不了 ICO）
  app.icns        macOS：icp4/icp5/icp6/ic07/ic08/ic09/ic10 + retina
                  ic11/ic12/ic13/ic14（ICNS 无 48 类型，48 仅 Windows/PNG 集）

用法：python3 generate_icons.py [源图路径]
默认源图为用户 LOGO avatar-v6-liquid-glass-bright-6000.png（6000x6000）。
依赖 Pillow。缩放用 LANCZOS，不加边距、不裁切、不改色。
"""
import io
import struct
import sys
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
DEFAULT_SRC = Path.home() / "workspace/imagine_media/avatar-v6-liquid-glass-bright-6000.png"
PNG_SIZES = [16, 32, 48, 64, 128, 256, 512, 1024]
ICO_SIZES = [16, 32, 48, 64, 128, 256]
# ICNS 类型 -> 像素尺寸（含 retina @2x 类型，像素与对应普通类型相同）
ICNS_TYPES = [
    (b"icp4", 16),    # 16
    (b"ic11", 32),    # 16@2x
    (b"icp5", 32),    # 32
    (b"ic12", 64),    # 32@2x
    (b"icp6", 64),    # 64
    (b"ic07", 128),   # 128
    (b"ic13", 256),   # 128@2x
    (b"ic08", 256),   # 256
    (b"ic14", 512),   # 256@2x
    (b"ic09", 512),   # 512
    (b"ic10", 1024),  # 512@2x / 1024
]


def png_bytes(img: Image.Image) -> bytes:
    buf = io.BytesIO()
    img.save(buf, format="PNG", optimize=True)
    return buf.getvalue()


def ico_bmp_entry(img: Image.Image) -> bytes:
    """ICO 内的 BMP/DIB 条目：BITMAPINFOHEADER（高=2 倍，含 AND 掩码）+ BGRA 自下而上 + AND 掩码。"""
    w, h = img.size
    rgba = img.convert("RGBA")
    pixels = rgba.load()
    xor = bytearray()
    for y in range(h - 1, -1, -1):  # DIB 自下而上
        for x in range(w):
            r, g, b, a = pixels[x, y]
            xor += bytes((b, g, r, a))
    # AND 掩码：每行按 32 位对齐，全 0（不透明，alpha 通道已表达）
    mask_row = ((w + 31) // 32) * 4
    and_mask = bytes(mask_row * h)
    header = struct.pack(
        "<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0, len(xor) + len(and_mask), 0, 0, 0, 0
    )
    return header + bytes(xor) + and_mask


def write_ico(images: dict, path: Path) -> None:
    entries = []
    for size in ICO_SIZES:
        img = images[size]
        data = png_bytes(img) if size >= 256 else ico_bmp_entry(img)
        entries.append((size, data))
    header = struct.pack("<HHH", 0, 1, len(entries))  # reserved, type=icon, count
    offset = len(header) + 16 * len(entries)
    directory = bytearray()
    body = bytearray()
    for size, data in entries:
        directory += struct.pack(
            "<BBBBHHII",
            0 if size >= 256 else size,  # 宽：0 表示 256
            0 if size >= 256 else size,  # 高
            0,  # 调色板数
            0,  # reserved
            1,  # 色彩平面
            32,  # 位深
            len(data),
            offset,
        )
        body += data
        offset += len(data)
    path.write_bytes(header + bytes(directory) + bytes(body))


def write_icns(images: dict, path: Path) -> None:
    body = bytearray()
    for type_code, size in ICNS_TYPES:
        data = png_bytes(images[size])
        body += type_code + struct.pack(">I", len(data) + 8) + data
    path.write_bytes(b"icns" + struct.pack(">I", len(body) + 8) + bytes(body))


def main() -> int:
    src = Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_SRC
    if not src.is_file():
        print(f"源图不存在：{src}", file=sys.stderr)
        return 1
    with Image.open(src) as im:
        print(f"源图 {src} {im.size[0]}x{im.size[1]} {im.mode}")
        base = im.convert("RGBA")
    images = {}
    for size in PNG_SIZES:
        img = base.resize((size, size), Image.LANCZOS)
        images[size] = img
        out = HERE / f"app-{size}.png"
        out.write_bytes(png_bytes(img))
        print(f"  {out.name} {size}x{size} {out.stat().st_size} bytes")
    write_ico(images, HERE / "app.ico")
    print(f"  app.ico sizes={ICO_SIZES} {(HERE / 'app.ico').stat().st_size} bytes")
    write_icns(images, HERE / "app.icns")
    print(f"  app.icns types={[t.decode() for t, _ in ICNS_TYPES]} "
          f"{(HERE / 'app.icns').stat().st_size} bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
