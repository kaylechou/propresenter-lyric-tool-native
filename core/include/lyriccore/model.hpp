#pragma once
#include <optional>
#include <string>
#include <vector>
namespace lyriccore {
// 逐字格式（样式模板/逐字编辑）：字段 optional，未设继承段落/主题/全局。
struct CharFormat {
  std::optional<std::string> fontFamily;
  std::optional<double> sizeScale;   // 相对基准字号倍率
  std::optional<std::string> colorHex;
  std::optional<bool> bold;
  std::optional<bool> italic;
  bool empty() const {
    return !fontFamily && !sizeScale && !colorHex && !bold && !italic;
  }
};
struct Line {
  std::string text;          // one lyric line (UTF-8)
  std::string translation{}; // 英文译文行（可空；首字母大写由数据本身保证）
  // 逐字格式，与 text 码点平行；空 vector=整行无逐字格式，
  // 元素 nullopt=该字继承。逐句格式=整行同值（applyLineFormat）。
  std::vector<std::optional<CharFormat>> charFormats{};
};
// 逐段格式（段落模块）：对齐 0=左 1=右 2=居中（照 ProPresenter paragraph_style
// alignment 实测值）；lineHeightMultiple 行距倍数；zhSizeScale 相对基准字号倍率。
struct ParaFormat {
  int alignment = 2;
  double lineHeightMultiple = 1.0;
  double zhSizeScale = 1.0;
  bool customized = false;  // 段落模块显式设置后才覆盖主题/全局对齐行距
};
struct Section {
  std::string name;                                   // 段落名，如 主歌一/副歌，可空
  std::vector<Line> lines;
  ParaFormat format{};
};
struct Song {
  std::string title;
  std::string artist;
  std::string titleTranslation;   // 歌名英文译文（可空，歌名页英文层用）
  std::string artistTranslation;  // 歌手英文译文（可空）
  // 歌名/歌手逐字格式，与 title/artist 码点平行（补丁 B，2026-12-16）；
  // 空 vector=无逐字格式（默认，向后兼容旧构造/旧数据），元素
  // nullopt=该字继承歌名页样式同步规则（字体/颜色/渐变/描边/阴影/
  // 滚动与歌词页同步，逐字颜色让位于渐变，口径同歌词页）。
  std::vector<std::optional<CharFormat>> titleCharFormats{};
  std::vector<std::optional<CharFormat>> artistCharFormats{};
  std::vector<Section> sections;
};
struct Page {
  std::string sectionName;                            // 所属段落名，可空
  std::vector<std::string> lines;                     // 本页歌词行
  std::vector<std::string> translations;              // 与 lines 平行；缺项/空串 = 无译文
  // 与 lines 平行：每行逐字格式（与该行文本码点平行，paginate 按 trim
  // 后文本切片透传）；内层空 vector = 该行无逐字格式。歌名页同此：
  // paginate 把 Song.titleCharFormats/artistCharFormats 透传到歌名页
  // 对应行（补丁 B；此前歌名页恒空）。导出层 .pro RTF 多段/.pptx 多
  // run 读此字段；手工构造 Page 时可缺项（缺项按无格式处理）。
  std::vector<std::vector<std::optional<CharFormat>>> charFormats{};
  bool isTitlePage = false;
  ParaFormat format{};                                // 所属段落格式透传（歌名页默认）
  bool blank() const { return lines.empty(); }
};
// Parse plain text: blank line separates sections; a line that is only a
// section label (主歌/副歌/桥段/…) starts a named section. Labels recognized
// in zh/en; see clean.cpp kSectionLabels. Title/artist set by caller.
// 纯文本导入不解析译文：Line.translation 由调用方（翻译流程/UI）填入。
Song parsePlainText(const std::string& text);
bool isSectionLabel(const std::string& line, std::string* normalized = nullptr);
}
