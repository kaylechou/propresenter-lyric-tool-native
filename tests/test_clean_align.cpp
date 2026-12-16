// test_clean_align.cpp — clean.cpp 与 Electron 版规则对齐测试集。
// 规则来源：ELECTRON_RULES.md §1；源文件 files/desktop-lyric-tool/app/index.html。
// 独立 main 断言程序，风格仿 tests/test_main.cpp；不依赖 CMake 集成亦可单独编译：
// g++ -std=c++17 -Icore/include tests/test_clean_align.cpp
// core/src/clean.cpp core/src/utf8.cpp core/src/model.cpp -o /tmp/tca && /tmp/tca
//
// 与 Electron 的已知差异（逐条）：
// 1. 字符串长度按 Unicode 码点计，JS 按 UTF-16 code unit；星平面字符（emoji 等）
// 在阈值判定（isNotationLine 占比、markerClass 长>24、谱头行长上限等）可能差 1。
// 2. 大小写不敏感匹配只折 ASCII/拉丁-1/希腊/西里尔大写；JS /i 的完整 Unicode
// 折叠（如 ſ、K、土耳其语 İ 的多码点折叠）未全量复制。
// 3. §1.12 字幕已移植（looksLikeSubtitles/parseSubtitles/cleanCueText/
// parseTimecode/organizeCues/organizeSummary，Electron L4766-L4963）：
// organizeLyrics 先判字幕走字幕路径（cues 为空才落纯文本路径）；ASS 取首个
// Format: 行定位列（哪怕在 [V4+ Styles]）等 JS 口径原样保留。JS null 时间
// 以 std::nullopt 表示；organizeLyrics 字幕路径 title 恒空同 JS（[ti:] 只经
// parseSubtitles 返回）。
// 4. 去括号拼音：括号内原始长度按 trim 后 1-60 判定，JS 正则是 \s* + {1,60}? + \s*，
// 括号内含大量首尾空格的极端情形可能差一两字；括号内容不命中时本实现逐字前进
// （JS 全局 replace 跳过整个匹配），嵌套括号的怪异输入结果可能不同。
// 5. markerInLine 括号标记：括号内 trim 后长 1-20 判定，JS 为 \s* + {1,20} + \s*，
// 同上极端空格情形可能差一两字；无括号英文关键词取最早出现者（JS 正则左most、
// 同位置 pre-chorus 优先，本实现同口径）。
// 6. 全局 curSongLang 改为显式 lang 参数（detectSongLang 推断后传入 inferLabel/
// labelStructure 等），行为等价、无全局状态。
// 7. 乱码清单经出参 vector<GarbleHit> 返回，不写全局 lastGarbleHits、不渲染 UI。
// 8. 旧 cleanText/isChordOnlyLine 原样保留、行为不变，新入口与之并行。
// 9. Electron 源码注释与正则不符一处：isChordToken 注释例 ACH/GmA 实际不匹配
//    其正则 ^[A-G][A-GM][A-G0-9]{0,3}$（H 不在 A-G、m 为小写），本实现按正则原文，
//    故 ACH/GmA 判否、BD/DA 判是，与 JS 实际运行一致。
#include "lyriccore/clean.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
static int failures = 0;
static int checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures;}} while (0)
#define CHECK_EQ(a, b) do { ++checks; auto va = (a); auto vb = (b); if (!(va == vb)) { std::printf("FAIL %s:%d [%s]!= [%s]\n", __FILE__, __LINE__, std::string(va).c_str(), std::string(vb).c_str()); ++failures;}} while (0)
#define CHECK_CONTAINS(hay, needle) do { ++checks; if (std::string(hay).find(needle) == std::string::npos) { std::printf("FAIL %s:%d [%s] missing [%s]\n", __FILE__, __LINE__, std::string(hay).c_str(), std::string(needle).c_str()); ++failures;}} while (0)
static bool nearSec(double a, double b) { return std::fabs(a - b) < 1e-9; }

