#include "lyriccore/protheme_export.hpp"
#include "lyriccore/utf8.hpp"
#include "lyriccore/zip.hpp"
#include "proto_wire.hpp"
#include <algorithm>
namespace lyriccore {
namespace {
using namespace wire;

// 15 张 slide 名（照 Electron PROTHEME_SLIDE_NAMES 顺序）。
const char* const kSlideNames[15] = {
    "Title", "Alternate Title", "Main Point", "List", "General Text",
    "Two Columns", "Media", "Media + General Text", "Scripture", "Quote",
    "Countdown", "Fullscreen Lyrics", "Lower Third Lyrics",
    "Lower Third Title", "Lower Third Scripture"};

// 一层样式（基准层或生效层或中性默认）的完整字段。
struct LayerStyle {
  std::string fontFamily;
  double size = 44;
  Rgb color{1, 1, 1};
  bool bold = false;
  bool italic = false;
  TextAlign align = TextAlign::Center;
  double lineHeight = 1.0;
  double strokeWidth = 0;
  Rgb strokeColor{1, 1, 1};
};

std::string stripSpaces(const std::string& s) {
  std::string o;
  for (char c : s) if (c != ' ') o += c;
  return o;
}
// Font {1 name=family去空格, 2 size, 9 family=同 name, 10 face}。
// 不写 bold(8)/italic(4)，粗细斜体由 face 表达（照 Electron
// prothemeFontMsg 注释 E1/E2/G6/H5：psName 不写入 Font）。
Bytes fontMsg(const LayerStyle& st) {
  std::string nm = stripSpaces(st.fontFamily);
  const char* face = st.bold && st.italic ? "Bold Italic"
                   : st.bold ? "Bold" : st.italic ? "Italic" : "Regular";
  Bytes font; strField(font, 1, nm); dblField(font, 2, st.size);
  strField(font, 9, nm); strField(font, 10, face);
  return font;
}
// Attributes {1 font, 3 text_solid_fill, 4 underline_style（空）,
//   6 paragraph_style{1 alignment, 5 line_height_multiple,
//                     13 text_list（空）},
//   9 strikethrough_style（空）, 11 stroke_width, 12 stroke_color（描边>0 时）,
//   13 custom_attributes{1 range, 12 original_font=生效层字体}}
// capitalization(2) 省略 = 默认 NONE（照 Electron E4；写 1 会全大写）。
Bytes attrsMsg(const LayerStyle& base, const LayerStyle& eff,
               const std::string& text) {
  Bytes para; varField(para, 1, (uint64_t)base.align);
  dblField(para, 5, base.lineHeight); lenField(para, 13, Bytes{});
  Bytes attr; lenField(attr, 1, fontMsg(base));
  lenField(attr, 3, colorMsg(base.color));
  lenField(attr, 4, Bytes{});
  lenField(attr, 6, para);
  lenField(attr, 9, Bytes{});
  if (base.strokeWidth > 0) {
    dblField(attr, 11, base.strokeWidth);
    lenField(attr, 12, colorMsg(base.strokeColor));
  }
  if (!text.empty()) {
    Bytes range; varField(range, 1, 0); varField(range, 2, charCount(text));
    Bytes custom; lenField(custom, 1, range);
    lenField(custom, 12, fontMsg(eff));
    lenField(attr, 13, custom);
  }
  return attr;
}
// Shadow {2 angle, 3 offset, 4 radius, 5 color, 6 opacity}（主题原值）。
Bytes shadowMsg(const ThemeStyle& theme) {
  Bytes o; dblField(o, 2, theme.shadow.angle);
  dblField(o, 3, theme.shadow.offset); dblField(o, 4, theme.shadow.radius);
  lenField(o, 5, colorMsg(hexToRgb(theme.shadow.colorHex)));
  dblField(o, 6, theme.shadow.opacity);
  return o;
}
// 文本元素（无 name，照 Electron prothemeTextElem）：
// GraphicsElement {1 uuid, 3 bounds, 5 opacity=1,
//   10 stroke{2 width,3 color}（歌词 slide 且描边>0）, 11 shadow（歌词 slide）,
//   13 text{3 attributes（基准层）, 5 rtf_data（生效层，core/rtf 三坑）,
//           6 vertical_alignment=1, 7 scale_behavior=1（展开以适应文本）,
//           8 margins（空）, 9 is_superscript_standardized=1}}
Bytes textElement(UuidSource& ids, const LayerStyle& base,
                  const LayerStyle& eff, const std::string& text,
                  double x, double y, double w, double h,
                  const ThemeStyle* fxTheme) {
  RtfStyle rs;
  rs.fontName = eff.fontFamily; rs.size = eff.size; rs.color = eff.color;
  rs.strokeColor = base.strokeColor; rs.strokeWidth = base.strokeWidth;
  rs.bold = eff.bold; rs.italic = eff.italic; rs.align = eff.align;
  rs.lineHeight = eff.lineHeight; rs.boxWidth = w;
  std::string rtf = makeRtf(text, rs);
  Bytes txt; lenField(txt, 3, attrsMsg(base, eff, text));
  lenField(txt, 5, Bytes(rtf.begin(), rtf.end()));
  varField(txt, 6, 1); varField(txt, 7, 1);
  lenField(txt, 8, Bytes{}); varField(txt, 9, 1);

  Bytes el; lenField(el, 1, uuidMsg(ids.next()));
  lenField(el, 3, boundsMsg(x, y, w, h)); dblField(el, 5, 1.0);
  if (fxTheme && base.strokeWidth > 0) {
    Bytes stroke; dblField(stroke, 2, base.strokeWidth);
    lenField(stroke, 3, colorMsg(base.strokeColor));
    lenField(el, 10, stroke);
  }
  if (fxTheme && fxTheme->hasShadow) lenField(el, 11, shadowMsg(*fxTheme));
  lenField(el, 13, txt);
  return el;
}
// Template.Slide {1 base_slide, 2 name}；
// base_slide = Slide {1 elements（wrapper）, 6 size, 7 uuid}；
// wrapper = Slide.Element {1 element, 4 info=3,
//   9 text_scroller{2 scroll_rate=0.5, 3 should_repeat=1,
//                   4 repeat_distance=0.06172839506172839}}
// （scroller 值照 Electron prothemeSlide 样本）。
Bytes templateSlide(UuidSource& ids, const std::string& name,
                    const Bytes& element, double canvasW, double canvasH) {
  Bytes scroller; dblField(scroller, 2, 0.5); varField(scroller, 3, 1);
  dblField(scroller, 4, 0.06172839506172839);
  Bytes wrapper; lenField(wrapper, 1, element); varField(wrapper, 4, 3);
  lenField(wrapper, 9, scroller);
  Bytes size; dblField(size, 1, canvasW); dblField(size, 2, canvasH);
  Bytes slide; lenField(slide, 1, wrapper);
  lenField(slide, 6, size); lenField(slide, 7, uuidMsg(ids.next()));
  Bytes out; lenField(out, 1, slide); strField(out, 2, name);
  return out;
}
// ApplicationInfo 样本值（Electron PROTHEME_HEADER_BYTES 解码）：
// {1 platform=1 macOS, 2 platform_version{1:12, 2:3},
//  3 application=1 ProPresenter,
//  4 application_version{1:7, 2:11, 4:"111816149"}}
Bytes applicationInfoMsg() {
  Bytes platformVersion; varField(platformVersion, 1, 12);
  varField(platformVersion, 2, 3);
  Bytes appVersion; varField(appVersion, 1, 7); varField(appVersion, 2, 11);
  strField(appVersion, 4, "111816149");
  Bytes info; varField(info, 1, 1); lenField(info, 2, platformVersion);
  varField(info, 3, 1); lenField(info, 4, appVersion);
  return info;
}
}  // namespace

std::vector<uint8_t> exportProTheme(
    const ThemeStyle& theme, double canvasW, double canvasH,
    const std::optional<ProThemeEffectiveStyle>& effective,
    const std::vector<std::string>& uuids) {
  UuidSource ids{uuids};
  const double sx = canvasW / 1920.0, sy = canvasH / 1080.0;

  // 基准层 = 主题原值；生效层 = 基准 + effective 覆盖。
  LayerStyle base;
  base.fontFamily = theme.fontFamily; base.size = theme.size;
  base.color = theme.color(); base.bold = theme.bold;
  base.italic = theme.italic; base.align = theme.align;
  base.lineHeight = theme.lineHeight; base.strokeWidth = theme.strokeWidth;
  base.strokeColor = theme.strokeColor();
  LayerStyle eff = base;
  std::string effText = "Lyrics";
  if (effective) {
    effText = effective->text;
    if (effective->fontFamily) eff.fontFamily = *effective->fontFamily;
    if (effective->size) eff.size = *effective->size;
    if (effective->color) eff.color = *effective->color;
    if (effective->bold) eff.bold = *effective->bold;
    if (effective->italic) eff.italic = *effective->italic;
    if (effective->align) eff.align = *effective->align;
    if (effective->lineHeight) eff.lineHeight = *effective->lineHeight;
  }
  // 中性默认（其余 13 张）：Arial 44 白色居中、无描边无阴影。
  LayerStyle neutral;
  neutral.fontFamily = "Arial"; neutral.size = 44;

  // Template.Document {1 application_info, 3 slides x15}
  Bytes doc; lenField(doc, 1, applicationInfoMsg());
  for (const char* nameC : kSlideNames) {
    std::string name = nameC;
    bool isLyrics = name == "Fullscreen Lyrics" ||
                    name == "Lower Third Lyrics";
    Bytes element;
    if (isLyrics) {
      element = textElement(ids, base, eff, effText,
                            150 * sx, 487 * sy, 1620 * sx, 106 * sy, &theme);
    } else {
      element = textElement(ids, neutral, neutral, name,
                            150 * sx, 300 * sy, 1620 * sx, 300 * sy, nullptr);
    }
    lenField(doc, 3, templateSlide(ids, name, element, canvasW, canvasH));
  }

  std::vector<ZipEntry> entries = {
      {theme.name + (effective ? effective->nameSuffix : std::string()) + "/Theme", doc, false},
      {theme.name + (effective ? effective->nameSuffix : std::string()) + "/Assets/", {}, true},
  };
  return zipStored(entries, /*fixedTimestamp=*/true);
}
}  // namespace lyriccore
