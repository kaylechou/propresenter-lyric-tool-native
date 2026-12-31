#pragma once
// 导出净化共享层（beta.8 异常 F1–F4 + 路径2样件审计）：.pro/.pptx/
// .proTheme/.txt/逐字格式统一口径——非法 UTF-8/NUL/控制字符净化、
// NaN/inf/超界数值钳制、画布宽高比钳制、fontName 去空格（.pro
// Font.name 为无空格 PostScript 名口径）。正常输入逐字节不变。
#include "lyriccore/export_options.hpp"
#include "lyriccore/model.hpp"
#include "lyriccore/theme.hpp"
#include "lyriccore/utf8.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>
namespace lyriccore::exportsanitize {
inline double clampD(double v, double lo, double hi, double dflt) {
  return std::isfinite(v) ? std::clamp(v, lo, hi) : dflt;
}
inline int clampI(long long v, long long lo, long long hi) {
  return (int)std::clamp(v, lo, hi);
}
inline Rgb clampRgb(Rgb c) {
  return {clampD(c.r, 0, 1, 1), clampD(c.g, 0, 1, 1),
          clampD(c.b, 0, 1, 1)};
}
inline std::string stripFontSpaces(std::string v) {
  v = sanitizeUtf8(v);
  std::string o;
  for (char c : v)
    if (c != ' ' && c != '\t') o += c;
  return o;
}
// 画布：宽高各自钳制 + 宽高比钳 [0.25, 4]（超宽/超高异常画布会让
// 装饰/字号几何爆掉；正常 4:3~21:9、竖屏 9:16 都在内不变）。
inline void clampCanvas(double& w, double& h) {
  w = clampD(w, 320, 16384, 1280);
  h = clampD(h, 240, 16384, 720);
  const double ratio = w / h;
  if (ratio > 4.0) w = h * 4.0;
  else if (ratio < 0.25) h = w * 4.0;
}
inline void sanitizeCharFormat(std::optional<CharFormat>& f) {
  if (!f) return;
  auto& c = *f;
  if (c.fontFamily) c.fontFamily = sanitizeUtf8(*c.fontFamily);
  if (c.sizeScale) c.sizeScale = clampD(*c.sizeScale, 0.1, 3.0, 1.0);
  if (c.colorHex) c.colorHex = sanitizeUtf8(*c.colorHex);
  if (c.offsetX) c.offsetX = clampD(*c.offsetX, -2000, 2000, 0);
  if (c.offsetY) c.offsetY = clampD(*c.offsetY, -2000, 2000, 0);
  if (c.strokeColorHex) c.strokeColorHex = sanitizeUtf8(*c.strokeColorHex);
  if (c.strokeWidth) c.strokeWidth = clampD(*c.strokeWidth, 0, 100, 0);
  if (c.shadowColorHex) c.shadowColorHex = sanitizeUtf8(*c.shadowColorHex);
  if (c.shadowAngle) c.shadowAngle = clampD(*c.shadowAngle, -360, 720, 315);
  if (c.shadowOffset) c.shadowOffset = clampD(*c.shadowOffset, -100, 100, 0);
  if (c.shadowRadius) c.shadowRadius = clampD(*c.shadowRadius, 0, 200, 0);
  if (c.shadowOpacity) c.shadowOpacity = clampD(*c.shadowOpacity, 0, 1, 0.75);
  if (c.gradientFromHex) c.gradientFromHex = sanitizeUtf8(*c.gradientFromHex);
  if (c.gradientToHex) c.gradientToHex = sanitizeUtf8(*c.gradientToHex);
  if (c.gradientAngle) c.gradientAngle = clampD(*c.gradientAngle, -360, 720, 315);
  if (c.textTransform) c.textTransform = clampI(*c.textTransform, 0, 3);
  if (c.charSpacing) c.charSpacing = clampD(*c.charSpacing, -50, 200, 0);
  if (c.lineHeight) c.lineHeight = clampD(*c.lineHeight, 0.5, 3.0, 1.0);
}
inline void sanitizeFormats(
    std::vector<std::optional<CharFormat>>& fmts) {
  for (auto& f : fmts) sanitizeCharFormat(f);
}
inline void sanitizeParaFormat(ParaFormat& p) {
  p.alignment = clampI(p.alignment, 0, 2);
  p.lineHeightMultiple = clampD(p.lineHeightMultiple, 0.5, 3.0, 1.0);
  // zhSizeScale 大值曾让 fitBlock 逐 2 递减循环卡死（路径2审计）：
  // 段落倍率钳 [0.3, 3]（UI 口径同逐字倍率上限）。
  p.zhSizeScale = clampD(p.zhSizeScale, 0.3, 3.0, 1.0);
}
inline void sanitizeSong(Song& song) {
  song.title = sanitizeUtf8(song.title);
  song.artist = sanitizeUtf8(song.artist);
  song.titleTranslation = sanitizeUtf8(song.titleTranslation);
  song.artistTranslation = sanitizeUtf8(song.artistTranslation);
  sanitizeFormats(song.titleCharFormats);
  sanitizeFormats(song.artistCharFormats);
  for (auto& sec : song.sections) {
    sec.name = sanitizeUtf8(sec.name);
    sanitizeParaFormat(sec.format);
    for (auto& l : sec.lines) {
      l.text = sanitizeUtf8(l.text);
      l.translation = sanitizeUtf8(l.translation);
      sanitizeFormats(l.charFormats);
    }
  }
}
inline void sanitizePages(std::vector<Page>& pages) {
  for (auto& pg : pages) {
    pg.sectionName = sanitizeUtf8(pg.sectionName);
    sanitizeParaFormat(pg.format);
    for (auto& l : pg.lines) l = sanitizeUtf8(l);
    for (auto& t : pg.translations) t = sanitizeUtf8(t);
    for (auto& line : pg.charFormats) sanitizeFormats(line);
  }
}
inline void sanitizeShape(ShapeSettings& sh) {
  static const char* kKinds[] = {"none", "rect", "round", "ellipse",
                                 "triangle", "rtriangle", "diamond",
                                 "star", "polygon", "arrow", "frame",
                                 "vbar", "line", "circle"};
  bool ok = false;
  for (const char* k : kKinds)
    if (sh.kind == k) ok = true;
  if (!ok) sh.kind = "none";
  sh.fill = clampRgb(sh.fill);
  sh.fillAlpha = clampD(sh.fillAlpha, 0, 1, 0.5);
  sh.strokeW = clampD(sh.strokeW, 0, 100, 0);
  sh.strokeColor = clampRgb(sh.strokeColor);
  sh.strokeStyle = clampI(sh.strokeStyle, 0, 3);
  if (sh.pos != "text" && sh.pos != "full" && sh.pos != "bottom" &&
      sh.pos != "top")
    sh.pos = "text";
  sh.round = clampD(sh.round, 0, 1, 0.2);
  sh.sides = clampI(sh.sides, 3, 24);
  sh.w = clampD(sh.w, 0, 16384, 0);
  sh.h = clampD(sh.h, 0, 16384, 0);
}
inline void sanitizeShadow(std::optional<TextShadow>& sh) {
  if (!sh) return;
  sh->angle = clampD(sh->angle, -360, 720, 315);
  sh->offset = clampD(sh->offset, -100, 100, 0);
  sh->radius = clampD(sh->radius, 0, 200, 0);
  sh->opacity = clampD(sh->opacity, 0, 1, 0.75);
  sh->color = clampRgb(sh->color);
}
inline void sanitizeGradient(std::optional<TextGradient>& g) {
  if (!g) return;
  g->start = clampRgb(g->start);
  g->end = clampRgb(g->end);
  g->angle = clampD(g->angle, -360, 720, 315);
}
inline TextAlign clampAlign(TextAlign a) {
  const int v = (int)a;
  return v >= 0 && v <= 2 ? a : TextAlign::Center;
}
inline void sanitizeCcli(CcliSettings& c) {
  c.author = sanitizeUtf8(c.author);
  c.artist = sanitizeUtf8(c.artist);
  c.songTitle = sanitizeUtf8(c.songTitle);
  c.publisher = sanitizeUtf8(c.publisher);
  c.year = clampI(c.year, 0, 2100);
  c.number = clampI(c.number, 0, 999999999LL);
}
inline void sanitizePageStyles(
    std::map<int, PageStyleOverride>& styles, bool stripFontName) {
  for (auto& [idx, po] : styles) {
    (void)idx;
    po.themeId = sanitizeUtf8(po.themeId);
    if (po.fontName)
      po.fontName = stripFontName ? stripFontSpaces(*po.fontName)
                                  : sanitizeUtf8(*po.fontName);
    if (po.fontFamily) po.fontFamily = sanitizeUtf8(*po.fontFamily);
    if (po.color) po.color = clampRgb(*po.color);
    if (po.gradient) sanitizeGradient(*po.gradient);
    if (po.strokeColor) po.strokeColor = clampRgb(*po.strokeColor);
    if (po.strokeWidthAt720)
      po.strokeWidthAt720 = clampD(*po.strokeWidthAt720, 0, 100, 0);
    if (po.shadow) sanitizeShadow(*po.shadow);
    if (po.align) po.align = clampAlign(*po.align);
    if (po.lineHeight) po.lineHeight = clampD(*po.lineHeight, 0.5, 3.0, 1.0);
  }
}

// 滚动文本分页插入（.pro/.pptx 共用）：按 afterPage 插入合成页
// （isScrollPage，sectionName=label 或「滚动文本」，单行文本），
// 并把逐页样式与（pptx）译文索引重映射到新页序；同位置多页保
// 输入顺序。text 净化后为空跳过；上限 50 页防异常设置爆页数。
inline void insertScrollPages(
    std::vector<Page>& pages,
    const std::vector<ScrollTextPage>& scrollPages,
    std::map<int, PageStyleOverride>& pageStyles,
    std::vector<std::vector<std::string>>* translations = nullptr) {
  struct Item { int pos; size_t order; Page page; };  // pos=插入点(原页序)
  std::vector<Item> items;
  const int n = (int)pages.size();
  for (size_t i = 0; i < scrollPages.size() && items.size() < 50; ++i) {
    std::string text = sanitizeUtf8(scrollPages[i].text);
    // 去首尾空白（含全角空格按字节粗去 ASCII 空白即可，中间保留）
    const size_t b = text.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) continue;
    const size_t e = text.find_last_not_of(" \t\r\n");
    text = text.substr(b, e - b + 1);
    if (text.size() > 4000) text.resize(4000);
    Page pg;
    pg.isScrollPage = true;
    std::string label = sanitizeUtf8(scrollPages[i].label);
    pg.sectionName = label.empty() ? std::string("滚动文本") : label;
    pg.lines = {text};
    const int ap = scrollPages[i].afterPage;
    const int pos = ap == -2 ? 0 : ap < 0 ? n
                    : std::min(ap + 1, n);
    items.push_back({pos, i, pg});
  }
  if (items.empty()) return;
  std::stable_sort(items.begin(), items.end(),
                   [](const Item& a, const Item& b) {
                     return a.pos != b.pos ? a.pos < b.pos
                                           : a.order < b.order;
                   });
  std::vector<Page> out;
  std::map<int, PageStyleOverride> newStyles;
  std::vector<std::vector<std::string>> newTr;
  size_t ii = 0;
  auto flush = [&](int pos) {
    while (ii < items.size() && items[ii].pos == pos) {
      out.push_back(items[ii].page);
      if (translations) newTr.emplace_back();
      ++ii;
    }
  };
  for (int i = 0; i < n; ++i) {
    flush(i);
    if (auto it = pageStyles.find(i); it != pageStyles.end())
      newStyles[(int)out.size()] = it->second;
    out.push_back(pages[i]);
    if (translations)
      newTr.push_back(i < (int)translations->size()
                          ? (*translations)[i]
                          : std::vector<std::string>{});
  }
  flush(n);
  pages = std::move(out);
  pageStyles = std::move(newStyles);
  if (translations) *translations = std::move(newTr);
}
}  // namespace lyriccore::exportsanitize
