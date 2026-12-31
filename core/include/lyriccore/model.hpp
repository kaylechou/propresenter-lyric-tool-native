#pragma once
#include <array>
#include <map>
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
  // 预览逐句/逐字位置（720 高基准画布单位，右/下为正）。
  std::optional<double> offsetX;
  std::optional<double> offsetY;
  // ProPresenter 字体相关逐句/逐字设置：描边、阴影、渐变、大小写、
  // 字距、行距。未设继承主题/全局/段落；整句同值时导出折叠到元素级。
  std::optional<std::string> strokeColorHex;
  std::optional<double> strokeWidth;  // zh=100、720 高基准
  std::optional<bool> shadowOn;
  std::optional<std::string> shadowColorHex;
  std::optional<double> shadowAngle;
  std::optional<double> shadowOffset;
  std::optional<double> shadowRadius;
  std::optional<double> shadowOpacity;
  std::optional<bool> gradientOn;
  std::optional<std::string> gradientFromHex;
  std::optional<std::string> gradientToHex;
  std::optional<double> gradientAngle;
  std::optional<int> textTransform;  // 0无 1全大写 2全小写 3首字母大写
  std::optional<double> charSpacing;  // 720 基准
  std::optional<double> lineHeight;
  bool empty() const {
    return !fontFamily && !sizeScale && !colorHex && !bold && !italic &&
           !offsetX && !offsetY && !strokeColorHex && !strokeWidth &&
           !shadowOn && !shadowColorHex && !shadowAngle && !shadowOffset &&
           !shadowRadius && !shadowOpacity && !gradientOn &&
           !gradientFromHex && !gradientToHex && !gradientAngle &&
           !textTransform && !charSpacing && !lineHeight;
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
  // 与 lines 平行来源索引：歌词页 section/line；歌名页 -1/行号，
  // labelAsTag=false 的段落名行 -2/-1。预览点选回写 song_ 用。
  std::vector<int> sourceSections{};
  std::vector<int> sourceLines{};
  bool isTitlePage = false;
  bool isScrollPage = false;  // 滚动文本分页（导出时插入，见 ScrollTextPage）
  ParaFormat format{};                                // 所属段落格式透传（歌名页默认）
  bool blank() const { return lines.empty(); }
};
// 导出拦截统一口径（P1 空歌词导出）：至少一页非歌名页含非空白歌词行
// 才可导出。歌名/歌手、段落名行（labelAsTag=false 时 sourceSections=-2
// 的正文首行）、纯空白行、只有译文都不算有效歌词。core 各导出函数
// （.pro/.pptx/.txt/.probundle 内层）据此返回空，app 入口据此报错且
// 不写文件/不覆盖原文件，杜绝「改成空歌词后导出空文件报成功」。
bool hasExportableLyricPages(const std::vector<Page>& pages);
// ---- 段落标记单表（1.1.0）----
// 全工程唯一段落别名表在 model.cpp（kSectionClasses，按类分组）：
// 主表 isSectionLabel、clean 的 markerClass/isLabelLine（LABEL_RE）、
// .pro 分组颜色/快捷键、inferLabel 规范名全部由此表生成，不再各写一份。
// 新增别名只改该表一行，三层自动同源。
struct SectionAlias {
  std::string alias;    // 别名原文（如 后副歌 / Post-Chorus / ラップ）
  std::string classId;  // verse/prechorus/chorus/postchorus/bridge/intro/
                        // interlude/outro/rap/solo/instrumental/breakdown/
                        // build/drop/vamp/turnaround/modulation/chant/
                        // worship/improv/declaration/response/repeat/
                        // ensemble/spoken/liturgy/doxology/reprise/section
  std::string lang;     // zh/zh-TW/en/ja/ko/es/…（markerLang/inferLabel 用）
  int hotKey = 0;       // .pro 分组默认快捷键 1=A…26=Z，0=无（section 类按字母）
  double r = 0.5, g = 0.5, b = 0.5;  // .pro 分组默认颜色
  unsigned flags = 0;   // bit0 子串可命中 markerClass；bit1 规范名（inferLabel）；
                        // bit2 final 修饰别名（ラスサビ）；bit3 big（大サビ）；
                        // bit4 只认括号/冒号装饰式（Amen/阿们等歌词常用词）
};
const std::vector<SectionAlias>& sectionAliases();

