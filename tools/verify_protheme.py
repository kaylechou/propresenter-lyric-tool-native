#!/usr/bin/env python3
"""用 21.4.2 恢复 schema 回验 core 生成的 .proTheme。

默认检查（对任何 core 导出的 .proTheme 都成立）：
  zip 为 STORED、含 "<主题名>/Theme" 与 "<主题名>/Assets/" 空目录；
  Theme 文档 parse->serialize 逐字节一致；15 张 slide 名与顺序照
  PROTHEME_SLIDE_NAMES；每 slide 单元素 info=3、scale_behavior=1
  （展开以适应文本）、vertical_alignment=1、框在画布内、RTF 三坑
  （扩展色表三项、\\cb3 分隔空格、paperw=框宽*20）；中性 slide 为
  Arial 44 白色居中无描边无阴影；歌词 slide 有元素级 stroke/shadow。
--expect-npcc-sample 额外断言 tests/test_style.cpp 样例的双层数值：
  基准层 npcc 原值（ProximaNova 35/白/右对齐/行距1.2/描边1黑/
  阴影 offset3 radius20 opacity1 #454545），生效层覆盖
  （48/红/左对齐/行距1.5/粗体，RTF \\fs96 \\ql \\sl360 \\cb3 Lyrics）。
用法：python3 tools/verify_protheme.py [sample.proTheme] [--expect-npcc-sample]
"""
import sys, os, zipfile
sys.path.insert(0, os.path.join(os.path.dirname(__file__),
    "../../hidden_files/pro21/protos_py"))
import template_pb2

args = [a for a in sys.argv[1:] if not a.startswith("--")]
expect_npcc = "--expect-npcc-sample" in sys.argv
path = args[0] if args else "sample.proTheme"

SLIDE_NAMES = ["Title", "Alternate Title", "Main Point", "List",
               "General Text", "Two Columns", "Media",
               "Media + General Text", "Scripture", "Quote", "Countdown",
               "Fullscreen Lyrics", "Lower Third Lyrics",
               "Lower Third Title", "Lower Third Scripture"]
LYRICS = {"Fullscreen Lyrics", "Lower Third Lyrics"}

z = zipfile.ZipFile(path)
infos = z.infolist()
names = [i.filename for i in infos]
assert len(names) == 2, names
theme_entry, assets_entry = names
assert theme_entry.endswith("/Theme"), theme_entry
theme_name = theme_entry[:-len("/Theme")]
assert assets_entry == theme_name + "/Assets/", assets_entry
for i in infos:
    assert i.compress_type == zipfile.ZIP_STORED, (i.filename, i.compress_type)
assert infos[1].external_attr == 0x10, hex(infos[1].external_attr)  # 目录位
assert z.read(assets_entry) == b"", "Assets/ 应为空目录"
data = z.read(theme_entry)

d = template_pb2.Template.Document()
d.ParseFromString(data)
assert d.SerializeToString() == data, "parse->serialize 不一致"
info = d.application_info
assert info.platform == 1 and info.application == 1, info
assert (info.platform_version.major_version,
        info.platform_version.minor_version) == (12, 3), info
assert (info.application_version.major_version,
        info.application_version.minor_version,
        info.application_version.build) == (7, 11, "111816149"), info
assert [s.name for s in d.slides] == SLIDE_NAMES, [s.name for s in d.slides]


def approx(a, b, tol=0.01):
    return abs(a - b) <= tol


def check_color(c, rgb, what):
    assert approx(c.red, rgb[0]) and approx(c.green, rgb[1]) and \
        approx(c.blue, rgb[2]), f"{what} 颜色不对: {c}"


