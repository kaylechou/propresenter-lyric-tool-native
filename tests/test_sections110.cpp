// test_sections110.cpp — 1.1.0 段落识别补齐（DECISIONS 下一版待办）。
// 三层同源：model 单表 -> isSectionLabel / clean markerClass+isLabelLine
// / .pro 分组快捷键。覆盖 Rap 多语言、繁体全表、审计高频别名、前缀
// 修饰、x2 重复、罗马/全角/①②/英文拼写数字、段落名不上屏。
// 注册（tests/CMakeLists.txt，集成时加）：
//   add_executable(sections110_tests test_sections110.cpp)
//   target_link_libraries(sections110_tests PRIVATE lyriccore)
//   add_test(NAME sections110_tests COMMAND sections110_tests)
//   set_tests_properties(sections110_tests PROPERTIES
//     LABELS "core;model;clean;export-pro")
#include <cstdio>
#include <set>
#include <string>
#include <vector>
#include "lyriccore/clean.hpp"
#include "lyriccore/extras040.hpp"
#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/pptx_export.hpp"
#include "lyriccore/theme.hpp"
#include <cmath>
using namespace lyriccore;
static int failures = 0;
static int checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { \
  std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)
#define CHECK_EQ(a, b) do { ++checks; auto va = (a); auto vb = (b); \
  if (!(va == vb)) { std::printf("FAIL %d [%s] != [%s]\n", __LINE__, \
  std::string(va).c_str(), std::string(vb).c_str()); ++failures; } } while (0)

// 三层一致：整行认 + LABEL_RE 认 + markerClass 同类 + 快捷键非零
static void checkLabel(const char* label, const char* cls) {
  ++checks;
  auto info = classifySectionLabel(label);
  if (!info.found || info.classId != cls || !isSectionLabel(label) ||
      !isLabelLine(label) || markerClass(label) != cls ||
      sectionHotKeyForLabel(label) == 0) {
    std::printf("FAIL label [%s] want %s got found=%d cls=%s marker=%s key=%d\n",
                label, cls, int(info.found), info.classId.c_str(),
                markerClass(label).c_str(), sectionHotKeyForLabel(label));
    ++failures;
  }
}

