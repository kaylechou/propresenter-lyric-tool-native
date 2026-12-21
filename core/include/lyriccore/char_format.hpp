#pragma once
#include "lyriccore/model.hpp"
#include "lyriccore/rtf.hpp"  // Rgb / parseHexColor
#include <string>
#include <vector>
namespace lyriccore {
// 逐段/逐句/逐字格式编辑（core 操作，界面入口接此）。
// 逐段：Section.format（ParaFormat）；逐句：整行 CharFormat；
// 逐字：Line.charFormats 码点区间。区间越界钳制，空区间返回 false。
bool applyCharFormat(Song& song, int sectionIdx, int lineIdx, int charStart,
                     int charEnd, const CharFormat& fmt);
bool applyLineFormat(Song& song, int sectionIdx, int lineIdx,
                     const CharFormat& fmt);
bool clearCharFormats(Song& song, int sectionIdx, int lineIdx);
// 歌名页逐字格式（补丁 B）：artist=false 作用于 Song.title、true 作用于
// Song.artist，区间/合并口径同 applyCharFormat；文本为空/区间空返回 false。
bool applyTitleCharFormat(Song& song, bool artist, int charStart,
                          int charEnd, const CharFormat& fmt);
bool clearTitleCharFormats(Song& song, bool artist);
// 连续同格式 run 切分（导出层/预览用）：text 为 run 文本。
struct FormatRun { std::string text; std::optional<CharFormat> format; };
std::vector<FormatRun> formatRuns(const Line& line);
// 导出层共用解析：text + 与码点平行的 charFormats（缺项=继承）切成
// 连续同格式 run 并解析字段——colorHex 解析失败按继承（不静默变白）、
// sizeScale 非正按 1、空 CharFormat 与 nullopt 同等对待后合并相邻
// 同值 run。无任何有效格式时返回单个全继承 run（导出走旧路径）。
struct ResolvedRun {
  std::string text;
  std::optional<std::string> fontFamily;
  double sizeScale = 1.0;
  std::optional<Rgb> color;
  std::optional<bool> bold;
  std::optional<bool> italic;
  double offsetX = 0, offsetY = 0;
  std::optional<Rgb> strokeColor;
  std::optional<double> strokeWidth;
  std::optional<bool> shadowOn;
  std::optional<Rgb> shadowColor;
  std::optional<double> shadowAngle, shadowOffset, shadowRadius,
      shadowOpacity;
  std::optional<bool> gradientOn;
  std::optional<Rgb> gradientFrom, gradientTo;
  std::optional<double> gradientAngle;
  std::optional<int> textTransform;
  std::optional<double> charSpacing, lineHeight;
  bool plain() const {
    return !fontFamily && sizeScale == 1.0 && !color && !bold && !italic &&
           offsetX == 0 && offsetY == 0 && !strokeColor && !strokeWidth &&
           !shadowOn && !shadowColor && !shadowAngle && !shadowOffset &&
           !shadowRadius && !shadowOpacity && !gradientOn && !gradientFrom &&
           !gradientTo && !gradientAngle && !textTransform && !charSpacing &&
           !lineHeight;
  }
};
std::vector<ResolvedRun> resolvedRuns(
    const std::string& text,
    const std::vector<std::optional<CharFormat>>& charFormats);
// 样式模板（tqSectionStyleTemplates 形状的 core 模型，持久化见 settings）。
struct SectionStyleTemplate {
  std::string id;
  std::string name;
  std::optional<std::string> font;
  std::optional<double> size;
  std::optional<std::string> color;
  std::optional<bool> bold;
  std::optional<bool> italic;
  std::optional<std::string> align;  // left/center/right
  std::optional<double> lh;
  std::optional<double> strokeW;
  std::optional<std::string> strokeColor;
  // shadow 原始形状未逐字段核实，保留可选文本描述（JSON 层保真见 settings）
  std::optional<std::string> shadowJson;
};
// 模板应用到段落格式+逐句格式（只应用模板中存在的字段）。
bool applySectionStyleTemplate(Song& song, int sectionIdx, const SectionStyleTemplate& tpl);
}  // namespace lyriccore
