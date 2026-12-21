#pragma once
#include <optional>
#include <string>
#include <vector>
namespace lyriccore {
struct Rgb { double r, g, b; };  // 0..1
// "#rrggbb" / "rrggbb" -> Rgb（0..1）；格式不对返回 nullopt（调用方
// 按继承处理，不静默变白——与 theme::hexToRgb 的回退白不同，逐字
// 颜色写错时宁可继承段落色）。逐字/逐句颜色解析唯一入口。
std::optional<Rgb> parseHexColor(const std::string& hex);
// 段落对齐，数值照 ProPresenter paragraph_style alignment 实测
// （graphicsData.proto Alignment：LEFT=0/RIGHT=1/CENTER=2；
//  与 model::ParaFormat.alignment 的 int 口径一致，可直接互转）。
enum class TextAlign { Left = 0, Right = 1, Center = 2 };
// 文字阴影（主题 shadow 同构）。offset/radius 单位由各导出 options 自行
// 注明：ProOptions 为 720 高基准画布单位（导出乘 s=canvasH/720），
// PptxOptions 为 pt（照 Electron ebRunXml 的 outerShdw 换算）。
struct TextShadow {
  double angle = 315;    // 度
  double offset = 5;
  double radius = 5;     // 模糊半径
  double opacity = 0.75; // 0..1
  Rgb color{0, 0, 0};
};
struct RtfStyle {
  std::string fontName;      // 如 Microsoft YaHei
  double size = 100;         // 字号（画布坐标）
  Rgb color{1,1,1};          // 文字色（真实值，进扩展色表第 1 项）
  Rgb strokeColor{0,0,0};    // 描边色（真实值，进扩展色表第 2 项）
  double strokeWidth = 0;
  bool bold = true;
  bool italic = false;
  TextAlign align = TextAlign::Center;  // \ql/\qr/\qc
  double lineHeight = 1.0;              // 行距倍数，\sl=lineHeight*240
  double kerning = 0;
  double boxWidth = 1000;    // paperw = 框宽*20
};
// RTF 一段 run（逐字/逐句格式）：未设字段继承 RtfStyle 基准。
// size 为绝对字号（画布坐标，调用方按 sizeScale 换算）；描边宽随
// run 字号等比（strokewidth = strokeWidth * runSize/style.size * 20，
// 铁律描边按字号等比），描边色全元素共用 style.strokeColor
// （CharFormat 无描边色字段）。
struct RtfRun {
  std::string text;
  std::optional<Rgb> color;
  std::optional<bool> bold;
  std::optional<bool> italic;
  std::optional<double> size;
  std::optional<std::string> fontName;  // RTF 字体名（无空格口径同 style）
  double offsetX = 0, offsetY = 0;      // 画布单位，右/下为正
  std::optional<Rgb> strokeColor;
  std::optional<double> strokeWidth;    // 画布单位
  std::optional<double> charSpacing;    // 画布单位
  std::optional<int> textTransform;
};
// RTF 生成唯一入口（RTF 三坑，AGENTS 2026-12-15）：
// 1) 扩展色表三项依次文字色/描边色/背景透明，必须按元素真实色生成；
// 2) \cb3 后加分隔空格，否则首个英文/拼音词被 ProPresenter 吃掉；
// 3) fs=字号*2、strokewidth=描边*20、expndtw=kerning*20、paperw=框宽*20；
//    中文与音调字母用 \uN? 转义。
std::string makeRtf(const std::string& text, const RtfStyle& st);
// 多段版（逐字/逐句）：色表前三项恒为基准文字色/描边色/背景透明
// （\cf1/\strokec2/\highlight3\cb3 口径不变），各 run 的真实文字色
// 去重后依次追加为 \cf4、\cf5…，扩展色表同序追加且每项 alpha=1，
// 背景项（第 3 项）恒透明；字体表 \f0 为基准字体，run 字体去重
// 追加 \f1…。run 间只写变化的控制字（\cf/\b/\b0/\i/\i0/\fs/\f/
// \strokewidth+\strokec2）；\cb3 后分隔空格照旧（防首词被吃），
// 以字母结尾的控制字（\b/\i）后跟文本时补分隔空格防与首词粘连。
// 单段且无覆盖时与 makeRtf 逐字节一致（旧导出不回归）。
std::string makeRtfRuns(const std::vector<RtfRun>& runs, const RtfStyle& st);
}