struct SectionLabelInfo {
  bool found = false;
  std::string normalized;  // 去装饰后的段落名原文（不上屏，进分组名）
  std::string classId;     // 同 SectionAlias::classId
  std::string lang;
  int number = 0;          // 编号（主歌四/Verse II/①/1st Ending…），无=0
  int repeat = 0;          // 重复标记（Chorus x2/副歌两遍），无=0
  std::string modifier;    // "final"/"big"/"small"/""（Final Chorus/最后副歌…）
  int hotKey = 0;          // 默认快捷键（verse 按编号 A/S/D/F/G…顺延）
  double r = 0.5, g = 0.5, b = 0.5;
};
// 整行段落名判定（锚定全行）：装饰括号/冒号、前缀修饰、编号
// （阿拉伯/全角/①②/罗马/中文/英文拼写/序数）、x2 重复标记均可。
SectionLabelInfo classifySectionLabel(const std::string& line);
// markerClass 语义：先整行判定，未中再按子串别名（flags bit0）找，
// 长>24 码点返回未中（保留旧口径）。clean::markerClass 由此生成。
SectionLabelInfo classifySectionMarker(const std::string& text);
// .pro 分组名 -> 默认快捷键/颜色（同源单表）；未知分组 hotKey=0。
int sectionHotKeyForLabel(const std::string& label);
bool sectionColorForLabel(const std::string& label, double* r, double* g, double* b);
// 段落标签差异化配色（1.2.0-beta.7，用户定）：主歌/副歌/桥段/预副歌/
// 前奏/间奏/尾声等每类不同背景色，预览/.pro 分组色/.pptx 页角标签
// 共用同一解析。默认色取单表 kSectionClasses 类色（与 .pro 分组色
// 历史口径一致），用户可按类覆盖（overrides 键=classId，含 "other"
// 未知段落回退，默认 #335577，旧单一标签背景色迁移到此键）。
// 主歌二/三按真实样件口径在类色上渐深（覆盖色同样渐深）。
struct SectionLabelClassColor {
  std::string classId;
  double r = 0.5, g = 0.5, b = 0.5;
};
// 设置区展示的 11 类（顺序即界面顺序，末位 other）。
std::vector<SectionLabelClassColor> sectionLabelClassDefaults();
// 解析某段落名的标签背景色：类覆盖 > 单表类色 > other 覆盖/默认。
// 恒返回 true（未知段落也有 other 回退色，不再无色）。
bool resolveSectionLabelColor(
    const std::string& label,
    const std::map<std::string, std::array<double, 3>>& classOverrides,
    double* r, double* g, double* b);
// 标签文字色可读性：首选色与背景对比度 >=3 时原样用，否则在黑/白中
// 取对比度高者（浅色类背景上白字看不清时自动转黑字，反之亦然）。
std::array<double, 3> readableLabelTextColor(
    const std::array<double, 3>& bg,
    const std::array<double, 3>& preferred);
// inferLabel 规范名：单表中 flags bit1 且 lang+class 命中者；
// 无则回退 en 规范名，再无返回空串。verse 编号拼法由 clean 处理。
std::string sectionCanonicalLabel(const std::string& classId, const std::string& lang);
// 输出段落标签语言（1.1.1）：label 按目标语言规范名输出
// （zh-CN/zh-TW/en/ja/ko；空=原文）。未知段落名原样返回；
// 编号与 final 修饰保留。预览/txt/pptx/.pro 分组名同口径。
std::string localizedSectionLabel(const std::string& label,
                                  const std::string& lang);

// Parse plain text: blank line separates sections; a line that is only a
// section label (主歌/副歌/桥段/…) starts a named section. Labels recognized
// from the single table above (zh/zh-TW/en/ja/ko + Electron 多语别名).
// Title/artist set by caller. 段落名只进 Section.name，绝不进歌词行（不上屏）。
// 纯文本导入不解析译文：Line.translation 由调用方（翻译流程/UI）填入。
Song parsePlainText(const std::string& text);
bool isSectionLabel(const std::string& line, std::string* normalized = nullptr);
}
