#!/usr/bin/env python3
"""从 Electron 版 index.html 实抽 34 个主题样式，生成 core/src/theme_data.inc。

来源（只读，不手抄）：
  ../../files/desktop-lyric-tool/app/index.html
  - var THEME_STYLES = [ ... ];        （24 个命名主题 + 10 个 gen-* 通用主题）
  - function themeShadowStd()          （标准阴影）
  - var THEME_PS_MAP = { ... };        （PostScript 名）
  - var THEME_FAMILY_MAP = { ... };    （字体族名覆盖，如 npcc）
用法：python3 tools/gen_theme_data.py
生成后 theme.cpp 以静态数组形式 include 该 .inc；改主题先改 index.html 再重跑本脚本。
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
INDEX_HTML = os.path.join(HERE, "..", "..", "files", "desktop-lyric-tool",
                          "app", "index.html")
OUT = os.path.join(HERE, "..", "core", "src", "theme_data.inc")

ALIGN = {"left": "TextAlign::Left", "right": "TextAlign::Right",
         "center": "TextAlign::Center"}


def cpp_str(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def cpp_num(v):
    v = float(v)
    return repr(v) if v != int(v) else f"{v:.1f}"


def parse_kv_map(src, var_name):
    m = re.search(r"var " + var_name + r" = \{([^}]*)\};", src)
    if not m:
        sys.exit(f"找不到 {var_name}")
    return dict(re.findall(r'(\w+):\s*"([^"]*)"', m.group(1)))


def parse_shadow(text, std_shadow):
    text = text.strip()
    if text == "themeShadowStd()":
        return std_shadow
    m = re.fullmatch(r"\{\s*angle:\s*([\d.]+),\s*offset:\s*([\d.]+),\s*"
                     r"radius:\s*([\d.]+),\s*opacity:\s*([\d.]+),\s*"
                     r'color:\s*"([^"]*)"\s*\}', text)
    if not m:
        sys.exit(f"阴影解析失败: {text}")
    return {"angle": m.group(1), "offset": m.group(2), "radius": m.group(3),
            "opacity": m.group(4), "color": m.group(5)}


def main():
    src = open(INDEX_HTML, encoding="utf-8").read()

    m = re.search(r"function themeShadowStd\(\) \{ return \{ angle: ([\d.]+), "
                  r"offset: ([\d.]+), radius: ([\d.]+), opacity: ([\d.]+), "
                  r'color: "([^"]*)" \};\}', src)
    if not m:
        sys.exit("找不到 themeShadowStd")
    std_shadow = {"angle": m.group(1), "offset": m.group(2),
                  "radius": m.group(3), "opacity": m.group(4),
                  "color": m.group(5)}

    ps_map = parse_kv_map(src, "THEME_PS_MAP")
    family_map = parse_kv_map(src, "THEME_FAMILY_MAP")

    m = re.search(r"var THEME_STYLES = \[(.*?)\n\];", src, re.S)
    if not m:
        sys.exit("找不到 THEME_STYLES")
    block = m.group(1)
    first_line = src[:m.start()].count("\n") + 1

    entry_re = re.compile(
        r'\{ id: "([^"]*)", name: "([^"]*)", src: "([^"]*)", '
        r'fontName: "([^"]*)", size: ([\d.]+), color: "([^"]*)", '
        r'bold: (true|false), italic: (true|false), align: "([^"]*)", '
        r'lh: ([\d.]+), strokeW: ([\d.]+), strokeColor: "([^"]*)", '
        r'shadow: (themeShadowStd\(\)|\{[^}]*\}) \}')
    themes = []
    for line in block.splitlines():
        line = line.strip().rstrip(",")
        if not line:
            continue
        em = entry_re.fullmatch(line)
        if not em:
            sys.exit(f"主题行解析失败: {line}")
        (tid, name, tsrc, font, size, color, bold, italic, align, lh,
         stroke_w, stroke_color, shadow) = em.groups()
        if align not in ALIGN:
            sys.exit(f"{tid}: 未知 align {align}")
        family = family_map.get(tid, font)
        themes.append({
            "id": tid, "name": name, "src": tsrc, "fontName": font,
            "fontFamily": family, "psName": ps_map.get(tid, family),
            "size": size, "color": color, "bold": bold, "italic": italic,
            "align": align, "lh": lh, "strokeW": stroke_w,
            "strokeColor": stroke_color,
            "shadow": parse_shadow(shadow, std_shadow),
        })

    ids = [t["id"] for t in themes]
    gen = [i for i in ids if i.startswith("gen-")]
    assert len(themes) == 34, f"主题数应为 34，实抽 {len(themes)}"
    assert len(gen) == 10, f"gen-* 应为 10，实抽 {len(gen)}"
    assert len(set(ids)) == 34, "主题 id 有重复"
    unknown_ps = set(ps_map) - set(ids)
    assert not unknown_ps, f"THEME_PS_MAP 有未知 id: {unknown_ps}"

    lines = [
        "// 由 tools/gen_theme_data.py 从 Electron 版 index.html 实抽生成，勿手改。",
        "// 重跑：python3 tools/gen_theme_data.py（在 qt-native 目录下）",
        f"// 来源：files/desktop-lyric-tool/app/index.html var THEME_STYLES"
        f"（约 L{first_line} 起，34 个 = 24 命名 + 10 gen-*）",
        "//       + THEME_PS_MAP（PostScript 名）+ THEME_FAMILY_MAP（字体族覆盖）",
        "//       + themeShadowStd()（标准阴影 angle315/offset5/radius5/opacity0.75/#000000）。",
        "// 字段顺序与 lyriccore::ThemeStyle 一致：id/name/src/fontName/fontFamily/psName/",
        "// size/colorHex/bold/italic/align/lineHeight/strokeWidth/strokeColorHex/shadow/hasShadow。",
    ]
    for t in themes:
        sh = t["shadow"]
        lines.append(
            "{%s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, "
            "{%s, %s, %s, %s, %s}, true}," % (
                cpp_str(t["id"]), cpp_str(t["name"]), cpp_str(t["src"]),
                cpp_str(t["fontName"]), cpp_str(t["fontFamily"]),
                cpp_str(t["psName"]), cpp_num(t["size"]), cpp_str(t["color"]),
                t["bold"], t["italic"], ALIGN[t["align"]], cpp_num(t["lh"]),
                cpp_num(t["strokeW"]), cpp_str(t["strokeColor"]),
                cpp_num(sh["angle"]), cpp_num(sh["offset"]),
                cpp_num(sh["radius"]), cpp_num(sh["opacity"]),
                cpp_str(sh["color"])))
    with open(OUT, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print(f"wrote {OUT}: {len(themes)} themes "
          f"({len(themes) - len(gen)} named + {len(gen)} gen-*), "
          f"ps_map {len(ps_map)} entries")


if __name__ == "__main__":
    main()
