#pragma once
namespace lyriccore {
// 排版基准单一来源（ARCHITECTURE.md §8-C6）：画布随输出屏幕，1280x720
// 只是 2026-12-15 真实样件批次的默认画布；歌词中文基准字号 84 为
// 720 高画布口径（s=canvasH/kCanvasBaseH，装饰/拼音/英文比例皆以此为锚）。
// decoration/pro/pptx/paginate 的公式与默认值一律引用此处，数值不变。
inline constexpr double kCanvasBaseW = 1280;
inline constexpr double kCanvasBaseH = 720;
inline constexpr double kBaseZhSizeAt720 = 84;
}  // namespace lyriccore
