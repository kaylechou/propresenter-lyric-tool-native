#include "lyriccore/pro_export.hpp"
#include "lyriccore/layout_const.hpp"
#include "lyriccore/char_format.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pinyin.hpp"
#include "lyriccore/utf8.hpp"
#include "lyriccore/extras040.hpp"
#include "lyriccore/theme.hpp"
#include "proto_wire.hpp"
#include "export_sanitize.hpp"
#include <algorithm>
#include <optional>
namespace lyriccore {
namespace {
// protobuf wire 写入子集见 proto_wire.hpp（与 protheme_export 共用）。
using namespace wire;

// ---- text elements -------------------------------------------------------
// Pinyin/English fixed style (对照版 §4.2): MicrosoftYaHei-Bold + bold,
// gold / light-blue with their own stroke colors, capitalization explicit 0
// (clear ALL_CAPS), Text shadow explicitly off. Chinese keeps opt font/color.
struct TextStyle {
  std::string fontName, fontFamily;  // face 由 bold/italic 派生
  bool bold = true;
  bool italic = false;
  double fontSize = 100;
  Rgb color{1, 1, 1};  // 纯色填充；有 gradient 时作 RTF 文字色
  std::optional<TextGradient> gradient;  // 双处写（元素级+逐段），见 textMsg
  Rgb strokeColor{0, 0, 0};
  double strokeW = 0;
  TextAlign align = TextAlign::Center;
  double lineHeight = 1.0;
  int capitalization = 0;  // Attributes 2, written explicitly (0 = NONE, 1 = ALL_CAPS)
  // 大小写模式 0无/1全大写/2全小写/3首字母大写（2026-12-31 P0）：
  // 只进 capitalization(1 时=1) + RTF \caps/文本变换，绝不写
  // Text.transform(字段10)——那是分行变换（2=每词一行/3=每字一行），
  // 写进去毁版式。样件 capitalization 只见 0/1，无小写/首字母枚举。
  int textTransform = 0;
  double kerning = 0;
  bool shadowOff = false;      // Text 4 shadow {7 enable=false}
  // 主题阴影（已按 s 缩放 offset/radius）：Text 4 与元素 11 各写一份
  // （照 Electron tq17TextElem 双写）；与 shadowOff 互斥，shadow 优先。
  std::optional<TextShadow> shadow;
  // 逐字格式 run（resolvedRuns 解析后，空 = 整行无逐字格式走旧路径；
  // 逐句整行同值在 exportPro 折叠进本结构体字段，不进此处）。
  // 有 gradient 时 run 颜色不进 RTF（渐变双处写不被逐字颜色覆盖，
  // 照对照版 keep_gradient 时 RTF 文字色用基准色/白色的口径），
  // 粗体/斜体/字号/字体仍逐 run 生效。
  std::vector<ResolvedRun> charRuns;
  double canvasScale = 1.0;
};
std::string stripSpaces(const std::string& v) {
  std::string o;
  for (char c : v) if (c != ' ') o += c;
  return o;
}
// Font {1 name（无空格）, 2 size, 4 italic（仅斜体时写）, 8 bold,
//       9 family, 10 face（由 bold/italic 派生）}
Bytes fontMsg(const std::string& name, const std::string& family, double size,
              bool bold, bool italic) {
  const char* face = bold && italic ? "Bold Italic"
                   : bold ? "Bold" : italic ? "Italic" : "Regular";
  Bytes font; strField(font, 1, name); dblField(font, 2, size);
  if (italic) varField(font, 4, 1);
  varField(font, 8, bold ? 1 : 0);
  strField(font, 9, family); strField(font, 10, face);
  return font;
}
// Shadow {2 angle, 3 offset, 4 radius, 5 color, 6 opacity, 7 enable}。
// 样件口径：Text.shadow 开时 enable=true 显式写（不写 = 关，参数在也
// 不生效）；元素级 shadow 不写 enable。关时由调用方写 {7 enable=false}。
Bytes shadowMsg(const TextShadow& sh, bool writeEnableTrue = false) {
  Bytes o; dblField(o, 2, sh.angle); dblField(o, 3, sh.offset);
  dblField(o, 4, sh.radius); lenField(o, 5, colorMsg(sh.color));
  dblField(o, 6, sh.opacity);
  if (writeEnableTrue) varField(o, 7, 1);
  return o;
}
// GradientFill {1 gradient}；Gradient {2 angle, 4 stops{1 color}}。
// 照真实样件：type/length/stretch_to_document_bounds 与 stops.position
// 均不写（默认 0），两色 stops 靠顺序区分。
Bytes gradientFillMsg(const TextGradient& gr) {
  Bytes gradient; dblField(gradient, 2, gr.angle);
  for (Rgb c : {gr.start, gr.end}) {
    Bytes stop; lenField(stop, 1, colorMsg(c));
    lenField(gradient, 4, stop);
  }
  Bytes fill; lenField(fill, 1, gradient); return fill;
}
// TextScroller（Slide.Element 9）：仅启用时调用。照样件默认值省略：
// direction=Left(0)/starts_off_screen=false/fade=0 不写，其余全写。
Bytes scrollerMsg(const TextScrollerSettings& sc) {
  Bytes o; varField(o, 1, 1); dblField(o, 2, sc.rate);
  varField(o, 3, sc.repeat ? 1 : 0); dblField(o, 4, sc.repeatDistance);
  if (sc.direction != ScrollDirection::Left)
    varField(o, 5, (uint64_t)sc.direction);
  if (sc.startsOffScreen) varField(o, 6, 1);
  if (sc.fadeLeft != 0) dblField(o, 7, sc.fadeLeft);
  if (sc.fadeRight != 0) dblField(o, 8, sc.fadeRight);
  return o;
}
// verticalAlignment / scaleBehavior: -1 = omit field (decoration empty text:
// scale_behavior must NOT be written; Line/Frame vertical alignment omitted
// in samples). Text elements: vertical=1 MIDDLE, scale=1 展开以适应文本.
Bytes textMsg(const TextStyle& st, const std::string& text, double boxW,
              int verticalAlignment, int scaleBehavior, bool superscriptStd) {
  Bytes font = fontMsg(st.fontName, st.fontFamily, st.fontSize, st.bold,
                       st.italic);
  // ParagraphStyle {1 alignment（0左/1右/2居中）, 5 line_height_multiple,
  //                 8 line_spacing=0}；对齐/行距与 RTF run 同值。
  Bytes para; varField(para, 1, (uint64_t)st.align);
  dblField(para, 5, st.lineHeight); dblField(para, 8, 0.0);
  lenField(para, 13, Bytes{});  // text_list 空壳（21.4.2 样件）
  // CustomAttribute {1 range{1 start,2 end}, 12 original_font}；有渐变时
  // 再加一条 {1 range, 5 text_gradient_fill}（逐段级，与元素级内容一致）。
  // 逐字格式时 original_font 按 run 分段（range 为码点偏移，字体/字号/
  // 粗斜为该 run 解析值）；渐变条恒整行一条、排在 original_font 之后，
  // 不被逐字格式拆分或覆盖（custom_attributes 无纯色填充字段，逐字
  // 颜色只进 RTF \cf，见 makeRtfRuns）。
  Bytes range; varField(range, 1, 0); varField(range, 2, charCount(text));
  std::vector<Bytes> customs;
  if (st.charRuns.empty()) {
    Bytes custom; lenField(custom, 1, range); lenField(custom, 12, font);
    customs.push_back(custom);
  } else {
    size_t pos = 0;
    for (const auto& r : st.charRuns) {
      size_t len = charCount(r.text);
      Bytes rr; varField(rr, 1, pos); varField(rr, 2, pos + len);
      std::string fam = r.fontFamily.value_or(st.fontFamily);
      Bytes rf = fontMsg(r.fontFamily ? stripSpaces(fam) : st.fontName, fam,
                         st.fontSize * r.sizeScale,
                         r.bold.value_or(st.bold),
                         r.italic.value_or(st.italic));
      Bytes custom; lenField(custom, 1, rr); lenField(custom, 12, rf);
      customs.push_back(custom);
      pos += len;
    }
  }
  // Attributes {1 font, 2 capitalization, 3 text_solid_fill /
  //             14 text_gradient_fill（fill oneof，二选一）,
  //             6 paragraph_style, 7 kerning, 11 stroke_width,
  //             12 stroke_color, 13 custom_attributes}
  // wire 升序：3 在 6 前、14 在 13 后。
  Bytes attr; lenField(attr, 1, font); varField(attr, 2, (uint64_t)st.capitalization);
  if (!st.gradient) lenField(attr, 3, colorMsg(st.color));
  lenField(attr, 4, Bytes{});  // underline_style 空壳（样件）
  lenField(attr, 6, para); dblField(attr, 7, st.kerning);
  lenField(attr, 9, Bytes{});  // strikethrough_style 空壳（样件）
  dblField(attr, 11, st.strokeW); lenField(attr, 12, colorMsg(st.strokeColor));
  for (const auto& custom : customs) lenField(attr, 13, custom);
  if (st.gradient) {
    Bytes gradCustom; lenField(gradCustom, 1, range);
    lenField(gradCustom, 5, gradientFillMsg(*st.gradient));
    lenField(attr, 13, gradCustom);
    lenField(attr, 14, gradientFillMsg(*st.gradient));
  }
  RtfStyle rs; rs.fontName = st.fontName; rs.size = st.fontSize; rs.color = st.color;
  rs.strokeColor = st.strokeColor; rs.strokeWidth = st.strokeW; rs.boxWidth = boxW;
  rs.bold = st.bold; rs.italic = st.italic; rs.align = st.align;
  rs.lineHeight = st.lineHeight; rs.kerning = st.kerning;
  // Text {3 attributes, 4 shadow, 5 rtf_data, 6 vertical_alignment,
  //       7 scale_behavior, 9 is_superscript_standardized}
  Bytes txt; lenField(txt, 3, attr);
  if (st.shadow) lenField(txt, 4, shadowMsg(*st.shadow, true));
  else if (st.shadowOff) { Bytes sh; varField(sh, 7, 0); lenField(txt, 4, sh); }
  std::string rtf;
  if (st.charRuns.empty()) {
    if (st.textTransform) {
      RtfRun run; run.text = text; run.textTransform = st.textTransform;
      rtf = makeRtfRuns({run}, rs);
    } else {
      rtf = makeRtf(text, rs);
    }
  } else {
    std::vector<RtfRun> runs;
    for (const auto& r : st.charRuns) {
      RtfRun run; run.text = r.text;
      // 有渐变时逐字颜色让位于渐变（对照版口径，见 TextStyle 注释）
      if (!st.gradient) run.color = r.color;
      run.bold = r.bold; run.italic = r.italic;
      if (r.sizeScale != 1.0) run.size = st.fontSize * r.sizeScale;
      if (r.fontFamily) run.fontName = stripSpaces(*r.fontFamily);
      run.offsetX = r.offsetX * st.canvasScale;
      run.offsetY = r.offsetY * st.canvasScale;
      run.strokeColor = r.strokeColor;
      if (r.strokeWidth)
        run.strokeWidth = *r.strokeWidth * st.fontSize / 100.0;
      if (r.charSpacing) run.charSpacing = *r.charSpacing * st.canvasScale;
      run.textTransform = r.textTransform;
      if (r.gradientOn && *r.gradientOn && r.gradientFrom)
        run.color = r.gradientFrom;
      runs.push_back(run);
    }
    rtf = makeRtfRuns(runs, rs);
  }
  lenField(txt, 5, Bytes(rtf.begin(), rtf.end()));
  if (verticalAlignment >= 0) varField(txt, 6, (uint64_t)verticalAlignment);
  if (scaleBehavior >= 0) varField(txt, 7, (uint64_t)scaleBehavior);
  lenField(txt, 8, Bytes{});  // margins 空壳（样件全零）
  if (superscriptStd) varField(txt, 9, 1);
  // Text.transform(10) 不写（P0，见 TextStyle.textTransform 注释）。
  // transformDelimiter(11) 样件残留 " • "、chord_pro(12) notation=2：
  // 21.4.2 样件口径补齐（真机未验，见 release notes）。
  if (scaleBehavior >= 0) {
    strField(txt, 11, " \xe2\x80\xa2 ");
    Bytes chord; varField(chord, 1, 2); lenField(txt, 12, chord);
  }
  return txt;
}
// Slide.Element {1 element, 4 info, 9 text_scroller（仅滚动启用时写）}
Bytes childBuildMsg(UuidSource& ids, int index) {
  Bytes cb; lenField(cb, 1, uuidMsg(ids.next()));
  varField(cb, 2, index == 0 ? 3 : 0);  // 首条 WITH_SLIDE，其余 ON_CLICK
  varField(cb, 4, (uint64_t)index);
  return cb;
}
Bytes wrapElement(const Bytes& el, int info,
                  const TextScrollerSettings* scroller = nullptr,
                  UuidSource* revealIds = nullptr, int revealCount = 0) {
  Bytes wrap; lenField(wrap, 1, el); varField(wrap, 4, (uint64_t)info);
  if (revealIds && revealCount > 0) {  // 逐行显示（Electron wrapper 5/7）
    varField(wrap, 5, 1);
    for (int i = 0; i < revealCount; ++i)
      lenField(wrap, 7, childBuildMsg(*revealIds, i));
  }
  if (scroller && scroller->enabled) lenField(wrap, 9, scrollerMsg(*scroller));
  return wrap;
}
Bytes textElement(UuidSource& ids, const std::string& name, const std::string& text,
                  double x, double y, double w, double h, const TextStyle& st,
                  const TextScrollerSettings* scroller = nullptr,
                  int revealCount = 0) {
  // GraphicsElement {1 uuid, 2 name, 3 bounds, 5 opacity,
  //                  11 shadow（主题阴影时，不写 enable）, 13 text}; info=3
  Bytes el; lenField(el, 1, uuidMsg(ids.next())); strField(el, 2, name);
  lenField(el, 3, boundsMsg(x, y, w, h)); dblField(el, 5, 1.0);
  if (st.shadow) lenField(el, 11, shadowMsg(*st.shadow));
  lenField(el, 13, textMsg(st, text, w, 1, 1, true));
  lenField(el, 14, Bytes{});  // text_line_mask 空壳（样件全零）
  return wrapElement(el, 3, scroller, revealCount > 0 ? &ids : nullptr,
                     revealCount);
}

// 每页有效中文样式：全歌样式（ProOptions，主题应用写入）为基，歌名页
// 再逐项套 titleStyle 覆盖（未设项保持同步）。跟随/不跟随档不影响此处，
// 只影响装饰几何基准。align/lineHeight 另有段落格式层，在 exportPro 内
// 按 覆盖 > 段落格式 > 全歌 的顺序定。
struct EffectiveStyle {
  std::string fontName, fontFamily;
  Rgb color{1, 1, 1};
  std::optional<TextGradient> gradient;
  Rgb strokeColor{0, 0, 0};
  double strokeWidthAt720 = 4;
  bool bold = true, italic = false;
  std::optional<TextShadow> shadow;
  TextScrollerSettings scroller;
  TransitionKind transition = TransitionKind::None;
  double transitionDuration = 1.0;
};
EffectiveStyle effectiveStyle(const ProOptions& opt, bool isTitlePage) {
  EffectiveStyle e;
  e.fontName = opt.fontName; e.fontFamily = opt.fontFamily;
  e.color = opt.color; e.gradient = opt.gradient;
  e.strokeColor = opt.strokeColor; e.strokeWidthAt720 = opt.strokeWidthAt720;
  e.bold = opt.bold; e.italic = opt.italic; e.shadow = opt.shadow;
  e.scroller = opt.textScroller;
  e.transition = opt.transition; e.transitionDuration = opt.transitionDuration;
  if (isTitlePage) {
    const TitleStyleOverride& o = opt.titleStyle;
    if (o.fontName) e.fontName = *o.fontName;
    if (o.fontFamily) e.fontFamily = *o.fontFamily;
    if (o.color) e.color = *o.color;
    if (o.gradient) e.gradient = *o.gradient;  // 内层空 = 明确纯色
    if (o.strokeColor) e.strokeColor = *o.strokeColor;
    if (o.strokeWidthAt720) e.strokeWidthAt720 = *o.strokeWidthAt720;
    if (o.bold) e.bold = *o.bold;
    if (o.italic) e.italic = *o.italic;
    if (o.shadow) e.shadow = *o.shadow;        // 内层空 = 明确无阴影
    if (o.scroller) e.scroller = *o.scroller;
    if (o.transition) e.transition = *o.transition;
    if (o.transitionDuration) e.transitionDuration = *o.transitionDuration;
  }
  return e;
}

// ---- decoration elements (PRO_EXPORT_GAPS.md §3) --------------------------
// bounds is the UNROTATED box; rotation is about the box center. Horizontal
// lines are thin tall boxes rotated 90deg, the vertical line a wide flat box
// rotated 270deg -- raw bounds may extend past the canvas while the visual
// (rotated) extent is inside. Sample stroke/shadow/feather values are at
// 720 height; from-zero export scales them by s (identical at s=1, the
// 对照版 deepcopy kept them unscaled -- not yet verified on a real machine).
struct ShadowSpec {
  std::optional<double> angle, offset, radius;
  double opacity = 0.75;
};
struct DecoStyle {
  Rgb fillColor{1, 1, 1};
  double fillAlpha = 1.0;
  bool fillEnable = true;        // false = omit enable (Frame, per sample)
  double strokeW = 3;
  Rgb strokeColor{1, 1, 1};
  bool strokeEnable = false;     // false = omit enable (lines); Frame = true
  ShadowSpec shadow;
  std::optional<double> featherRadius;  // nullopt = empty Feather message
  int verticalAlignment = 1;     // Upper/Corner=1; Line/Frame=-1 (omitted)
};
Bytes rectPathMsg() {
  // Path {1 closed=true, 2 points x4, 3 shape{1 type=1 TYPE_RECTANGLE}}
  Bytes path; varField(path, 1, 1);
  const double pts[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  for (auto& p : pts) {
    Bytes bp;
    for (int f = 1; f <= 3; ++f) {  // point / q0 / q1, same value
      Bytes pt; dblField(pt, 1, p[0]); dblField(pt, 2, p[1]);
      lenField(bp, f, pt);
    }
    lenField(path, 2, bp);
  }
  Bytes shape; varField(shape, 1, 1); lenField(path, 3, shape);
  return path;
}
Bytes decorationElement(UuidSource& ids, const std::string& name,
                        double x, double y, double w, double h, double rotation,
                        const DecoStyle& ds, const EffectiveStyle& eff, double s) {
  // Fill {1 color, 4 enable}
  Bytes fill; lenField(fill, 1, colorMsg(ds.fillColor, ds.fillAlpha));
  if (ds.fillEnable) varField(fill, 4, 1);
  // Stroke {2 width, 3 color, 5 enable}
  Bytes stroke; dblField(stroke, 2, ds.strokeW); lenField(stroke, 3, colorMsg(ds.strokeColor));
  if (ds.strokeEnable) varField(stroke, 5, 1);
  // Shadow {2 angle, 3 offset, 4 radius, 5 color(black), 6 opacity}; enable omitted
  Bytes shadow;
  if (ds.shadow.angle) dblField(shadow, 2, *ds.shadow.angle);
  if (ds.shadow.offset) dblField(shadow, 3, *ds.shadow.offset);
  if (ds.shadow.radius) dblField(shadow, 4, *ds.shadow.radius);
  lenField(shadow, 5, colorMsg(Rgb{0, 0, 0}));
  dblField(shadow, 6, ds.shadow.opacity);
  // Feather {2 radius} or empty message
  Bytes feather;
  if (ds.featherRadius) dblField(feather, 2, *ds.featherRadius);
  // Empty text (samples carry a full Text with no visible glyphs; whether
  // omitting it still reads as a template element is unverified, §5.3).
  // Page effective font/stroke (title page follows its override), no
  // scale_behavior (decoration must not use 1), no scroller (empty text).
  TextStyle ts; ts.fontName = eff.fontName; ts.fontFamily = eff.fontFamily;
  ts.fontSize = 100.0 * s; ts.color = Rgb{1, 1, 1};
  ts.bold = eff.bold; ts.italic = eff.italic;
  ts.strokeColor = eff.strokeColor; ts.strokeW = eff.strokeWidthAt720 * s;
  // GraphicsElement {1 uuid, 2 name, 3 bounds, 4 rotation, 5 opacity,
  //                  8 path, 9 fill, 10 stroke, 11 shadow, 12 feather, 13 text}
  // rotation is written explicitly even when 0 (samples omit it for
  // Left/Right Corner and Frame). text_line_mask (14) from samples is not
  // written -- unverified either way.
  Bytes el; lenField(el, 1, uuidMsg(ids.next())); strField(el, 2, name);
  lenField(el, 3, boundsMsg(x, y, w, h)); dblField(el, 4, rotation);
  dblField(el, 5, 1.0);
  lenField(el, 8, rectPathMsg()); lenField(el, 9, fill); lenField(el, 10, stroke);
  lenField(el, 11, shadow); lenField(el, 12, feather);
  lenField(el, 13, textMsg(ts, "", w, ds.verticalAlignment, -1, false));
  lenField(el, 14, Bytes{});  // text_line_mask 空壳
  return wrapElement(el, 1);  // info=1 INFO_IS_TEMPLATE_ELEMENT
}

// ---- 背景形状 / 主题形状（0.4.0；Electron proShapePathPb/proBgShapeWrapper/
// TQ17_BUILTIN_SHAPES）Path {1 closed,2 points,3 shape{1 type,...}}
Bytes shapePathMsg(const std::string& kind, double round, int sides) {
  int type = 1;
  if (kind == "ellipse" || kind == "circle") type = 2;
  else if (kind == "triangle" || kind == "rtriangle") type = 3;
  else if (kind == "diamond") type = 4;
  else if (kind == "star") type = 5;
  else if (kind == "polygon") type = 6;
  else if (kind == "arrow") type = 7;
  else if (kind == "round") type = 8;
  Bytes path; varField(path, 1, 1);
  const double pts[4][2] = {{0,0},{1,0},{1,1},{0,1}};
  for (auto& pt : pts) {
    Bytes bp;
    for (int f = 1; f <= 3; ++f) {
      Bytes q; dblField(q, 1, pt[0]); dblField(q, 2, pt[1]); lenField(bp, f, q);
    }
    lenField(path, 2, bp);
  }
  Bytes shape; varField(shape, 1, (uint64_t)type);
  if (kind == "round") { Bytes rr; dblField(rr, 1, round); lenField(shape, 2, rr); }
  else if (kind == "polygon") { Bytes pg; varField(pg, 1, (uint64_t)std::max(3, sides)); lenField(shape, 3, pg); }
  else if (kind == "star") { Bytes st; dblField(st, 1, 0.4); varField(st, 2, 5); lenField(shape, 4, st); }
  else if (kind == "arrow") { Bytes ar, pt; dblField(pt, 1, 0.7); dblField(pt, 2, 0.5); lenField(ar, 1, pt); lenField(shape, 5, ar); }
  lenField(path, 3, shape);
  return path;
}
Bytes shapeElement(UuidSource& ids, const std::string& name,
                   const std::string& kind, double x, double y, double w,
                   double h, Rgb fill, double fillAlpha, bool strokeOn,
                   double strokeW, Rgb strokeColor, int strokeStyle,
                   double round, int sides) {
  Bytes fillMsg; lenField(fillMsg, 1, colorMsg(fill, fillAlpha));
  varField(fillMsg, 4, 1);
  Bytes el; lenField(el, 1, uuidMsg(ids.next())); strField(el, 2, name);
  lenField(el, 3, boundsMsg(x, y, w, h)); dblField(el, 5, 1.0);
  lenField(el, 8, shapePathMsg(kind, round, sides));
  lenField(el, 9, fillMsg);
  if (strokeOn) {
    Bytes stroke; varField(stroke, 1, (uint64_t)strokeStyle);
    dblField(stroke, 2, strokeW);
    lenField(stroke, 3, colorMsg(strokeColor));
    static const double kPat[4][2] = {{0,0},{8,4},{3,3},{12,4}};
    if (strokeStyle >= 1 && strokeStyle <= 3) {
      dblField(stroke, 4, kPat[strokeStyle][0]);
      dblField(stroke, 4, kPat[strokeStyle][1]);
    }
    varField(stroke, 5, 1);
    lenField(el, 10, stroke);
  }
  lenField(el, 14, Bytes{});
  return wrapElement(el, 1);
}
// Decorations: shared geometry (decoration.hpp) -- arm length, thickness
// and gaps scale with font size (k=zh/(84s)), not only canvas (2026-12-16
// user detail: 「」distance and size follow font size). Styles per sample.
DecoFit appendDecorations(std::vector<Bytes>& elements, UuidSource& ids,
                       const ProOptions& opt, const EffectiveStyle& eff,
                       double top, double pageTotal, double basisTotal,
                       double zhSize, double textWidth) {
  const double s = opt.canvasH / kCanvasBaseH;
  const DecoFit fit = fitDecorationCentered(opt.decoration, opt.canvasW,
                               opt.canvasH, top, pageTotal, basisTotal,
                               zhSize, textWidth);
  const auto& g = fit.geometry;
  for (const auto& r : g.rects) {
    DecoStyle ds;
    // 审计 C①：装饰色统一取主题文字色（预览同口径 alpha 200/255），
    // 不再恒白——深色文字主题预览所见=导出所得；Frame 保持样件口径。
    ds.fillColor = eff.color; ds.fillAlpha = 200.0 / 255.0;
    ds.strokeColor = eff.color;
    ds.shadow = {{315.0}, {5 * s * g.scaleK}, {5 * s * g.scaleK}, 0.75};
    ds.featherRadius = 0.05 * s;
    if (opt.decoration == DecorationKind::VerticalLine) {
      ds.strokeW = 1 * s * g.scaleK; ds.strokeColor = Rgb{0, 0, 0};
      ds.shadow = {std::nullopt, std::nullopt, {20 * s * g.scaleK}, 0.35};
      ds.featherRadius = std::nullopt; ds.verticalAlignment = -1;
    } else if (opt.decoration == DecorationKind::Frame) {
      ds.fillColor = Rgb{0, 0, 0}; ds.fillAlpha = 0.502; ds.fillEnable = false;
      ds.strokeW = r.thickness; ds.strokeEnable = true;
      ds.shadow = {{315.0}, {5.657 * s * g.scaleK}, std::nullopt, 0.333};
      ds.featherRadius = std::nullopt; ds.verticalAlignment = -1;
      elements.push_back(decorationElement(ids, r.name,
        r.cx - r.length / 2, r.cy - g.frameH / 2, r.length, g.frameH, 0, ds, eff, s));
      continue;
    } else {
      ds.strokeW = 3 * s * g.scaleK;
    }
    // bounds = unrotated th x L box centered on the visual center
    elements.push_back(decorationElement(ids, r.name,
      r.cx - r.thickness / 2, r.cy - r.length / 2, r.thickness, r.length,
      r.rotation, ds, eff, s));
  }
  return fit;
}

// ---- title-page transition (PRO_EXPORT_GAPS.md §1) ------------------------
Bytes transitionMsg(UuidSource& ids, TransitionKind kind, double duration) {
  struct Preset { const char* name; const char* category;
                  const char* renderId; const char* favoriteUuid; };
  const Preset* preset = nullptr;
  static const Preset kDoor{"Door", "Objects",
    "DAA798F1-359A-46C3-AEC6-5C3DFE93635A", "22868f2c-49dd-4624-a216-7d3bb65d3467"};
  static const Preset kAmoeba{"Amoeba", "Wipes",
    "B5E9AD29-DCEC-4AD2-A78D-3C49A101E1D2", "604643e7-3577-495b-a5df-fa5e9c5cfcb6"};
  static const Preset kKaleido{"Kaleidoscope Wipe", "Objects",
    "5717B340-8ED9-457C-A6EE-74A8D2679E43", "40b3794b-8666-40f0-b027-535e164a4c8f"};
  static const Preset kFlyIn{"Fly In", "Movements",
    "ADF02083-C3B8-4A47-BC9A-BA57A887C404", "28d08e74-5e4c-4ef6-a039-a28d5e928ba8"};
  switch (kind) {
    case TransitionKind::Door: preset = &kDoor; break;
    case TransitionKind::Amoeba: preset = &kAmoeba; break;
    case TransitionKind::KaleidoscopeWipe: preset = &kKaleido; break;
    case TransitionKind::FlyIn: preset = &kFlyIn; break;
    case TransitionKind::None: return {};
  }
  // Effect {1 uuid(new instance), 2 enabled, 3 name, 4 render_id,
  //         5 behavior_description(=name), 6 category, 7 variables}
  Bytes effect; lenField(effect, 1, uuidMsg(ids.next())); varField(effect, 2, 1);
  strField(effect, 3, preset->name); strField(effect, 4, preset->renderId);
  strField(effect, 5, preset->name); strField(effect, 6, preset->category);
  if (kind == TransitionKind::Amoeba) {
    // EffectVariable {1 name, 2 description, 4 float{1 value,2 default,3 min,4 max}}
    Bytes fl; fltField(fl, 1, 40.0f); fltField(fl, 2, 40.0f);
    fltField(fl, 3, 10.0f); fltField(fl, 4, 100.0f);
    Bytes var; strField(var, 1, "Scale"); strField(var, 2, "Size of the spread");
    lenField(var, 4, fl); lenField(effect, 7, var);
  } else if (kind == TransitionKind::FlyIn) {
    // EffectVariable {1 name, 2 description,
    //                 6 direction{1 direction=16 CENTER, 2 default=2 TOP,
    //                             3 available=511 all nine}}
    Bytes dir; varField(dir, 1, 16); varField(dir, 2, 2); varField(dir, 3, 511);
    Bytes var; strField(var, 1, "Direction"); strField(var, 2, "Direction of Fly In");
    lenField(var, 6, dir); lenField(effect, 7, var);
  }
  // Transition {1 duration, 2 favorite_uuid, 3 effect}
  Bytes tr; dblField(tr, 1, duration);
  lenField(tr, 2, uuidMsg(preset->favoriteUuid)); lenField(tr, 3, effect);
  return tr;
}

// ---- title-page media reference (PRO_EXPORT_GAPS.md §2) -------------------
std::string baseName(const std::string& path) {
  size_t pos = path.find_last_of("/\\");
  return pos == std::string::npos ? path : path.substr(pos + 1);
}
std::string mediaDisplayName(const MediaRef& media) {
  if (!media.displayName.empty()) return media.displayName;
  std::string name = baseName(!media.relativePath.empty() ? media.relativePath
                                                          : media.absolutePath);
  if (media.kind == MediaRef::Kind::Video) {  // video: strip extension (sample)
    size_t dot = name.find_last_of('.');
    if (dot != std::string::npos && dot > 0) name = name.substr(0, dot);
  }  // audio keeps the full file name incl. extension (sample)
  return name;
}
Bytes mediaUrlMsg(const MediaRef& media) {
  // URL {1 absolute_string, 3 platform=2 WIN32,
  //      4 local{1 root=10 ROOT_SHOW, 2 path}}
  std::string rel = media.relativePath;
  if (rel.empty()) {
    std::string name = baseName(media.absolutePath);
    if (!name.empty()) rel = "Media/Assets/" + name;
  }
  Bytes url;
  if (!media.absolutePath.empty()) strField(url, 1, media.absolutePath);
  varField(url, 3, 2);
  Bytes local; varField(local, 1, 10); strField(local, 2, rel);
  lenField(url, 4, local);
  return url;
}
Bytes transportMsg(const MediaRef& media) {
  // TransportProperties {1 play_rate=1, 3 out_point=duration,
  //   9 should_fade_in, 10 should_fade_out, 11 end_point=duration,
  //   12 playback_behavior=1 LOOP (video only; audio omits it in sample),
  //   14 times_to_loop=1, 15 retrigger=3 AUTOMATIC}
  Bytes tr; dblField(tr, 1, 1.0); dblField(tr, 3, media.durationSec);
  varField(tr, 9, 1); varField(tr, 10, 1); dblField(tr, 11, media.durationSec);
  if (media.kind == MediaRef::Kind::Video) varField(tr, 12, 1);
  varField(tr, 14, 1); varField(tr, 15, 3);
  return tr;
}
// Action {1 uuid, 2 name, 6 isEnabled, 9 type=2 MEDIA, 20 media}
Bytes mediaAction(UuidSource& ids, const MediaRef& media) {
  const bool video = media.kind == MediaRef::Kind::Video;
  const Bytes url = mediaUrlMsg(media);
  Bytes file; lenField(file, 1, url);  // FileProperties {1 local_url} (same URL)
  Bytes typeProps;
  if (video) {
    // VideoTypeProperties {1 drawing, 2 audio, 3 transport, 4 video, 5 file}
    Bytes natural; dblField(natural, 1, media.naturalW); dblField(natural, 2, media.naturalH);
    Bytes drawing; lenField(drawing, 5, natural);
    lenField(drawing, 11, uuidMsg("00000000-0000-0000-0000-000000000000"));
    lenField(drawing, 14, Bytes{});  // crop_insets: present but all zero
    varField(drawing, 15, 1);        // alpha_type=1 STRAIGHT
    Bytes audio; dblField(audio, 1, 1.0);  // AudioProperties {1 volume}
    Bytes vprops; dblField(vprops, 1, media.frameRate);
    dblField(vprops, 3, -1.0);       // thumbnail_position
    lenField(typeProps, 1, drawing); lenField(typeProps, 2, audio);
    lenField(typeProps, 3, transportMsg(media)); lenField(typeProps, 4, vprops);
    lenField(typeProps, 5, file);
  } else {
    // AudioTypeProperties {1 audio, 2 transport, 3 file}
    // AudioProperties {1 volume=1, 2 audio_channels x2}:
    //   ch0 {5 outputs:[{}]}, ch1 {1 index=1, 5 outputs:[{2 channel_index=1}]}
    Bytes out0; Bytes ch0; lenField(ch0, 5, out0);
    Bytes out1; varField(out1, 2, 1);
    Bytes ch1; varField(ch1, 1, 1); lenField(ch1, 5, out1);
    Bytes audio; dblField(audio, 1, 1.0);
    lenField(audio, 2, ch0); lenField(audio, 2, ch1);
    lenField(typeProps, 1, audio);
    lenField(typeProps, 2, transportMsg(media));
    lenField(typeProps, 3, file);
  }
  // Media {1 uuid, 2 url, 3 metadata, oneof: 4 audio / 6 video}
  Bytes element; lenField(element, 1, uuidMsg(ids.next())); lenField(element, 2, url);
  Bytes metadata;
  if (!video) {  // Metadata {1 manufacture_name=file name, 5 format}
    std::string name = baseName(!media.relativePath.empty() ? media.relativePath
                                                            : media.absolutePath);
    if (!name.empty()) strField(metadata, 1, name);
  }
  if (!media.format.empty()) strField(metadata, 5, media.format);
  if (!metadata.empty()) lenField(element, 3, metadata);
  lenField(element, video ? 6 : 4, typeProps);
  // MediaType {5 element, oneof marker: 7 video / 8 audio (empty message,
  // required); layer_type (10) omitted = background layer}
  Bytes mediaType; lenField(mediaType, 5, element);
  lenField(mediaType, video ? 7 : 8, Bytes{});
  Bytes act; lenField(act, 1, uuidMsg(ids.next()));
  strField(act, 2, mediaDisplayName(media));
  varField(act, 6, 1); varField(act, 9, 2); lenField(act, 20, mediaType);
  return act;
}

// ---- three-layer line layout (PRO_EXPORT_GAPS.md §4.2) --------------------
// Single-line width shrink (对照版 fit_size): estimate Han 1.02em, other
// 0.54em; step -2 down to 26 (not scaled by s). Box heights stay based on
// the unshrunk block sizes.
using CharFormats = std::vector<std::optional<CharFormat>>;
const CharFormats& formatsAt(const Page& page, size_t i) {
  static const CharFormats kEmpty;
  return i < page.charFormats.size() ? page.charFormats[i] : kEmpty;
}
double charScaleAt(const CharFormats& fmts, size_t i) {
  if (i < fmts.size() && fmts[i] && fmts[i]->sizeScale && std::isfinite(*fmts[i]->sizeScale) &&
      *fmts[i]->sizeScale > 0)
    return std::clamp(*fmts[i]->sizeScale, 0.1, 3.0);
  return 1.0;
}
// 逐段字号倍率（ParaFormat.zhSizeScale）：歌名页不套（段落格式属歌词
// 段落）；非正按 1。align/lineHeight 仍只在 customized 时覆盖，
// zhSizeScale 本身即显式值、!=1 即生效。整块（拼音/英文比例）随
// fitBlock 基准同缩，防溢出 shrink 口径不变。
double paraZhScale(const Page& page) {
  if (page.isTitlePage) return 1.0;
  double v = page.format.zhSizeScale;
  return std::isfinite(v) ? std::clamp(v, 0.3, 3.0) : 1.0;
}
double fitLineSize(const std::string& text, double baseSize, double boxW,
                   const CharFormats& fmts = {}) {
  // 逐字 sizeScale 进估宽：放大字按倍率占宽，整页字号据此 shrink，
  // 保证放大后仍完整入框（防溢出）；无格式时与旧估宽逐值一致。
  double em = 0;
  auto cps = decodeUtf8(text);
  for (size_t i = 0; i < cps.size(); ++i)
    em += charCellEm(cps[i]) * 1.02 * charScaleAt(fmts, i);
  double size = std::isfinite(baseSize) ? std::clamp(baseSize, 0.5, 2000.0)
                                        : kBaseZhSizeAt720;
  if (!std::isfinite(boxW) || boxW <= 0) return size;
  // 解析缩放防极大字号逐 2 递减卡死（beta.8）
  if (em > 0 && size > 26.0 && em * size > boxW) {
    const double threshold = std::max(26.0, boxW / em);
    const double steps = std::ceil((size - threshold) / 2.0);
    size -= 2.0 * std::max(0.0, steps);
  }
  // 任务A 保入画布：极长行到 26 仍超框时继续等比缩到刚好入框，
  // 不让中文/拼音锚点溢出左右（拼音 cell 随 zhActual 同缩）。
  if (em > 0 && boxW > 0 && em * size > boxW) size = boxW / em;
  return size;
}
// 装饰基准文本宽估算（旧口径每字 1.02em，逐字倍率乘入；无格式不变）
double lineBasisWidth(const std::string& text, const CharFormats& fmts,
                      double zhSize) {
  double w = 0;
  size_t n = charCount(text);
  for (size_t i = 0; i < n; ++i) w += 1.02 * charScaleAt(fmts, i);
  return w * zhSize;
}
TextStyle latinStyle(double fontSize, Rgb color, Rgb strokeColor, double s,
                     double refSizeAt720 = 34.0, bool auxStrokeOn = false) {
  TextStyle st; st.fontName = "MicrosoftYaHei-Bold";
  st.fontFamily = "Microsoft YaHei"; st.bold = true;  // face 派生为 Bold
  st.fontSize = fontSize; st.color = color; st.strokeColor = strokeColor;
  // 描边随实际字号等比（任务A）：基准字号（拼音34/英文42 @720）
  // 时 1.5s 逐值不变，字号放大/缩小时同比例。
  // 拼音/英文描边可选默认关（2026-12-31 用户定，不豁免默认关）：
  // auxStrokeOn=false 时 strokeW=0（RTF \strokewidth0、属性同值，
  // 描边色表项保留三坑口径）；true 按对照版 1.5 等比写。
  st.strokeW = !auxStrokeOn ? 0.0
               : refSizeAt720 > 0 ? 1.5 * s * fontSize / (refSizeAt720 * s)
                                  : 1.5 * s;
  st.capitalization = 0; st.kerning = 0;
  st.shadowOff = true;
  return st;
}
// Per-character pinyin, one element centered over each Han character.
// Cell width cw = charCellEm(cp)*zhActual*sizeScale + kerning
// （2026-12-31 中英混排修复：ASCII 0.54em/空格 0.32em/汉字 1.0em，
// 与中文元素真实推进宽同口径；此前非汉字按整字宽推进，英文词后
// 拼音锚点漂移约 2 字宽）。非汉字推进游标但不写元素。
// 任务A 成组联动：左右填充 pad=zh*8/84、音节上限扣减 zh*2/84
// 随中文字号等比，bounds x=cx-pad, w=cw+2pad，框高 pin*1.32。
void appendPinyin(std::vector<Bytes>& elements, UuidSource& ids,
                  const std::string& line, double y, double zhActual,
                  double pinSize, TextAlign align,
                  const ProOptions& opt, double s,
                  const CharFormats& fmts = {}) {
  auto chars = pinyinPerChar(line, PinyinOptions{opt.pinyinWithTone});
  auto cps = decodeUtf8(line);
  std::vector<double> cellW;
  double totalW = 0;
  for (size_t i = 0; i < chars.size(); ++i) {
    // 逐字字号倍率进字格宽，拼音仍居中于该字正上方（紧贴铁律）；
    // 审计 C②：字距 kerning 同进槽宽（中文元素 kerning 同值），
    // 否则字距≠0 时逐字漂移越往右越偏。空格格不加字距。
    double cell = zhActual * charScaleAt(fmts, i);
    const char32_t cp = i < cps.size() ? cps[i] : U' ';
    double cw = cell * charCellEm(cp) +
                (cp == U' ' ? 0.0 : opt.charSpacing * s);
    cellW.push_back(cw); totalW += cw;
  }
  // 审计 C②：槽位起点随 align+边距（中文框 marginX..marginX+boxW），
  // 不再恒画布中心——左/右对齐与非对称边距下拼音与中文不错位。
  const double marginX = 70.0 * s + opt.marginL * s;
  const double boxW = opt.canvasW - 140.0 * s - (opt.marginL + opt.marginR) * s;
  double cx = align == TextAlign::Left ? marginX
            : align == TextAlign::Right ? marginX + boxW - totalW
            : marginX + boxW / 2 - totalW / 2;
  // 全行统一拼音字号（1.1.1）：最长音节决定缩比，shuāng/shǒu 同号，
  // 不再逐音节各缩各的导致字号不一致。
  const double pad = zhActual * 8.0 / kAuxRatioBaseZh;
  double linePs = pinSize;
  for (size_t i = 0; i < chars.size(); ++i)
    if (!chars[i].py.empty())
      linePs = std::min(linePs, (cellW[i] - zhActual * 2.0 / kAuxRatioBaseZh) /
                                    ((double)charCount(chars[i].py) * 0.60));
  for (size_t i = 0; i < chars.size(); ++i) {
    if (!chars[i].py.empty()) {
      double ps = linePs;
      if (ps <= 0) ps = 0.1;  // degenerate guard; formula itself has no floor
      const double offX = i < fmts.size() && fmts[i] && fmts[i]->offsetX
                              ? *fmts[i]->offsetX * s : 0;
      const double offY = i < fmts.size() && fmts[i] && fmts[i]->offsetY
                              ? *fmts[i]->offsetY * s : 0;
      elements.push_back(textElement(ids, "Pinyin", chars[i].py,
        cx - pad + offX, y + offY, cellW[i] + 2 * pad, pinSize * kPinBoxRatio,
        latinStyle(ps, Rgb{1.0, 0.835, 0.31}, Rgb{0.25, 0.16, 0}, s, 34.0,
                   opt.auxStrokeOn)));
    }
    cx += cellW[i];
  }
}
// ---- 分组对齐（2026-12-31 用户定，优先级：ProPresenter 21 字段语义
// > 样件共享 ID 与组名 > 用户自定义名/色/快捷键保留）----
// application_group_identifier(5)/application_group_name(6) 与组名
// 实读 2026-12-15 真实样件（~/workspace/user/files/*.pro 逐字段
// 解析，禁止编造）：歌名/主歌/主歌1/主歌2/主歌3/副歌六类有共享
// ID；其余已知类（桥段/预副歌等）与用户自定义名不写 identifier，
// 组名原样保留。labelLang 为非中文时组名走用户选的语言、不套样件。
struct SampleGroup { std::string name; std::string appId; };
std::optional<SampleGroup> sampleGroupFor(const std::string& orig,
                                          bool isTitlePage,
                                          const std::string& labelLang) {
  if (isTitlePage)
    return SampleGroup{"歌名", "d80c5c5e-e699-43b8-88f2-4a4902634077"};
  if (!labelLang.empty() && labelLang != "zh-CN" && labelLang != "zh-TW")
    return std::nullopt;
  SectionLabelInfo info = classifySectionLabel(orig);
  if (!info.found || !info.modifier.empty()) return std::nullopt;
  if (info.classId == "verse") {
    static const char* kIds[] = {
        "30587898-8c9c-4706-9a64-72b81acb05b2",   // 主歌
        "5ada53c4-9740-4af8-b530-463f4f530474",   // 主歌1
        "4648c021-6b48-4106-9749-7f67429491ec",   // 主歌2
        "37d4ad01-5d36-4282-8b06-e4506dcf4d56"};  // 主歌3
    std::string name = "主歌" + (info.number > 0
                                     ? std::to_string(info.number) : "");
    return SampleGroup{name, info.number <= 3 ? kIds[info.number] : ""};
  }
  if (info.classId == "chorus") {
    if (info.number > 0)
      return SampleGroup{"副歌" + std::to_string(info.number), ""};
    return SampleGroup{"副歌", "4fe45212-25cf-4c21-a66d-4703bf88037a"};
  }
  return std::nullopt;
}
} // namespace

std::string resolveNextLineText(const std::vector<Page>& pages,
    size_t pageIdx, const std::map<std::string, std::string>& custom,
    const std::map<std::string, std::string>& mode) {
  if (pageIdx >= pages.size() || pages[pageIdx].isTitlePage ||
      pages[pageIdx].isScrollPage) return "";
  const bool lastOfSection =
      pageIdx + 1 >= pages.size() ||
      pages[pageIdx + 1].sectionName != pages[pageIdx].sectionName;
  if (lastOfSection) {
    std::string m;
    if (auto it = mode.find(pages[pageIdx].sectionName); it != mode.end())
      m = it->second;
    std::string cust;
    if (auto it = custom.find(pages[pageIdx].sectionName);
        it != custom.end())
      cust = it->second;
    if (m.empty()) m = cust.empty() ? "auto" : "custom";  // 旧设置迁移
    if (m == "none") return "";
    if (m == "custom") return cust;
  }
  for (size_t ni = pageIdx + 1; ni < pages.size(); ++ni) {
    if (pages[ni].blank() || pages[ni].isTitlePage ||
        pages[ni].isScrollPage) continue;
    return pages[ni].lines.empty() ? std::string() : pages[ni].lines[0];
  }
  return "";
}
std::vector<uint8_t> exportPro(const Song& songIn,
                               const std::vector<Page>& pagesIn,
                               const ProOptions& optIn,
                               const std::vector<std::string>& uuids) {
  // 无有效歌词页返回空字节=失败信号，调用方报错不写文件（不生成
  // 只有歌名页/控制字符净化后为空的空壳 .pro，2026-12-31 第13项）。
  // 守卫在净化后判：控制字符歌词净化前非空、净化后为空，旧口径
  // 在净化前判会绕过。
  // ---- 导出净化（beta.7 ProPresenter 崩溃排查）----
  // 损坏的主题/模板/手填数值可能带 NaN/inf/负宽高/超界颜色，导入
  // 文本可能带非法 UTF-8/NUL；全部在此钳制/净化后再写 protobuf，
  // 正常输入逐字节不变。wire 层另有 finite/颜色/宽高兜底。
  Song song = songIn;
  std::vector<Page> pages = pagesIn;
  ProOptions opt = optIn;
  using namespace exportsanitize;
  sanitizeSong(song);
  sanitizePages(pages);
  if (!hasExportableLyricPages(pages)) return {};
  // 滚动文本分页插入 + 逐页样式重映射（原页序口径不变）
  insertScrollPages(pages, opt.scrollPages, opt.pageStyles);
  auto clampD = [](double v, double lo, double hi, double dflt) {
    return std::isfinite(v) ? std::clamp(v, lo, hi) : dflt;
  };
  clampCanvas(opt.canvasW, opt.canvasH);
  opt.baseZhSizeAt720 = clampD(opt.baseZhSizeAt720, 8, 400, kBaseZhSizeAt720);
  opt.marginL = clampD(opt.marginL, -400, 400, 0);
  opt.marginR = clampD(opt.marginR, -400, 400, 0);
  opt.marginT = clampD(opt.marginT, -400, 400, 0);
  opt.marginB = clampD(opt.marginB, -400, 400, 0);
  opt.paraSpacing = clampD(opt.paraSpacing, -100, 400, 0);
  opt.charSpacing = clampD(opt.charSpacing, -50, 200, 0);
  opt.lineHeight = clampD(opt.lineHeight, 0.5, 3.0, 1.0);
  opt.align = clampAlign(opt.align);
  opt.textTransform = clampI(opt.textTransform, 0, 3);
  opt.strokeWidthAt720 = clampD(opt.strokeWidthAt720, 0, 100, 0);
  opt.color = clampRgb(opt.color);
  opt.strokeColor = clampRgb(opt.strokeColor);
  if (opt.nextLineColor) opt.nextLineColor = clampRgb(*opt.nextLineColor);
  sanitizeGradient(opt.gradient);
  sanitizeShadow(opt.shadow);
  sanitizeShape(opt.shape);
  sanitizeCcli(opt.ccli);
  sanitizePageStyles(opt.pageStyles, true);
  opt.nextLineSize = clampD(opt.nextLineSize, 8, 200, 36);
  opt.nextLinePos = normalizeNextLinePos(opt.nextLinePos);
  opt.customNoticeText = sanitizeUtf8(opt.customNoticeText);
  opt.titleSizeScale = clampD(opt.titleSizeScale, 0.2, 4.0, 1.0);
  opt.transitionDuration = clampD(opt.transitionDuration, 0, 10, 1.0);
  if ((int)opt.transition < 0 || (int)opt.transition > 4)
    opt.transition = TransitionKind::None;
  if ((int)opt.decoration < 0 || (int)opt.decoration > 4)
    opt.decoration = DecorationKind::None;
  opt.textScroller.rate = clampD(opt.textScroller.rate, 0.01, 5.0, 0.15);
  opt.textScroller.repeatDistance =
      clampD(opt.textScroller.repeatDistance, 0, 1, 0.06172839506172839);
  opt.textScroller.fadeLeft = clampD(opt.textScroller.fadeLeft, 0, 0.5, 0);
  opt.textScroller.fadeRight = clampD(opt.textScroller.fadeRight, 0, 0.5, 0);
  if ((int)opt.textScroller.direction < 0 ||
      (int)opt.textScroller.direction > 3)
    opt.textScroller.direction = ScrollDirection::Left;
  if (opt.titleStyle.scroller) {
    auto& sc = *opt.titleStyle.scroller;
    sc.rate = clampD(sc.rate, 0.01, 5.0, 0.15);
    sc.repeatDistance = clampD(sc.repeatDistance, 0, 1, 0.06172839506172839);
    sc.fadeLeft = clampD(sc.fadeLeft, 0, 0.5, 0);
    sc.fadeRight = clampD(sc.fadeRight, 0, 0.5, 0);
    if ((int)sc.direction < 0 || (int)sc.direction > 3)
      sc.direction = ScrollDirection::Left;
  }
  // fontName 去空格（Font.name 无空格口径），family 保留空格
  opt.fontFamily = sanitizeUtf8(opt.fontFamily);
  opt.fontName = stripFontSpaces(opt.fontName);
  if (opt.fontName.empty()) opt.fontName = stripFontSpaces(opt.fontFamily);
  if (opt.fontName.empty()) { opt.fontName = "MicrosoftYaHei"; opt.fontFamily = "Microsoft YaHei"; }
  if (opt.titleStyle.fontFamily)
    opt.titleStyle.fontFamily = sanitizeUtf8(*opt.titleStyle.fontFamily);
  if (opt.titleStyle.fontName)
    opt.titleStyle.fontName = stripFontSpaces(*opt.titleStyle.fontName);
  if (opt.titleStyle.color) opt.titleStyle.color = clampRgb(*opt.titleStyle.color);
  if (opt.titleStyle.strokeColor)
    opt.titleStyle.strokeColor = clampRgb(*opt.titleStyle.strokeColor);
  if (opt.titleStyle.strokeWidthAt720)
    opt.titleStyle.strokeWidthAt720 =
        clampD(*opt.titleStyle.strokeWidthAt720, 0, 100, 0);
  if (opt.titleStyle.align) opt.titleStyle.align = clampAlign(*opt.titleStyle.align);
  if (opt.titleStyle.lineHeight)
    opt.titleStyle.lineHeight = clampD(*opt.titleStyle.lineHeight, 0.5, 3.0, 1.0);
  if (opt.titleStyle.gradient) sanitizeGradient(*opt.titleStyle.gradient);
  if (opt.titleStyle.shadow) sanitizeShadow(*opt.titleStyle.shadow);
  if (opt.titleStyle.transition &&
      ((int)*opt.titleStyle.transition < 0 ||
       (int)*opt.titleStyle.transition > 4))
    opt.titleStyle.transition = TransitionKind::None;
  if (opt.titleStyle.transitionDuration)
    opt.titleStyle.transitionDuration =
        clampD(*opt.titleStyle.transitionDuration, 0, 10, 1.0);
  for (auto& [k, v] : opt.nextLineCustom) v = sanitizeUtf8(v);
  for (auto& [k, v] : opt.labelColors) v = clampRgb(v);
  for (auto& [k, v] : opt.labelClassColors) v = clampRgb(v);
  if (opt.labelBgColor) opt.labelBgColor = clampRgb(*opt.labelBgColor);
  if (opt.labelTextColor) opt.labelTextColor = clampRgb(*opt.labelTextColor);
  opt.labelLang = sanitizeUtf8(opt.labelLang);
  if (opt.revealMode != "none" && opt.revealMode != "line" &&
      opt.revealMode != "word")
    opt.revealMode = "none";
  opt.timelineDuration = clampD(opt.timelineDuration, 0, 86400, 300);
  opt.timelineTimecodeOffset = clampD(opt.timelineTimecodeOffset, -86400, 86400, 0);
  for (auto& tc : opt.timelineCues) {
    tc.triggerTime = clampD(tc.triggerTime, 0, 86400, 0);
    tc.name = sanitizeUtf8(tc.name);
  }
  for (auto& a : opt.arrangements) {
    a.name = sanitizeUtf8(a.name);
    for (auto& g : a.groupNames) g = sanitizeUtf8(g);
  }
  opt.selectedArrangement = sanitizeUtf8(opt.selectedArrangement);
  auto sanitizeMedia = [&](std::optional<MediaRef>& m) {
    if (!m) return;
    m->absolutePath = sanitizeUtf8(m->absolutePath);
    m->relativePath = sanitizeUtf8(m->relativePath);
    m->format = sanitizeUtf8(m->format);
    m->displayName = sanitizeUtf8(m->displayName);
    m->durationSec = clampD(m->durationSec, 0, 86400, 0);
    m->frameRate = clampD(m->frameRate, 1, 240, 30);
    m->naturalW = clampD(m->naturalW, 16, 16384, 1920);
    m->naturalH = clampD(m->naturalH, 16, 16384, 1080);
  };
  sanitizeMedia(opt.media);
  sanitizeMedia(opt.backgroundMedia);
  UuidSource ids{uuids};
  const double s = opt.canvasH / kCanvasBaseH;
  const double marginX = 70.0 * s + opt.marginL * s;
  const double boxW = opt.canvasW - 140.0 * s - (opt.marginL + opt.marginR) * s;

  // 装饰基准：整首歌最长行/最大块（全歌统一，不随页跳动）
  double songTextW = 0, songBlockH = 0;
  for (const auto& pg : pages) {
    if (pg.blank() || pg.isScrollPage) continue;  // 长滚动文本不进装饰基准
    int nn = (int)pg.lines.size();
    // 歌名拼音/英文随歌名字号等比（任务A）：基准 pin36/en48 乘
    // 用户字号比与歌名倍率（默认逐值不变）；此前恒 36s/48s，
    // 中文放大时拼音/英文不跟、比例失调。全歌基准与本页同口径。
    const double titleScale = opt.titleSizeScale > 0 ? opt.titleSizeScale : 1.0;
    BlockMetrics mm = pg.isTitlePage
      ? fitBlock(opt.canvasH, nn, (nn <= 1 ? kTitleZhSingleAt720 : kTitleZhMultiAt720) * s * opt.baseZhSizeAt720 / kBaseZhSizeAt720 * titleScale,
                 opt.withPinyin, opt.withEnglish, 26.0,
                 kTitlePinSizeAt720 * s * opt.baseZhSizeAt720 / kAuxRatioBaseZh * titleScale,
                 kTitleEnSizeAt720 * s * opt.baseZhSizeAt720 / kAuxRatioBaseZh * titleScale,
                 maxCharSizeScale(pg), opt.marginT, opt.marginB,
                 opt.paraSpacing)
      : fitBlock(opt.canvasH, nn, opt.baseZhSizeAt720 * s * paraZhScale(pg),
                 opt.withPinyin, opt.withEnglish, 26.0, 0.0, 0.0,
                 maxCharSizeScale(pg), opt.marginT, opt.marginB,
                 opt.paraSpacing);
    songBlockH = std::max(songBlockH, mm.totalHeight);  // 含段距
    for (size_t i = 0; i < pg.lines.size(); ++i)
      songTextW = std::max(songTextW,
          lineBasisWidth(pg.lines[i], formatsAt(pg, i), mm.zhSize));
  }
  struct CueInfo { std::string uuid; std::string group; std::string origGroup; std::string appId; Bytes cue; };
  std::vector<CueInfo> cues;
  for (size_t pageIdx = 0; pageIdx < pages.size(); ++pageIdx) {
    const auto& page = pages[pageIdx];
    if (page.blank()) continue;
    const int n = (int)page.lines.size();
    // Title page: zh 单行120/多行115（样件115-130，2026-12-31），
    // pin/en 按 36/84、42/84 比例随基准。Lyric page: zh 基准100。
    // fitBlock shrinks the whole
    // block to fit; English flag is passed through (was hardcoded false).
    // 逐字倍率防护（补丁 B）：fitBlock 按本页最大 sizeScale 重算中文
    // 框高并自动缩整页字号，歌名页（含歌名/歌手逐字）同口径。
    // 审计 C②.5：本页无任何译文时英文层不占高（与预览/.pptx 同口径）；
    // 有译文的页整页预留（行间对齐）。全歌装饰基准仍按 withEnglish
    // 上限算（songBlockH 上方），各页装饰不跳动。
    bool pageHasEn = false;
    if (opt.withEnglish && !page.isScrollPage)
      for (const auto& t : page.translations)
        if (!t.empty()) { pageHasEn = true; break; }
    const double titleScale = opt.titleSizeScale > 0 ? opt.titleSizeScale : 1.0;
    BlockMetrics m = page.isTitlePage
      ? fitBlock(opt.canvasH, n, (n <= 1 ? kTitleZhSingleAt720 : kTitleZhMultiAt720) * s * opt.baseZhSizeAt720 / kBaseZhSizeAt720 * titleScale,
                 opt.withPinyin && !page.isScrollPage, pageHasEn, 26.0,
                 kTitlePinSizeAt720 * s * opt.baseZhSizeAt720 / kAuxRatioBaseZh * titleScale,
                 kTitleEnSizeAt720 * s * opt.baseZhSizeAt720 / kAuxRatioBaseZh * titleScale,
                 maxCharSizeScale(page))
      : fitBlock(opt.canvasH, n, opt.baseZhSizeAt720 * s * paraZhScale(page),
                 opt.withPinyin && !page.isScrollPage, pageHasEn, 26.0, 0.0, 0.0,
                 maxCharSizeScale(page), opt.marginT, opt.marginB,
                 opt.paraSpacing);
    // 段距进整块（任务A）：逐行推进含 paraSpacing，居中/装饰包住
    // 须按含段距的实际块高算，否则块底溢出画布、整块偏心。
    double pageTotal = m.totalHeight;  // fitBlock 已含段距
    double top = (opt.canvasH - pageTotal) / 2 + (opt.marginT - opt.marginB) * s / 2;

    std::vector<Bytes> elements;
    double textW = 0;
    for (size_t i = 0; i < page.lines.size(); ++i)
      textW = std::max(textW,
          lineBasisWidth(page.lines[i], formatsAt(page, i), m.zhSize));
    const bool ownBasis = page.isTitlePage && !opt.titleFollowsSongRule;
    // 样式同步：有效样式只分歌名覆盖与否，与跟随档无关（ownBasis 只改
    // 下面的装饰几何基准）。
    EffectiveStyle eff = effectiveStyle(opt, page.isTitlePage);
    std::string pageThemeId;
    if (auto pit = opt.pageStyles.find((int)pageIdx); pit != opt.pageStyles.end()) {
      const auto& po = pit->second;
      pageThemeId = po.themeId;
      if (po.fontName) eff.fontName = *po.fontName;
      if (po.fontFamily) eff.fontFamily = *po.fontFamily;
      if (po.color) eff.color = *po.color;
      if (po.gradient) eff.gradient = *po.gradient;
      if (po.strokeColor) eff.strokeColor = *po.strokeColor;
      if (po.strokeWidthAt720) eff.strokeWidthAt720 = *po.strokeWidthAt720;
      if (po.bold) eff.bold = *po.bold;
      if (po.italic) eff.italic = *po.italic;
      if (po.shadow) eff.shadow = *po.shadow;
    }
    // 审计 F10：逐页主题 align/lineHeight 此前 app 填了 core 不读；
    // 优先级 歌名覆盖 > 逐页主题 > 段落格式 > 全歌（下方 zh 组装）。
    std::optional<TextAlign> pageAlign;
    std::optional<double> pageLineHeight;
    if (auto pit = opt.pageStyles.find((int)pageIdx); pit != opt.pageStyles.end()) {
      pageAlign = pit->second.align;
      pageLineHeight = pit->second.lineHeight;
    }
    // 主题形状几何（gen-*，1920x1080 设计坐标缩放至画布）+ 通用背景形状，
    // 均在装饰/文本之前（底层），不遮挡歌词。
    for (const auto& sh : themeShapes(pageThemeId)) {
      double sx = opt.canvasW / 1920.0, sy = opt.canvasH / 1080.0;
      elements.push_back(shapeElement(ids, sh.name,
          sh.kind == "frame" || sh.kind == "vbar" || sh.kind == "line" ? "rect" : sh.kind,
          sh.x * sx, sh.y * sy, sh.w * sx, sh.h * sy,
          hexToRgb(sh.fillHex), sh.fillAlpha, sh.strokeOn,
          sh.strokeW * s, hexToRgb(sh.strokeHex), 0, 0.2, 6));
    }
    if (opt.shape.kind != "none" && !opt.shape.kind.empty()) {
      auto rect = shapeRectFor(opt.shape.pos, opt.canvasW, opt.canvasH,
                               ownBasis ? textW : songTextW,
                               ownBasis ? pageTotal : songBlockH,
                               opt.shape.w * s, opt.shape.h * s);
      // text 位置形状中心对齐文本块中心
      double ry = opt.shape.pos == "text" ? top + pageTotal / 2 - rect.h / 2 : rect.y;
      elements.push_back(shapeElement(ids, "ShapeElement", opt.shape.kind,
          rect.x, ry, rect.w, rect.h, opt.shape.fill, opt.shape.fillAlpha,
          opt.shape.strokeOn, opt.shape.strokeW * s, opt.shape.strokeColor,
          opt.shape.strokeStyle, opt.shape.round, opt.shape.sides));
    }
    // 装饰字号基准：跟随全歌规则时恒用歌词基准字号（歌名页大字不参与
    // 缩放，双直线/四角歌名与歌词页严格统一，疑点 3）；不跟随才用自身。
    const double decoZh = ownBasis ? m.zhSize : opt.baseZhSizeAt720 * s;
    const DecoFit decoFit = appendDecorations(
        elements, ids, opt, eff, top, pageTotal,
        ownBasis ? pageTotal : songBlockH, decoZh,
        ownBasis ? textW : songTextW);  // 全歌统一/歌名页自身
    // 审计 C①：装饰 fit 缩小时整页文字块同比例缩（预览已修、导出同病）：
    // 装饰按缩小几何画、文字按原字号排会压拼音。缩比以 decoZh 为锚
    // （跟随档 decoZh=歌词基准，歌名页同缩比保持相对比例），块重新居中。
    if (decoFit.shrunk && decoZh > 0) {
      const double f = decoFit.zhSize / decoZh;
      if (f > 0 && f < 1.0) {
        m.zhSize *= f; m.pinSize *= f; m.enSize *= f;
        m.blockHeight *= f; m.totalHeight *= f; m.zhBoxHeight *= f;
        m.gapAfterPinyin *= f; m.gapAfterLyrics *= f; m.lineGap *= f;
        pageTotal = m.totalHeight;
        top = (opt.canvasH - pageTotal) / 2 +
              (opt.marginT - opt.marginB) * s / 2;
        textW *= f;
      }
    }
    double y = top;
    // 整页统一字号（疑点 4）：以本页最长行能进括号的字号为准，全页同号，
    // 不再逐行缩（160 档两行差 20 号的问题）。
    double zhPage = m.zhSize;
    // 滚动页长文本不缩字号塞框：靠滚动呈现，保持基准字号
    for (size_t i = 0; !page.isScrollPage && i < page.lines.size(); ++i)
      zhPage = std::min(zhPage, fitLineSize(page.lines[i], m.zhSize,
        decorationTextBoxWidth(opt.decoration, opt.canvasW, opt.canvasH, m.zhSize),
        formatsAt(page, i)));
    for (int i = 0; i < n; ++i) {
      const std::string& ln = page.lines[i];
      const std::string translation =
        i < (int)page.translations.size() ? page.translations[i] : "";
      const double zhActual = zhPage;
      const CharFormats& fmts = formatsAt(page, (size_t)i);
      // 审计 C②.3：长行 zhPage 缩小时拼音等比跟缩（此前 pin 恒原值
      // 比例失调）；对齐口径与中文一致（段落/逐页/歌名覆盖链）。
      const double pinActual =
          m.zhSize > 0 ? m.pinSize * zhActual / m.zhSize : m.pinSize;
      TextAlign lineAlign = page.format.customized
                                ? (TextAlign)page.format.alignment
                                : opt.align;
      if (pageAlign) lineAlign = *pageAlign;
      if (page.isTitlePage && opt.titleStyle.align)
        lineAlign = *opt.titleStyle.align;
      if (opt.withPinyin && !page.isScrollPage) {
        appendPinyin(elements, ids, ln, y, zhActual, pinActual, lineAlign,
                     opt, s, fmts);
        y += pinActual * kPinBoxRatio + m.gapAfterPinyin;
      }
      TextStyle zh; zh.fontName = eff.fontName; zh.fontFamily = eff.fontFamily;
      zh.fontSize = zhActual; zh.color = eff.color; zh.gradient = eff.gradient;
      zh.strokeColor = eff.strokeColor;
      zh.bold = eff.bold; zh.italic = eff.italic;
      // 对齐/行距：歌名单独覆盖 > 段落格式 > 全歌样式
      zh.align = lineAlign;
      zh.lineHeight = page.format.customized ? page.format.lineHeightMultiple : opt.lineHeight;
      if (pageLineHeight) zh.lineHeight = *pageLineHeight;
      if (page.isTitlePage && opt.titleStyle.align) zh.align = *opt.titleStyle.align;
      if (page.isTitlePage && opt.titleStyle.lineHeight)
        zh.lineHeight = *opt.titleStyle.lineHeight;
      if (eff.shadow) {  // offset/radius 720 基准 -> 画布坐标
        zh.shadow = *eff.shadow;
        zh.shadow->offset *= s; zh.shadow->radius *= s;
      } else {
        zh.shadowOff = true;  // 阴影明确关（跟主题/原文件，不强制开）
      }
      // Stroke width scales with actual size (对照版: by zhActual/original);
      // strokeWidthAt720 is the width at zh=100 on a 720-high canvas.
      // 歌名大字与歌词同比例：strokeW/zhActual 两页一致。
      zh.strokeW = eff.strokeWidthAt720 * zhActual / 100.0;
      zh.kerning = opt.charSpacing * s;
      zh.textTransform = opt.textTransform;
      zh.capitalization = opt.textTransform == 1 ? 1 : 0;
      double lineOffX = 0, lineOffY = 0;
      zh.canvasScale = s;
      // 逐字/逐句格式贯通：整行同值（逐句，或逐字恰好全行一致）折叠
      // 进元素级样式（字体/字号/粗斜/纯色与 RTF 同值，不留元素与 RTF
      // 字号不一致）；多段则 charRuns 进 RTF 多段 + original_font 分段。
      // 有渐变时颜色不折叠（渐变双处写不被逐字颜色覆盖）。
      if (!fmts.empty()) {
        auto runs = resolvedRuns(ln, fmts);
        if (runs.size() == 1 && !runs[0].plain()) {
          const ResolvedRun& r = runs[0];
          if (r.fontFamily) {
            zh.fontFamily = *r.fontFamily;
            zh.fontName = stripSpaces(*r.fontFamily);
          }
          zh.fontSize = zhActual * r.sizeScale;
          zh.strokeW *= r.sizeScale;  // 描边随字号等比
          if (r.bold) zh.bold = *r.bold;
          if (r.italic) zh.italic = *r.italic;
          if (r.color && !zh.gradient) zh.color = *r.color;
          lineOffX = r.offsetX * s; lineOffY = r.offsetY * s;
          if (r.strokeColor) zh.strokeColor = *r.strokeColor;
          if (r.strokeWidth) zh.strokeW = *r.strokeWidth * zhActual / 100.0;
          if (r.charSpacing) zh.kerning = *r.charSpacing * s;
          if (r.lineHeight) zh.lineHeight = *r.lineHeight;
          if (r.textTransform) {
            zh.textTransform = *r.textTransform;
            zh.capitalization = *r.textTransform == 1 ? 1 : 0;
          }
          if (r.gradientOn) {
            if (*r.gradientOn && r.gradientFrom && r.gradientTo) {
              TextGradient g; g.start = *r.gradientFrom; g.end = *r.gradientTo;
              g.angle = r.gradientAngle.value_or(315); zh.gradient = g;
            } else if (!*r.gradientOn) zh.gradient.reset();
          }
          if (r.shadowOn) {
            if (*r.shadowOn) {
              TextShadow sh;
              sh.angle = r.shadowAngle.value_or(315);
              sh.offset = r.shadowOffset.value_or(5) * s;
              sh.radius = r.shadowRadius.value_or(5) * s;
              sh.opacity = r.shadowOpacity.value_or(0.75);
              sh.color = r.shadowColor.value_or(Rgb{0,0,0});
              zh.shadow = sh; zh.shadowOff = false;
            } else { zh.shadow.reset(); zh.shadowOff = true; }
          }
        } else if (runs.size() > 1) {
          zh.charRuns = runs;
        }
      }
      {
        TextScrollerSettings wordScroller = eff.scroller;
        // 可选对象：歌词页看 onLyrics、歌名页看 onTitle（beta.8）
        if (page.isTitlePage ? !eff.scroller.onTitle
                             : !eff.scroller.onLyrics)
          wordScroller.enabled = false;
        // 逐页覆盖（用户定）：本页强制滚/不滚压过全歌开关与对象；
        // 强制滚时全歌关也滚（参数用全歌速度/方向等）。滚动文本
        // 分页恒滚。显式不滚时逐词 reveal 也不得重新启用。
        std::optional<bool> pageScroll;
        if (auto pit = opt.pageStyles.find((int)pageIdx);
            pit != opt.pageStyles.end())
          pageScroll = pit->second.scroll;
        if (page.isScrollPage) pageScroll = true;
        if (pageScroll) wordScroller.enabled = *pageScroll;
        if (opt.revealMode == "word" && !wordScroller.enabled &&
            !pageScroll && !page.isTitlePage) {
          wordScroller.enabled = true; wordScroller.rate = 0.5;
          wordScroller.repeat = true;
          wordScroller.repeatDistance = 0.0520833;
        }
        int revealCount = (opt.revealMode == "line" && i == 0) ? n : 0;
        elements.push_back(textElement(ids, "Lyrics", ln,
                                       marginX + lineOffX, y + lineOffY, boxW,
                                       m.zhBoxHeight, zh, &wordScroller,
                                       revealCount));
      }
      y += m.zhBoxHeight;  // 含逐字最大倍率，放大字不压英文/下一行
      if (pageHasEn) {
        y += m.gapAfterLyrics;
        if (!translation.empty()) {
          double enActual = fitLineSize(translation, m.enSize, boxW);
          TextStyle en = latinStyle(enActual, Rgb{0.68, 0.905, 1.0},
                                    Rgb{0, 0.12, 0.25}, s, 42.0,
                                    opt.auxStrokeOn);
          en.align = zh.align; en.lineHeight = zh.lineHeight;
          elements.push_back(textElement(ids, "English", translation,
            marginX, y, boxW, m.enSize * kEnBoxRatio, en));
        }  // empty translation: layer height reserved, no element written
        y += m.enSize * kEnBoxRatio;
      }
      if (i + 1 < n) y += m.lineGap + opt.paraSpacing * s;
    }
    if (opt.showNextLine && !page.isTitlePage && !page.isScrollPage) {
      // 段末三档（auto/none/custom）与预览/.pptx 共用解析（beta.7）
      std::string nxText = resolveNextLineText(
          pages, pageIdx, opt.nextLineCustom, opt.nextLineMode);
      if (!nxText.empty()) {
        TextStyle nx; nx.fontName = eff.fontName; nx.fontFamily = eff.fontFamily;
        nx.fontSize = opt.nextLineSize * s;
        nx.color = opt.nextLineColor ? *opt.nextLineColor : eff.color;
        if (!opt.nextLineColor) {
          nx.color.r *= 0.75; nx.color.g *= 0.75; nx.color.b *= 0.75;
        }
        nx.bold = false; nx.italic = eff.italic;
        nx.strokeColor = eff.strokeColor;
        // 描边跟随开关（beta.8）：跟随且主描边关=无描边；跟随且开=
        // 随主描边宽等比；不跟随=旧固定细描边。
        nx.strokeW = !opt.nextLineStrokeFollow
            ? 1.5 * s
            : (eff.strokeWidthAt720 > 0
                   ? eff.strokeWidthAt720 * nx.fontSize / 100.0
                   : 0.0);
        const auto nxPlace = nextLinePlacement(
            opt.nextLinePos, opt.canvasW, opt.canvasH, opt.marginL,
            opt.marginT, opt.marginR, opt.marginB, opt.nextLineSize);
        nx.align = nxPlace.align; nx.shadowOff = true;
        const auto nxFit = fitNextLine(nextLineDisplayText(nxText), nx.fontSize, nxPlace.w);
        nx.fontSize = nxFit.fontSize; nxText = nxFit.text;
        TextScrollerSettings nxScroller = opt.textScroller;
        if (!nxScroller.onNextLine) nxScroller.enabled = false;
        elements.push_back(textElement(ids, "NextLine", nxText, nxPlace.x,
                                       nxPlace.y, nxPlace.w, nxPlace.h, nx,
                                       &nxScroller));
      }
    }
    // 段落标签滚动对象（beta.8 可选）：仅启用且选标签时加小字元素
    if (opt.textScroller.enabled && opt.textScroller.onLabel &&
        !page.isTitlePage && !page.isScrollPage &&
        !page.sectionName.empty()) {
      TextStyle lb; lb.fontName = eff.fontName; lb.fontFamily = eff.fontFamily;
      lb.fontSize = 28 * s; lb.color = eff.color; lb.bold = true;
      lb.align = TextAlign::Left; lb.shadowOff = true;
      lb.strokeColor = eff.strokeColor; lb.strokeW = 0;
      elements.push_back(textElement(
          ids, "SectionLabel",
          localizedSectionLabel(page.sectionName, opt.labelLang),
          40 * s, 24 * s, opt.canvasW - 80 * s, 40 * s, lb,
          &opt.textScroller));
    }
    // 自定义提示滚动对象（beta.8）：选自定义且文本非空时底部元素
    if (opt.textScroller.enabled && opt.textScroller.onCustom &&
        !page.isScrollPage && !opt.customNoticeText.empty()) {
      TextStyle cn; cn.fontName = eff.fontName; cn.fontFamily = eff.fontFamily;
      cn.fontSize = 28 * s; cn.color = eff.color; cn.bold = false;
      cn.align = TextAlign::Center; cn.shadowOff = true;
      cn.strokeColor = eff.strokeColor; cn.strokeW = 0;
      elements.push_back(textElement(
          ids, "CustomNotice", opt.customNoticeText, 40 * s,
          opt.canvasH - 64 * s, opt.canvasW - 80 * s, 40 * s, cn,
          &opt.textScroller));
    }
    // Slide {1 elements, 5 background_color, 6 size, 7 uuid}
    Bytes slide;
    for (auto& e : elements) lenField(slide, 1, e);
    lenField(slide, 5, colorMsg(Rgb{0,0,0}, 1.0));
    Bytes sz; dblField(sz, 1, opt.canvasW); dblField(sz, 2, opt.canvasH);
    lenField(slide, 6, sz); lenField(slide, 7, uuidMsg(ids.next()));
    // PresentationSlide {1 base_slide, 5 transition (title page only)}
    Bytes presSlide; lenField(presSlide, 1, slide);
    if (page.isTitlePage && eff.transition != TransitionKind::None)
      lenField(presSlide, 5, transitionMsg(ids, eff.transition,
                                           eff.transitionDuration));
    Bytes actSlide; lenField(actSlide, 2, presSlide);
    // Action {1 uuid, 3 label (title+media only), 6 isEnabled, 9 type=11, 23 slide}
    // 对齐真实样件（2026-12-21 用户定）：slide action 的 label 只在
    // 歌名页挂媒体的 cue 上出现，文本 = 媒体名、无颜色字段；歌词页
    // slide action 不带段落名 label。段落分组仍由 Cue 名（字段 2）与
    // CueGroup（名/分组色/快捷键）承载，逐段色只进 CueGroup。
    const bool attachMedia = page.isTitlePage && opt.media.has_value();
    Bytes act; lenField(act, 1, uuidMsg(ids.next()));
    // 同 cue 有媒体才有 label（样件《读经》4 cue 全有媒体全有 label）：
    // 歌名媒体优先，其次每页背景媒体；无媒体歌词页不带。
    if (attachMedia || opt.backgroundMedia) {
      Bytes label;
      strField(label, 2, mediaDisplayName(
          attachMedia ? *opt.media : *opt.backgroundMedia));
      lenField(act, 3, label);
    }
    varField(act, 6, 1); varField(act, 9, 11); lenField(act, 23, actSlide);
    std::string cueUuid = ids.next();
    const auto sampleGroup =
        sampleGroupFor(page.sectionName, page.isTitlePage, opt.labelLang);
    std::string group = sampleGroup
        ? sampleGroup->name
        : (page.sectionName.empty()
               ? "歌词"
               : localizedSectionLabel(page.sectionName, opt.labelLang));
    // Cue {1 uuid, 2 name, 10 actions (slide first, media after), 12 isEnabled}
    Bytes cue; lenField(cue, 1, uuidMsg(cueUuid)); strField(cue, 2, group);
    lenField(cue, 10, act);
    if (attachMedia) lenField(cue, 10, mediaAction(ids, *opt.media));
    if (opt.backgroundMedia)
      lenField(cue, 10, mediaAction(ids, *opt.backgroundMedia));
    varField(cue, 12, 1);
    cues.push_back({cueUuid, group,
                    page.isTitlePage ? group : page.sectionName,
                    sampleGroup ? sampleGroup->appId : std::string(), cue});
  }

  Bytes pres;
  // ApplicationInfo 对齐 ProPresenter 21.4.2 样件（beta.8，不考虑
  // 7.16）：platform=2 Windows / platform_version 10 build 19041 /
  // application=1 / application_version 21.4.2 build 352584193。
  Bytes appInfo; varField(appInfo, 1, 2);
  { Bytes pv; varField(pv, 1, 10); strField(pv, 4, "19041");
    lenField(appInfo, 2, pv); }
  varField(appInfo, 3, 1);
  { Bytes av; varField(av, 1, 21); varField(av, 2, 4); varField(av, 3, 2);
    strField(av, 4, "352584193"); lenField(appInfo, 4, av); }
  lenField(pres, 1, appInfo);
  lenField(pres, 2, uuidMsg(ids.next()));
  strField(pres, 3, song.title);
  // Background {1 color}
  Bytes bg; lenField(bg, 1, colorMsg(Rgb{0,0,0}, 1.0));
  lenField(pres, 8, bg);
  // CueGroups: 按分组名聚合（Group 字段见下方写出注释）
  std::vector<std::string> groupNames;
  for (auto& c : cues) if (std::find(groupNames.begin(), groupNames.end(), c.group) == groupNames.end()) groupNames.push_back(c.group);
  // 分组颜色+快捷键（1.1.0 单表生成，源 model.cpp kSectionClasses）：
  // 真实样件口径保留（主歌 A/主歌二 S/主歌三 D/副歌 C/预副歌 P/桥 B/
  // 前奏 I/间奏 N/尾声 O/独唱 L/合唱 H/说唱 R），主歌四起 F/G/H/J…，
  // Post-Chorus 独立 T（旧版含 Chorus 子串误落 C 再顺延，已修），
  // Rap 多语言/繁体/新段类各有默认字母。冲突分配先预留全部默认键，
  // 重复组（Rap1/Rap2、副歌/Final Chorus）挑未用字母，不级联挤占
  // 他人默认键（旧 ++ 顺延会把 Rap2 挤到主歌二的 S）。
  struct GroupStyle { Rgb color{0.5, 0.5, 0.5}; bool hasColor = true; int preferredKey = 0; bool userKey = false; };
  std::vector<GroupStyle> groupStyles;
  for (auto& gname : groupNames) {
    GroupStyle st;
    if (gname == "歌名") {
      // 样件歌名组无 color/hot_key 字段（21 语义对齐）；用户逐段
      // 色（下方 labelColors）设了才写。
      st.hasColor = false;
    } else {
      // 差异化配色（beta.7）：与预览/.pptx 共用 resolveSectionLabelColor
      // （类覆盖>单表类色>other 回退，主歌二/三渐深在解析内）。
      std::map<std::string, std::array<double, 3>> overrides;
      for (const auto& [k, v] : opt.labelClassColors)
        overrides[k] = {v.r, v.g, v.b};
      double r = 0.5, g = 0.5, bcol = 0.5;
      resolveSectionLabelColor(gname, overrides, &r, &g, &bcol);
      st.color = Rgb{r, g, bcol};
      st.preferredKey = sectionHotKeyForLabel(gname);
    }
    // 审计 F02/C③：原文名双查；逐段用户色优先于全局标签背景色
    // （此前背景色恒在最后刷掉全部分组色与用户逐段色）。
    std::string origName = gname;
    for (auto& c : cues)
      if (c.group == gname) { origName = c.origGroup; break; }
    auto lc = opt.labelColors.find(origName);
    if (lc == opt.labelColors.end()) lc = opt.labelColors.find(gname);
    if (lc != opt.labelColors.end()) {
      st.color = lc->second;  // 逐段用户色最高优先
      st.hasColor = true;
    }
    else if (opt.labelBgColor && gname != "歌名" &&
             !classifySectionLabel(origName).found &&
             !classifySectionMarker(origName).found &&
             !classifySectionLabel(gname).found &&
             !classifySectionMarker(gname).found &&
             opt.labelClassColors.find("other") ==
                 opt.labelClassColors.end())
      // 旧单一标签背景色只作未知段落回退，不再刷掉各段落类差异色。
      st.color = *opt.labelBgColor;
    auto hk = opt.labelHotKeys.find(origName);
    if (hk == opt.labelHotKeys.end()) hk = opt.labelHotKeys.find(gname);
    if (hk == opt.labelHotKeys.end()) {
      // beta.7 下拉可选：按段落类存键（verse/chorus/…/other），
      // 段落名叫 Verse 1/主歌一都命中同一类设置。
      SectionLabelInfo info = classifySectionLabel(origName);
      if (!info.found) info = classifySectionMarker(origName);
      if (!info.found) info = classifySectionLabel(gname);
      if (!info.found) info = classifySectionMarker(gname);
      hk = opt.labelHotKeys.find(info.found ? info.classId
                                            : std::string("other"));
    }
    if (hk != opt.labelHotKeys.end()) {
      if (hk->second == "none" || hk->second == "-") {
        st.preferredKey = 0;  // 下拉选「无」：明确不要快捷键
        st.userKey = true;
      } else if (hk->second.size() == 1) {
        char c = hk->second[0];
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        if (c >= 'A' && c <= 'Z') { st.preferredKey = c - 'A' + 1; st.userKey = true; }
      }
    }
    groupStyles.push_back(st);
  }
  std::vector<int> assignedKeys(groupNames.size(), 0);
  {
    std::vector<int> reserved, used;
    for (auto& st : groupStyles)
      if (st.preferredKey) reserved.push_back(st.preferredKey);
    auto takePreferred = [&](bool userOnly) {
      for (size_t i = 0; i < groupNames.size(); ++i) {
        int k = groupStyles[i].preferredKey;
        if (!k || assignedKeys[i]) continue;
        if (userOnly != groupStyles[i].userKey) continue;
        if (std::find(used.begin(), used.end(), k) != used.end()) continue;
        assignedKeys[i] = k;
        used.push_back(k);
      }
    };
    takePreferred(true);   // 用户显式快捷键优先
    takePreferred(false);  // 其次单表默认键
    // 重复默认键的组挑未用字母（避开全部预留键，键盘行优先）
    static const int kFallback[] = {1, 19, 4, 6, 7, 8, 10, 11, 12,
                                    17, 23, 5, 18, 20, 25, 21, 9, 15, 16,
                                    26, 24, 3, 22, 2, 14, 13};
    for (size_t i = 0; i < groupNames.size(); ++i) {
      if (!groupStyles[i].preferredKey || assignedKeys[i]) continue;
      for (int k : kFallback) {
        if (std::find(reserved.begin(), reserved.end(), k) != reserved.end())
          continue;
        if (std::find(used.begin(), used.end(), k) != used.end()) continue;
        assignedKeys[i] = k;
        used.push_back(k);
        break;
      }
      if (!assignedKeys[i])  // 预留占满时退而求其次：任一未用字母
        for (int k = 1; k <= 26; ++k)
          if (std::find(used.begin(), used.end(), k) == used.end()) {
            assignedKeys[i] = k;
            used.push_back(k);
            break;
          }
    }
  }
  std::vector<std::pair<std::string, std::string>> groupUuids;  // 名->uuid
  std::vector<Bytes> cueGroupMsgs;
  for (size_t gi = 0; gi < groupNames.size(); ++gi) {
    const std::string& gname = groupNames[gi];
    std::string groupUuid = ids.next();
    groupUuids.push_back({gname, groupUuid});
    // Group {1 uuid, 2 name, 3 color, 4 hot_key{1 code},
    //        5 application_group_identifier{1 uuid},
    //        6 application_group_name}（21.4.2 样件字段序）
    Bytes group; lenField(group, 1, uuidMsg(groupUuid)); strField(group, 2, gname);
    if (groupStyles[gi].hasColor)
      lenField(group, 3, colorMsg(groupStyles[gi].color, 1.0));
    if (assignedKeys[gi]) {
      Bytes hot; varField(hot, 1, assignedKeys[gi]); lenField(group, 4, hot);
    }
    std::string appId;
    for (auto& c : cues)
      if (c.group == gname && !c.appId.empty()) { appId = c.appId; break; }
    if (!appId.empty()) lenField(group, 5, uuidMsg(appId));
    strField(group, 6, gname);
    Bytes cg; lenField(cg, 1, group);
    for (auto& c : cues) if (c.group == gname) lenField(cg, 2, uuidMsg(c.uuid));
    cueGroupMsgs.push_back(cg);
  }
  // 编排（10 selected_arrangement / 11 arrangements）：默认单个 Master
  // 含全部分组、selected 指向它（Electron + sample-zanmei 同形）；
  // 多编排按 opt.arrangements，groupNames 空=全部分组、未知分组跳过。
  if (opt.writeArrangement) {
    std::vector<ArrangementSettings> arrs = opt.arrangements;
    if (arrs.empty()) arrs.push_back(ArrangementSettings{});
    std::vector<std::pair<std::string, Bytes>> arrMsgs;  // 名->消息
    std::string selectedUuid;
    for (auto& a : arrs) {
      std::string arrUuid = ids.next();
      if (selectedUuid.empty() ||
          (!opt.selectedArrangement.empty() &&
           a.name == opt.selectedArrangement))
        selectedUuid = arrUuid;
      Bytes arr; lenField(arr, 1, uuidMsg(arrUuid));
      strField(arr, 2, a.name.empty() ? "Master" : a.name);
      std::vector<std::string> names = a.groupNames;
      if (names.empty()) names = groupNames;
      for (auto& gn : names) {
        // 编排里写主歌一/主歌1/Verse 1 都命中样件组名主歌1。
        std::string want = gn;
        if (auto sg = sampleGroupFor(gn, gn == "歌名", "")) want = sg->name;
        for (auto& gu : groupUuids)
          if (gu.first == want) lenField(arr, 3, uuidMsg(gu.second));
      }
      arrMsgs.push_back({a.name, arr});
    }
    lenField(pres, 10, uuidMsg(selectedUuid));
    for (auto& am : arrMsgs) lenField(pres, 11, am.second);
  }
  for (auto& cg : cueGroupMsgs) lenField(pres, 12, cg);
  for (auto& c : cues) lenField(pres, 13, c.cue);
  if (!opt.ccli.empty()) {
    Bytes ccli;
    strField(ccli, 1, opt.ccli.author);
    strField(ccli, 2, opt.ccli.artist);
    strField(ccli, 3, opt.ccli.songTitle.empty() ? song.title : opt.ccli.songTitle);
    strField(ccli, 4, opt.ccli.publisher);
    if (opt.ccli.year) varField(ccli, 5, (uint64_t)opt.ccli.year);
    if (opt.ccli.number) varField(ccli, 6, (uint64_t)opt.ccli.number);
    lenField(pres, 14, ccli);
  }
  // 时间线（17 Timeline）：默认 duration=300 与 21.4.2 真实样件同形；
  // 触发点只写 cues_v2(11)（Timeline.Cue{1 trigger_time,2 cue_id,
  // 3 name}），不写旧 cues(1) 防两表合并重复触发（未真机验）。
  if (opt.writeTimeline) {
    Bytes tl;  // 字段序 5/6/9/10/11（parse->serialize 逐字节口径）
    if (opt.timelineDuration > 0) dblField(tl, 5, opt.timelineDuration);
    if (opt.timelineLoop) varField(tl, 6, 1);
    if (opt.timelineTimecodeEnable) varField(tl, 9, 1);
    if (opt.timelineTimecodeOffset != 0)
      dblField(tl, 10, opt.timelineTimecodeOffset);
    for (auto& tc : opt.timelineCues) {
      if (tc.pageIndex < 0 || tc.pageIndex >= (int)cues.size()) continue;
      Bytes cue; dblField(cue, 1, tc.triggerTime);
      lenField(cue, 2, uuidMsg(cues[tc.pageIndex].uuid));
      strField(cue, 3, tc.name.empty() ? cues[tc.pageIndex].group : tc.name);
      lenField(tl, 11, cue);
    }
    lenField(pres, 17, tl);
  }
  return pres;
}
}
