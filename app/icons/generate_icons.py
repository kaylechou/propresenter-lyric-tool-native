#!/usr/bin/env python3
"""从用户 LOGO 生成 Qt 版应用图标尺寸集。

2026-12-16 图标修复：源 LOGO 是液态玻璃浅色全幅图（近白底），直接缩放后
在白色桌面上几乎看不见。现改为：
  - 深蓝品牌色渐变圆角底衬（透明外边距 + 浅蓝描边，白/深桌面都立得住）；
  - LOGO 内嵌：裁取爱心/十字主体（枝叶、J·KSPACE 字样在小尺寸本就不可辨，
    裁掉后主体放大），圆角裁切嵌入底衬；
  - 内嵌图增强：压高光（gamma 曲线）+ 对比 + 饱和，避免白底洗白；
  - 小尺寸（<=48）底衬边框不减薄（白底对比优先），缩放后再加锐化与对比，
    保证 16/32/48 仍清晰。

产物（本目录）：
  app-<size>.png  16/32/48/64/128/256/512/1024
  app.ico         Windows：16/32/48/64/128 为 BMP/DIB 条目（最大兼容），
                  256 为 PNG 条目（ICO 格式上限 256，512/1024 进不了 ICO）
  app.icns        macOS：icp4/icp5/icp6/ic07/ic08/ic09/ic10 + retina
                  ic11/ic12/ic13/ic14（ICNS 无 48 类型，48 仅 Windows/PNG 集）
  desktop-preview.png  白底桌面模拟：48/32/16 实际尺寸 + "Pro Pages tool"
                  文字，附 6 倍放大行供目检对比度。

用法：python3 generate_icons.py [源图路径]
默认源图为用户 LOGO avatar-v6-liquid-glass-bright-6000.png（6000x6000）。
依赖 Pillow。每个尺寸独立以 4 倍超采样渲染后 LANCZOS 缩小。
"""
import io
import struct
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageFont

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

# 主体裁切框（相对源图边长）：爱心+十字+枝叶，去掉底部 J·KSPACE 字样行。
CROP_BOX = (0.10, 0.03, 0.90, 0.83)
# 深蓝渐变底衬：左上 -> 右下。
GRAD_TOP_LEFT = (27, 68, 148)     # #1B4494
GRAD_BOTTOM_RIGHT = (7, 20, 54)   # #071436
RIM_COLOR = (96, 140, 220, 255)   # 浅蓝描边，深色桌面上也分得开
GLOW_COLOR = (64, 150, 255)       # 主体后方微光


def enhance_logo(img: Image.Image) -> Image.Image:
    """压高光 + 对比 + 饱和：让钻石爱心在浅底上不再被洗白。"""
    # gamma 曲线压高光：亮部明显变深、暗部基本不动，边缘分离度上来。
    lut = [round(255 * (v / 255) ** 1.35) for v in range(256)]
    img = img.point(lut * 3)
    img = ImageEnhance.Contrast(img).enhance(1.22)
    img = ImageEnhance.Color(img).enhance(1.55)
    img = ImageEnhance.Brightness(img).enhance(0.97)
    return img


def rounded_mask(size: int, box, radius: int) -> Image.Image:
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).rounded_rectangle(box, radius=radius, fill=255)
    return mask


def gradient_backing(size: int, box, radius: int) -> Image.Image:
    """深蓝对角渐变 + 中心微光，圆角裁切。渐变在 256 边长计算后放大（平滑无损）。"""
    if size > 256:
        small_box = tuple(round(v * 256 / size) for v in box)
        small = gradient_backing(256, small_box, round(radius * 256 / size))
        return small.resize((size, size), Image.BILINEAR)
    grad = Image.new("RGB", (size, size))
    px = grad.load()
    x0, y0, x1, y1 = box
    span = max(1, (x1 - x0) + (y1 - y0))
    cx, cy = size * 0.5, size * 0.42
    glow_r = size * 0.62
    for y in range(size):
        for x in range(size):
            t = ((x - x0) + (y - y0)) / span
            t = min(1.0, max(0.0, t))
            r = GRAD_TOP_LEFT[0] + (GRAD_BOTTOM_RIGHT[0] - GRAD_TOP_LEFT[0]) * t
            g = GRAD_TOP_LEFT[1] + (GRAD_BOTTOM_RIGHT[1] - GRAD_TOP_LEFT[1]) * t
            b = GRAD_TOP_LEFT[2] + (GRAD_BOTTOM_RIGHT[2] - GRAD_TOP_LEFT[2]) * t
            d = ((x - cx) ** 2 + (y - cy) ** 2) ** 0.5 / glow_r
            glow = max(0.0, 1.0 - d) ** 2 * 0.35
            r += (GLOW_COLOR[0] - r) * glow
            g += (GLOW_COLOR[1] - g) * glow
            b += (GLOW_COLOR[2] - b) * glow
            px[x, y] = (round(r), round(g), round(b))
    out = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    out.paste(grad, (0, 0), rounded_mask(size, box, radius))
    return out


