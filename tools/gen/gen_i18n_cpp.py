#!/usr/bin/env python3
# 把 extract.js 实读解析的 Electron UI_STRINGS(845) + menu.js 未收 39 条
# 生成 C++ 条目并插入 core/src/i18n.cpp 的 entries 表尾（原子写）。
# UI 条目 key 用 Electron 原 key；菜单条目加 menu. 前缀，zh-TW 用 zh-CN 值
# （Electron menu.js 无繁体）。themeSuffix 的 zh 两格空串按原样保留。
# 用法：node tools/gen/extract_i18n_strings.js && \
#       python3 tools/gen/gen_i18n_cpp.py（在 qt-native 目录下）
# 注意：一次性插入（assert 生成段标记不在 i18n.cpp 内）；文案已入表后
# 重跑会按设计报错，Electron 文案变更时须先移除 i18n.cpp 生成段再重跑，
# 或改走 i18n_extra_data.inc 增量（gen_i18n_dynamic.js）。
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
QT = os.path.dirname(os.path.dirname(HERE))
I18N_CPP = os.path.join(QT, "core/src/i18n.cpp")
MARKER = "      // ==== Electron 全量文案（脚本生成，勿手改此段）===="

# 已覆盖的菜单 7 条（menu.file/lyrics/edit/view/language/help +
# button.checkUpdate），其余 39 条本次补入。
MENU_COVERED = {"file", "edit", "lyrics", "view", "language", "help",
                "checkUpdate"}

# UI_STRINGS 按 Electron 源顺序分段标注所属模块（下标区间，含起不含止）。
SECTIONS = [
    (0, "9 模块名（mod*）"),
    (9, "导入歌词（粘贴/歌谱/搜索/预设/清空/OCR 引擎）"),
    (48, "校对歌词（过滤分组/智能整理/简繁）"),
    (60, "拆页"),
    (69, "字体/段落/歌名页"),
    (107, "样式（主题/模板）"),
    (109, "翻译·拼音"),
    (121, "歌库保存/导出/使用说明"),
    (145, "段落样式/主题应用"),
    (168, "分页预览（演示/逐页编辑/AI 匹配/分类树）"),
    (216, "设置（界面语言）"),
    (217, "样式（导入主题）"),
    (231, "样式（tq17 布局编辑）"),
    (294, "对话框/歌库"),
    (314, "歌库（共享歌库/同步/扩展 ss*）"),
    (463, "导入搜索/网络（nettest/wm/tier2/mx）"),
    (580, "样式（tq17 主题名）"),
    (618, "状态栏（lively*）"),
    (655, "导入搜索（推荐/比对 csRec/csp）"),
    (710, "下一段（nx*）"),
    (737, "反馈/日志（fb/fbk/log/toast）"),
    (818, "字体警告（fw*）"),
    (824, "分页预览背景（pvBg*）"),
]


def cpp_str(s):
    out = []
    for ch in s:
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\r":
            out.append("\\r")
        elif ch == "\t":
            out.append("\\t")
        elif ord(ch) < 0x20:
            out.append("\\x%02x" % ord(ch))
        else:
            out.append(ch)
    return '"' + "".join(out) + '"'


def entry(key, texts):
    return "      {%s, {%s}}," % (
        cpp_str(key), ", ".join(cpp_str(t) for t in texts))


def main():
    with open(os.path.join(HERE, "strings.json"), encoding="utf-8") as f:
        data = json.load(f)
    ui, menu = data["ui"], data["menu"]
    assert len(ui) == 845, len(ui)
    assert len(menu) == 46, len(menu)
    langs = ["zh-CN", "zh-TW", "en", "ja", "ko"]
    empties = [(k, l) for k, v in ui.items() for l in langs if not v[l]]
    assert empties == [("themeSuffix", "zh-CN"),
                       ("themeSuffix", "zh-TW")], empties

    lines = [MARKER,
             "      // 来源：files/desktop-lyric-tool/app/index.html UI_STRINGS"
             "（845 条，key 为 Electron 原 key）",
             "      // 与 app/menu.js T 表未收 39 条（menu. 前缀）。"
             "由 tools/gen/",
             "      // extract_i18n_strings.js 实读解析 + gen_i18n_cpp.py 生成；"
             "Electron 更新文案后重跑两脚本。",
             "      // themeSuffix 的 zh-CN/zh-TW 空串为 Electron 原样"
             "（中文主题名不加后缀），",
             "      // uiText 对其按 Electron uiT 回退 en，"
             "missingUiTexts 不计这两格。"]
    section_at = dict(SECTIONS)
    for i, (key, v) in enumerate(ui.items()):
        if i in section_at:
            lines.append("      // -- %s --" % section_at[i])
        lines.append(entry(key, [v[l] for l in langs]))

    menu_new = [k for k in menu if k not in MENU_COVERED]
    assert len(menu_new) == 39, menu_new
    lines.append("      // -- 原生菜单未收 39 条（menu.js T 表；"
                 "Electron 无 zh-TW，繁体格用 zh-CN 值）--")
    for k in menu_new:
        v = menu[k]
        assert all(v[l] for l in ("zh", "en", "ja", "ko")), k
        lines.append(entry("menu." + k,
                           [v["zh"], v["zh"], v["en"], v["ja"], v["ko"]]))
    block = "\n".join(lines) + "\n"

    with open(I18N_CPP, encoding="utf-8") as f:
        src = f.read()
    assert MARKER not in src, "already generated"
    anchor = "  };\n  return entries;"
    assert src.count(anchor) == 1
    src = src.replace(anchor, block + anchor)
    tmp = I18N_CPP + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        f.write(src)
    os.rename(tmp, I18N_CPP)
    print("inserted ui=845 menu=%d total_new=%d" % (len(menu_new),
                                                    845 + len(menu_new)))


if __name__ == "__main__":
    main()