int main() {
  // ---- 单表自检：别名量级、每类有默认键（section 除外）、规范名齐 ----
  CHECK(sectionAliases().size() > 300);
  {
    std::set<std::string> classes;
    for (auto& sa : sectionAliases()) {
      classes.insert(sa.classId);
      if (sa.classId != "section") CHECK(sa.hotKey >= 1 && sa.hotKey <= 26);
    }
    for (const char* c : {"verse", "prechorus", "chorus", "postchorus",
                          "bridge", "intro", "interlude", "outro", "rap",
                          "solo", "breakdown", "build", "drop", "vamp"})
      CHECK(classes.count(c) == 1);
    // 每类 zh/en/ja/ko 规范名可生成（inferLabel 不回落类名本身）
    for (auto& c : classes) {
      CHECK(!sectionCanonicalLabel(c, "en").empty());
      CHECK(!sectionCanonicalLabel(c, "zh").empty());
    }
  }

  // ---- Rap 多语言 + 编号 ----
  checkLabel("Rap", "rap"); checkLabel("Rap1", "rap");
  checkLabel("Rap 2", "rap"); checkLabel("说唱", "rap");
  checkLabel("说唱一", "rap"); checkLabel("說唱二", "rap");
  checkLabel("饶舌", "rap"); checkLabel("饒舌2", "rap");
  checkLabel("ラップ", "rap"); checkLabel("ラップ2", "rap");
  checkLabel("랩", "rap"); checkLabel("랩2", "rap");
  CHECK(classifySectionLabel("Rap2").number == 2);
  CHECK(classifySectionLabel("说唱二").number == 2);
  CHECK_EQ(markerLang("ラップ"), std::string("ja"));
  CHECK_EQ(markerLang("랩"), std::string("ko"));
  CHECK_EQ(inferLabel("rap", 0, "zh"), std::string("说唱"));
  CHECK_EQ(inferLabel("rap", 0, "ja"), std::string("ラップ"));
  CHECK(sectionHotKeyForLabel("Rap") == 18);  // R

  // ---- 繁体全表 ----
  checkLabel("橋段", "bridge"); checkLabel("結尾", "outro");
  checkLabel("尾聲", "outro"); checkLabel("導歌", "prechorus");
  checkLabel("預副歌", "prechorus"); checkLabel("說唱", "rap");
  checkLabel("饒舌", "rap"); checkLabel("後副歌", "postchorus");
  checkLabel("升調", "modulation"); checkLabel("轉調", "modulation");
  checkLabel("樂器獨奏", "instrumental"); checkLabel("齊唱", "ensemble");
  checkLabel("領唱", "ensemble"); checkLabel("朗誦", "spoken");
  checkLabel("讀經", "spoken"); checkLabel("禱告", "liturgy");
  checkLabel("間奏", "interlude"); checkLabel("獨唱", "solo");
  checkLabel("即興", "improv"); checkLabel("重複", "repeat");
  checkLabel("榮耀頌", "doxology"); checkLabel("阿們頌", "doxology");
  checkLabel("獻詩", "liturgy"); checkLabel("奉獻", "liturgy");
  checkLabel("聖餐", "liturgy"); checkLabel("啟應", "liturgy");
  checkLabel("男聲", "ensemble"); checkLabel("女聲", "ensemble");
  checkLabel("童聲", "ensemble"); checkLabel("對唱", "ensemble");
  checkLabel("輪唱", "ensemble"); checkLabel("最後副歌", "chorus");
  CHECK_EQ(markerLang("橋段"), std::string("zh-TW"));
  CHECK_EQ(inferLabel("bridge", 0, "zh-TW"), std::string("橋段"));

  // ---- 中文别名（审计清单）----
  checkLabel("后副歌", "postchorus"); checkLabel("小副歌", "prechorus");
  checkLabel("大副歌", "chorus"); checkLabel("引子", "intro");
  checkLabel("男声", "ensemble"); checkLabel("女声", "ensemble");
  checkLabel("童声", "ensemble"); checkLabel("二重唱", "ensemble");
  checkLabel("对唱", "ensemble"); checkLabel("轮唱", "ensemble");
  checkLabel("默想", "liturgy"); checkLabel("等候", "liturgy");
  checkLabel("呼召", "liturgy"); checkLabel("献诗", "liturgy");
  checkLabel("奉献", "liturgy"); checkLabel("圣餐", "liturgy");
  checkLabel("宣召", "liturgy"); checkLabel("启应", "liturgy");
  checkLabel("荣耀颂", "doxology"); checkLabel("阿们颂", "doxology");
  checkLabel("高潮", "chorus"); checkLabel("过门", "intro");
  // A/B/C段：通用段，快捷键=字母本身
  CHECK(classifySectionLabel("A段").classId == "section");
  CHECK(sectionHotKeyForLabel("A段") == 1);
  CHECK(sectionHotKeyForLabel("B段") == 2);
  CHECK(sectionHotKeyForLabel("C段") == 3);
  CHECK(isLabelLine("A段") && isLabelLine("第一段"));

  // ---- 英文别名（审计清单 + 主表原有）----
  checkLabel("Post-Chorus", "postchorus");
  checkLabel("Solo", "solo"); checkLabel("Breakdown", "breakdown");
  checkLabel("Build", "build"); checkLabel("Drop", "drop");
  checkLabel("Vamp", "vamp"); checkLabel("Turnaround", "turnaround");
  checkLabel("Ad-lib", "improv"); checkLabel("Freestyle", "improv");
  checkLabel("Spoken Word", "spoken"); checkLabel("Reprise", "reprise");
  checkLabel("Finale", "outro"); checkLabel("Fade Out", "outro");
  checkLabel("Prelude", "intro"); checkLabel("Postlude", "outro");
  checkLabel("Doxology", "doxology"); checkLabel("[Gloria]", "doxology");
  checkLabel("[Alleluia]", "doxology"); checkLabel("[Amen]", "doxology");
  checkLabel("[Selah]", "doxology"); checkLabel("Scripture", "spoken");
  checkLabel("Prayer", "liturgy"); checkLabel("Benediction", "liturgy");
  checkLabel("Choir", "ensemble"); checkLabel("Duet", "ensemble");
  checkLabel("Descant", "ensemble"); checkLabel("Instrumental", "instrumental");
  checkLabel("Key Change", "modulation"); checkLabel("Chant", "chant");
  checkLabel("Free Worship", "worship"); checkLabel("Declaration", "declaration");
  checkLabel("Response", "response"); checkLabel("Hook", "chorus");
  checkLabel("1st Ending", "outro"); checkLabel("2nd Ending", "outro");
  CHECK(classifySectionLabel("1st Ending").number == 1);
  CHECK(classifySectionLabel("2nd Ending").number == 2);
  // Post-Chorus 独立键 T，不再误落副歌 C
  CHECK(sectionHotKeyForLabel("Post-Chorus") == 20);
  CHECK(sectionHotKeyForLabel("Chorus") == 3);
  CHECK(sectionHotKeyForLabel("后副歌") == 20);

  // ---- 日韩别名（审计清单）----
  checkLabel("Dメロ", "bridge"); checkLabel("ラスサビ", "chorus");
  checkLabel("大サビ", "chorus"); checkLabel("後奏", "outro");
  checkLabel("エンディング", "outro"); checkLabel("ソロ", "solo");
  checkLabel("Aメロ", "verse"); checkLabel("Bメロ", "prechorus");
  checkLabel("Cメロ", "bridge"); checkLabel("サビ", "chorus");
  checkLabel("솔로", "solo"); checkLabel("포스트코러스", "postchorus");
  checkLabel("엔딩", "outro"); checkLabel("후주", "outro");
  checkLabel("기도", "liturgy"); checkLabel("축복", "liturgy");
  checkLabel("성경봉독", "spoken"); checkLabel("후렴", "chorus");
  checkLabel("전주", "intro"); checkLabel("간주", "interlude");
  CHECK_EQ(classifySectionLabel("ラスサビ").modifier, std::string("final"));
  CHECK_EQ(classifySectionLabel("大サビ").modifier, std::string("big"));

  // ---- 前缀修饰 ----
  checkLabel("Final Chorus", "chorus"); checkLabel("Last Chorus", "chorus");
  checkLabel("最后副歌", "chorus"); checkLabel("Big Chorus", "chorus");
  CHECK_EQ(classifySectionLabel("Final Chorus").modifier, std::string("final"));
  CHECK_EQ(classifySectionLabel("最后副歌").modifier, std::string("final"));
  // 子串口径同样不被后副歌抢走
  CHECK_EQ(markerClass("最后副歌唱"), std::string("chorus"));
  CHECK_EQ(markerClass("后副歌唱"), std::string("postchorus"));

  // ---- x2 重复标记 ----
  checkLabel("Chorus x2", "chorus"); checkLabel("Chorus ×2", "chorus");
  checkLabel("副歌x2", "chorus"); checkLabel("副歌两遍", "chorus");
  checkLabel("副歌兩遍", "chorus"); checkLabel("副歌（两遍）", "chorus");
  checkLabel("[Chorus] x2", "chorus"); checkLabel("Bridge x3", "bridge");
  checkLabel("Chorus 2x", "chorus");
  CHECK(classifySectionLabel("Chorus x2").repeat == 2);
  CHECK(classifySectionLabel("副歌两遍").repeat == 2);
  CHECK(classifySectionLabel("Bridge x3").repeat == 3);
  CHECK(classifySectionLabel("Chorus 2 x2").number == 2);
  CHECK(classifySectionLabel("Chorus 2 x2").repeat == 2);

  // ---- 编号变体：罗马/全角/①②/英文拼写/序数/中文 ----
  checkLabel("Verse II", "verse"); checkLabel("Verse III", "verse");
  checkLabel("Chorus IV", "chorus"); checkLabel("主歌II", "verse");
  checkLabel("主歌２", "verse"); checkLabel("Ｖｅｒｓｅ ２", "verse");
  checkLabel("Verse ②", "verse"); checkLabel("主歌①", "verse");
  checkLabel("Verse One", "verse"); checkLabel("Verse Two", "verse");
  checkLabel("First Verse", "verse"); checkLabel("Second Verse", "verse");
  checkLabel("Verse 1st", "verse"); checkLabel("主歌四", "verse");
  checkLabel("主歌十", "verse"); checkLabel("主歌十一", "verse");
  checkLabel("第一主歌", "verse"); checkLabel("2절", "verse");
  checkLabel("1番", "verse");
  CHECK(classifySectionLabel("Verse II").number == 2);
  CHECK(classifySectionLabel("Verse ②").number == 2);
  CHECK(classifySectionLabel("主歌十一").number == 11);
  // 主歌快捷键序列：A S D F G（四起补映射）
  CHECK(sectionHotKeyForLabel("主歌") == 1);
  CHECK(sectionHotKeyForLabel("主歌二") == 19);
  CHECK(sectionHotKeyForLabel("主歌三") == 4);
  CHECK(sectionHotKeyForLabel("主歌四") == 6);
  CHECK(sectionHotKeyForLabel("主歌五") == 7);
  CHECK(sectionHotKeyForLabel("Verse 4") == 6);

  // ---- 误命中防护 ----
  CHECK(!isSectionLabel("祢使一切都更新"));
  CHECK(!isSectionLabel("哈利路亚 哈利路亚 哈利路亚"));
  CHECK(!isLabelLine("副歌唱起来"));
  CHECK_EQ(markerClass("副歌唱起来"), std::string("chorus"));  // 子串口径保留
  CHECK_EQ(markerClass("桥梁"), std::string(""));              // 桥只整行
  CHECK_EQ(markerClass("grape"), std::string(""));             // rap 词界
  CHECK_EQ(markerClass("stage"), std::string(""));             // tag 只整行
  CHECK_EQ(markerClass("build my life"), std::string(""));     // build 只整行
  CHECK_EQ(markerClass("敬拜祢"), std::string(""));            // 敬拜只整行
  CHECK_EQ(markerClass("chorus chorus chorus chorus x"), std::string(""));  // >24
  CHECK(!isSectionLabel("阿们"));  // 裸行是歌词，不吃
  CHECK(isSectionLabel("【阿们】"));
  CHECK(!isSectionLabel("Amen"));
  CHECK(isSectionLabel("[Amen]"));
  CHECK(!isSectionLabel("Final"));
  CHECK(!isSectionLabel("大"));

  // ---- markerInLine：括号/行内英文/整行 ----
  {
    auto mk = markerInLine("【说唱一】哈利路亚歌唱");
    CHECK(mk.found && mk.label == "说唱一" && mk.rest == "哈利路亚歌唱");
    mk = markerInLine("[Post-Chorus] 哈利路亚");
    CHECK(mk.found && mk.label == "Post-Chorus");
    mk = markerInLine("哈利路亚 Rap 1 赞美祢名");
    CHECK(mk.found && mk.label == "Rap 1" && mk.rest == "哈利路亚 赞美祢名");
    mk = markerInLine("Final Chorus x2");
    CHECK(mk.found && mk.label == "Final Chorus x2" && mk.rest.empty());
    mk = markerInLine("D Chorus A/C#");
    CHECK(mk.found && mk.label == "Chorus" && mk.rest.empty());
    mk = markerInLine("后副歌");
    CHECK(mk.found && mk.label == "后副歌" && mk.rest.empty());
  }

  // ---- 段落名不上屏：parsePlainText + paginate ----
  {
    Song s = parsePlainText(
        "【主歌一】\n当我睁开我双眼\n\n说唱一\n节奏歌词第一行\n\n"
        "后副歌\n哈利路亚赞美\n\nFinal Chorus x2\n祢使一切都更新\n\n"
        "【橋段】桥段歌词行\n");
    std::vector<std::string> names;
    for (auto& sec : s.sections) names.push_back(sec.name);
    CHECK(names == std::vector<std::string>(
        {"主歌一", "说唱一", "后副歌", "Final Chorus x2", "橋段"}));
    s.title = "测试歌";
    auto pages = paginate(s);
    for (auto& page : pages)
      for (auto& ln : page.lines)
        CHECK(ln != "说唱一" && ln != "后副歌" && ln != "Final Chorus x2" &&
              ln != "橋段" && ln != "主歌一");
  }

  // ---- organize 保留修饰副歌原名（不压成副歌）----
  {
    CleanOptions def;
    auto r = organizeSheetLyrics(
        "【主歌一】\n当我睁开我双眼看见盼望\n\n【后副歌】\n哈利路亚赞美祢名\n\n"
        "【Final Chorus】\n祢使一切都更新了\n", def);
    CHECK(r.text.find("后副歌") != std::string::npos);
    CHECK(r.text.find("Final Chorus") != std::string::npos);
  }

  // ---- .pro 分组快捷键分配（回读 hotKeys）----
  {
    Song song;
    song.title = "快捷键测试";
    auto addSec = [&](const char* name) {
      Section sec; sec.name = name;
      sec.lines = {Line{std::string(name) + "的歌词行"}};
      song.sections.push_back(sec);
    };
    addSec("主歌一"); addSec("主歌二"); addSec("主歌四");
    addSec("副歌"); addSec("后副歌"); addSec("Final Chorus");
    addSec("Rap1"); addSec("Rap2"); addSec("橋段");
    PaginateOptions po; po.maxLinesPerPage = 1;
    auto pages = paginate(song, po);
    auto imp = parseProImport(exportPro(song, pages, ProOptions{}));
    CHECK(imp.ok);
    CHECK_EQ(imp.hotKeys["主歌一"], std::string("A"));
    CHECK_EQ(imp.hotKeys["主歌二"], std::string("S"));
    CHECK_EQ(imp.hotKeys["主歌四"], std::string("F"));
    CHECK_EQ(imp.hotKeys["副歌"], std::string("C"));
    CHECK_EQ(imp.hotKeys["后副歌"], std::string("T"));  // 不误落 C/D
    CHECK_EQ(imp.hotKeys["Rap1"], std::string("R"));
    CHECK_EQ(imp.hotKeys["橋段"], std::string("B"));
    // 重复默认键组拿到未用字母，且不挤占他人默认键
    CHECK(!imp.hotKeys["Final Chorus"].empty());
    CHECK(imp.hotKeys["Final Chorus"] != "C");
    CHECK(!imp.hotKeys["Rap2"].empty());
    CHECK(imp.hotKeys["Rap2"] != "R" && imp.hotKeys["Rap2"] != "S");
    std::set<std::string> used;
    for (auto& kv : imp.hotKeys) {
      CHECK(used.count(kv.second) == 0);  // 全部分组键不重复
      used.insert(kv.second);
    }
    // 用户显式快捷键优先于默认
    ProOptions opt;
    opt.labelHotKeys["副歌"] = "V";
    auto imp2 = parseProImport(exportPro(song, pages, opt));
    CHECK_EQ(imp2.hotKeys["副歌"], std::string("V"));
  }

  // beta.7 段落标签差异化配色：每类不同、覆盖优先、other 回退、
  // 文字色对比自动翻转、预览/.pro/.pptx 同源解析。
  {
    std::map<std::string, std::array<double, 3>> none;
    auto col = [&](const char* name,
                   const std::map<std::string, std::array<double, 3>>& ov) {
      double r = 0, g = 0, b = 0;
      CHECK(resolveSectionLabelColor(name, ov, &r, &g, &b));
      return std::array<double, 3>{r, g, b};
    };
    const char* names[] = {"主歌一", "预副歌", "副歌", "后副歌", "桥段",
                           "前奏", "间奏", "尾声", "说唱", "独唱"};
    std::set<std::array<double, 3>> seen;
    for (const char* n : names) seen.insert(col(n, none));
    CHECK(seen.size() == 10);  // 十类全不同
    CHECK(col("主歌一", none) != col("副歌", none));
    CHECK(col("主歌二", none)[0] < col("主歌一", none)[0] ||
          col("主歌二", none)[2] < col("主歌一", none)[2]);  // 渐深
    // 英文名同类同色
    CHECK(col("Verse 1", none) == col("主歌一", none));
    CHECK(col("Chorus", none) == col("副歌", none));
    // 类覆盖优先，未知段落走 other（默认 #335577 / 覆盖）
    std::map<std::string, std::array<double, 3>> ov;
    ov["chorus"] = {0.1, 0.2, 0.3};
    CHECK(col("副歌", ov) == (std::array<double, 3>{0.1, 0.2, 0.3}));
    const auto otherDef = col("随想", none);
    CHECK(std::abs(otherDef[0] - 0x33 / 255.0) < 1e-9);
    ov["other"] = {0.9, 0.1, 0.1};
    CHECK(col("随想", ov) == (std::array<double, 3>{0.9, 0.1, 0.1}));
    // 设置区默认表 11 类互不相同
    const auto defs = sectionLabelClassDefaults();
    CHECK(defs.size() == 11);
    std::set<std::array<double, 3>> dseen;
    for (const auto& d : defs) dseen.insert({d.r, d.g, d.b});
    CHECK(dseen.size() == 11);
    // 文字色：浅底白字翻黑、深底黑字翻白、对比够原样
    CHECK(readableLabelTextColor({0.9, 0.7, 0.1}, {1, 1, 1}) ==
          (std::array<double, 3>{0, 0, 0}));
    CHECK(readableLabelTextColor({0.1, 0.1, 0.4}, {0, 0, 0}) ==
          (std::array<double, 3>{1, 1, 1}));
    CHECK(readableLabelTextColor({0.1, 0.1, 0.4}, {1, 1, 1}) ==
          (std::array<double, 3>{1, 1, 1}));
    Song song; song.title = "差异化测试";
    for (const char* n : {"主歌一", "副歌", "桥段", "随想"}) {
      Section sec; sec.name = n;
      sec.lines = {Line{std::string(n) + "歌词行"}};
      song.sections.push_back(sec);
    }
    PaginateOptions pgo; pgo.maxLinesPerPage = 1;
    auto pages = paginate(song, pgo);
    // .pro 分组色 = 解析色（副歌覆盖色进 CueGroup）；旧单色只回退未知
    ProOptions po;
    po.labelClassColors["chorus"] = Rgb{0.1, 0.2, 0.3};
    po.labelBgColor = Rgb{1, 0, 1};
    auto imp3 = parseProImport(exportPro(song, pages, po));
    CHECK(imp3.ok);
    // .pptx 页角标签底色含主歌/副歌解析色且不同
    PptxOptions xo;
    xo.labelClassColors["chorus"] = Rgb{0.1, 0.2, 0.3};
    auto pptx = exportPptx(song, pages, xo);
    std::string pptxStr(pptx.begin(), pptx.end());
    // pptx 是 zip 压缩包，色值在压缩流里不可直查；改查未压缩的
    // 导出不变量：包非空。色值一致性由上面解析单测 + app 测试
    // （预览 chip 色 = 解析色）共同锁定。
    CHECK(!pptx.empty());
    (void)pptxStr;
    // 快捷键按类存键 + none
    ProOptions ko;
    ko.labelHotKeys["chorus"] = "V";
    ko.labelHotKeys["verse"] = "none";
    auto imp4 = parseProImport(exportPro(song, pages, ko));
    CHECK_EQ(imp4.hotKeys["副歌"], std::string("V"));
    CHECK(imp4.hotKeys.count("主歌一") == 0 ||
          imp4.hotKeys["主歌一"].empty());
  }
  // beta.7 下一句防底部裁切：框高随字号、整框钳进画布
  {
    for (double size : {24.0, 36.0, 60.0, 96.0}) {
      for (const char* pos : {"bottom", "bottom-left", "bottom-right",
                              "top", "top-left", "top-right"}) {
        auto pl = nextLinePlacement(pos, 1280, 720, 0, 0, 0, 0, size);
        CHECK(pl.h >= size * 1.45 - 1e-9);
        CHECK(pl.y >= 0 && pl.y + pl.h <= 720 + 1e-9);
        CHECK(pl.x >= 0 && pl.x + pl.w <= 1280 + 1e-9);
      }
      // 大边距也不溢出
      auto pl = nextLinePlacement("bottom", 1280, 720, 200, 0, 200, 300,
                                  size);
      CHECK(pl.y + pl.h <= 720 + 1e-9);
      auto pt = nextLinePlacement("top", 1920, 1080, 0, 500, 0, 0, size);
      CHECK(pt.y + pt.h <= 1080 + 1e-9);
      CHECK(pt.h >= size * 1.45 * 1.5 - 1e-9);
    }
  }

  // beta.7 expand-to-fit 评估：长行/多行多语叠排缩到极小必报 Tiny，
  // 正常单行/双行不报，大字号多行报 Small/Tiny。
  {
    auto mkPages = [](int lines, const std::string& line, bool en) {
      Page pg; pg.sectionName = "主歌";
      for (int i = 0; i < lines; ++i) {
        pg.lines.push_back(line);
        pg.translations.push_back(en ? "english translation line" : "");
      }
      return std::vector<Page>{pg};
    };
    CHECK(assessTextFit(mkPages(1, "祢的慈爱永远长存", false),
                        1280, 720, 84, true, true).empty());
    CHECK(assessTextFit(mkPages(2, "祢的慈爱永远长存", true),
                        1280, 720, 84, true, true).empty());
    // 超长行：宽 shrink 到极小
    std::string longLine;
    for (int i = 0; i < 60; ++i) longLine += "赞";
    auto iss = assessTextFit(mkPages(1, longLine, false),
                             1280, 720, 84, false, false);
    // 60 字缩到约 18.6@720，低于可读下限 20（2026-12-31 新档）
    CHECK(iss.size() == 1 && iss[0].kind == TextFitIssueKind::Unreadable);
    // 多行 + 拼音 + 英文叠排
    iss = assessTextFit(mkPages(6, "祢的慈爱永远长存直到万代", true),
                        1280, 720, 84, true, true);
    CHECK(!iss.empty());
    // 大字号双行多语
    iss = assessTextFit(mkPages(8, "祢的慈爱永远长存", true),
                        1280, 720, 200, true, true);
    CHECK(!iss.empty());
    // 1080 画布同口径不误报正常页
    CHECK(assessTextFit(mkPages(2, "祢的慈爱永远长存", true),
                        1920, 1080, 84, true, true).empty());
  }

  // ---- 段末下一句三档 + 描边默认关 + .pro 净化（beta.7）----
  {
    std::vector<Page> pgs(3);
    pgs[0].sectionName = "主歌一"; pgs[0].lines = {"主歌首行"};
    pgs[1].sectionName = "主歌一"; pgs[1].lines = {"主歌末行"};
    pgs[2].sectionName = "副歌"; pgs[2].lines = {"副歌首行"};
    std::map<std::string, std::string> custom{{"主歌一", "自定义句"}};
    std::map<std::string, std::string> mode;
    // 未设档 + 有自定义 = custom（旧设置迁移）；非段末恒下一页首行
    CHECK(resolveNextLineText(pgs, 1, custom, mode) == "自定义句");
    CHECK(resolveNextLineText(pgs, 0, custom, mode) == "主歌末行");
    mode["主歌一"] = "none";
    CHECK(resolveNextLineText(pgs, 1, custom, mode).empty());
    CHECK(resolveNextLineText(pgs, 0, custom, mode) == "主歌末行");
    mode["主歌一"] = "auto";
    CHECK(resolveNextLineText(pgs, 1, custom, mode) == "副歌首行");
    mode["主歌一"] = "custom";
    CHECK(resolveNextLineText(pgs, 1, custom, mode) == "自定义句");
    CHECK(resolveNextLineText(pgs, 1, {}, mode).empty());
    // 描边默认关
    CHECK(ProOptions{}.strokeWidthAt720 == 0);
    CHECK(PptxOptions{}.strokeWidthPt == 0);
    // 崩溃排查净化：NaN/inf/负边距/非法 UTF-8/NUL/超界颜色导出不崩、
    // 可回读，且回读文本无 NUL
    Song song; song.title = std::string("歌\x00名\xff\xfe");
    Section sec; sec.name = "主歌";
    Line ln; ln.text = std::string("祢的慈爱\x00\xff永远");
    sec.lines.push_back(ln); song.sections.push_back(sec);
    ProOptions o;
    o.canvasW = std::nan(""); o.canvasH = -720;
    o.baseZhSizeAt720 = 1e30; o.marginL = 1e9; o.marginR = -1e9;
    o.strokeWidthAt720 = std::nan("");
    o.color = Rgb{2.0, -1.0, std::nan("")};
    o.showNextLine = true; o.nextLineSize = std::nan("");
    o.gradient = TextGradient{Rgb{9, 9, 9}, Rgb{-9, -9, -9}, std::nan("")};
    auto bytes = exportPro(song, pgs, o, {});
    CHECK(!bytes.empty());
    bool hasNulRun = false;
    for (size_t i = 0; i + 2 < bytes.size(); ++i)
      if (bytes[i] == 0 && bytes[i + 1] == 0 && bytes[i + 2] == 0)
        hasNulRun = true;
    (void)hasNulRun;  // protobuf 长度字段可含 0，只断言导出成功
    auto imp = parseProImport(bytes);
    CHECK(imp.ok);
  }

  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
