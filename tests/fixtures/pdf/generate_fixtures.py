#!/usr/bin/env python3
# 生成歌谱式 PDF 样本（纯标准库，无 reportlab 依赖），供 import_tests
# 交叉验证内置 PDF 文本提取 -> 谱面过滤只取歌词管线。
# 形态仿常见生成器：正确 xref、FlateDecode 内容流、中文 CID 字形 +
# ToUnicode CMap、英文 Helvetica WinAnsi 字面串/TJ 数组。
# 重新生成：python3 generate_fixtures.py（输出同目录 *.pdf，确定性字节）
import zlib
from pathlib import Path

OUT = Path(__file__).resolve().parent


class Pdf:
    def __init__(self):
        self.objects = []  # bytes, 1-based

    def add(self, body: bytes) -> int:
        self.objects.append(body)
        return len(self.objects)

    def stream(self, dict_extra: str, data: bytes, compress=True) -> int:
        if compress:
            raw = zlib.compress(data, 9)
            filt = " /Filter /FlateDecode"
        else:
            raw, filt = data, ""
        body = (f"<< /Length {len(raw)}{filt} {dict_extra} >>\nstream\n"
                .encode() + raw + b"\nendstream")
        return self.add(body)

    def render(self, root_id: int) -> bytes:
        out = bytearray(b"%PDF-1.4\n%\xe2\xe3\xcf\xd3\n")
        offsets = []
        for i, body in enumerate(self.objects, 1):
            offsets.append(len(out))
            out += f"{i} 0 obj\n".encode() + body + b"\nendobj\n"
        xref = len(out)
        out += f"xref\n0 {len(self.objects) + 1}\n".encode()
        out += b"0000000000 65535 f \n"
        for off in offsets:
            out += f"{off:010d} 00000 n \n".encode()
        out += (f"trailer\n<< /Size {len(self.objects) + 1} "
                f"/Root {root_id} 0 R >>\nstartxref\n{xref}\n%%EOF\n").encode()
        return bytes(out)


class CjkFont:
    """中文 CID 字体：逐字分配 code，生成 ToUnicode bfchar。"""

    def __init__(self, pdf):
        self.pdf = pdf
        self.codes = {}

    def code(self, ch: str) -> int:
        if ch not in self.codes:
            self.codes[ch] = len(self.codes) + 1
        return self.codes[ch]

    def hex_text(self, text: str) -> str:
        return "".join(f"{self.code(ch):04X}" for ch in text)

    def finish(self) -> int:
        items = sorted(self.codes.items(), key=lambda kv: kv[1])
        chunks = []
        for i in range(0, len(items), 100):
            part = items[i:i + 100]
            lines = "\n".join(
                f"<{code:04X}> <{ord(ch):04X}>" for ch, code in part)
            chunks.append(f"{len(part)} beginbfchar\n{lines}\nendbfchar")
        cmap = ("/CIDInit /ProcSet findresource begin\n12 dict begin\n"
                "begincmap\n1 begincodespacerange\n<0000> <FFFF>\n"
                "endcodespacerange\n" + "\n".join(chunks) +
                "\nendcmap\nend\nend").encode()
        cmap_id = self.pdf.stream("", cmap)
        descendant = self.pdf.add(
            b"<< /Type /Font /Subtype /CIDFontType2 /BaseFont /FakeCJK "
            b"/CIDSystemInfo << /Registry (Adobe) /Ordering (Identity) "
            b"/Supplement 0 >> /DW 1000 >>")
        return self.pdf.add(
            f"<< /Type /Font /Subtype /Type0 /BaseFont /FakeCJK "
            f"/Encoding /Identity-H /DescendantFonts [{descendant} 0 R] "
            f"/ToUnicode {cmap_id} 0 R >>".encode())


def page_content(lines):
    """lines: [(font, size, x, y, pdf_text_op)] -> 内容流 bytes。"""
    parts = []
    for font, size, x, y, op in lines:
        parts.append(f"BT /{font} {size} Tf {x} {y} Td {op} ET")
    return "\n".join(parts).encode()


def build(pages_lines, cjk, pdf, extra_resources=""):
    """先用 cjk.hex_text 组内容（登记 code），再调本函数 finish 字体。"""
    font_cjk = cjk.finish()
    font_en = pdf.add(b"<< /Type /Font /Subtype /Type1 "
                      b"/BaseFont /Helvetica /Encoding /WinAnsiEncoding >>")
    resources = (f"<< /Font << /FC {font_cjk} 0 R /FE {font_en} 0 R >> "
                 f"{extra_resources} >>")
    page_ids = []
    for content in pages_lines:
        cid = pdf.stream("", content)
        pid = pdf.add(
            f"<< /Type /Page /Parent PAGES 0 R /MediaBox [0 0 595 842] "
            f"/Resources {resources} /Contents {cid} 0 R >>".encode())
        page_ids.append(pid)
    kids = " ".join(f"{p} 0 R" for p in page_ids)
    pages_id = pdf.add(f"<< /Type /Pages /Kids [{kids}] "
                       f"/Count {len(page_ids)} >>".encode())
    for pid in page_ids:  # 回填 Parent 占位，xref 在 render 时重算
        pdf.objects[pid - 1] = pdf.objects[pid - 1].replace(
            b"PAGES", str(pages_id).encode())
    catalog = pdf.add(f"<< /Type /Catalog /Pages {pages_id} 0 R >>".encode())
    return pdf.render(catalog)


def tj_cjk(cjk, text):
    return f"<{cjk.hex_text(text)}> Tj"


