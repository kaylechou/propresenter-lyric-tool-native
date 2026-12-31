#pragma once
#include "lyriccore/export_options.hpp"  // ProOptions/PptxOptions（不再拖入导出头，§8-C1）
#include "lyriccore/rtf.hpp"
#include <string>
#include <vector>
namespace lyriccore {
// 主题样式库（内置 34 个：24 个命名主题 + 10 个 gen-* 通用形状主题）。
// 数据由 tools/gen_theme_data.py 从 Electron 版 index.html 的 THEME_STYLES
// 实抽生成 core/src/theme_data.inc（勿手抄/手改 .inc，改源后重跑脚本）。
// 样式取自 pro 主题文件夹各主题的主歌词 slide，只存样式参数（字体名仅作
// 引用，不内嵌主题文件、背景图、字体文件），与 Electron 版口径一致。
struct ThemeShadow {
  double angle = 315;    // 度
  double offset = 5;
  double radius = 5;
  double opacity = 0.75; // 0..1
  std::string colorHex = "#000000";
};
struct ThemeStyle {
  std::string id;          // 如 topograph / gen-bottom-bar
  std::string name;        // 如 Topograph（.proTheme 文件名/包内目录名）
  std::string src;         // 来源标注，如 "Topograph 主题" / "通用主题"
  std::string fontName;    // index.html 原值，如 "Helvetica Neue"
  std::string fontFamily;  // THEME_FAMILY_MAP 覆盖后，如 npcc 的 "Proxima Nova"
  std::string psName;      // PostScript 名（THEME_PS_MAP；无映射时 = fontFamily）。
                           // Electron 版不写入 Font 消息，仅作字体可用性
                           // 核对引用（prothemeFontMsg 注释 E1/E2）。
  double size = 70;        // 主行字号（主题原值；.proTheme 基准层用原值，
                           // 不套 themeMainPt 放大）
  std::string colorHex = "#ffffff";
  bool bold = false;
  bool italic = false;
  TextAlign align = TextAlign::Center;
  double lineHeight = 1.0; // 行距倍数（index.html 的 lh）
  double strokeWidth = 0;  // 描边宽（index.html 的 strokeW，主题字号口径）
  std::string strokeColorHex = "#ffffff";
  ThemeShadow shadow;
  bool hasShadow = true;   // 内置 34 个全有阴影（标准阴影或主题自有值）
  // 主题渐变填充（内置 34 个无渐变数据，为空；用户/导入主题可设，
  // applyTheme 同步到 ProOptions.gradient，歌名+歌词双处写）。
  // 字段加在末尾：theme_data.inc 聚合初始化缺尾项取默认值，不受影响。
  std::optional<TextGradient> gradient = std::nullopt;

  Rgb color() const;        // colorHex 解析（0..1）
  Rgb strokeColor() const;  // strokeColorHex 解析
  TextShadow textShadow() const;  // shadow 转 TextShadow（颜色解析为 Rgb）
};
// 内置主题表（顺序与 index.html THEME_STYLES 一致）。
const std::vector<ThemeStyle>& builtinThemes();
// 按 id 查内置主题；找不到返回 nullptr（导入主题不在 core 内置表内）。
const ThemeStyle* themeById(const std::string& id);
// "#rrggbb" -> Rgb（0..1）；格式不对返回白色（照 Electron prothemeColorRaw
// 解析失败回退 [1,1,1]）。
Rgb hexToRgb(const std::string& hex);
// Rgb -> "RRGGBB"（大写，pptx srgbClr 用）。
std::string rgbToHex(Rgb c);
// 主题主行字号放大（照 Electron themeMainPt）：译文 round(S*92/120)、
// 拼音 round(S*50/120) 任一低于下限（36/24）时 S 逐磅上调，只放大不缩小。
// .proTheme 基准层不用此值（用 theme.size 原值）。
double themeMainPt(const ThemeStyle& theme);

// 主题应用：把字体/颜色/渐变/粗细/斜体/对齐/行距/描边/阴影写入导出
// options（原地修改，canvas/拼音/英文/滚动/转场/装饰/媒体/歌名页单独
// 覆盖等其余字段不动——覆盖是用户单独改的歌名页样式，换主题不冲掉；
// 主题无渐变/无阴影时清掉 options 对应项，防上一主题残留）。
// 写入的是全歌样式：歌名页与歌词页同步生效（不分跟随档）。
// 字号不套主题：core 几何基准（歌词 100s、歌名 120s/115s，s=canvasH/720）
// 不变，theme.size 只用于描边等比换算与 .proTheme 基准层原值。
// 描边换算（等比于字号，照铁律）：
//   ProOptions.strokeWidthAt720 = 100 * strokeWidth / size
//     （导出时再按 zhActual/100 缩放，zh=100 时描边 = 100*strokeWidth/size）
//   PptxOptions.strokeWidthPt   = 75 * strokeWidth / size
//     （75pt = 100 画布单位在 720 高/7.5inch 下的 pt 值）
// 字体名：ProOptions.fontName = fontFamily 去空格（如 CMGSans，照样件
// Font.name=MicrosoftYaHei 口径）、fontFamily = fontFamily 原值；
// PptxOptions.fontName = fontFamily 原值（PowerPoint typeface 名）。
void applyTheme(const ThemeStyle& theme, ProOptions& opt);
void applyTheme(const ThemeStyle& theme, PptxOptions& opt);
}  // namespace lyriccore
