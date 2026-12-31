#include "lyriccore/protheme_export.hpp"
#include "lyriccore/utf8.hpp"
#include "lyriccore/zip.hpp"
#include "proto_wire.hpp"
#include "export_sanitize.hpp"
#include <cmath>
#include <algorithm>
namespace lyriccore {
namespace {
// 审计 F14：主题名/后缀含 / \ .. 时消毒，包内路径不越界、不破结构。
std::string sanitizeThemeDir(std::string v) {
  for (char& c : v)
    if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
        c == '"' || c == '<' || c == '>' || c == '|')
      c = '_';
  while (!v.empty() && (v.front() == '.' || v.front() == ' '))
    v.erase(v.begin());
  while (!v.empty() && (v.back() == '.' || v.back() == ' ')) v.pop_back();
  return v.empty() ? std::string("Theme") : v;
}
using namespace wire;

// 15 张 slide 名（照 Electron PROTHEME_SLIDE_NAMES 顺序，1.1.0 不增删不改名）。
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
  std::optional<TextGradient> gradient;  // 主题渐变（2026-12-31 补齐）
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
  if (st.italic) varField(font, 4, 1);
  varField(font, 8, st.bold ? 1 : 0);  // 显式0/1（21.4.2 样件口径）
  strField(font, 9, sanitizeUtf8(st.fontFamily)); strField(font, 10, face);
  return font;
}
// GradientFill {1 gradient{2 angle, 4 stops{1 color}}}，与 .pro
// 同口径（样件：type/stops.position 不写，两色靠顺序）。
Bytes gradientFillMsg(const TextGradient& gr) {
  Bytes gradient; dblField(gradient, 2, gr.angle);
  for (Rgb c : {gr.start, gr.end}) {
    Bytes stop; lenField(stop, 1, colorMsg(c));
    lenField(gradient, 4, stop);
  }
  Bytes fill; lenField(fill, 1, gradient); return fill;
}
// Attributes {1 font, 3 text_solid_fill / 14 text_gradient_fill,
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
  // 主题渐变双处写（元素级 14 + 逐段 custom 5，与 .pro/.pptx 一致）；
  // 此前只写纯色、渐变被丢弃（2026-12-31 第11项）。fill oneof
  // 二选一：有渐变不写 text_solid_fill(3)。
  if (!base.gradient) lenField(attr, 3, colorMsg(base.color));
  lenField(attr, 4, Bytes{});
  lenField(attr, 6, para);
  lenField(attr, 9, Bytes{});
  dblField(attr, 11, base.strokeWidth);  // 显式0（21.4.2）
  lenField(attr, 12, colorMsg(base.strokeColor));
  if (!text.empty()) {
    Bytes range; varField(range, 1, 0); varField(range, 2, charCount(text));
    Bytes custom; lenField(custom, 1, range);
    lenField(custom, 12, fontMsg(eff));
    lenField(attr, 13, custom);
    if (base.gradient) {
      Bytes gradCustom; lenField(gradCustom, 1, range);
      lenField(gradCustom, 5, gradientFillMsg(*base.gradient));
      lenField(attr, 13, gradCustom);
    }
  }
  if (base.gradient) lenField(attr, 14, gradientFillMsg(*base.gradient));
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
// RTF 多行换行：真实 .proTheme 样件（NPCC Styles）行间为「反斜杠+换行」
// 的 RTF line break；core/rtf 转义只留裸换行（RTF 规范下会被忽略），
// 故示例页 RTF 在此把裸换行补成反斜杠+换行。生成的 RTF 其余部分无裸
// 换行，此替换只作用于示例文本的行间。
std::string rtfLineBreaks(const std::string& rtf) {
  std::string o;
  o.reserve(rtf.size() + 16);
  for (char c : rtf) {
    if (c == '\n') o += char(92);  // 反斜杠
    o += c;
  }
  return o;
}
// 文本元素（无 name，照 Electron prothemeTextElem）：
// GraphicsElement {1 uuid, 3 bounds, 5 opacity=1,
//   10 stroke{2 width,3 color}（歌词 slide 且描边>0）, 11 shadow（歌词 slide）,
//   13 text{3 attributes（基准层）, 5 rtf_data（生效层，core/rtf 三坑）,
//           6 vertical_alignment=1, 7 scale_behavior=1（展开以适应文本）,
//           8 margins（空）, 9 is_superscript_standardized=1}}
// runs 非空时 RTF 走 makeRtfRuns 多段示例（1.1.0 示例页逐行样式），
// text 须为各 run 文本拼接（custom_attributes range 按此计）。
Bytes textElement(UuidSource& ids, const LayerStyle& base,
                  const LayerStyle& eff, const std::string& text,
                  double x, double y, double w, double h,
                  const ThemeStyle* fxTheme,
                  const std::vector<RtfRun>& runs = {}) {
  RtfStyle rs;
  rs.fontName = eff.fontFamily; rs.size = eff.size; rs.color = eff.color;
  rs.strokeColor = base.strokeColor; rs.strokeWidth = base.strokeWidth;
  rs.bold = eff.bold; rs.italic = eff.italic; rs.align = eff.align;
  rs.lineHeight = eff.lineHeight; rs.boxWidth = w;
  std::string rtf = runs.empty() ? makeRtf(text, rs)
                                 : rtfLineBreaks(makeRtfRuns(runs, rs));
  Bytes txt; lenField(txt, 3, attrsMsg(base, eff, text));
  lenField(txt, 5, Bytes(rtf.begin(), rtf.end()));
  varField(txt, 6, 1); varField(txt, 7, 1);
  lenField(txt, 8, Bytes{}); varField(txt, 9, 1);
  strField(txt, 11, " \xe2\x80\xa2 ");
  { Bytes chord; varField(chord, 1, 2); lenField(txt, 12, chord); }

  Bytes el; lenField(el, 1, uuidMsg(ids.next()));
  lenField(el, 3, boundsMsg(x, y, w, h)); dblField(el, 5, 1.0);
  if (fxTheme && base.strokeWidth > 0) {
    Bytes stroke; dblField(stroke, 2, base.strokeWidth);
    lenField(stroke, 3, colorMsg(base.strokeColor));
    lenField(el, 10, stroke);
  }
  if (fxTheme && fxTheme->hasShadow) lenField(el, 11, shadowMsg(*fxTheme));
  lenField(el, 13, txt);
  lenField(el, 14, Bytes{});  // text_line_mask 空壳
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
// ApplicationInfo 对齐 ProPresenter 21.4.2（beta.8，不考虑 7.16）：
// platform=2 Windows / 10 build 19041 / application 21.4.2 build
// 352584193（与 .pro 同口径；旧 Electron 7.11 macOS 样本已弃）。
Bytes applicationInfoMsg() {
  Bytes platformVersion; varField(platformVersion, 1, 10);
  strField(platformVersion, 4, "19041");
  Bytes appVersion; varField(appVersion, 1, 21);
  varField(appVersion, 2, 4); varField(appVersion, 3, 2);
  strField(appVersion, 4, "352584193");
  Bytes info; varField(info, 1, 2); lenField(info, 2, platformVersion);
  varField(info, 3, 1); lenField(info, 4, appVersion);
  return info;
}

// ---- 1.1.0 示例页（非歌词 13 张）----
// 契约不变（tools/verify_protheme.py 现断言）：每 slide 单元素 info=3、
// 基准层中性默认 Arial 44 白色居中无描边无阴影、RTF 首行 = slide 名。
// 详细化落在生效层 RTF 多段 run：逐行字号/颜色/粗斜/主题字体，覆盖
// 歌名页、拼音、译文、装饰与全部段落（前奏/主歌/预副歌/副歌/后副歌/
// 桥段/Rap/间奏/结尾）；段落色照 .pro 分组色板（pro_export groupStyle），
// 拼音金、译文浅蓝照对照版口径。示例字号由 theme.size 派生并钳制，
// 与中性 44 同为 1920x1080 口径、不随画布缩放（与既有中性/歌词层一致）。
struct ExampleLine {
  std::string text;
  double size;
  Rgb color;
  bool bold = false;
  bool italic = false;
};
struct ExampleSlide {
  double x, y, w, h;  // 1920x1080 基准框
  std::vector<ExampleLine> lines;
};

ExampleSlide exampleSlide(const std::string& name, const ThemeStyle& theme) {
  const Rgb themeColor = theme.color();
  const Rgb dim{0.75, 0.75, 0.75};
  const Rgb pinyin{1, 0.84, 0};          // 拼音金
  const Rgb translation{0.68, 0.85, 1};  // 译文浅蓝
  // 段落色板（与 .pro 分组颜色一致；后副歌 .pro 未单列，取副歌系玫红）
  const Rgb intro{0.4, 0.4, 0.9}, verse{0, 0.47, 0.8}, pre{0.9, 0.5, 0.1};
  const Rgb chorus{0.8, 0, 0.31}, post{0.85, 0.2, 0.45};
  const Rgb bridge{0.2, 0.7, 0.3}, rap{0.9, 0.3, 0.1};
  const Rgb interlude{0.3, 0.6, 0.9}, outro{0.6, 0.2, 0.7};
  auto clampSize = [](double v, double lo, double hi) {
    return std::isfinite(v) ? std::max(lo, std::min(hi, v)) : lo;
  };
  const double heading = clampSize(theme.size * 1.7, 56, 120);
  const double body = clampSize(theme.size * 1.2, 40, 84);
  const double small = clampSize(theme.size * 0.85, 28, 56);
  const double tiny = clampSize(theme.size * 0.65, 22, 40);
  const double huge = clampSize(theme.size * 2.2, 72, 160);

  if (name == "Title")  // 歌名页 + 装饰横线
    return {150, 220, 1620, 640,
            {{"歌名示例 Song Title", heading, themeColor, true},
             {"────────────────", small, dim},
             {"歌手示例 Artist", body, themeColor},
             {"歌名页 Title Page · 装饰随整首最长行统一", tiny, dim}}};
  if (name == "Alternate Title")  // 拼音在上 / 原文 / 译文在下紧贴
    return {150, 220, 1620, 640,
            {{"Gē míng shì lì", small, pinyin},
             {"歌名示例", heading, themeColor, true},
             {"Song Title (Translation 译文示例)", body, translation},
             {"拼音在上 · 原文居中 · 译文在下，紧贴整块入画布", tiny, dim}}};
  if (name == "Main Point")  // 副歌 + 后副歌
    return {150, 200, 1620, 680,
            {{"副歌 Chorus", small, chorus, true},
             {"哈利路亚 赞美祢名", heading, themeColor, true},
             {"Hallelujah, praise Your name", body, translation},
             {"后副歌 Post-Chorus：哈利路亚", small, post, true}}};
  if (name == "List")  // 全部段落索引（段落色板）
    return {150, 140, 1620, 800,
            {{"前奏 Intro", small, intro, true},
             {"主歌 Verse", small, verse, true},
             {"预副歌 Pre-Chorus", small, pre, true},
             {"副歌 Chorus", small, chorus, true},
             {"后副歌 Post-Chorus", small, post, true},
             {"桥段 Bridge", small, bridge, true},
             {"Rap 说唱", small, rap, true},
             {"间奏 Interlude", small, interlude, true},
             {"结尾 Outro", small, outro, true}}};
  if (name == "General Text")  // 主歌 + 逐字拼音 + 译文 + 四角装饰
    return {150, 180, 1620, 720,
            {{"「 主歌 Verse 」", small, verse, true},
             {"Nǐ de cí'ài yǒngyuǎn chángcún", small, pinyin},
             {"祢的慈爱永远长存", body, themeColor, true},
             {"Your love endures forever", small, translation},
             {"我要歌唱祢的恩典", body, themeColor},
             {"装饰「」随字号缩放 · 外扩包住文本 · 不溢出画布", tiny, dim}}};
  if (name == "Two Columns")  // 双栏：主歌/副歌、桥段/Rap
    return {150, 180, 1620, 720,
            {{"左栏 Left │ 右栏 Right", tiny, dim},
             {"主歌 Verse │ 副歌 Chorus", body, themeColor, true},
             {"祢的慈爱永远长存 │ 哈利路亚 赞美祢名", small, themeColor},
             {"桥段 Bridge │ Rap 说唱", body, themeColor, true},
             {"圣灵请祢来 │ 节奏明快 宣告祢的爱", small, themeColor}}};
  if (name == "Media")  // 前奏/间奏媒体页
    return {150, 260, 1620, 560,
            {{"前奏 Intro", body, intro, true},
             {"背景图 / 背景视频示例 Background Media", body, themeColor},
             {"间奏 Interlude：媒体页可不放歌词", small, dim}}};
  if (name == "Media + General Text")  // 结尾 + 译文
    return {150, 220, 1620, 640,
            {{"结尾 Outro", small, outro, true},
             {"愿祢的平安与我们同在", body, themeColor, true},
             {"May Your peace be with us", small, translation}}};
  if (name == "Scripture")  // 经文 + 出处
    return {150, 220, 1620, 640,
            {{"祢的话是我脚前的灯", body, themeColor, false, true},
             {"是我路上的光", body, themeColor, false, true},
             {"诗篇 Psalm 119:105", small, dim}}};
  if (name == "Quote")  // 桥段引文
    return {150, 220, 1620, 640,
            {{"“圣灵请祢来，充满这地”", body, themeColor, false, true},
             {"桥段 Bridge 示例", small, bridge, true},
             {"— 出处示例 Source", tiny, dim}}};
  if (name == "Countdown")  // 倒计时
    return {150, 260, 1620, 560,
            {{"05:00", huge, themeColor, true},
             {"倒计时 Countdown · 前奏 Intro 后开始", small, dim}}};
  if (name == "Lower Third Title")  // 下三分之一歌名页
    return {150, 800, 1620, 200,
            {{"歌名示例 Song Title", body, themeColor, true},
             {"歌手示例 Artist", small, dim}}};
  // Lower Third Scripture：下三分之一经文
  return {150, 800, 1620, 200,
          {{"祢的慈爱永远长存", body, themeColor},
           {"诗篇 Psalm 136:1（出处示例）", small, dim}}};
}
}  // namespace