for sl in d.slides:
    base = sl.base_slide
    W, H = base.size.width, base.size.height
    assert W > 0 and H > 0 and base.uuid.string
    assert len(base.elements) == 1, sl.name
    el = base.elements[0]
    assert el.info == 3, sl.name
    assert el.text_scroller.scroll_rate == 0.5 and \
        el.text_scroller.should_repeat, sl.name
    g = el.element
    x, y = g.bounds.origin.x, g.bounds.origin.y
    w, h = g.bounds.size.width, g.bounds.size.height
    assert 0 <= x and 0 <= y and x + w <= W + 1 and y + h <= H + 1, \
        (sl.name, x, y, w, h, W, H)
    assert g.opacity == 1.0
    t = g.text
    assert t.scale_behavior == 1, f"{sl.name} scale_behavior 必须=1"
    assert t.vertical_alignment == 1, sl.name
    assert t.is_superscript_standardized, sl.name
    rtf = t.rtf_data
    # RTF 三坑：扩展色表（末项背景透明）、\cb3 分隔空格、paperw=框宽*20
    assert b"expandedcolortbl" in rtf, sl.name
    assert b"\\c100000\\c100000\\c100000\\c0;" in rtf, sl.name
    assert b"\\cb3 " in rtf, sl.name
    assert ("\\paperw%d" % int(w * 20)).encode() in rtf, (sl.name, w)
    a = t.attributes
    assert not a.HasField("capitalization"), \
        f"{sl.name} capitalization 应省略（默认 NONE，写 1 会全大写）"
    assert len(a.custom_attributes) == 1, sl.name
    custom = a.custom_attributes[0]
    assert custom.range.start == 0 and custom.range.end > 0, sl.name
    assert custom.original_font.name and custom.original_font.size > 0
    if sl.name in LYRICS:
        assert g.HasField("stroke") and g.stroke.width > 0, sl.name
        assert g.HasField("shadow"), sl.name
        assert a.stroke_width == g.stroke.width, sl.name
    else:  # 中性默认 Arial 44 白色居中、无描边无阴影
        assert a.font.name == "Arial" and a.font.size == 44, sl.name
        assert a.paragraph_style.alignment == 2, sl.name
        check_color(a.text_solid_fill, (1, 1, 1), sl.name)
        assert not g.HasField("stroke") and not g.HasField("shadow"), sl.name
        assert ("\\cb3 " + sl.name).encode() in rtf, sl.name

if expect_npcc:
    assert theme_name == "NPCC Styles", theme_name
    for sl in d.slides:
        if sl.name not in LYRICS:
            continue
        g = sl.base_slide.elements[0].element
        t, a = g.text, g.text.attributes
        # 基准层 = npcc 主题原值
        assert a.font.name == "ProximaNova" and a.font.family == "ProximaNova"
        assert a.font.size == 35 and a.font.face == "Regular", a.font
        check_color(a.text_solid_fill, (1, 1, 1), "基准文字色")
        assert a.paragraph_style.alignment == 1, "基准应右对齐"
        assert approx(a.paragraph_style.line_height_multiple, 1.2)
        assert a.stroke_width == 1.0
        check_color(a.stroke_color, (0, 0, 0), "基准描边色")
        assert g.stroke.width == 1.0
        sh = g.shadow
        assert (sh.angle, sh.offset, sh.radius, sh.opacity) == \
            (315.0, 3.0, 20.0, 1.0), sh
        check_color(sh.color, (0x45 / 255,) * 3, "阴影色")
        # 生效层 = 覆盖值（48/红/左/1.5/粗体）
        custom = a.custom_attributes[0]
        assert (custom.range.start, custom.range.end) == (0, 6)  # "Lyrics"
        assert custom.original_font.size == 48
        assert custom.original_font.face == "Bold"
        rtf = t.rtf_data
        assert b"\\csgenericrgb\\c100000\\c0\\c0\\c100000;" in rtf  # 红字
        assert b"\\cb3 Lyrics" in rtf
        assert b"\\fs96" in rtf and b"\\ql" in rtf and b"\\sl360" in rtf
        assert b"\\b\\i0" in rtf
        assert b"\\paperw32400" in rtf  # 框宽 1620*20

print(f"VERIFY OK theme={theme_name} slides={len(d.slides)} "
      f"theme_bytes={len(data)} zip_bytes={os.path.getsize(path)} "
      f"entries={names} expect_npcc={expect_npcc}")
