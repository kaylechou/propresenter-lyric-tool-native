#pragma once
#include <optional>
#include <string>
#include <vector>
namespace lyriccore {
// 排版基准单一来源（ARCHITECTURE.md §8-C6）：画布随输出屏幕，1280x720
// 只是 2026-12-15 真实样件批次的默认画布；歌词中文基准字号 100 为
// 720 高画布口径（2026-12-31 用户定：对齐样件歌词 100、歌名 115-130；
// s=canvasH/kCanvasBaseH，装饰比例以此为锚）。
// decoration/pro/pptx/paginate 的公式与默认值一律引用此处，数值不变。
// 2026-12-16 用户追加：首次使用须设置画布屏幕（输出屏幕分辨率），
// 预设/自定义校验/字号缩放的单一来源也在本头，app 向导与设置共用。
inline constexpr double kCanvasBaseW = 1280;
inline constexpr double kCanvasBaseH = 720;
inline constexpr double kBaseZhSizeAt720 = 100;
// 歌名页中文基准（720 高）：单行 120、多行 115（样件 115-130 区间）；
// 实际字号 = 基准 * s * baseZhSizeAt720/kBaseZhSizeAt720 * 歌名倍率，
// fit shrink 防溢出口径不变。
inline constexpr double kTitleZhSingleAt720 = 120;
inline constexpr double kTitleZhMultiAt720 = 115;

// 多语整块成组联动单一来源（任务A）：拼音/英文/间隙一律按中文字号
// 等比，保持对照版比例 pin=zh*34/84、en=zh*42/84、层间隙
// 拼音->中文 zh*2/84、中文->英文 zh*4/84、行间隙 zh*26/84
// （2026-12-31 基准抬到 zh=100 时 pin≈40.5/en=50，比例不变）；
// 用户改字号或整块 shrink 时同比例缩放，
// 不再固定绝对间隙。框高倍率留足下行部（拼音>=1.32、英文>=1.38）。
inline constexpr double kZhBoxRatio = 1.16;
inline constexpr double kPinBoxRatio = 1.32;
inline constexpr double kEnBoxRatio = 1.38;
inline constexpr double kAuxRatioBaseZh = 84;  // 拼音/英文/间隙比例锚（对照版）
inline constexpr double kPinSizeAtZh84 = 34;
inline constexpr double kEnSizeAtZh84 = 42;
inline double pinSizeForZh(double zh) { return zh * kPinSizeAtZh84 / kAuxRatioBaseZh; }
inline double enSizeForZh(double zh) { return zh * kEnSizeAtZh84 / kAuxRatioBaseZh; }
inline double gapAfterPinyinForZh(double zh) { return zh * 2.0 / kAuxRatioBaseZh; }
inline double gapAfterLyricsForZh(double zh) { return zh * 4.0 / kAuxRatioBaseZh; }
inline double lineGapForZh(double zh) { return zh * 26.0 / kAuxRatioBaseZh; }
// 逐字字格宽（em，拼音锚点/估宽共用单一来源，2026-12-31 中英混排
// 漂移修复）：汉字/全角 1.0、ASCII 字母数字标点 0.54、空格 0.32、
// 拉丁扩展等半角 0.54。此前非汉字一律按整字宽 1.0 推进，英文词后
// 的汉字拼音锚点漂移约 2 字宽、极端溢出画布。估宽防溢出另乘
// 1.02 安全系数（调用方），锚点本身按真实推进宽。
inline double charCellEm(char32_t cp) {
  if (cp == U' ' || cp == 0x3000) return cp == U' ' ? 0.32 : 1.0;
  if (cp < 0x80) return 0.54;
  if (cp < 0x250) return 0.54;  // 拉丁扩展/音标字母（半角）
  return 1.0;                   // 汉字/假名/谚文/全角标点
}
// 歌名页拼音/英文基准（对照版 pin=36/en=48 @720、基准 zh=84 口径）：
// 实际 = 基准 * s * baseZhSizeAt720/kAuxRatioBaseZh * 歌名倍率，
// 与歌词拼音/英文同比例随基准字号走（默认 pin≈42.9/en≈57.1）。
inline constexpr double kTitlePinSizeAt720 = 36;
inline constexpr double kTitleEnSizeAt720 = 48;
inline double titlePinSizeForZh(double titleZh, double titleBaseZhAt720) {
  return titleBaseZhAt720 > 0 ? titleZh * kTitlePinSizeAt720 / titleBaseZhAt720 : 0;
}
inline double titleEnSizeForZh(double titleZh, double titleBaseZhAt720) {
  return titleBaseZhAt720 > 0 ? titleZh * kTitleEnSizeAt720 / titleBaseZhAt720 : 0;
}

// 画布尺寸（输出屏幕像素）。默认 = 样件批次画布，未设置时仅作占位，
// 是否已设置由 settings 的 tqQtCanvasW/H 记录判定（见 settings.hpp）。
struct CanvasSize {
  int width = static_cast<int>(kCanvasBaseW);
  int height = static_cast<int>(kCanvasBaseH);
};
inline bool operator==(const CanvasSize& a, const CanvasSize& b) {
  return a.width == b.width && a.height == b.height;
}
inline bool operator!=(const CanvasSize& a, const CanvasSize& b) {
  return !(a == b);
}
// 自定义宽高合理范围：宽 320..7680、高 240..7680（覆盖 8K 横/竖屏），
// 宽高比 1:4..4:1（覆盖竖屏 LED 到 32:9 超宽，挡住误填的极端值）。
inline constexpr int kCanvasMinW = 320;
inline constexpr int kCanvasMaxW = 7680;
inline constexpr int kCanvasMinH = 240;
inline constexpr int kCanvasMaxH = 7680;
inline bool isValidCanvasSize(int width, int height) {
  if (width < kCanvasMinW || width > kCanvasMaxW || height < kCanvasMinH ||
      height > kCanvasMaxH)
    return false;
  const double ratio = static_cast<double>(width) / height;
  return ratio >= 0.25 && ratio <= 4.0;
}
inline bool isValidCanvasSize(const CanvasSize& c) {
  return isValidCanvasSize(c.width, c.height);
}
// 向导预设（顺序即界面顺序）：16:9 四档 + 4:3 一档；自定义不在表内。
inline const std::vector<CanvasSize>& canvasPresets() {
  static const std::vector<CanvasSize> kPresets = {
      {1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}, {1024, 768}};
  return kPresets;
}
// "1920x1080" 形（Settings.canvasSize 同形）；分隔符 x/X/×、两侧空格可容忍，
// 解析后仍须过 isValidCanvasSize，否则 nullopt。
inline std::optional<CanvasSize> parseCanvasSize(const std::string& text) {
  size_t sep = std::string::npos;
  size_t sepLen = 1;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == 'x' || text[i] == 'X') { sep = i; break; }
    // UTF-8 ×（0xC3 0x97）
    if (static_cast<unsigned char>(text[i]) == 0xC3 && i + 1 < text.size() &&
        static_cast<unsigned char>(text[i + 1]) == 0x97) {
      sep = i; sepLen = 2; break;
    }
  }
  if (sep == std::string::npos) return std::nullopt;
  auto num = [](const std::string& s) -> std::optional<int> {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t')) --e;
    if (b >= e) return std::nullopt;
    long v = 0;
    for (size_t i = b; i < e; ++i) {
      if (s[i] < '0' || s[i] > '9') return std::nullopt;
      v = v * 10 + (s[i] - '0');
      if (v > 100000) return std::nullopt;
    }
    return static_cast<int>(v);
  };
  const auto w = num(text.substr(0, sep));
  const auto h = num(text.substr(sep + sepLen));
  if (!w || !h || !isValidCanvasSize(*w, *h)) return std::nullopt;
  return CanvasSize{*w, *h};
}
inline std::string formatCanvasSize(const CanvasSize& c) {
  return std::to_string(c.width) + "x" + std::to_string(c.height);
}
// 字号按画布高缩放（铁律口径）：s=canvasH/720，720 高中文基准 100、
// 1080 高即 150（100*1.5）；装饰/拼音/英文同乘 s，见各导出实现。
inline double canvasScaleH(double canvasH) { return canvasH / kCanvasBaseH; }
inline double zhSizeAtCanvas(double baseZhSizeAt720, double canvasH) {
  return baseZhSizeAt720 * canvasScaleH(canvasH);
}
}  // namespace lyriccore