def chinese_sheet():
    pdf = Pdf()
    cjk = CjkFont(pdf)
    lines = [
        ("FC", 22, 200, 780, tj_cjk(cjk, "奇异恩典（G原调）")),
        ("FE", 12, 72, 745, "(G        C        D        G) Tj"),
        ("FE", 12, 72, 725, "(5 3 2 1 - 5 -) Tj"),
        ("FC", 14, 72, 695, tj_cjk(cjk, "【主歌】")),
        ("FC", 16, 72, 665, tj_cjk(cjk, "奇异恩典何等甘甜")),
        ("FC", 16, 72, 635, tj_cjk(cjk, "我罪已得赦免")),
        ("FC", 16, 72, 605, tj_cjk(cjk, "前我失丧今被寻回")),
        ("FC", 16, 72, 575, tj_cjk(cjk, "瞎眼今得看见")),
        ("FC", 14, 72, 530, tj_cjk(cjk, "【副歌】")),
        ("FC", 16, 72, 500, tj_cjk(cjk, "哈利路亚赞美祢")),
        ("FC", 16, 72, 470, tj_cjk(cjk, "哈利路亚歌唱祢")),
        ("FC", 10, 280, 40, tj_cjk(cjk, "第 1 页")),
    ]
    return build([page_content(lines)], cjk, pdf)


def english_chord_sheet():
    pdf = Pdf()
    cjk = CjkFont(pdf)
    # TJ 数组带字距调整：大负值（词距）与小负值（字距）各一处
    lines = [
        ("FE", 22, 180, 780, "(Amazing Grace) Tj"),
        ("FE", 12, 72, 745, "(G        C        D) Tj"),
        ("FE", 14, 72, 710, "(Verse 1) Tj"),
        ("FE", 16, 72, 680, "[(Amazing) -260 (grace) -40 (how sweet)] TJ"),
        ("FE", 16, 72, 650, "(That saved a wretch like me) Tj"),
        ("FE", 16, 72, 620, "(I once was lost but now am found) Tj"),
        ("FE", 16, 72, 590, "(Was blind but now I see) Tj"),
        ("FE", 14, 72, 545, "(Chorus) Tj"),
        ("FE", 16, 72, 515, "(Praise God praise God) Tj"),
        ("FE", 10, 72, 40, "(Public domain hymn - page 1) Tj"),
    ]
    return build([page_content(lines)], cjk, pdf)


def mixed_bilingual():
    pdf = Pdf()
    cjk = CjkFont(pdf)
    # 一行中文拆两个 Tj 字形串（常见于子集字体分段输出），中间无 Td
    split = (f"<{cjk.hex_text('奇异恩典')}> Tj "
             f"<{cjk.hex_text('何等甘甜')}> Tj")
    lines = [
        ("FC", 22, 170, 780, tj_cjk(cjk, "奇异恩典 Amazing Grace")),
        ("FC", 14, 72, 730, tj_cjk(cjk, "【主歌】")),
        ("FC", 16, 72, 700, split),
        ("FE", 14, 72, 672, "(Amazing grace how sweet the sound) Tj"),
        ("FC", 16, 72, 640, tj_cjk(cjk, "我罪已得赦免")),
        ("FE", 14, 72, 612, "(That saved a wretch like me) Tj"),
        ("FC", 14, 72, 565, tj_cjk(cjk, "【副歌】")),
        ("FC", 16, 72, 535, tj_cjk(cjk, "哈利路亚赞美祢")),
        ("FE", 14, 72, 507, "(Hallelujah praise You Lord) Tj"),
    ]
    return build([page_content(lines)], cjk, pdf)


def multipage_sheet():
    pdf = Pdf()
    cjk = CjkFont(pdf)
    p1 = page_content([
        ("FC", 22, 200, 780, tj_cjk(cjk, "奇异恩典（G原调）")),
        ("FC", 14, 72, 730, tj_cjk(cjk, "【主歌】")),
        ("FC", 16, 72, 700, tj_cjk(cjk, "奇异恩典何等甘甜")),
        ("FC", 16, 72, 670, tj_cjk(cjk, "我罪已得赦免")),
    ])
    # 第 2 页：页脚先写入内容流（版面在底部）——提取顺序与视觉顺序差异样本
    p2 = page_content([
        ("FC", 10, 280, 40, tj_cjk(cjk, "第 2 页")),
        ("FC", 14, 72, 730, tj_cjk(cjk, "【副歌】")),
        ("FC", 16, 72, 700, tj_cjk(cjk, "哈利路亚赞美祢")),
        ("FC", 16, 72, 670, tj_cjk(cjk, "哈利路亚歌唱祢")),
    ])
    return build([p1, p2], cjk, pdf)


def scanned_image_only():
    pdf = Pdf()
    cjk = CjkFont(pdf)
    img = bytes([200] * (8 * 8))
    img_id = pdf.stream("/Type /XObject /Subtype /Image /Width 8 /Height 8 "
                        "/ColorSpace /DeviceGray /BitsPerComponent 8",
                        img, compress=False)
    content = b"q 400 0 0 500 90 170 cm /Im1 Do Q"
    return build([content], cjk, pdf,
                 extra_resources=f"/XObject << /Im1 {img_id} 0 R >>")


if __name__ == "__main__":
    for name, fn in [("chinese_sheet.pdf", chinese_sheet),
                     ("english_chord_sheet.pdf", english_chord_sheet),
                     ("mixed_bilingual.pdf", mixed_bilingual),
                     ("multipage_sheet.pdf", multipage_sheet),
                     ("scanned_image_only.pdf", scanned_image_only)]:
        data = fn()
        (OUT / name).write_bytes(data)
        print(name, len(data))
