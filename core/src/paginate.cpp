#include "lyriccore/paginate.hpp"
#include "lyriccore/layout_const.hpp"
#include "lyriccore/utf8.hpp"
#include <algorithm>
namespace lyriccore {
std::vector<Page> paginate(const Song& song, const PaginateOptions& opt) {
  std::vector<Page> pages;
  if (opt.titlePage && !song.title.empty()) {
    Page p; p.isTitlePage = true; p.lines = {song.title};
    p.translations = {song.titleTranslation};
    // 歌名/歌手逐字格式透传（补丁 B）：与文本码点平行归一化——
    // 源为空则内层空（无格式，旧行为）；长度不齐缺位补 nullopt。
    auto norm = [](const std::string& text,
                   const std::vector<std::optional<CharFormat>>& fmts) {
      std::vector<std::optional<CharFormat>> out;
      if (fmts.empty()) return out;
      out.assign(charCount(text), std::nullopt);
      for (size_t i = 0; i < out.size() && i < fmts.size(); ++i)
        out[i] = fmts[i];
      return out;
    };
    p.charFormats = {norm(song.title, song.titleCharFormats)};
    if (!song.artist.empty()) {
      p.lines.push_back(song.artist);
      p.translations.push_back(song.artistTranslation);
      p.charFormats.push_back(norm(song.artist, song.artistCharFormats));
    }
    pages.push_back(p);
  }
  const bool byLines = opt.pageBy != "chars";
  const bool byChars = opt.pageBy != "lines";
  const bool flow = opt.mode == "flow";
  Page cur; int chars = 0;
  auto flush = [&] {
    if (!cur.lines.empty()) pages.push_back(cur);
    cur = Page{}; chars = 0;
  };
  for (const auto& sec : song.sections) {
    if (!flow) flush();
    if (cur.lines.empty()) { cur.sectionName = sec.name; cur.format = sec.format; }
    // labelAsTag=false：段落名作正文首行（计入行数/字数）
    std::vector<Line> secLines = sec.lines;
    if (!opt.labelAsTag && !sec.name.empty()) {
      Line lab; lab.text = sec.name;
      secLines.insert(secLines.begin(), lab);
    }
    for (const auto& ln : secLines) {
      std::string t = trim(ln.text);
      if (t.empty()) continue;
      int c = static_cast<int>(charCount(t));
      bool full = !cur.lines.empty() &&
        ((byLines && static_cast<int>(cur.lines.size()) >= opt.maxLinesPerPage) ||
         (byChars && chars + c > opt.maxCharsPerPage));
      if (full) {
        flush();
        cur.sectionName = sec.name; cur.format = sec.format;
      }
      if (cur.lines.empty()) { cur.sectionName = sec.name; cur.format = sec.format; }
      cur.lines.push_back(t);
      cur.translations.push_back(trim(ln.translation));
      std::vector<std::optional<CharFormat>> fmts;
      if (!ln.charFormats.empty()) {
        auto cps = decodeUtf8(ln.text);
        auto ws = [](char32_t ch) {
          return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' ||
                 ch == 0x3000 || ch == 0x00A0;
        };
        size_t b = 0, e = cps.size();
        while (b < e && ws(cps[b])) ++b;
        while (e > b && ws(cps[e - 1])) --e;
        fmts.assign(e - b, std::nullopt);
        for (size_t i = b; i < e && i < ln.charFormats.size(); ++i)
          fmts[i - b] = ln.charFormats[i];
      }
      cur.charFormats.push_back(fmts);
      chars += c;
    }
  }
  flush();
  return pages;
}
double maxCharSizeScale(
    const std::vector<std::optional<CharFormat>>& charFormats) {
  double m = 1.0;
  for (const auto& f : charFormats)
    if (f && f->sizeScale && *f->sizeScale > m) m = *f->sizeScale;
  return m;
}
double maxCharSizeScale(const Page& page) {
  double m = 1.0;
  for (const auto& line : page.charFormats)
    m = std::max(m, maxCharSizeScale(line));
  return m;
}
BlockMetrics fitBlock(double canvasH, int lineCount, double baseZhSize,
                      bool withPinyin, bool withEnglish, double minZhSize,
                      double basePinSize, double baseEnSize,
                      double maxCharScale) {
  // 数值对齐 2026-12-15 对照版（PRO_EXPORT_GAPS.md §4.2，720 高基准 s=canvasH/720）：
  // 歌词页中文 84 / 拼音 34 / 英文 42；框高中文 1.16、拼音 1.32、英文 1.38
  // （留足下行部）；层间拼音→中文 +2s、中文→英文 +4s；行间隙 26s。
  // 取舍（明确修正，不照抄）：对照版单行块高公式含 +10s，但逐行实际推进
  // 只有 +2s+4s=+6s，total 每行高估 4s、整块略偏上、装饰 bottom 略偏下。
  // Qt 版块高只含实际层间隙（+6s），与对照版居中位置差 2s/行，须真机比对后定。
  const double s = canvasH / kCanvasBaseH;
  const double gapPin = withPinyin ? 2.0 * s : 0.0;
  const double gapEn = withEnglish ? 4.0 * s : 0.0;
  const double lineGap = 26.0 * s;
  // 逐字倍率防护（补丁 B）：放大字（sizeScale>1）按最大倍率重算
  // 中文框高，整块随之变高并触发下方自动缩整页字号；<=1 不变。
  const double effScale = maxCharScale > 1.0 ? maxCharScale : 1.0;
  double zh = baseZhSize;
  auto compute = [&](double z) {
    const double ratio = baseZhSize > 0 ? z / baseZhSize : 1.0;
    double pin = !withPinyin ? 0.0
               : basePinSize > 0 ? basePinSize * ratio : z * 34.0 / kBaseZhSizeAt720;
    double en = !withEnglish ? 0.0
              : baseEnSize > 0 ? baseEnSize * ratio : z * 42.0 / kBaseZhSizeAt720;
    const double zhBox = z * 1.16 * effScale;
    double block = (withPinyin ? pin * 1.32 + gapPin : 0.0) + zhBox +
                   (withEnglish ? gapEn + en * 1.38 : 0.0);
    double total = block * lineCount + lineGap * std::max(0, lineCount - 1);
    // 放大时另预留装饰上下间距（四角 gapV=30s*k，k 同 decoration.hpp
    // 钳制口径）+ 安全边距 12s，装饰包住整块且不出画布；未放大时
    // 保持原 0.92 口径逐值不变。
    double limit = canvasH * 0.92;
    if (effScale > 1.0) {
      const double k = std::clamp(z / (kBaseZhSizeAt720 * s), 0.4, 2.5);
      limit = std::min(limit, canvasH - 2.0 * (30.0 * s * k + 12.0 * s));
    }
    BlockMetrics m{z, pin, en, block, total, total <= limit};
    m.gapAfterPinyin = gapPin; m.gapAfterLyrics = gapEn; m.lineGap = lineGap;
    m.maxCharScale = effScale; m.zhBoxHeight = zhBox;
    return m;
  };
  BlockMetrics m = compute(zh);
  while (!m.fitsCanvas && zh > minZhSize) { zh -= 2; m = compute(zh); }
  return m;
}
}