def render_icon(logo_crop: Image.Image, size: int) -> Image.Image:
    """渲染单个尺寸：超采样绘制后缩小，小尺寸再做清晰化。"""
    ss = max(size * 4, 256)  # 超采样画布边长
    small = size <= 48
    outer_m = round(ss * 0.035)                 # 透明外边距
    frame = round(ss * (0.075 if small else 0.080))  # 深蓝边框厚度（小尺寸不减薄，保证白底对比）
    outer_box = (outer_m, outer_m, ss - outer_m - 1, ss - outer_m - 1)
    outer_r = round(ss * 0.22)
    inner_m = outer_m + frame
    inner_box = (inner_m, inner_m, ss - inner_m - 1, ss - inner_m - 1)
    inner_r = round(ss * 0.16)
    inner_side = inner_box[2] - inner_box[0] + 1

    canvas = gradient_backing(ss, outer_box, outer_r)
    # 内嵌 LOGO（已增强），圆角裁切。
    logo = logo_crop.resize((inner_side, inner_side), Image.LANCZOS)
    canvas.paste(logo, (inner_m, inner_m),
                 rounded_mask(ss, inner_box, inner_r).crop(
                     (inner_m, inner_m, inner_m + inner_side, inner_m + inner_side)))
    draw = ImageDraw.Draw(canvas)
    # 内嵌边缘深色细线，压住浅色图与底衬的交界。
    draw.rounded_rectangle(inner_box, radius=inner_r,
                           outline=(10, 24, 60, 160), width=max(1, ss // 256))
    # 外描边浅蓝，深色桌面/任务栏上也立得住。
    draw.rounded_rectangle(outer_box, radius=outer_r,
                           outline=RIM_COLOR, width=max(1, ss // 170))

    img = canvas.resize((size, size), Image.LANCZOS)
    if small:
        # 小尺寸清晰化：锐化 + 轻对比/饱和，16px 也能认出爱心轮廓。
        rgb = img.convert("RGB")
        rgb = ImageEnhance.Contrast(rgb).enhance(1.16)
        rgb = ImageEnhance.Color(rgb).enhance(1.18)
        rgb = ImageEnhance.Brightness(rgb).enhance(0.95)
        rgb = rgb.filter(ImageFilter.UnsharpMask(radius=1, percent=130, threshold=2))
        img = rgb.convert("RGBA")
        img.putalpha(canvas.resize((size, size), Image.LANCZOS).split()[3])
    return img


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


def load_font(px: int) -> ImageFont.ImageFont:
    for cand in (
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
    ):
        if Path(cand).is_file():
            return ImageFont.truetype(cand, px)
    return ImageFont.load_default()


def write_desktop_preview(images: dict, path: Path) -> None:
    """白底桌面模拟：48/32/16 实际尺寸 + 标签，下附 6 倍放大行供目检。"""
    sizes = [48, 32, 16]
    cell_w, top_y, label_h = 330, 40, 34
    zoom = 6
    zoom_y = top_y + 48 + label_h + 46
    height = zoom_y + 48 * zoom + label_h + 30
    canvas = Image.new("RGB", (cell_w * len(sizes) + 40, height), (255, 255, 255))
    draw = ImageDraw.Draw(canvas)
    font = load_font(15)
    font_small = load_font(13)
    for i, size in enumerate(sizes):
        cx = 20 + cell_w * i + cell_w // 2
        icon = images[size].convert("RGBA")
        # 实际尺寸（桌面上看到的大小），底部对齐同一基线。
        canvas.paste(icon, (cx - size // 2, top_y + 48 - size), icon)
        for text, fnt, dy in (("Pro Pages tool", font, 48 + 6),
                              (f"{size}x{size} actual", font_small, 48 + 6 + 20)):
            tw = draw.textlength(text, font=fnt)
            draw.text((cx - tw / 2, top_y + dy), text, font=fnt, fill=(30, 30, 30))
        # 6 倍放大（最近邻，保留真实像素）供目检对比度。
        big = icon.resize((size * zoom, size * zoom), Image.NEAREST)
        canvas.paste(big, (cx - big.width // 2, zoom_y + 48 * zoom - big.height), big)
        text = f"{size}x{size} x{zoom}"
        tw = draw.textlength(text, font=font_small)
        draw.text((cx - tw / 2, zoom_y + 48 * zoom + 6), text,
                  font=font_small, fill=(90, 90, 90))
    canvas.save(path, format="PNG", optimize=True)


def main() -> int:
    src = Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_SRC
    if not src.is_file():
        print(f"源图不存在：{src}", file=sys.stderr)
        return 1
    with Image.open(src) as im:
        print(f"源图 {src} {im.size[0]}x{im.size[1]} {im.mode}")
        base = im.convert("RGB")
    w, h = base.size
    crop = base.crop((round(CROP_BOX[0] * w), round(CROP_BOX[1] * h),
                      round(CROP_BOX[2] * w), round(CROP_BOX[3] * h)))
    crop = enhance_logo(crop)
    print(f"主体裁切 {crop.size[0]}x{crop.size[1]}，已压高光/增对比饱和")

    images = {}
    for size in PNG_SIZES:
        img = render_icon(crop, size)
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
