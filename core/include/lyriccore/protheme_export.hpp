#pragma once
#include "lyriccore/theme.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace lyriccore {
// .proTheme 生效层样式覆盖（双层规则的用户 2026-11-03 定稿，见下）。
// 未填字段 = 用主题原值；text 为歌词 slide 的示例文本（RTF run 与
// custom_attributes 范围按此文本）。
struct ProThemeEffectiveStyle {
  std::string text = "Lyrics";
  std::optional<std::string> fontFamily;
  std::optional<double> size;
  std::optional<Rgb> color;
  std::optional<bool> bold;
  std::optional<bool> italic;
  std::optional<TextAlign> align;
  std::optional<double> lineHeight;
  // 各页分别文件时给主题名加后缀（如 " p1 歌名页"），避免多份导入
  // ProPresenter 时内部主题名相同冲突（2026-12-16 样件疑点 5）。
  std::string nameSuffix;
};
// 生成 .proTheme（zip 字节，STORED）：包内含 "<主题名>/Theme"（Template
// 文档）与 "<主题名>/Assets/" 空目录（无背景图时仍保留，照 Electron F3）。
// 字体只引用、不打包字体文件；不写背景 Assets 内容。
//
// 双层输出（照 Electron prothemeDoc 双层规则）：
// - 基准层：歌词 slide（Fullscreen Lyrics / Lower Third Lyrics）元素外层
//   Attributes = 主题原值（字体/字号/颜色/粗细/斜体/对齐/行距/描边），
//   元素级 stroke/shadow 亦主题原值；基准字号用 theme.size 原值，
//   不套 themeMainPt 放大。
// - 生效层：同一元素 RTF run + custom_attributes.original_font =
//   effective 覆盖后的最终样式（未传 effective 时 = 基准值）。
//   RTF 走 core/rtf 唯一入口（三坑规则：扩展色表按生效文字色/主题描边色、
//   背景透明；\cb3 后分隔空格；fs=字号*2、paperw=框宽*20）。
//   注：Electron 版 prothemeRtf 不写 \cb3/描边色表且 paperw=画布宽*20，
//   core 版按三坑规则统一，未真机验两者差异。
// - 其余 13 张 slide 中性默认（Arial 44 白色居中、无描边无阴影），
//   文本为 slide 名。15 张 slide 名照 PROTHEME_SLIDE_NAMES 顺序。
// - 所有文本元素 scale_behavior=1（展开以适应文本）、vertical=1、
//   info=3、text_scroller 照 Electron 样本值（rate 0.5/repeat/0.0617…）。
// - 歌词框 (150,487,1620,106)、歌名框 (150,300,1620,300) 为 1920x1080
//   基准，按 canvasW/1920、canvasH/1080 缩放（Electron 中性 slide 框
//   未缩放，core 版统一缩放）；Slide.size 写画布尺寸。
// - application_info 照 Electron PROTHEME_HEADER_BYTES 样本值
//   （platform=1 macOS、platform_version 12.3、application=1、
//   application_version 7.11 build "111816149"），未真机验。
// uuids 可注入以便测试确定性（每 slide 元素+slide 各一，共 30 个）；
// 空则内部生成。不考虑 7.16、不做 .pro6。
std::vector<uint8_t> exportProTheme(
    const ThemeStyle& theme, double canvasW = 1920, double canvasH = 1080,
    const std::optional<ProThemeEffectiveStyle>& effective = std::nullopt,
    const std::vector<std::string>& uuids = {});
}  // namespace lyriccore
