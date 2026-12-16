#!/usr/bin/env python3
"""Extract Electron WM_ST_PAIRS into core/src/s2t_table.inc.

Source (in-repo Electron app, read-only):
  ../files/desktop-lyric-tool/app/index.html
  var WM_ST_PAIRS = [...]  (L5417 at the 2026-12-16 baseline; located by
  regex, not line number, so baseline drift in line numbers is harmless)

Build logic mirrors Electron index.html L5419-5421 exactly:
  WM_ST_PAIRS.forEach(p => {
    if (p.length === 2 && p[0] !== p[1]) {
      WM_S2T_MAP[p[0]] = p[1]; WM_T2S_MAP[p[1]] = p[0];
    }
  });
i.e. only 2-char pairs with differing chars enter the tables, later writes
overwrite earlier values but keep first-insertion order (JS object key
order == Python dict order here). Emits kS2tPairs (simp->trad) and
kT2sPairs (trad->simp), consumed by core/src/library_ops.cpp.

Note: tools/gen_s2t_table.py is a different chain (it emits
opencc_data.inc from s2t-phrases.js + vendor/opencc-full.js); this script
is the WM_ST_PAIRS chain for s2t_table.inc. Do not confuse the two.

Usage: python3 tools/gen_wm_st_pairs.py   (from qt-native/)
Re-run after Electron updates WM_ST_PAIRS; do not hand-edit the .inc.
"""
import json
import os
import pathlib
import re
import sys

QT = pathlib.Path(__file__).resolve().parent.parent
INDEX_HTML = QT.parent / "files" / "desktop-lyric-tool" / "app" / "index.html"
OUT = QT / "core" / "src" / "s2t_table.inc"


def main():
    html = INDEX_HTML.read_text(encoding="utf-8")
    m = re.search(r"var WM_ST_PAIRS = (\[.*?\]);", html, re.S)
    if not m:
        sys.exit("WM_ST_PAIRS not found in Electron index.html")
    pairs = json.loads(m.group(1))
    s2t, t2s = {}, {}
    for p in pairs:
        if len(p) == 2 and p[0] != p[1]:
            s2t[p[0]] = p[1]
            t2s[p[1]] = p[0]
    if not s2t or not t2s:
        sys.exit("WM_ST_PAIRS produced empty table")
    lines = [
        "// 由 tools/gen_wm_st_pairs.py 提取自 Electron index.html WM_ST_PAIRS，勿手改。",
        "// 建表逻辑同源（index.html L5419）：仅二字且两字不同入表，后写覆盖先写。",
        "// 重跑：python3 tools/gen_wm_st_pairs.py（在 qt-native 目录下）",
        "static const std::pair<const char*, const char*> kS2tPairs[] = {",
    ]
    lines += [f'    {{"{k}", "{v}"}},' for k, v in s2t.items()]
    lines.append("};")
    lines.append(
        "static const std::pair<const char*, const char*> kT2sPairs[] = {")
    lines += [f'    {{"{k}", "{v}"}},' for k, v in t2s.items()]
    lines.append("};")
    tmp = str(OUT) + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    os.rename(tmp, OUT)
    print(f"wrote {OUT}: raw pairs {len(pairs)}, "
          f"kS2tPairs {len(s2t)}, kT2sPairs {len(t2s)}")


if __name__ == "__main__":
    main()
