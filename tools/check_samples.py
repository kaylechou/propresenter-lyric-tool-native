#!/usr/bin/env python3
"""样件补充几何核查（tools/verify_pro.py 之外，不改其断言）。

逐 cue 打印装饰元素视觉框（旋转后 AABB）、文本字号与拼音音节，
供 samples/验证清单.md 记录：防溢出两档的括号位置、歌名页跟随/不跟随
的左右距、双直线各页长度是否统一、拼音带调/不带调差异。
用法：python3 tools/check_samples.py samples/*.pro
"""
import sys, os, math, re
sys.path.insert(0, os.path.join(os.path.dirname(__file__),
    "../../hidden_files/pro21/protos_py"))
import presentation_pb2

DECO = {"Upper Line", "Line", "Top Corner Line", "Left Corner Line",
        "Right Corner Line", "Bottom Corner Line", "Frame"}


def aabb(g):
    x, y = g.bounds.origin.x, g.bounds.origin.y
    w, h = g.bounds.size.width, g.bounds.size.height
    cx, cy = x + w / 2, y + h / 2
    rad = math.radians(g.rotation if g.HasField("rotation") else 0.0)
    aw = abs(w * math.cos(rad)) + abs(h * math.sin(rad))
    ah = abs(w * math.sin(rad)) + abs(h * math.cos(rad))
    return cx - aw / 2, cy - ah / 2, cx + aw / 2, cy + ah / 2


def rtf_text(rtf):
    """粗抽 RTF 可见文本（\\uN? 与 ASCII），够核拼音/歌词。"""
    s = rtf.decode("ascii", "ignore")
    s = s.split("\\cb3 ", 1)[-1]
    out, i = [], 0
    while i < len(s):
        if s.startswith("\\u", i):
            m = re.match(r"\\u(-?\d+)\s?\??", s[i:])
            if m:
                n = int(m.group(1))
                out.append(chr(n + 65536 if n < 0 else n))
                i += m.end()
                continue
        if s[i] == "\\":
            m = re.match(r"\\[a-zA-Z]+-?\d*\s?", s[i:])
            i += m.end() if m else 1
            continue
        if s[i] not in "{}":
            out.append(s[i])
        i += 1
    return "".join(out).strip()


for path in sys.argv[1:]:
    data = open(path, "rb").read()
    p = presentation_pb2.Presentation()
    p.ParseFromString(data)
    print(f"== {os.path.basename(path)} name={p.name} cues={len(p.cues)} "
          f"bytes={len(data)} roundtrip={p.SerializeToString() == data}")
    for ci, cue in enumerate(p.cues):
        sl = cue.actions[0].slide.presentation.base_slide
        W, H = sl.size.width, sl.size.height
        deco, zh, pin, en = [], [], [], []
        out_of_canvas = []
        for el in sl.elements:
            g = el.element
            x0, y0, x1, y1 = aabb(g)
            if x0 < -1 or y0 < -1 or x1 > W + 1 or y1 > H + 1:
                out_of_canvas.append(g.name)
            if g.name in DECO:
                deco.append(f"{g.name}[x{x0:.0f}..{x1:.0f} y{y0:.0f}..{y1:.0f} "
                            f"长{x1-x0:.0f} 厚{y1-y0:.1f}]"
                            if x1 - x0 >= y1 - y0 else
                            f"{g.name}[x{x0:.0f}..{x1:.0f} y{y0:.0f}..{y1:.0f} "
                            f"长{y1-y0:.0f} 厚{x1-x0:.1f}]")
            elif g.name == "Lyrics":
                zh.append(f"{rtf_text(g.text.rtf_data)}@{g.text.attributes.font.size:.0f}")
            elif g.name == "Pinyin":
                pin.append(rtf_text(g.text.rtf_data))
            elif g.name == "English":
                en.append(rtf_text(g.text.rtf_data))
        print(f" cue{ci} {'歌名页' if ci == 0 else ''} 画布{W:.0f}x{H:.0f} "
              f"出画布={out_of_canvas or '无'}")
        print(f"   装饰: {' '.join(deco) or '无'}")
        print(f"   中文: {' / '.join(zh)}")
        if pin:
            print(f"   拼音: {' '.join(pin)}")
        if en:
            print(f"   英文: {' / '.join(en)}")