std::vector<uint8_t> exportProTheme(
    const ThemeStyle& themeIn, double canvasW, double canvasH,
    const std::optional<ProThemeEffectiveStyle>& effectiveIn,
    const std::vector<std::string>& uuids) {
  ThemeStyle theme = themeIn;
  std::optional<ProThemeEffectiveStyle> effective = effectiveIn;
  {
    using namespace exportsanitize;
    clampCanvas(canvasW, canvasH);
    theme.id = sanitizeUtf8(theme.id);
    theme.name = sanitizeUtf8(theme.name);
    theme.fontName = sanitizeUtf8(theme.fontName);
    theme.fontFamily = sanitizeUtf8(theme.fontFamily);
    if (theme.fontFamily.empty()) theme.fontFamily = theme.fontName;
    if (theme.fontFamily.empty()) theme.fontFamily = "Microsoft YaHei";
    theme.size = clampD(theme.size, 8, 400, 70);
    theme.colorHex = sanitizeUtf8(theme.colorHex);
    theme.strokeColorHex = sanitizeUtf8(theme.strokeColorHex);
    theme.align = clampAlign(theme.align);
    theme.lineHeight = clampD(theme.lineHeight, 0.5, 3.0, 1.0);
    theme.strokeWidth = clampD(theme.strokeWidth, 0, 100, 0);
    theme.shadow.angle = clampD(theme.shadow.angle, -360, 720, 315);
    theme.shadow.offset = clampD(theme.shadow.offset, -100, 100, 0);
    theme.shadow.radius = clampD(theme.shadow.radius, 0, 200, 0);
    theme.shadow.opacity = clampD(theme.shadow.opacity, 0, 1, 0.75);
    theme.shadow.colorHex = sanitizeUtf8(theme.shadow.colorHex);
    sanitizeGradient(theme.gradient);
    if (effective) {
      effective->text = sanitizeUtf8(effective->text);
      effective->nameSuffix = sanitizeUtf8(effective->nameSuffix);
      if (effective->fontFamily)
        effective->fontFamily = sanitizeUtf8(*effective->fontFamily);
      if (effective->size)
        effective->size = clampD(*effective->size, 8, 400, 70);
      if (effective->color) effective->color = clampRgb(*effective->color);
      if (effective->align) effective->align = clampAlign(*effective->align);
      if (effective->lineHeight)
        effective->lineHeight = clampD(*effective->lineHeight, 0.5, 3.0, 1.0);
    }
  }
  // 空守卫（2026-12-31 第13项）：主题名或生效示例文本净化后为空
  // 返回空字节=失败信号，不生成空壳 .proTheme 报成功。
  if (trim(theme.name).empty()) return {};
  if (effective && trim(effective->text).empty()) return {};
  UuidSource ids{uuids};
  const double sx = canvasW / 1920.0, sy = canvasH / 1080.0;

  // 基准层 = 主题原值；生效层 = 基准 + effective 覆盖。
  LayerStyle base;
  base.fontFamily = theme.fontFamily; base.size = theme.size;
  base.color = theme.color(); base.bold = theme.bold;
  base.italic = theme.italic; base.align = theme.align;
  base.lineHeight = theme.lineHeight; base.strokeWidth = theme.strokeWidth;
  base.strokeColor = theme.strokeColor();
  base.gradient = theme.gradient;
  LayerStyle eff = base;
  std::string effText = "Lyrics";
  if (effective) {
    effText = effective->text;
    if (effective->fontFamily) eff.fontFamily = *effective->fontFamily;
    if (effective->size) eff.size = *effective->size;
    if (effective->color) {
      eff.color = *effective->color;
      eff.gradient.reset();  // 用户显式纯色覆盖主题渐变
      base.gradient.reset();
    }
    if (effective->bold) eff.bold = *effective->bold;
    if (effective->italic) eff.italic = *effective->italic;
    if (effective->align) eff.align = *effective->align;
    if (effective->lineHeight) eff.lineHeight = *effective->lineHeight;
  }
  // 中性默认（其余 13 张基准层）：Arial 44 白色居中、无描边无阴影。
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
      // 全屏歌词框居中；下三分之一歌词框贴底（1.1.0 分开几何，
      // 此前两张同框）。框宽同为 1620，paperw 口径不变。
      const double y = name == "Lower Third Lyrics" ? 780 : 487;
      const double h = name == "Lower Third Lyrics" ? 220 : 106;
      element = textElement(ids, base, eff, effText,
                            150 * sx, y * sy, 1620 * sx, h * sy, &theme);
    } else {
      // 示例页：首行 slide 名（中性层原样），其后逐行示例 run
      // （主题字体、派生字号、段落/拼音/译文色）。
      ExampleSlide ex = exampleSlide(name, theme);
      std::string text = name;
      std::vector<RtfRun> runs;
      RtfRun label; label.text = name + "\n"; runs.push_back(label);
      for (size_t i = 0; i < ex.lines.size(); ++i) {
        const ExampleLine& ln = ex.lines[i];
        text += "\n" + ln.text;
        RtfRun run;
        run.text = ln.text + (i + 1 < ex.lines.size() ? "\n" : "");
        run.color = ln.color;
        run.bold = ln.bold;
        run.italic = ln.italic;
        run.size = ln.size;
        run.fontName = stripSpaces(theme.fontFamily);
        runs.push_back(run);
      }
      element = textElement(ids, neutral, neutral, text,
                            ex.x * sx, ex.y * sy, ex.w * sx, ex.h * sy,
                            nullptr, runs);
    }
    lenField(doc, 3, templateSlide(ids, name, element, canvasW, canvasH));
  }

  std::vector<ZipEntry> entries = {
      {sanitizeThemeDir(theme.name +
                        (effective ? effective->nameSuffix : std::string())) +
           "/Theme",
       doc, false},
      {sanitizeThemeDir(theme.name +
                        (effective ? effective->nameSuffix : std::string())) +
           "/Assets/",
       {}, true},
  };
  return zipStored(entries, /*fixedTimestamp=*/true);
}
}  // namespace lyriccore
