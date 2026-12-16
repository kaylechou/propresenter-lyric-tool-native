#!/usr/bin/env python3
"""用 21.4.2 恢复 schema 回验 core 生成的 .pro。

默认检查（对任何 core 导出的 .pro 都成立）：
  parse->serialize 逐字节一致；元素视觉框（按 rotation 旋转后的 AABB，
  横线/竖线未旋转 bounds 可伸出画布）在画布内；文本元素 info=3、
  scale_behavior=1、RTF 三坑；装饰元素 info=1、不写 scale_behavior、
  path/fill/stroke/shadow/feather 齐全且排在文本之前；转场/媒体若存在
  必须只在歌名页且字段与样件预设表一致；拼音/英文元素样式对齐对照版。
--expect-full 额外要求四项齐全（转场+媒体+四角装饰+英文+拼音），
用于 tests/pro_sample.cpp 生成的 sample.pro。
"""
import sys, os, math
sys.path.insert(0, os.path.join(os.path.dirname(__file__),
    "../../hidden_files/pro21/protos_py"))
import presentation_pb2

args = [a for a in sys.argv[1:] if not a.startswith("--")]
expect_full = "--expect-full" in sys.argv
data = open(args[0] if args else "sample.pro", "rb").read()
p = presentation_pb2.Presentation(); p.ParseFromString(data)
assert p.SerializeToString() == data, "parse->serialize 不一致"
assert p.name, "歌名为空"
assert len(p.cues) >= 2, "cue 太少"
groups = [g.group.name for g in p.cue_groups]
assert "歌名" in groups, groups

# 转场预设表（PRO_EXPORT_GAPS.md §1.2 样件实测）
TRANSITIONS = {
    "Door": ("Objects", "DAA798F1-359A-46C3-AEC6-5C3DFE93635A",
             "22868f2c-49dd-4624-a216-7d3bb65d3467"),
    "Amoeba": ("Wipes", "B5E9AD29-DCEC-4AD2-A78D-3C49A101E1D2",
               "604643e7-3577-495b-a5df-fa5e9c5cfcb6"),
    "Kaleidoscope Wipe": ("Objects", "5717B340-8ED9-457C-A6EE-74A8D2679E43",
                          "40b3794b-8666-40f0-b027-535e164a4c8f"),
    "Fly In": ("Movements", "ADF02083-C3B8-4A47-BC9A-BA57A887C404",
               "28d08e74-5e4c-4ef6-a039-a28d5e928ba8"),
}
DECO_NAMES = {"Upper Line", "Line", "Top Corner Line", "Left Corner Line",
              "Right Corner Line", "Bottom Corner Line", "Frame"}

def rotated_aabb(g):
    """bounds 是未旋转框、rotation 绕中心转；返回视觉 AABB (x0,y0,x1,y1)。"""
    x, y = g.bounds.origin.x, g.bounds.origin.y
    w, h = g.bounds.size.width, g.bounds.size.height
    cx, cy = x + w / 2, y + h / 2
    rad = math.radians(g.rotation if g.HasField("rotation") else 0.0)
    aw = abs(w * math.cos(rad)) + abs(h * math.sin(rad))
    ah = abs(w * math.sin(rad)) + abs(h * math.cos(rad))
    return cx - aw / 2, cy - ah / 2, cx + aw / 2, cy + ah / 2

def approx(a, b, tol=0.01):
    return abs(a - b) <= tol

def check_color(c, rgb, what):
    assert approx(c.red, rgb[0]) and approx(c.green, rgb[1]) and \
        approx(c.blue, rgb[2]), f"{what} 颜色不对: {c}"

seen = {"transition": None, "media": None, "corners": 0,
        "english": 0, "pinyin": 0, "decoration": set()}
