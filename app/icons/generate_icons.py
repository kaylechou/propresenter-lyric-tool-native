#!/usr/bin/env python3
"""从选定图标源图生成 Qt 版应用图标尺寸集。

2026-12-21 用户真机反馈图标不对、LOGO 原图亦不对，重新设计三方案后
用户选定方案 B：浅青液态玻璃分页叠页+大金音符+顶部小十字。
源图 app/icons/source-icon-b.png（1600x1600，圆角外白边已抠透明），
每个尺寸只做 LANCZOS 等比缩放，不加边框、不裁切、不调色。

产物（本目录）：
  app-<size>.png  16/32/48/64/128/256/512/1024（窗口/任务栏运行时图标
                  经 Qt 资源 :/icons/ 嵌入，见 app/CMakeLists.txt 与 main.cpp）
  app.ico         Windows exe/快捷方式/NSIS 安装卸载图标：
                  16/32/48/64/128 为 BMP/DIB 条目，256 为 PNG 条目
  app.icns        macOS bundle 图标：icp4/icp5/icp6/ic07/ic08/ic09/ic10
                  + retina ic11/ic12/ic13/ic14
  desktop-preview.png  白/深底桌面模拟：48/32/16 实际尺寸 + 6 倍放大行。

用法：python3 generate_icons.py [源图路径]，依赖 Pillow。
"""
import io
import struct
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
DEFAULT_SRC = HERE / "source-icon-b.png"
PNG_SIZES = [16, 32, 48, 64, 128, 256, 512, 1024]
ICO_SIZES = [16, 32, 48, 64, 128, 256]
ICNS_TYPES = [
    (b"icp4", 16), (b"ic11", 32), (b"icp5", 32), (b"ic12", 64),
    (b"icp6", 64), (b"ic07", 128), (b"ic13", 256), (b"ic08", 256),
    (b"ic14", 512), (b"ic09", 512), (b"ic10", 1024),
]


def png_bytes(img: Image.Image) -> bytes:
    buf = io.BytesIO()
    img.save(buf, format="PNG", optimize=True)
    return buf.getvalue()


def ico_bmp_entry(img: Image.Image) -> bytes:
    """ICO 内的 BMP/DIB 条目：BITMAPINFOHEADER（高=2 倍）+ BGRA 自下而上 + AND 掩码。"""
    w, h = img.size
    pixels = img.convert("RGBA").load()
    xor = bytearray()
    for y in range(h - 1, -1, -1):
        for x in range(w):
            r, g, b, a = pixels[x, y]
            xor += bytes((b, g, r, a))
    mask_row = ((w + 31) // 32) * 4
    and_mask = bytes(mask_row * h)
    header = struct.pack("<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0,
                         len(xor) + len(and_mask), 0, 0, 0, 0)
    return header + bytes(xor) + and_mask


def write_ico(images: dict, path: Path) -> None:
    entries = [(s, png_bytes(images[s]) if s >= 256 else ico_bmp_entry(images[s]))
               for s in ICO_SIZES]
    header = struct.pack("<HHH", 0, 1, len(entries))
    offset = len(header) + 16 * len(entries)
    directory, body = bytearray(), bytearray()
    for size, data in entries:
        directory += struct.pack("<BBBBHHII", 0 if size >= 256 else size,
                                 0 if size >= 256 else size, 0, 0, 1, 32,
                                 len(data), offset)
        body += data
        offset += len(data)
    path.write_bytes(header + bytes(directory) + bytes(body))


def write_icns(images: dict, path: Path) -> None:
    body = bytearray()
    for type_code, size in ICNS_TYPES:
        data = png_bytes(images[size])
        body += type_code + struct.pack(">I", len(data) + 8) + data
    path.write_bytes(b"icns" + struct.pack(">I", len(body) + 8) + bytes(body))


def load_font(px: int) -> ImageFont.ImageFont:
    for cand in ("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                 "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
                 "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf"):
        if Path(cand).is_file():
            return ImageFont.truetype(cand, px)
    return ImageFont.load_default()


def write_desktop_preview(images: dict, path: Path) -> None:
    """白底/深底各一行 48/32/16 实际尺寸，下附 48 的 6 倍放大供目检。"""
    sizes = [48, 32, 16]
    cell_w, label_h, zoom = 330, 34, 6
    row_h = 48 + label_h + 30
    height = row_h * 2 + 48 * zoom + label_h + 40
    canvas = Image.new("RGB", (cell_w * len(sizes) + 40, height), (255, 255, 255))
    draw = ImageDraw.Draw(canvas)
    draw.rectangle((0, row_h, canvas.width, row_h * 2), fill=(24, 28, 40))
    font, font_small = load_font(15), load_font(13)
    for row, fg in enumerate(((30, 30, 30), (235, 235, 235))):
        top_y = row * row_h + 20
        for i, size in enumerate(sizes):
            cx = 20 + cell_w * i + cell_w // 2
            icon = images[size].convert("RGBA")
            canvas.paste(icon, (cx - size // 2, top_y + 48 - size), icon)
            for text, fnt, dy in (("Pro Pages tool", font, 54),
                                  (f"{size}x{size} actual", font_small, 74)):
                tw = draw.textlength(text, font=fnt)
                draw.text((cx - tw / 2, top_y + dy), text, font=fnt, fill=fg)
    zoom_y = row_h * 2 + 20
    big = images[48].convert("RGBA").resize((48 * zoom, 48 * zoom), Image.NEAREST)
    canvas.paste(big, (20, zoom_y), big)
    draw.text((20, zoom_y + 48 * zoom + 6), "48x48 x6 (nearest, true pixels)",
              font=font_small, fill=(90, 90, 90))
    canvas.save(path, format="PNG", optimize=True)


def main() -> int:
    src = Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_SRC
    if not src.is_file():
        print(f"源图不存在：{src}", file=sys.stderr)
        return 1
    with Image.open(src) as im:
        print(f"源图 {src} {im.size[0]}x{im.size[1]} {im.mode}")
        base = im.convert("RGBA")
    if base.width != base.height:
        side = min(base.size)
        left, top = (base.width - side) // 2, (base.height - side) // 2
        base = base.crop((left, top, left + side, top + side))
        print(f"源图非正方形，居中裁为 {side}x{side}")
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
    write_desktop_preview(images, HERE / "desktop-preview.png")
    print(f"  desktop-preview.png {(HERE / 'desktop-preview.png').stat().st_size} bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
