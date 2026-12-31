#include "lyriccore/rtf.hpp"
#include "lyriccore/utf8.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace lyriccore {
namespace {
std::string esc(const std::string& text) {
  std::string o;
  for (char32_t cp : decodeUtf8(text)) {
    if (cp < 128 && cp != '\\' && cp != '{' && cp != '}') o += static_cast<char>(cp);
    else if (cp < 128) { o += '\\'; o += static_cast<char>(cp); }
    else if (cp < 0x10000) {
      // RTF \uN 是 16 位有符号数：>=32768 写负数形式。
      long v = cp < 32768 ? (long)cp : (long)cp - 65536;
      o += "\\u" + std::to_string(v) + " ?";
    } else {
      // 星平面字符（emoji/扩展汉字等）：拆 UTF-16 代理对，逐个 \uN?；
      // 直接写码点会超 16 位范围，ProPresenter 解析为乱码/丢字。
      char32_t v = cp - 0x10000;
      long hi = 0xD800 + (long)(v >> 10);
      long lo = 0xDC00 + (long)(v & 0x3FF);
      o += "\\u" + std::to_string(hi - 65536) + " ?";
      o += "\\u" + std::to_string(lo - 65536) + " ?";
    }
  }
  return o;
}
double clamp01(double c) {
  return std::isfinite(c) ? std::clamp(c, 0.0, 1.0) : 0.0;
}
long r255(double c) { return std::lround(clamp01(c) * 255); }
long r100k(double c) { return std::lround(clamp01(c) * 100000); }
bool sameColor(Rgb a, Rgb b) {
  return r100k(a.r) == r100k(b.r) && r100k(a.g) == r100k(b.g) &&
         r100k(a.b) == r100k(b.b);
}
std::string colorTblEntry(Rgb c) {
  return "\\red" + std::to_string(r255(c.r)) + "\\green" +
         std::to_string(r255(c.g)) + "\\blue" + std::to_string(r255(c.b));
}
std::string expandedEntry(Rgb c, bool opaque) {
  return "\\csgenericrgb\\c" + std::to_string(r100k(c.r)) + "\\c" +
         std::to_string(r100k(c.g)) + "\\c" + std::to_string(r100k(c.b)) +
         (opaque ? "\\c100000;" : "\\c0;");
}
}  // namespace
std::optional<Rgb> parseHexColor(const std::string& hex) {
  std::string h = hex;
  if (!h.empty() && h[0] == '#') h = h.substr(1);
  if (h.size() != 6) return std::nullopt;
  for (char c : h) {
    bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F');
    if (!ok) return std::nullopt;
  }
  unsigned r = 0, g = 0, b = 0;
  if (std::sscanf(h.c_str(), "%2x%2x%2x", &r, &g, &b) != 3)
    return std::nullopt;
  return Rgb{r / 255.0, g / 255.0, b / 255.0};
}
std::string makeRtfRuns(const std::vector<RtfRun>& runsIn, const RtfStyle& st) {
  std::vector<RtfRun> runs;
  for (const auto& r : runsIn)
    if (!r.text.empty()) runs.push_back(r);
  if (runs.empty()) runs.push_back(RtfRun{});
  // 色表：1 基准文字色、2 描边色、3 背景（扩展表透明）、4+ run 文字色去重。
  // run 颜色与基准/描边/白色背景同值时复用既有下标，不重复进表。
  std::vector<Rgb> colors = {st.color, st.strokeColor, Rgb{1, 1, 1}};
  auto colorIndex = [&](Rgb c) {
    for (size_t i = 0; i < colors.size(); ++i)
      if (sameColor(colors[i], c)) return (int)i + 1;
    colors.push_back(c);
    return (int)colors.size();
  };
  std::vector<std::string> fonts = {st.fontName};
  auto fontIndex = [&](const std::string& name) {
    for (size_t i = 0; i < fonts.size(); ++i)
      if (fonts[i] == name) return (int)i;
    fonts.push_back(name);
    return (int)fonts.size() - 1;
  };
  struct Resolved { const RtfRun* run; int cf; int font; bool bold; bool italic;
                    double size; int strokeCf; };
  std::vector<Resolved> resolved;
  for (const auto& r : runs) {
    Resolved x;
    x.run = &r;
    x.cf = colorIndex(r.color.value_or(st.color));
    x.font = fontIndex(r.fontName.value_or(st.fontName));
    x.bold = r.bold.value_or(st.bold);
    x.italic = r.italic.value_or(st.italic);
    x.size = r.size.value_or(st.size);
    x.strokeCf = r.strokeColor && !sameColor(*r.strokeColor, st.strokeColor)
                     ? colorIndex(*r.strokeColor) : 2;
    resolved.push_back(x);
  }
  std::string o = "{\\rtf0\\ansi\\ansicpg1252{\\fonttbl";
  for (size_t i = 0; i < fonts.size(); ++i) {
    // 字体名转义（审计 F09）：手填字体名含 ; } { \\ 会破 fonttbl 结构；
    // 非 ASCII 走 esc 的 \\u 转义。正常字体名逐字节不变。
    std::string fname;
    for (char c : fonts[i])
      if (c != ';') fname += c;
    o += "\\f" + std::to_string(i) + "\\fnil " + esc(fname) + ";";
  }
  o += "}{\\colortbl";
  for (Rgb c : colors) o += ";" + colorTblEntry(c);
  o += ";}{\\*\\expandedcolortbl;";
  for (size_t i = 0; i < colors.size(); ++i)
    o += expandedEntry(colors[i], i != 2);  // 第 3 项背景透明，其余不透明
  o += "}{\\*\\listtable}{\\*\\listoverridetable}\\uc1";
  o += "\\paperw" + std::to_string(
      (long)(std::clamp(std::isfinite(st.boxWidth) ? st.boxWidth : 0.0,
                         1.0, 100000.0) * 20)) +
       "\\margl0\\margr0\\margt0\\margb0";
  // 对齐/行距与 paragraph_style 同值（主题 align/lh 贯通 RTF run）；
  // 默认 Center/1.0 时与旧版字节一致（\qc、\sl240）。
  const char* alignCode = st.align == TextAlign::Left ? "\\ql"
                        : st.align == TextAlign::Right ? "\\qr" : "\\qc";
  o += "\\pard\\li0\\fi0\\ri0"; o += alignCode;
  o += "\\sb0\\sa0\\sl" + std::to_string(std::lround(
      std::clamp(std::isfinite(st.lineHeight) ? st.lineHeight : 1.0,
                 0.1, 10.0) * 240)) +
       "\\slmult1\\slleading200";
  o += "\\f0"; o += st.bold ? "\\b" : "\\b0";
  o += st.italic ? "\\i" : "\\i0";
  o += "\\ul0\\strike0\\fs" + std::to_string((long)(
      std::clamp(std::isfinite(st.size) ? st.size : 0.0, 1.0, 2000.0) * 2));
  o += "\\expnd" + std::to_string((long)(st.kerning * 4)) +
       "\\expndtw" + std::to_string((long)(st.kerning * 20));
  o += "\\CocoaLigature1\\cf1\\strokewidth" +
       std::to_string((long)(std::clamp(
           std::isfinite(st.strokeWidth) ? st.strokeWidth : 0.0,
           0.0, 500.0) * 20));
  o += "\\strokec2\\nosupersub\\ulc0\\highlight3\\cb3";
  o += " ";  // 分隔空格：防首词被吃（RTF 三坑之二）
  // 当前状态 = 头部基准控制字；逐 run 只写变化项。
  int curCf = 1, curFont = 0, curStrokeCf = 2;
  bool curBold = st.bold, curItalic = st.italic;
  double curSize = st.size, curOffsetY = 0, curSpacing = st.kerning;
  int curTransform = 0;
  for (const auto& x : resolved) {
    std::string ctrl;
    if (x.font != curFont) ctrl += "\\f" + std::to_string(x.font);
    if (x.bold != curBold) ctrl += x.bold ? "\\b" : "\\b0";
    if (x.italic != curItalic) ctrl += x.italic ? "\\i" : "\\i0";
    if (x.size != curSize) {
      ctrl += "\\fs" + std::to_string((long)(x.size * 2));
      // 描边宽随 run 字号等比（strokewidth 口径不变）；描边色恒 \strokec2
      double sw = st.size > 0 ? st.strokeWidth * x.size / st.size
                              : st.strokeWidth;
      ctrl += "\\strokewidth" + std::to_string((long)(sw * 20)) + "\\strokec2";
    }
    if (x.cf != curCf) ctrl += "\\cf" + std::to_string(x.cf);
    if (x.run->strokeWidth) {
      ctrl += "\\strokewidth" +
              std::to_string((long)(*x.run->strokeWidth * 20));
    }
    if (x.strokeCf != curStrokeCf)
      ctrl += "\\strokec" + std::to_string(x.strokeCf);
    const double spacing = x.run->charSpacing.value_or(st.kerning) +
                           x.run->offsetX;
    if (spacing != curSpacing) {
      ctrl += "\\expnd" + std::to_string((long)(spacing * 4)) +
              "\\expndtw" + std::to_string((long)(spacing * 20));
    }
    if (x.run->offsetY != curOffsetY) {
      // RTF \up/\dn 单位 half-point；画布单位近似 pt（720 高口径）。
      const long hp = std::lround(std::abs(x.run->offsetY) * 2);
      ctrl += x.run->offsetY > 0 ? "\\dn" + std::to_string(hp)
                                 : "\\up" + std::to_string(hp);
      if (hp == 0) ctrl += "\\nosupersub";
    }
    const int transform = x.run->textTransform.value_or(0);
    // 大小写口径（2026-12-31 P0）：1 全大写走 RTF \caps（+ .pro
    // capitalization=1）；2 全小写/3 首字母大写无 RTF 控制字、
    // capitalization 枚举亦无此值（样件只见 0/1），对 RTF 文本
    // 本身做 ASCII 变换（与 .pptx 同口径），不写 Text.transform。
    if (transform != curTransform)
      ctrl += transform == 1 ? "\\caps" : "\\caps0";
    o += ctrl;
    // 控制字以字母结尾（\b/\i）时补分隔空格，否则与紧跟的英文首词
    // 粘连成未知控制字、首词被吃（与 \cb3 分隔空格同一坑）。
    if (!ctrl.empty() && ctrl.back() >= 'a' && ctrl.back() <= 'z') o += " ";
    std::string runText = x.run->text;
    if (transform == 2) {
      for (char& c : runText)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    } else if (transform == 3) {
      bool wordStart = true;
      for (char& c : runText) {
        if (c >= 'a' && c <= 'z' && wordStart) c = char(c - 'a' + 'A');
        wordStart = !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
                    !(c >= '0' && c <= '9') && (unsigned char)c < 0x80;
      }
    }
    o += esc(runText);
    curCf = x.cf; curFont = x.font; curBold = x.bold;
    curItalic = x.italic; curSize = x.size; curStrokeCf = x.strokeCf;
    curOffsetY = x.run->offsetY; curSpacing = spacing;
    curTransform = transform;
  }
  o += "}";
  return o;
}
std::string makeRtf(const std::string& text, const RtfStyle& st) {
  RtfRun run; run.text = text;
  return makeRtfRuns({run}, st);
}
}
