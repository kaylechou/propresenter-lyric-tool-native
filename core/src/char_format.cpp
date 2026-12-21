#include "lyriccore/char_format.hpp"
#include "lyriccore/utf8.hpp"
#include <algorithm>
namespace lyriccore {
namespace {
Line* lineAt(Song& song, int s, int l) {
  if (s < 0 || s >= (int)song.sections.size()) return nullptr;
  auto& sec = song.sections[s];
  if (l < 0 || l >= (int)sec.lines.size()) return nullptr;
  return &sec.lines[l];
}
// 文本+平行格式表上的区间合并（歌词行与歌名/歌手共用同一口径）。
bool applyToText(const std::string& text,
                 std::vector<std::optional<CharFormat>>& fmts, int start,
                 int end, const CharFormat& fmt) {
  if (fmt.empty()) return false;
  size_t n = charCount(text);
  if (fmts.size() != n) fmts.assign(n, std::nullopt);
  start = std::max(0, std::min(start, (int)n));
  end = std::max(0, std::min(end, (int)n));
  if (end <= start) return false;
  for (int i = start; i < end; ++i) {
    auto cur = fmts[i].value_or(CharFormat{});
    if (fmt.fontFamily) cur.fontFamily = fmt.fontFamily;
    if (fmt.sizeScale) cur.sizeScale = fmt.sizeScale;
    if (fmt.colorHex) cur.colorHex = fmt.colorHex;
    if (fmt.bold) cur.bold = fmt.bold;
    if (fmt.italic) cur.italic = fmt.italic;
    if (fmt.offsetX) cur.offsetX = fmt.offsetX;
    if (fmt.offsetY) cur.offsetY = fmt.offsetY;
    if (fmt.strokeColorHex) cur.strokeColorHex = fmt.strokeColorHex;
    if (fmt.strokeWidth) cur.strokeWidth = fmt.strokeWidth;
    if (fmt.shadowOn) cur.shadowOn = fmt.shadowOn;
    if (fmt.shadowColorHex) cur.shadowColorHex = fmt.shadowColorHex;
    if (fmt.shadowAngle) cur.shadowAngle = fmt.shadowAngle;
    if (fmt.shadowOffset) cur.shadowOffset = fmt.shadowOffset;
    if (fmt.shadowRadius) cur.shadowRadius = fmt.shadowRadius;
    if (fmt.shadowOpacity) cur.shadowOpacity = fmt.shadowOpacity;
    if (fmt.gradientOn) cur.gradientOn = fmt.gradientOn;
    if (fmt.gradientFromHex) cur.gradientFromHex = fmt.gradientFromHex;
    if (fmt.gradientToHex) cur.gradientToHex = fmt.gradientToHex;
    if (fmt.gradientAngle) cur.gradientAngle = fmt.gradientAngle;
    if (fmt.textTransform) cur.textTransform = fmt.textTransform;
    if (fmt.charSpacing) cur.charSpacing = fmt.charSpacing;
    if (fmt.lineHeight) cur.lineHeight = fmt.lineHeight;
    fmts[i] = cur;
  }
  return true;
}
}  // namespace
bool applyCharFormat(Song& song, int s, int l, int start, int end,
                     const CharFormat& fmt) {
  Line* line = lineAt(song, s, l);
  if (!line) return false;
  return applyToText(line->text, line->charFormats, start, end, fmt);
}
bool applyTitleCharFormat(Song& song, bool artist, int start, int end,
                          const CharFormat& fmt) {
  return artist ? applyToText(song.artist, song.artistCharFormats, start,
                              end, fmt)
                : applyToText(song.title, song.titleCharFormats, start,
                              end, fmt);
}
bool clearTitleCharFormats(Song& song, bool artist) {
  auto& fmts = artist ? song.artistCharFormats : song.titleCharFormats;
  if ((artist ? song.artist : song.title).empty()) return false;
  fmts.clear();
  return true;
}
bool applyLineFormat(Song& song, int s, int l, const CharFormat& fmt) {
  Line* line = lineAt(song, s, l);
  if (!line) return false;
  return applyCharFormat(song, s, l, 0, (int)charCount(line->text), fmt);
}
bool clearCharFormats(Song& song, int s, int l) {
  Line* line = lineAt(song, s, l);
  if (!line) return false;
  line->charFormats.clear();
  return true;
}
std::vector<FormatRun> formatRuns(const Line& line) {
  auto cps = decodeUtf8(line.text);
  std::vector<FormatRun> out;
  for (size_t i = 0; i < cps.size(); ++i) {
    std::optional<CharFormat> f;
    if (i < line.charFormats.size()) f = line.charFormats[i];
    std::string ch = encodeUtf8(cps[i]);
    auto same = [](const std::optional<CharFormat>& a,
                   const std::optional<CharFormat>& b) {
      if (a.has_value() != b.has_value()) return false;
      if (!a) return true;
      return a->fontFamily == b->fontFamily && a->sizeScale == b->sizeScale &&
             a->colorHex == b->colorHex && a->bold == b->bold &&
             a->italic == b->italic && a->offsetX == b->offsetX &&
             a->offsetY == b->offsetY &&
             a->strokeColorHex == b->strokeColorHex &&
             a->strokeWidth == b->strokeWidth && a->shadowOn == b->shadowOn &&
             a->shadowColorHex == b->shadowColorHex &&
             a->shadowAngle == b->shadowAngle &&
             a->shadowOffset == b->shadowOffset &&
             a->shadowRadius == b->shadowRadius &&
             a->shadowOpacity == b->shadowOpacity &&
             a->gradientOn == b->gradientOn &&
             a->gradientFromHex == b->gradientFromHex &&
             a->gradientToHex == b->gradientToHex &&
             a->gradientAngle == b->gradientAngle &&
             a->textTransform == b->textTransform &&
             a->charSpacing == b->charSpacing &&
             a->lineHeight == b->lineHeight;
    };
    if (!out.empty() && same(out.back().format, f)) out.back().text += ch;
    else out.push_back({ch, f});
  }
  return out;
}
std::vector<ResolvedRun> resolvedRuns(
    const std::string& text,
    const std::vector<std::optional<CharFormat>>& charFormats) {
  Line line; line.text = text; line.charFormats = charFormats;
  std::vector<ResolvedRun> out;
  for (const auto& fr : formatRuns(line)) {
    ResolvedRun r;
    r.text = fr.text;
    if (fr.format) {
      r.fontFamily = fr.format->fontFamily;
      if (fr.format->sizeScale && *fr.format->sizeScale > 0)
        r.sizeScale = *fr.format->sizeScale;
      if (fr.format->colorHex) r.color = parseHexColor(*fr.format->colorHex);
      r.bold = fr.format->bold;
      r.italic = fr.format->italic;
      r.offsetX = fr.format->offsetX.value_or(0);
      r.offsetY = fr.format->offsetY.value_or(0);
      if (fr.format->strokeColorHex)
        r.strokeColor = parseHexColor(*fr.format->strokeColorHex);
      r.strokeWidth = fr.format->strokeWidth;
      r.shadowOn = fr.format->shadowOn;
      if (fr.format->shadowColorHex)
        r.shadowColor = parseHexColor(*fr.format->shadowColorHex);
      r.shadowAngle = fr.format->shadowAngle;
      r.shadowOffset = fr.format->shadowOffset;
      r.shadowRadius = fr.format->shadowRadius;
      r.shadowOpacity = fr.format->shadowOpacity;
      r.gradientOn = fr.format->gradientOn;
      if (fr.format->gradientFromHex)
        r.gradientFrom = parseHexColor(*fr.format->gradientFromHex);
      if (fr.format->gradientToHex)
        r.gradientTo = parseHexColor(*fr.format->gradientToHex);
      r.gradientAngle = fr.format->gradientAngle;
      r.textTransform = fr.format->textTransform;
      r.charSpacing = fr.format->charSpacing;
      r.lineHeight = fr.format->lineHeight;
    }
    auto sameStyle = [](const ResolvedRun& a, const ResolvedRun& b) {
      auto sameColor = [](const std::optional<Rgb>& x,
                          const std::optional<Rgb>& y) {
        if (x.has_value() != y.has_value()) return false;
        return !x || (x->r == y->r && x->g == y->g && x->b == y->b);
      };
      return a.fontFamily == b.fontFamily && a.sizeScale == b.sizeScale &&
             sameColor(a.color, b.color) && a.bold == b.bold &&
             a.italic == b.italic && a.offsetX == b.offsetX &&
             a.offsetY == b.offsetY &&
             sameColor(a.strokeColor, b.strokeColor) &&
             a.strokeWidth == b.strokeWidth && a.shadowOn == b.shadowOn &&
             sameColor(a.shadowColor, b.shadowColor) &&
             a.shadowAngle == b.shadowAngle &&
             a.shadowOffset == b.shadowOffset &&
             a.shadowRadius == b.shadowRadius &&
             a.shadowOpacity == b.shadowOpacity &&
             a.gradientOn == b.gradientOn &&
             sameColor(a.gradientFrom, b.gradientFrom) &&
             sameColor(a.gradientTo, b.gradientTo) &&
             a.gradientAngle == b.gradientAngle &&
             a.textTransform == b.textTransform &&
             a.charSpacing == b.charSpacing && a.lineHeight == b.lineHeight;
    };
    if (!out.empty() && sameStyle(out.back(), r)) out.back().text += r.text;
    else out.push_back(r);
  }
  if (out.empty()) out.push_back(ResolvedRun{});
  return out;
}
bool applySectionStyleTemplate(Song& song, int s, const SectionStyleTemplate& tpl) {
  if (s < 0 || s >= (int)song.sections.size()) return false;
  auto& sec = song.sections[s];
  if (tpl.align || tpl.lh) {
    sec.format.customized = true;
    if (tpl.align)
      sec.format.alignment = *tpl.align == "left" ? 0
                             : *tpl.align == "right" ? 1 : 2;
    if (tpl.lh) sec.format.lineHeightMultiple = *tpl.lh;
  }
  CharFormat cf;
  cf.fontFamily = tpl.font;
  cf.colorHex = tpl.color;
  cf.bold = tpl.bold;
  cf.italic = tpl.italic;
  if (!cf.empty())
    for (int l = 0; l < (int)sec.lines.size(); ++l)
      applyLineFormat(song, s, l, cf);
  return true;
}
}  // namespace lyriccore
