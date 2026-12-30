#include "lyriccore/paginate.hpp"
#include <cmath>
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
    p.sourceSections = {-1}; p.sourceLines = {0};
    if (!song.artist.empty()) {
      p.lines.push_back(song.artist);
      p.translations.push_back(song.artistTranslation);
      p.charFormats.push_back(norm(song.artist, song.artistCharFormats));
      p.sourceSections.push_back(-1); p.sourceLines.push_back(1);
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
  for (size_t secIdx = 0; secIdx < song.sections.size(); ++secIdx) {
    const auto& sec = song.sections[secIdx];
    if (!flow) flush();
    if (cur.lines.empty()) { cur.sectionName = sec.name; cur.format = sec.format; }
    // labelAsTag=false：段落名作正文首行（计入行数/字数）
    std::vector<Line> secLines = sec.lines;
    std::vector<int> secLineIdx;
    for (size_t li = 0; li < sec.lines.size(); ++li)
      secLineIdx.push_back((int)li);
    if (!opt.labelAsTag && !sec.name.empty()) {
      Line lab; lab.text = sec.name;
      secLines.insert(secLines.begin(), lab);
      secLineIdx.insert(secLineIdx.begin(), -1);
    }
    for (size_t linePos = 0; linePos < secLines.size(); ++linePos) {
      const auto& ln = secLines[linePos];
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
      cur.sourceSections.push_back(secLineIdx[linePos] < 0 ? -2
                                                            : (int)secIdx);
      cur.sourceLines.push_back(secLineIdx[linePos]);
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
    if (f && f->sizeScale && std::isfinite(*f->sizeScale) &&
        *f->sizeScale > m)
      m = std::min(*f->sizeScale, 3.0);  // 逐字倍率钳制防卡死/溢出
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
                      double maxCharScale, double marginTop720,
                      double marginBottom720, double paraSpacing720) {
  // 异常钳制（beta.8）：NaN/inf/极大字号曾让逐 2 递减循环卡死。
  auto cl = [](double v, double lo, double hi, double d) {
    return std::isfinite(v) ? std::clamp(v, lo, hi) : d;
  };
  canvasH = cl(canvasH, 240, 16384, 720);
  lineCount = std::clamp(lineCount, 0, 200);
  baseZhSize = cl(baseZhSize, 1, 2000, 84);
  minZhSize = cl(minZhSize, 1, 500, 26);
  basePinSize = cl(basePinSize, 0, 2000, 0);
  baseEnSize = cl(baseEnSize, 0, 2000, 0);
  maxCharScale = cl(maxCharScale, 1.0, 3.0, 1.0);
  marginTop720 = cl(marginTop720, -400, 400, 0);
  marginBottom720 = cl(marginBottom720, -400, 400, 0);
  paraSpacing720 = cl(paraSpacing720, -100, 400, 0);
  // 数值对齐 2026-12-15 对照版（PRO_EXPORT_GAPS.md §4.2）：zh=84 时
  // 拼音 34 / 英文 42；框高中文 1.16、拼音 1.32、英文 1.38（留足
  // 下行部）；层间拼音→中文 +2、中文→英文 +4、行间隙 26。
  // 任务A 成组联动：间隙随 zh 等比（gap*ForZh），字号改到
  // 100/150 或整块 shrink 时拼音位置/字号/间距同比例，不再固定
  // 绝对间隙；zh=84（及画布等比 126@1080 等）时与对照版逐值一致。
  // 取舍（明确修正，不照抄）：对照版单行块高公式含 +10s，但逐行实际推进
  // 只有 +2s+4s=+6s，total 每行高估 4s、整块略偏上、装饰 bottom 略偏下。
  // Qt 版块高只含实际层间隙（+6s），与对照版居中位置差 2s/行，须真机比对后定。
  const double s = canvasH / kCanvasBaseH;
  // 逐字倍率防护（补丁 B）：放大字（sizeScale>1）按最大倍率重算
  // 中文框高，整块随之变高并触发下方自动缩整页字号；<=1 不变。
  const double effScale = maxCharScale > 1.0 ? maxCharScale : 1.0;
  double zh = baseZhSize;
  auto limitFor = [&](double z) {
    double limit = canvasH * 0.92;
    // 边距进 fitBlock（beta.8 路径2）：上下边距占可用高，大边距时
    // 整块须再缩，不再只靠调用方偏移后溢出。
    const double margins = (std::max(0.0, marginTop720) +
                            std::max(0.0, marginBottom720)) * s;
    if (margins > 0) limit = std::min(limit, canvasH - margins);
    if (effScale > 1.0) {
      const double k = std::clamp(z / (kBaseZhSizeAt720 * s), 0.4, 2.5);
      limit = std::min(limit, canvasH - 2.0 * (30.0 * s * k + 12.0 * s));
    }
    return limit;
  };
  auto compute = [&](double z) {
    const double ratio = baseZhSize > 0 ? z / baseZhSize : 1.0;
    double pin = !withPinyin ? 0.0
               : basePinSize > 0 ? basePinSize * ratio : pinSizeForZh(z);
    double en = !withEnglish ? 0.0
              : baseEnSize > 0 ? baseEnSize * ratio : enSizeForZh(z);
    const double gapPin = withPinyin ? gapAfterPinyinForZh(z) : 0.0;
    const double gapEn = withEnglish ? gapAfterLyricsForZh(z) : 0.0;
    const double lineGap = lineGapForZh(z);
    const double zhBox = z * kZhBoxRatio * effScale;
    double block = (withPinyin ? pin * kPinBoxRatio + gapPin : 0.0) + zhBox +
                   (withEnglish ? gapEn + en * kEnBoxRatio : 0.0);
    // 段距进 fitBlock（beta.8）：total 含 paraSpacing，调用方不再另加。
    double total = block * lineCount +
                   (lineGap + paraSpacing720 * s) *
                       std::max(0, lineCount - 1);
    // 放大时另预留装饰上下间距（四角 gapV=30s*k，k 同 decoration.hpp
    // 钳制口径）+ 安全边距 12s，装饰包住整块且不出画布；未放大时
    // 保持原 0.92 口径逐值不变。
    BlockMetrics m{z, pin, en, block, total, total <= limitFor(z)};
    m.gapAfterPinyin = gapPin; m.gapAfterLyrics = gapEn; m.lineGap = lineGap;
    m.maxCharScale = effScale; m.zhBoxHeight = zhBox;
    return m;
  };
  BlockMetrics m = compute(zh);
  // 解析缩放（beta.8）：极大 baseZh 不再逐 2 递减海量次卡死；
  // 先按比例跳到限内附近，再小步微调保持既有字号口径。
  if (!m.fitsCanvas && m.totalHeight > 0) {
    const double lim = limitFor(zh);
    if (lim > 0 && lim < m.totalHeight) {
      // total 中段距部分不随 zh 缩，解析解：blockPart 缩放
      const double fixed = paraSpacing720 * s * std::max(0, lineCount - 1);
      const double scalable = m.totalHeight - fixed;
      if (scalable > 0 && lim > fixed) {
        zh = std::max(zh * (lim - fixed) / scalable, 0.5);
        m = compute(zh);
      }
    }
  }
  for (int guard = 0; !m.fitsCanvas && zh > minZhSize && guard < 64;
       ++guard) {
    zh = std::max(minZhSize, zh - 2);
    m = compute(zh);
  }
  // 任务A 保入画布：到常规下限仍放不下（行数过多/逐字放大等）时
  // 继续等比缩（整块各层同比例，紧贴不重叠），直至入画布；
  // 不溢出/不裁优先于 minZhSize 下限。解析缩放兜底保证收敛。
  for (int guard = 0; !m.fitsCanvas && zh > 0 && guard < 64; ++guard) {
    const double limit = limitFor(zh);
    double f = (m.totalHeight > 0 && limit > 0) ? limit / m.totalHeight : 0.5;
    if (!(f > 0) || f >= 1.0) f = 0.5;
    zh *= f * 0.999;
    m = compute(zh);
  }
  return m;
}

std::vector<TextFitIssue> assessTextFit(const std::vector<Page>& pages,
                                        double canvasW, double canvasH,
                                        double baseZhSizeAt720,
                                        bool withPinyin, bool withEnglish,
                                        double marginTop720,
                                        double marginBottom720,
                                        double paraSpacing720) {
  std::vector<TextFitIssue> issues;
  if (canvasW <= 0 || canvasH <= 0 || baseZhSizeAt720 <= 0) return issues;
  const double s = canvasH / kCanvasBaseH;
  auto units = [](const std::string& t) {
    double u = 0;
    for (size_t i = 0; i < t.size();) {
      const unsigned char c = static_cast<unsigned char>(t[i]);
      size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : 4;
      if (i + len > t.size()) len = 1;
      u += len == 1 ? (c == ' ' ? 0.3 : 0.55) : 1.02;
      i += len;
    }
    return u;
  };
  for (size_t pi = 0; pi < pages.size(); ++pi) {
    const Page& page = pages[pi];
    if (page.blank()) continue;
    const int n = static_cast<int>(page.lines.size());
    bool en = withEnglish;
    if (en) {
      bool any = false;
      for (const auto& t : page.translations)
        if (!t.empty()) any = true;
      en = any;
    }
    auto m = page.isTitlePage
        ? fitBlock(canvasH, n,
                   (n <= 1 ? 110.0 : 92.0) * s * baseZhSizeAt720 / 84.0,
                   withPinyin, en, 26.0,
                   kTitlePinSizeAt720 * s * baseZhSizeAt720 / 84.0,
                   kTitleEnSizeAt720 * s * baseZhSizeAt720 / 84.0,
                   maxCharSizeScale(page), marginTop720, marginBottom720,
                   paraSpacing720)
        : fitBlock(canvasH, n, baseZhSizeAt720 * s, withPinyin, en, 26.0,
                   0.0, 0.0, maxCharSizeScale(page), marginTop720,
                   marginBottom720, paraSpacing720);
    double zh = m.zhSize;
    // 长行宽 shrink（原文/英文译文都算，取最宽）
    double textW = 0;
    for (size_t i = 0; i < page.lines.size(); ++i) {
      double scale = 1.0;
      if (i < page.charFormats.size())
        scale = maxCharSizeScale(page.charFormats[i]);
      textW = std::max(textW, units(page.lines[i]) * zh * scale);
      if (en && i < page.translations.size() && !page.translations[i].empty())
        textW = std::max(textW, units(page.translations[i]) * m.enSize);
    }
    const double availW = canvasW - 140.0 * s;
    if (textW > availW && textW > 0 && availW > 0) zh *= availW / textW;
    const double zh720 = s > 0 ? zh / s : zh;
    if (zh720 < 32.0)
      issues.push_back({(int)pi, TextFitIssueKind::Tiny, zh720});
    else if (zh720 < 44.0)
      issues.push_back({(int)pi, TextFitIssueKind::Small, zh720});
  }
  return issues;
}
}
