#pragma once
#include <optional>
#include <string>
#include <vector>
namespace lyriccore {

// ---- 旧接口（保留不动，app 在用）----
// 文本清理（子集）：
// - 去 BOM、统一换行 CRLF/CR -> LF
// - 去行首尾空白（含全角空格）、折叠行内连续空格为单个（保留英文词间空格）
// - 去除纯谱面行（和弦行：只含 A-G、#、b、m、数字、/、空格等且无汉字）
std::string cleanText(const std::string& text);
bool isChordOnlyLine(const std::string& line);

// ---- Electron 对齐接口（规则见 ELECTRON_RULES.md §1，源 files/desktop-lyric-tool/app/index.html）----
// 六个清理开关，不持久化；默认值即 Electron HTML 初始 aria-pressed。
struct CleanOptions {
  bool optNotation = true;     // 删简谱数字行
  bool optChords = true;       // 删和弦行与谱头信息
  bool optEdges = false;       // 去行首尾数字符号（默认关）
  bool optSpaces = true;       // 只去汉字间空格
  bool optPunct = true;        // 去除标点符号
  bool optStripPinyin = true;  // 去括号拼音
};

// 乱码删除清单条目（Electron noteGarble/lastGarbleHits）：原行 / 删掉内容 / 结果。
struct GarbleHit {
  std::string orig;
  std::string removed;
  std::string result;
};

struct LabeledSection {
  std::string label;  // 可空（无标签段）
  std::vector<std::string> lines;
};

// organize 入口返回（Electron organizeSheetLyrics/organizeLyrics 的 {text,title,changed,msg,garble}）。
struct OrganizeResult {
  std::string text;
  std::string title;   // 谱头认出的歌名（organizeLyrics 恒空）
  bool changed = false;
  std::string msg;
  std::vector<GarbleHit> garble;
};

// ---- 字幕解析（§1.12，Electron L4766-L4963）----
// 时间为秒；JS 的 null 以 std::nullopt 表示。
struct SubtitleCue {
  std::optional<double> start;
  std::optional<double> end;
  std::string text;
};
struct ParsedSubtitles {
  std::string title;  // 仅 LRC [ti:] 有值，其余恒空（同 Electron）
  std::vector<SubtitleCue> cues;
};
// organizeCues 返回（Electron {sections, chorusCount, lineCount[, verseNumbered]}；
// labelStructure 命中时 JS 无 verseNumbered 字段，此处恒 false）。
struct OrganizeCuesResult {
  std::vector<LabeledSection> sections;
  int chorusCount = 0;
  int lineCount = 0;
  bool verseNumbered = false;
};
bool looksLikeSubtitles(const std::string& text);  // L4766
// L4774：h:mm:ss.mmm 优先于 m:ss.mmm（全串先找前者），./, 均可；无匹配 nullopt。
std::optional<double> parseTimecode(const std::string& s);
std::string cleanCueText(const std::string& t);  // L4781
// L4790：ASS/SSA 按首个 Format: 行定位 start/end/text 列（缺省 1/2/9、
// 列名缺失时 start/end 回落 1/2、text 回落最后一列），不排序；
// LRC [ti:]/[offset:](毫秒)/多标签每标签一 cue，按 start 排序、
// end=下一 start（末条 start+4）；SRT/VTT 空行分块、序号行忽略、按 start 排序。
ParsedSubtitles parseSubtitles(const std::string& text);
// L4928：labelStructure 找重复副歌优先；否则 gap>=2.2s 或 held>=9s 处断段，
// 分出 >=2 段依次标主歌一、二…，单段无标签。标签语言由 cue 文本推断（setSongLang）。
OrganizeCuesResult organizeCues(const std::vector<SubtitleCue>& cues);
std::string organizeSummary(const OrganizeCuesResult& org);  // L4956

// 入口（§1.1 / §1.4 / §1.12 字幕+纯文本路径 / §1.9）。
// garble 非空时回填乱码清单（cleanLyrics 的 lastGarbleHits）。
std::string cleanLyrics(const std::string& text, const CleanOptions& opt,
                        std::vector<GarbleHit>* garble = nullptr);
std::string applyPunctSetting(const std::string& text, const CleanOptions& opt);
OrganizeResult organizeLyrics(const std::string& text, const CleanOptions& opt);
OrganizeResult organizeSheetLyrics(const std::string& text, const CleanOptions& opt);

// ---- 辅助判定（§1.2/1.3/1.5/1.6/1.7/1.8/1.10）----
bool isNotationLine(const std::string& line);    // 汉字占比<0.35 且记谱字符>=0.5
bool isChordToken(const std::string& tok);       // 含 OCR 残词 ACH/GmA/BD/DA
bool isChordLine(const std::string& line);
bool isGibberishLine(const std::string& line);
bool isSheetInfoLine(const std::string& line);
bool isHeaderKeywordLine(const std::string& line);
bool isMergedHeaderNumberLine(const std::string& line);
int findLyricAnchor(const std::vector<std::string>& lines);  // 无则 -1
int cjkCount(const std::string& s);              // [一-鿿] 计数（§1.6 口径）
// 行内残渣清理（白名单 GOD/LORD/JESUS/AMEN/HOLY）；garble 非空时记清单。
std::string stripInlineNoise(const std::string& line, std::vector<GarbleHit>* garble = nullptr);
// 去括号拼音（§1.2）；always=true 无视开关。
std::string stripBracketPinyinText(const std::string& text, const CleanOptions& opt, bool always = false);
bool isPinyinBracketContent(const std::string& raw);
std::vector<std::string> splitLongLineByPunct(const std::string& line);   // §1.3，弱标点阈值 28
std::vector<std::string> splitLineByStrongPunct(const std::string& line); // 只按 。；！？

// 段落标记单表（1.1.0，model.cpp kSectionClasses 三层同源）：
// (a) 整行段落名 LABEL_RE 口径 = classifySectionLabel 锚定全行
bool isLabelLine(const std::string& line);
// (b) 标记分类 markerClass = classifySectionMarker（子串口径，长>24
//     返回空串）；返回 verse/prechorus/chorus/postchorus/bridge/intro/
//     interlude/outro/rap/solo/…（全类见 model.hpp）或 ""
std::string markerClass(const std::string& t);
std::string markerLang(const std::string& t);  // 无命中默认 "en"，空串返回 ""
std::string cleanMarkerText(const std::string& t);
bool isBareVerseLabel(const std::string& label);
std::string inferLabel(const std::string& cls, int verseNo, const std::string& lang);
std::string detectSongLang(const std::string& text);
// (c) 行内标记 markerInLine（L4430）
struct MarkerInLine {
  bool found = false;
  std::string label;
  std::string rest;
};
MarkerInLine markerInLine(const std::string& line);
bool looksLyricLine(const std::string& s);

// 结构推断（§1.10）
int sharedPrefixCount(const std::string& a, const std::string& b);
// 上下两行配对：成功返回 true 并填 first/second（偶数行/奇数行）。
bool tryPairLines(const std::vector<std::string>& lines,
                  std::vector<std::string>* first, std::vector<std::string>* second);
// 副歌两遍重排：成功返回 true 并填 reordered。
bool chorusPassOrder(const std::vector<std::string>& lines, std::vector<std::string>* reordered);
bool splitByChorusStart(const std::vector<std::string>& lines,
                        std::vector<std::string>* head, std::vector<std::string>* tail);
struct ChorusMatch {
  bool found = false;
  int len = 0;
  std::vector<int> occ;
};
ChorusMatch findChorus(const std::vector<std::string>& flat);
// 重复段标副歌、其余标主歌/桥段/尾声；找不到副歌返回 false。
bool labelStructure(const std::vector<std::string>& flat, const std::string& lang,
                    std::vector<LabeledSection>* out);
bool analyzeUnlabeledSections(const std::vector<std::string>& flat, const std::string& lang,
                              std::vector<LabeledSection>* out);
std::string sectionsToText(const std::vector<LabeledSection>& sections);

}  // namespace lyriccore