int main() {
using namespace lyriccore;
CleanOptions def; // 默认：notation/chords/spaces/punct/stripPinyin 开，edges 关
CHECK(def.optNotation && def.optChords &&!def.optEdges && def.optSpaces &&
def.optPunct && def.optStripPinyin);

// ---- §1.1-4 简谱行：汉字占比<0.35 且记谱字符>=0.5 ----
CHECK(isNotationLine("5 3 2 1 -"));
CHECK(!isNotationLine("奇异恩典 5")); // 汉字占比高保留
CHECK(isNotationLine("奇5 3")); // 1/3<0.35，2/3>=0.5
CHECK(!isNotationLine("奇异5 3")); // 2/4=0.5 不 <0.35
CHECK(isNotationLine("ab12")); // 记谱占比恰 0.5
CHECK(!isNotationLine("abcd1")); // 1/5<0.5
CHECK(!isNotationLine(""));

// ---- §1.5 和弦 token/行 ----
CHECK(isChordToken("Bm7") && isChordToken("D/A") && isChordToken("G"));
CHECK(isChordToken("C#m7") && isChordToken("Gmaj7") && isChordToken("Dsus4"));
CHECK(isChordToken("Bb") && isChordToken("F#m7b5") && isChordToken("(G)"));
CHECK(isChordToken("BD") && isChordToken("DA"));  // OCR 残词
  CHECK(!isChordToken("ACH") && !isChordToken("GmA"));  // JS 注释例与正则不符，见文件头差异 9 // OCR 残词
CHECK(!isChordToken("H") &&!isChordToken("love") &&!isChordToken("Coda") &&!isChordToken("Am7x"));
CHECK(isChordLine("Bm7 D/A G"));
CHECK(!isChordLine("万人 D")); // 占比 0.5，不是和弦行
CHECK(isChordLine("G"));
CHECK(!isChordLine("G D x")); // 2/3<0.7
CHECK(isChordLine("G D A x")); // 3/4>=0.7
CHECK(!isChordLine("奇异恩 G D")); // 汉字>2

// ---- §1.6 谱头/乱码行 ----
CHECK(isGibberishLine("SETA Im 4"));
CHECK(!isGibberishLine("Amazing grace how sweet"));
CHECK(isGibberishLine("KERE 1a"));
CHECK(isGibberishLine("HELLO WORLD")); // 全大写
CHECK(isGibberishLine("Amazing grace how sweet the sound 1"));  // 汉字<=2+拉丁>=4+含数字（JS 第三条） // 长>26 且非全大写
CHECK(isSheetInfoLine("♩ = 75"));
CHECK(isSheetInfoLine("=75"));
CHECK(isSheetInfoLine("1= D 4/4"));
CHECK(isSheetInfoLine("4/4"));
CHECK(isSheetInfoLine("作词：某某某"));
CHECK(isSheetInfoLine("游智婷 曲"));
CHECK(isSheetInfoLine("《深爱耶稣》"));
CHECK(isSheetInfoLine("原曲 D 调"));
CHECK(isSheetInfoLine("赞美之泉"));
CHECK(isSheetInfoLine("2025 KERE 1a"));
CHECK(isSheetInfoLine("D 原调"));
CHECK(isSheetInfoLine("诗篇 27:11"));
CHECK(!isSheetInfoLine("奇异恩典何等甘甜"));
CHECK(!isSheetInfoLine("《深爱耶稣》我心歌唱。赞美祢名直到永远")); // 含句号不算出处行
CHECK(isHeaderKeywordLine("原唱：某某某"));
CHECK(!isHeaderKeywordLine("奇异恩典何等甘甜"));
CHECK(isMergedHeaderNumberLine("142宣告地信心地"));
CHECK(!isMergedHeaderNumberLine("30宣告地信心地")); // <40
CHECK(!isMergedHeaderNumberLine("300宣告地信心地")); // >240
CHECK(!isMergedHeaderNumberLine("142宣告，信心地")); // 含句读
CHECK(findLyricAnchor({"SETA Im 4", "奇异恩典何等甘甜"}) == 1);
CHECK(findLyricAnchor({"142宣告地信心地", "奇异恩典何等甘甜"}) == 1);
CHECK(findLyricAnchor({"短"}) == -1);
CHECK(cjkCount("奇异恩典abc") == 4);

// ---- §1.7 行内残渣 ----
{
std::vector<GarbleHit> g;
CHECK_EQ(stripInlineNoise("万人歌唱 BER 哈利路亚", &g), std::string("万人歌唱哈利路亚"));
CHECK(g.size() == 1 && g[0].removed == "BER");
}
CHECK_EQ(stripInlineNoise("赞美 GOD 哈利路亚"), std::string("赞美 GOD 哈利路亚")); // 白名单
CHECK_EQ(stripInlineNoise("万人 D"), std::string("万人 D")); // 汉字<3 不动
CHECK_EQ(stripInlineNoise("歌唱赞美 2025 哈利路亚"), std::string("歌唱赞美 2025 哈利路亚")); // 年份保留
CHECK_EQ(stripInlineNoise("歌唱赞美 A1 哈利路亚"), std::string("歌唱赞美哈利路亚"));

// ---- §1.2 去括号拼音 ----
CHECK_EQ(stripBracketPinyinText("奇（qi）异（yi）恩（en）典（dian）", def), std::string("奇异恩典"));
CHECK_EQ(stripBracketPinyinText("奇异恩典（amazing grace）", def),
std::string("奇异恩典（amazing grace）")); // 英文保留
CHECK_EQ(stripBracketPinyinText("奇异恩典（love）", def), std::string("奇异恩典（love）"));
CHECK_EQ(stripBracketPinyinText("奇（qí）异（yì）", def), std::string("奇异")); // 带调字母
CHECK_EQ(stripBracketPinyinText("奇（qi2）异（yi4）", def), std::string("奇异")); // 声调数字
CHECK_EQ(stripBracketPinyinText("绿（lv）", def), std::string("绿"));
CHECK_EQ(stripBracketPinyinText("奇异（qi yi）", def), std::string("奇异")); // 多音节
CHECK_EQ(stripBracketPinyinText("（副歌）", def), std::string("（副歌）")); // 段落名行不动
CHECK_EQ(stripBracketPinyinText("(qi)奇", def), std::string("(qi)奇")); // 括号前非汉字
CHECK_EQ(stripBracketPinyinText("grace（qi）", def), std::string("grace（qi）"));
{
CleanOptions o = def; o.optStripPinyin = false;
CHECK_EQ(stripBracketPinyinText("奇（qi）异", o), std::string("奇（qi）异")); // 开关关
CHECK_EQ(stripBracketPinyinText("奇（qi）异", o, true), std::string("奇异")); // always
}
CHECK(isPinyinBracketContent("qi yi") && isPinyinBracketContent("ng") &&
isPinyinBracketContent("hm") && isPinyinBracketContent("lve"));
CHECK(!isPinyinBracketContent("love") &&!isPinyinBracketContent("amazing grace") &&
!isPinyinBracketContent(""));
{
std::string many;
for (int i = 0; i < 25; ++i) many += (i? " a": "a");
CHECK(!isPinyinBracketContent(many)); // >24 个 token
}

// ---- §1.3 按标点断句 ----
CHECK(splitLongLineByPunct("奇异恩典，何等甘甜").size() == 1); // 短行逗号不切
CHECK(splitLongLineByPunct("奇异恩典。何等甘甜").size() == 2); // 强标点任何长度切
// 核心长 29>=28 弱标点切；27 不切（阈值边界）
CHECK(splitLongLineByPunct("奇异恩典何等甘甜我罪已得赦免，前我失丧今被寻回瞎眼今得看见").size() == 2);
CHECK(splitLongLineByPunct("奇异恩典何等甘甜我罪已赦免，前我失丧今被寻回瞎眼今得看见").size() == 1);
CHECK(splitLongLineByPunct("\u3010副歌\u3011").size() == 1); // 段落名不切
CHECK(splitLineByStrongPunct("奇异恩典，何等甘甜").size() == 1); // 逗号不断
CHECK(splitLineByStrongPunct("奇异恩典。何等甘甜；我罪赦免").size() == 3);

// ---- §1.8a 整行段落名 ----
CHECK(isLabelLine("主歌一") && isLabelLine("\u3010副歌\u3011") && isLabelLine("Chorus 2:"));
CHECK(isLabelLine("（桥段）") && isLabelLine("Pre-Chorus") && isLabelLine("prechorus"));
CHECK(isLabelLine("2절") && isLabelLine("サビ") && isLabelLine("후렴구"));
CHECK(isLabelLine("序曲") && isLabelLine("重复") && isLabelLine("Hook") && isLabelLine("couplet"));
CHECK(!isLabelLine("副歌唱起来")); // 整行锚定
CHECK(!isLabelLine("Chorus唱"));

// ---- §1.8b markerClass（子串口径，与 1.8a 不同）----
CHECK_EQ(markerClass("副歌"), std::string("chorus"));
CHECK_EQ(markerClass("副歌唱起来"), std::string("chorus")); // 子串命中（isLabelLine 为否）
CHECK_EQ(markerClass("导歌"), std::string("prechorus"));
CHECK_EQ(markerClass("Pre-Chorus"), std::string("prechorus")); // 必须先于副歌
CHECK_EQ(markerClass("Bメロ"), std::string("prechorus"));
CHECK_EQ(markerClass("桥"), std::string("bridge"));
CHECK_EQ(markerClass("桥梁"), std::string("")); // ^桥$ 不命中桥梁
CHECK_EQ(markerClass("hook"), std::string("chorus"));
CHECK_EQ(markerClass("2절"), std::string("verse"));
CHECK_EQ(markerClass("chorus chorus chorus chorus x"), std::string("")); // 长>24
CHECK_EQ(markerLang("副歌"), std::string("zh"));
CHECK_EQ(markerLang("サビ"), std::string("ja"));
CHECK_EQ(markerLang("후렴"), std::string("ko"));
CHECK_EQ(markerLang("Chorus"), std::string("en"));
CHECK_EQ(markerLang("estribillo"), std::string("es"));
CHECK_EQ(markerLang(""), std::string(""));
CHECK(isBareVerseLabel("主歌") &&!isBareVerseLabel("主歌一") &&!isBareVerseLabel("副歌"));
CHECK_EQ(inferLabel("verse", 2, "zh"), std::string("主歌二"));
CHECK_EQ(inferLabel("verse", 2, "en"), std::string("Verse 2"));
CHECK_EQ(inferLabel("verse", 2, "ko"), std::string("2절"));
CHECK_EQ(inferLabel("chorus", 0, "ja"), std::string("サビ"));
CHECK_EQ(cleanMarkerText("副歌： "), std::string("副歌"));
CHECK_EQ(detectSongLang("奇异恩典何等甘甜"), std::string("zh"));
CHECK_EQ(detectSongLang("Amazing grace how sweet the sound"), std::string("en"));

// ---- §1.8c markerInLine ----
{
auto mk = markerInLine("\u3010副歌\u3011哈利路亚");
CHECK(mk.found && mk.label == "副歌" && mk.rest == "哈利路亚");
mk = markerInLine("D Chorus A/C#");
CHECK(mk.found && mk.label == "Chorus" && mk.rest.empty());
mk = markerInLine("主歌一");
CHECK(mk.found && mk.label == "主歌一" && mk.rest.empty());
mk = markerInLine("哈利路亚 Chorus 赞美");
CHECK(mk.found && mk.label == "Chorus" && mk.rest == "哈利路亚 赞美");
CHECK(!markerInLine("奇异恩典何等甘甜").found);
}

// ---- §1.10 结构推断 ----
CHECK(sharedPrefixCount("奇异恩典，何等", "奇异恩典啊") == 4);
{
std::vector<std::string> f, s;
CHECK(tryPairLines({"若我的生命充满赞美", "当我抬头仰望祢面",
"走过死荫幽谷也不怕", "祢的杖祢的竿安慰我"}, &f, &s));
CHECK(f.size() == 2 && f[0] == "若我的生命充满赞美" && s[1] == "祢的杖祢的竿安慰我");
CHECK(!tryPairLines({"若我的生命充满赞美", "当我抬头仰望祢面", "走过死荫幽谷也不怕"}, &f, &s)); // 奇数
CHECK(!tryPairLines({"短行一二三", "当我抬头仰望祢面", "走过死荫幽谷也不怕", "祢的杖祢的竿安慰我"}, &f, &s)); // 碎行<6
std::vector<std::string> ord;
CHECK(chorusPassOrder({"哈利路亚赞美祢名", "哈利路亚歌唱跳舞",
"全地都要向祢欢呼", "万民都要拍手称颂"}, &ord));
CHECK(ord.size() == 4 && ord[1] == "全地都要向祢欢呼" && ord[2] == "哈利路亚歌唱跳舞");
}
{
// 主歌 副歌 主歌 副歌：findChorus 标副歌
std::vector<std::string> flat = {"奇异恩典何等甘甜", "我罪已得赦免",
"哈利路亚赞美祢", "哈利路亚歌唱祢",
"前我失丧今被寻回", "瞎眼今得看见",
"哈利路亚赞美祢", "哈利路亚歌唱祢"};
auto ch = findChorus(flat);
CHECK(ch.found && ch.len == 2 && ch.occ.size() == 2);
std::vector<LabeledSection> secs;
CHECK(labelStructure(flat, "zh", &secs));
CHECK(secs.size() == 4 && secs[0].label == "主歌一" && secs[1].label == "副歌" &&
secs[2].label == "主歌二" && secs[3].label == "副歌");
// 重复行全部保留（§1.11）
int total = 0;
for (auto& s: secs) total += (int)s.lines.size();
CHECK(total == 8);
}
CHECK(findChorus({"甲甲甲", "乙乙乙", "甲甲甲", "甲甲甲"}).found); // 单行重复>=3
CHECK(!findChorus({"甲甲甲", "乙乙乙", "甲甲甲", "丙丙丙"}).found); // 单行只重复 2 次
{
// 尾声：最后一段、前面有副歌、长<=4、非第一个 run
std::vector<std::string> flat = {"奇异恩典何等甘甜", "哈利路亚赞美祢", "哈利路亚歌唱祢",
"前我失丧今被寻回", "哈利路亚赞美祢", "哈利路亚歌唱祢",
"阿们阿们"};
std::vector<LabeledSection> secs;
CHECK(labelStructure(flat, "zh", &secs));
CHECK(!secs.empty() && secs.back().label == "尾声");
}

// ---- §1.1 cleanLyrics ----
CHECK_EQ(cleanLyrics("5 3 2 1 -\nBm7 D/A G\n奇 异 恩 典 amazing grace\n奇异恩典，何等甘甜！\n\n\n\n副歌\n哈利路亚\n哈利路亚", def),
std::string("奇异恩典 amazing grace\n奇异恩典何等甘甜\n\n副歌\n哈利路亚\n哈利路亚"));
// 上例同时覆盖：简谱/和弦行删、去汉字间空格保留英文空格、去标点、空行折叠、重复行保留（§1.11）
CHECK_EQ(cleanLyrics("\u3010副歌\u3011\n哈利路亚", def), std::string("副歌\n哈利路亚")); // 不豁免段落名
CHECK_EQ(cleanLyrics("奇异恩典\n\n何等甘甜", def), std::string("奇异恩典\n\n何等甘甜")); // 单个空行保留
CHECK_EQ(cleanLyrics("奇异恩典\r\n何等甘甜", def), std::string("奇异恩典\n何等甘甜"));
CHECK_EQ(cleanLyrics("奇（qi）异（yi）恩（en）典（dian）", def), std::string("奇异恩典"));
{
std::vector<GarbleHit> g;
CHECK_EQ(cleanLyrics("万人 D\n奇异恩典何等甘甜", def, &g), std::string("奇异恩典何等甘甜"));
CHECK(g.size() == 1); // 短碎行删且记清单
g.clear();
CHECK_EQ(cleanLyrics("万人歌唱 BER 哈利路亚", def, &g), std::string("万人歌唱哈利路亚"));
CHECK(g.size() == 1 && g[0].removed == "BER");
}
{
CleanOptions o = def; o.optEdges = true; o.optPunct = false;
CHECK_EQ(cleanLyrics("1. 奇异恩典 *", o), std::string("奇异恩典"));
o.optEdges = false;
CHECK_EQ(cleanLyrics("1. 奇异恩典", o), std::string("1. 奇异恩典")); // 默认关不去首尾
}
{
CleanOptions o = def; o.optNotation = false; o.optChords = false;
CHECK_EQ(cleanLyrics("5 3 2 1 -", o), std::string("5 3 2 1")); // 只剩去标点删 -
o = def; o.optChords = false;
CHECK_EQ(cleanLyrics("Bm7 D/A G\n奇异恩典何等甘甜", o),
std::string("Bm7 DA G\n奇异恩典何等甘甜")); // 和弦行保留（/ 被去标点删）
o = def; o.optSpaces = false; o.optChords = false;
CHECK_EQ(cleanLyrics("奇 异 恩 典", o), std::string("奇 异 恩 典"));
o = def; o.optPunct = false;
CHECK_EQ(cleanLyrics("奇异恩典，何等甘甜！", o), std::string("奇异恩典，何等甘甜！"));
}

// ---- §1.4 applyPunctSetting（段落名豁免，与 cleanLyrics 差异）----
CHECK_EQ(applyPunctSetting("\u3010副歌\u3011\n奇异恩典，何等甘甜！\n奇 异 恩 典", def),
std::string("\u3010副歌\u3011\n奇异恩典何等甘甜\n奇异恩典"));
{
CleanOptions o = def; o.optPunct = false;
CHECK_EQ(applyPunctSetting("奇（qi）异，何等", o), std::string("奇异，何等")); // 只去括号拼音
}

// ---- §1.12 organizeLyrics 纯文本路径 ----
{
auto r = organizeLyrics("奇异恩典何等甘甜\n我罪已得赦免\n\n前我失丧今被寻回\n瞎眼今得看见", def);
CHECK_CONTAINS(r.text, "主歌一");
CHECK_CONTAINS(r.text, "主歌二");
r = organizeLyrics("奇异恩典何等甘甜\n哈利路亚赞美祢\n哈利路亚歌唱祢\n"
"前我失丧今被寻回\n哈利路亚赞美祢\n哈利路亚歌唱祢", def);
CHECK_CONTAINS(r.text, "副歌");
CHECK_CONTAINS(r.text, "主歌一");
r = organizeLyrics("[00:12.34]奇异恩典何等甘甜\n[00:15.00]我罪已得赦免", def);
// 字幕路径：两 cue 无停顿（end=下一 start）→ 单段无标签（organizeCues L4928）
CHECK_EQ(r.text, std::string("奇异恩典何等甘甜\n我罪已得赦免"));
CHECK_CONTAINS(r.msg, "去掉时间轴和序号");
r = organizeLyrics("\u3010主歌一\u3011\n奇异恩典何等甘甜\n\n\u3010副歌\u3011\n哈利路亚赞美祢", def);
CHECK_EQ(r.text, std::string("主歌一\n奇异恩典何等甘甜\n\n副歌\n哈利路亚赞美祢")); // 原名保留
}

// ---- §1.12 字幕：looksLikeSubtitles / parseTimecode / cleanCueText ----
CHECK(looksLikeSubtitles("1\n00:00:01,000 --> 00:00:04,000\n奇异恩典"));
CHECK(looksLikeSubtitles("WEBVTT\n\n00:01.000 --> 00:04.000\n奇异恩典"));
CHECK(looksLikeSubtitles("[00:12.34]奇异恩典何等甘甜"));
CHECK(looksLikeSubtitles("[Events]\nDialogue: 0,0:00:01.00,0:00:04.00,Default,,0,0,0,,奇异恩典"));
CHECK(!looksLikeSubtitles("奇异恩典何等甘甜\n我罪已得赦免"));
CHECK(!looksLikeSubtitles(""));
CHECK(!looksLikeSubtitles("[123:45]奇异恩典"));  // 分钟只许 1-2 位
CHECK(!looksLikeSubtitles("奇异恩典 [00:12.34] 何等甘甜"));  // LRC 标签须在行首（\s* 后）
// 回归（perf-stability fuzz，2026-12-16）：空白段内多行首曾 O(n^2) 挂死
// （10 万换行 >30s）；\s* 跨行语义不变，落点缓存后须仍判对。
CHECK(!looksLikeSubtitles(std::string(100000, '\n')));
CHECK(looksLikeSubtitles(std::string(50000, '\n') + "WEBVTT\n"));
CHECK(looksLikeSubtitles("\n\n  \n[00:12.34]奇异恩典"));
CHECK(!looksLikeSubtitles(std::string(50000, '\n') + "奇异恩典"));
CHECK(parseTimecode("00:01:02,500") && nearSec(*parseTimecode("00:01:02,500"), 62.5));
CHECK(parseTimecode("1:23.4") && nearSec(*parseTimecode("1:23.4"), 83.4));
CHECK(parseTimecode("x 0:00:05.25 y") && nearSec(*parseTimecode("x 0:00:05.25 y"), 5.25));
CHECK(!parseTimecode("没有时间"));
CHECK(parseTimecode("1:23.4 0:01:02.3") &&
      nearSec(*parseTimecode("1:23.4 0:01:02.3"), 62.3));  // h 式全串优先
CHECK_EQ(cleanCueText("{\\an8}<b>奇异</b>恩典\\N何等&nbsp;甘甜 "),
         std::string("奇异恩典\n何等 甘甜"));  // 删样式块/标签、\N 转换行、&nbsp; 转空格

// ---- §1.12 字幕：SRT（空行分块、序号忽略、多行 cue 拆条、按 start 排序）----
{
auto p = parseSubtitles(
"2\n00:00:05,000 --> 00:00:08,000\n我罪已得赦免\n\n"
"1\n00:00:01,000 --> 00:00:04,500\n{\\an8}奇异恩典\n何等甘甜\n");
CHECK(p.title.empty());
CHECK(p.cues.size() == 3);
CHECK(p.cues[0].text == "奇异恩典" && p.cues[0].start && nearSec(*p.cues[0].start, 1) &&
      p.cues[0].end && nearSec(*p.cues[0].end, 4.5));
CHECK(p.cues[1].text == "何等甘甜" && p.cues[1].start && nearSec(*p.cues[1].start, 1));
CHECK(p.cues[2].text == "我罪已得赦免" && p.cues[2].start && nearSec(*p.cues[2].start, 5) &&
      p.cues[2].end && nearSec(*p.cues[2].end, 8));
}

// ---- §1.12 字幕：LRC（ti/offset/多标签/排序/end=下一 start、末条+4）----
{
auto p = parseSubtitles(
"[ti:奇异恩典]\n[offset:500]\n"
"[00:10.00][00:20.00]哈利路亚赞美祢\n"
"[00:05.00]奇异恩典何等甘甜\n"
"[00:30.00]阿们");
CHECK_EQ(p.title, std::string("奇异恩典"));
CHECK(p.cues.size() == 4);
CHECK(p.cues[0].text == "奇异恩典何等甘甜" && p.cues[0].start &&
      nearSec(*p.cues[0].start, 5.5) && p.cues[0].end && nearSec(*p.cues[0].end, 10.5));
CHECK(p.cues[1].text == "哈利路亚赞美祢" && p.cues[1].start &&
      nearSec(*p.cues[1].start, 10.5));  // 多标签第一处
CHECK(p.cues[2].text == "哈利路亚赞美祢" && p.cues[2].start &&
      nearSec(*p.cues[2].start, 20.5) && p.cues[2].end && nearSec(*p.cues[2].end, 30.5));
CHECK(p.cues[3].text == "阿们" && p.cues[3].end && nearSec(*p.cues[3].end, 34.5));  // 末条 +4
}

// ---- §1.12 字幕：ASS（Format 列定位、text 含逗号保留）+ 无 Format 缺省列 ----
{
auto p = parseSubtitles(
"[Events]\n"
"Format: Layer, End, Start, Style, Text\n"
"Dialogue: 0,0:00:04.50,0:00:01.00,Default,{\\an8}奇异恩典,何等甘甜\n"
"Dialogue: 0,0:00:08.00,0:00:05.00,Default,我罪已得赦免");
CHECK(p.cues.size() == 2);
CHECK(p.cues[0].start && nearSec(*p.cues[0].start, 1) && p.cues[0].end &&
      nearSec(*p.cues[0].end, 4.5));
CHECK_EQ(p.cues[0].text, std::string("奇异恩典,何等甘甜"));
CHECK(p.cues[1].start && nearSec(*p.cues[1].start, 5));
auto q = parseSubtitles(
"[Events]\n"
"Dialogue: 0,0:00:01.00,0:00:04.00,Default,,0,0,0,,奇异恩典何等甘甜");
CHECK(q.cues.size() == 1 && q.cues[0].text == "奇异恩典何等甘甜" &&
      q.cues[0].start && nearSec(*q.cues[0].start, 1));  // 缺省列 1/2/9
}

// ---- §1.12 organizeCues：停顿分段（gap>=2.2 / held>=9）、单段无标签 ----
{
auto org = organizeCues({{0, 3, "奇异恩典何等甘甜"}, {3.5, 6, "我罪已得赦免"},
                         {9, 12, "前我失丧今被寻回"}});  // gap=9-6=3>=2.2 断段
CHECK(org.sections.size() == 2 && org.verseNumbered && org.chorusCount == 0);
CHECK(org.sections[0].label == "主歌一" && org.sections[0].lines.size() == 2);
CHECK(org.sections[1].label == "主歌二" && org.sections[1].lines.size() == 1);
CHECK_CONTAINS(organizeSummary(org), "主歌一至主歌二");
org = organizeCues({{0, 10, "奇异恩典何等甘甜"}, {10.5, 13, "我罪已得赦免"}});
CHECK(org.sections.size() == 2);  // gap=0.5 但 held=10>=9 断段
org = organizeCues({{0, 3, "奇异恩典何等甘甜"}, {3.5, 6, "我罪已得赦免"}});
CHECK(org.sections.size() == 1 && org.sections[0].label.empty() && !org.verseNumbered);
CHECK_CONTAINS(organizeSummary(org), "共 1 段、2 行");
}

// ---- §1.12 organizeLyrics 字幕路径：重复副歌优先、停顿标主歌、空 cues 落纯文本 ----
{
auto r = organizeLyrics(
"1\n00:00:00,000 --> 00:00:03,000\n奇异恩典何等甘甜\n\n"
"2\n00:00:03,500 --> 00:00:06,500\n我罪已得赦免\n\n"
"3\n00:00:07,000 --> 00:00:10,000\n哈利路亚赞美祢\n\n"
"4\n00:00:10,500 --> 00:00:13,500\n哈利路亚歌唱祢\n\n"
"5\n00:00:14,000 --> 00:00:17,000\n前我失丧今被寻回\n\n"
"6\n00:00:17,500 --> 00:00:20,500\n瞎眼今得看见\n\n"
"7\n00:00:21,000 --> 00:00:24,000\n哈利路亚赞美祢\n\n"
"8\n00:00:24,500 --> 00:00:27,500\n哈利路亚歌唱祢", def);
CHECK_EQ(r.text, std::string(
"主歌一\n奇异恩典何等甘甜\n我罪已得赦免\n\n"
"副歌\n哈利路亚赞美祢\n哈利路亚歌唱祢\n\n"
"主歌二\n前我失丧今被寻回\n瞎眼今得看见\n\n"
"副歌\n哈利路亚赞美祢\n哈利路亚歌唱祢"));
CHECK_CONTAINS(r.msg, "识别出副歌 ×2");
r = organizeLyrics(
"WEBVTT\n\n00:01.000 --> 00:04.000\n奇异恩典何等甘甜\n\n"
"00:10.000 --> 00:13.000\n我罪已得赦免", def);  // VTT + gap=6 停顿分段
CHECK_EQ(r.text, std::string("主歌一\n奇异恩典何等甘甜\n\n主歌二\n我罪已得赦免"));
CHECK_CONTAINS(r.msg, "主歌一至主歌二");
r = organizeLyrics("00:01 --> 00:02\n", def);  // 像字幕但 cues 空 → 纯文本路径
CHECK_EQ(r.text, std::string(""));
}

// ---- §1.9 organizeSheetLyrics ----
{
auto r = organizeSheetLyrics(
"谢谢你成为我的家（D原调）\nBm7 D/A G\n\u3010主歌\u3011\n奇异恩典何等甘甜\n我罪已得赦免\n"
"\u3010副歌\u3011\n哈利路亚赞美祢\n哈利路亚歌唱祢", def);
CHECK(r.changed);
CHECK_EQ(r.title, std::string("谢谢你成为我的家")); // 谱头歌名
CHECK_CONTAINS(r.text, "主歌");
CHECK_CONTAINS(r.text, "副歌");
CHECK(r.text.find("Bm7") == std::string::npos);
}
{
// 无标记：重复段推断副歌
auto r = organizeSheetLyrics(
"奇异恩典何等甘甜\n我罪已得赦免\n哈利路亚赞美祢\n哈利路亚歌唱祢\n"
"前我失丧今被寻回\n瞎眼今得看见\n哈利路亚赞美祢\n哈利路亚歌唱祢", def);
CHECK(r.changed);
CHECK_CONTAINS(r.text, "副歌");
CHECK_CONTAINS(r.text, "主歌一");
}
{
// 并短碎行：碎行并回上一行尾（加和弦行使 changed=true 以观察结果）
auto r = organizeSheetLyrics("Bm7 D/A G\n奇异恩典何等甘甜\n花\n我罪已得赦免今", def);
CHECK(r.changed);
CHECK_CONTAINS(r.text, "奇异恩典何等甘甜花");
}
{
// 谱头整段清除：锚点前的谱头关键词长行整段删
auto r = organizeSheetLyrics(
"原曲出处说明文字说明文字说明文字说明文字说明文字说明文字说明文字说明\n"
"奇异恩典何等甘甜\n我罪已得赦免", def);
CHECK(r.changed);
CHECK(r.text.find("原曲出处") == std::string::npos);
CHECK_CONTAINS(r.text, "奇异恩典何等甘甜");
}
{
// 未变返回原文 changed=false
auto r = organizeSheetLyrics("奇异恩典何等甘甜\n我罪已得赦免", def);
CHECK(!r.changed);
CHECK_EQ(r.text, std::string("奇异恩典何等甘甜\n我罪已得赦免"));
}
{
// markerInLine rest 成歌词行
auto r = organizeSheetLyrics("\u3010副歌\u3011哈利路亚赞美祢\n哈利路亚歌唱祢名", def);
CHECK(r.changed);
CHECK_CONTAINS(r.text, "副歌\n哈利路亚赞美祢");
}

// ---- 旧接口兼容（行为不变）----
CHECK_EQ(cleanText("\xEF\xBB\xBFG Am7\n祢 使一切\n"), std::string("祢 使一切"));
CHECK(isChordOnlyLine("C#m7 G/B"));
CHECK(!isChordOnlyLine("祢使一切都更新"));

std::printf("%d checks, %d failures\n", checks, failures);
if (failures == 0) std::printf("ALL TESTS PASSED\n");
return failures? 1: 0;
}