for ci, cue in enumerate(p.cues):
    is_title = (ci == 0)
    slide_actions = [a for a in cue.actions if a.type == 11]
    media_actions = [a for a in cue.actions if a.type == 2]
    assert len(slide_actions) == 1, f"cue{ci} slide action 数不对"
    assert cue.actions[0].type == 11, f"cue{ci} slide action 必须在前"
    pres_slide = slide_actions[0].slide.presentation
    sl = pres_slide.base_slide
    W, H = sl.size.width, sl.size.height
    assert W > 0 and H > 0
    s = H / 720.0

    # --- 转场：只在歌名页，预设身份与样件表一致 ---
    if pres_slide.HasField("transition"):
        assert is_title, f"cue{ci} 歌词页不应有转场"
        tr = pres_slide.transition
        eff = tr.effect
        assert eff.name in TRANSITIONS, f"未知转场 {eff.name}"
        cat, render_id, fav = TRANSITIONS[eff.name]
        assert eff.category == cat and eff.render_id == render_id, eff.name
        assert eff.behavior_description == eff.name
        assert eff.enabled and eff.uuid.string
        assert tr.favorite_uuid.string == fav, eff.name
        assert tr.duration > 0
        if eff.name == "Amoeba":
            assert len(eff.variables) == 1
            v = eff.variables[0]
            assert v.name == "Scale" and v.WhichOneof("Type") == "float"
            f = v.float
            assert (f.value, f.default_value, f.min, f.max) == (40.0, 40.0, 10.0, 100.0)
        elif eff.name == "Fly In":
            assert len(eff.variables) == 1
            v = eff.variables[0]
            assert v.name == "Direction" and v.WhichOneof("Type") == "direction"
            d = v.direction
            assert (d.direction, d.default_direction, d.available_directions) == (16, 2, 511)
        else:
            assert len(eff.variables) == 0, eff.name
        seen["transition"] = eff.name

    # --- 媒体：只在歌名页、slide 之后，label 在 slide action 上 ---
    if media_actions:
        assert is_title, f"cue{ci} 歌词页不应挂媒体"
        assert len(media_actions) == 1 and cue.actions[1].type == 2
        ma = media_actions[0]
        assert slide_actions[0].HasField("label"), "slide action 缺 label"
        assert slide_actions[0].label.text == ma.name, "label 与 media name 不一致"
        assert not ma.HasField("label"), "label 不应在 media action 上"
        mt = ma.media
        assert not mt.HasField("layer_type"), "layer_type 应不写（默认背景层）"
        kind = mt.WhichOneof("MediaType")
        assert kind in ("video", "audio"), f"MediaType oneof 缺失: {kind}"
        el = mt.element
        assert el.WhichOneof("TypeProperties") == kind
        for url in (el.url, getattr(el, kind).file.local_url):
            assert url.absolute_string, "url 缺 absolute_string"
            assert url.platform == 2, "url platform 应=2 WIN32"
            assert url.local.root == 10 and url.local.path, "url local 应 root=10"
        assert el.url.absolute_string == getattr(el, kind).file.local_url.absolute_string
        assert el.url.local.path == getattr(el, kind).file.local_url.local.path
        tp = getattr(el, kind).transport
        assert tp.play_rate == 1.0 and tp.should_fade_in and tp.should_fade_out
        assert tp.retrigger == 3 and tp.times_to_loop == 1
        assert tp.out_point == tp.end_point and tp.out_point > 0
        if kind == "video":
            assert tp.playback_behavior == 1, "视频应 LOOP"
            assert el.video.drawing.natural_size.width > 0
            assert el.video.video.frame_rate > 0
            assert el.video.video.thumbnail_position == -1.0
        else:
            assert not tp.HasField("playback_behavior"), "音频不写 playback_behavior"
            assert len(el.audio.audio.audio_channels) == 2
        seen["media"] = (kind, ma.name)
    else:
        assert not slide_actions[0].HasField("label"), \
            "无媒体时 slide action 不应有 label"

    # --- 元素：视觉框入画布、装饰在文本之前、样式断言 ---
    corner_names = []
    seen_text = False
    for el in sl.elements:
        g = el.element
        x0, y0, x1, y1 = rotated_aabb(g)
        assert x0 >= -1 and y0 >= -1, f"元素 {g.name} 视觉框出画布左上 {(x0, y0)}"
        assert x1 <= W + 1, f"元素 {g.name} 视觉框出画布右 {x1} > {W}"
        assert y1 <= H + 1, f"元素 {g.name} 视觉框出画布下 {y1} > {H}"
        if el.info == 1:  # 装饰
            assert not seen_text, "装饰必须放在文本之前"
            assert g.name in DECO_NAMES, f"未知装饰 {g.name}"
            seen["decoration"].add(g.name)
            if "Corner" in g.name:
                corner_names.append(g.name)
            for f in ("uuid", "bounds", "rotation", "opacity", "path",
                      "fill", "stroke", "shadow", "feather", "text"):
                assert g.HasField(f), f"装饰 {g.name} 缺 {f}"
            assert g.opacity == 1.0
            assert g.path.closed and len(g.path.points) == 4
            assert g.path.shape.type == 1
            assert not g.text.HasField("scale_behavior"), \
                f"装饰 {g.name} 不应写 scale_behavior"
            if g.name == "Upper Line":
                # 双直线随整首最长行统一变动（2026-12-16 规则），不再固定 900s；
                # 只断言视觉长合理且在画布宽内（统一性由 decoration 测试断言）
                assert 0 < x1 - x0 <= W + 1, (x1 - x0, W)
            if g.name == "Frame":
                assert approx(g.fill.color.alpha, 0.502, 0.001)
                assert not g.fill.HasField("enable"), "Frame fill enable 应不写"
                assert g.stroke.enable and approx(g.stroke.width, 10 * s)
        elif el.info == 3:  # 文本
            seen_text = True
            assert g.HasField("text"), f"文本 {g.name} 缺 text"
            t = g.text
            assert t.scale_behavior == 1, "scale_behavior 必须=1（展开以适应文本）"
            assert b"\\cb3 " in t.rtf_data, "RTF 缺 \\cb3 分隔空格"
            assert b"expandedcolortbl" in t.rtf_data, "RTF 缺扩展色表"
            a = t.attributes
            assert a.HasField("capitalization") and a.capitalization == 0, \
                f"{g.name} capitalization 必须显式 0"
            if g.name in ("Pinyin", "English"):
                assert a.font.name == "MicrosoftYaHei-Bold", a.font.name
                assert a.font.family == "Microsoft YaHei" and a.font.face == "Bold"
                assert a.font.bold, f"{g.name} bold 必须 true"
                assert t.shadow.HasField("enable") and not t.shadow.enable
                assert approx(a.stroke_width, 1.5 * s), a.stroke_width
                if g.name == "Pinyin":
                    seen["pinyin"] += 1
                    check_color(a.text_solid_fill, (1.0, 0.835, 0.31), "拼音")
                    check_color(a.stroke_color, (0.25, 0.16, 0), "拼音描边")
                else:
                    seen["english"] += 1
                    check_color(a.text_solid_fill, (0.68, 0.905, 1.0), "英文")
                    check_color(a.stroke_color, (0, 0.12, 0.25), "英文描边")
        else:
            raise AssertionError(f"元素 {g.name} info={el.info} 未预期")
    if corner_names:
        assert sorted(corner_names) == sorted(
            ["Top Corner Line", "Left Corner Line",
             "Right Corner Line", "Bottom Corner Line"]), corner_names
        seen["corners"] += 1

if expect_full:
    assert seen["transition"], "缺歌名页转场"
    assert seen["media"], "缺歌名页媒体 action"
    assert seen["corners"] == len(p.cues), "每页应有四角装饰"
    assert seen["english"] > 0, "缺英文元素"
    assert seen["pinyin"] > 0, "缺拼音元素"
print(f"VERIFY OK name={p.name} cues={len(p.cues)} groups={groups} bytes={len(data)} "
      f"transition={seen['transition']} media={seen['media']} "
      f"decoration={sorted(seen['decoration'])} english={seen['english']} "
      f"pinyin={seen['pinyin']}")
