#include "lyriccore/clean.hpp"
#include "lyriccore/log.hpp"
#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pinyin.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/rtf.hpp"
#include "lyriccore/txt_export.hpp"
#include <cmath>
#include <cstdio>
#include <string>
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)
#define CHECK_EQ(a, b) do { auto va = (a); auto vb = (b); if (!(va == vb)) { std::printf("FAIL %s:%d [%s] != [%s]\n", __FILE__, __LINE__, std::string(va).c_str(), std::string(vb).c_str()); ++failures; } } while (0)
int main() {
  using namespace lyriccore;
  // 清理：BOM/和弦行/多空格
  CHECK_EQ(cleanText("\xEF\xBB\xBFG  Am7\n祢  使一切\n"), std::string("祢 使一切"));
  CHECK(isChordOnlyLine("C#m7  G/B"));
  CHECK(!isChordOnlyLine("祢使一切都更新"));
  // 段落识别与模型
  Song song = parsePlainText("【主歌一】\n当我睜開我雙眼\n祢的復活盼望在我裡面\n\n副歌：\n祢使一切都更新\n祢使一切都更新了 是新的\n過去不再限制我\n祢使一切都更新了 是新的\n");
  song.title = "祢使一切都更新"; song.artist = "約書亞樂團";
  CHECK(song.sections.size() == 2);
  CHECK_EQ(song.sections[0].name, std::string("主歌一"));
  CHECK_EQ(song.sections[1].name, std::string("副歌"));
  // 分页：歌名页 + 每页≤2行/24字，空白不产生
  auto pages = paginate(song);
  CHECK(pages.size() == 1 + 1 + 2);
  CHECK(pages[0].isTitlePage);
  for (auto& p : pages) CHECK(!p.blank());
  // H7 txt：段落名无冒号、页间空行
  std::string txt = exportTxt(pages);
  CHECK(txt.find("主歌一\n当我睜開我雙眼") != std::string::npos);
  CHECK(txt.find("副歌：") == std::string::npos);
  // 段落全表回归（2026-12-16 真机：《祢使一切都更新》结构，每页全标副歌）
  {
    Song s2 = parsePlainText(
      "前奏\n\n【主歌一】\n当我睁开我双眼\n祢的复活盼望在我里面\n\n"
      "[主歌二]\n使我躺卧青草地\n\n(副歌预热)\n祢的恩惠慈爱\n\n"
      "副歌：\n祢使一切都更新\n\n桥段一\n每当我哭泣时候\n\n"
      "桥段二\n我会张开双手\n\n桥段三\n我无法停止赞美\n\n"
      "结尾\n哈利路亚 哈利路亚\n\n尾句\n阿们\n\n间奏\n");
    std::vector<std::string> names;
    for (auto& sec : s2.sections) if (!sec.lines.empty()) names.push_back(sec.name);
    CHECK(names == std::vector<std::string>({"主歌一","主歌二","副歌预热","副歌",
        "桥段一","桥段二","桥段三","结尾","尾句"}));
    auto pg = paginate(s2);
    for (auto& page : pg)
      for (auto& ln : page.lines)
        CHECK(ln != "桥段三" && ln != "结尾" && ln != "尾句");  // 段落名不上屏
    // 段落名只标一次：Bridge 连续三页 txt 只出现一次标签
    {
      Song s3 = parsePlainText(
          "[Bridge]\n第一行\n第二行\n第三行\n第四行\n第五行\n第六行\n");
      auto pg3 = paginate(s3);
      std::string t3 = exportTxt(pg3);
      size_t cnt = 0, pos = 0;
      while ((pos = t3.find("Bridge", pos)) != std::string::npos) {
        ++cnt; pos += 6;
      }
      CHECK(cnt == 1);
    }
    std::string t2 = exportTxt(pg);
    CHECK(t2.find("桥段三\n我无法停止赞美") != std::string::npos);
    CHECK(t2.find("结尾\n哈利路亚") != std::string::npos);
    // 英文/序号变体
    // 输出段落标签语言（1.1.1）
    CHECK_EQ(localizedSectionLabel("桥段", "en"), std::string("Bridge"));
    CHECK_EQ(localizedSectionLabel("Bridge", "zh-CN"),
             sectionCanonicalLabel("bridge", "zh-CN"));
    CHECK_EQ(localizedSectionLabel("主歌二", "en"), std::string("Verse 2"));
    CHECK_EQ(localizedSectionLabel("副歌", "ja"),
             sectionCanonicalLabel("chorus", "ja"));
    CHECK_EQ(localizedSectionLabel("自定义段", "en"),
             std::string("自定义段"));
    CHECK(isSectionLabel("Verse 2"));
    CHECK(isSectionLabel("[Pre-Chorus]"));
    CHECK(isSectionLabel("Bridge 3:"));
    CHECK(isSectionLabel("【副歌二】"));
    CHECK(isSectionLabel("前副歌"));
    CHECK(isSectionLabel("Outro"));
    CHECK(!isSectionLabel("祢使一切都更新"));
    CHECK(!isSectionLabel("哈利路亚 哈利路亚 哈利路亚"));
  }
  // 逐字拼音：祢 nǐ、一/不变调、乐歌 yuè gē
  CHECK_EQ(pinyinLine("祢使一切都更新"), std::string("nǐ shǐ yí qiè dōu gēng xīn"));
  CHECK_EQ(pinyinLine("一宿"), std::string("yí sù"));
  CHECK_EQ(pinyinLine("乐歌"), std::string("yuè gē"));
  CHECK_EQ(pinyinLine("不要"), std::string("bú yào"));
  CHECK_EQ(pinyinLine("祢使一切", PinyinOptions{false}), std::string("ni shi yi qie"));  // 不带调开关
  // 音节完整不拆字母（1.1.1 回归）：逐字音节整串、带调正确
  {
    auto pc = pinyinPerChar("双手高举");
    CHECK(pc.size() == 4);
    CHECK_EQ(pc[0].py, std::string("shu\u0101ng"));
    CHECK_EQ(pc[1].py, std::string("sh\u01d2u"));
    CHECK_EQ(pinyinLine("双手"), std::string("shu\u0101ng sh\u01d2u"));
  }
  auto pc = pinyinPerChar("祢A使");
  CHECK(pc.size() == 3 && pc[1].py.empty());  // 一一对应，非汉字占位
  // 整块入画布：长行多行自动缩
  auto m = fitBlock(720, 2, 84, true, true);
  CHECK(m.fitsCanvas && m.totalHeight <= 720 * 0.92);
  auto m2 = fitBlock(720, 4, 100, true, true);
  CHECK(m2.zhSize < 100);  // 放不下自动缩
  // fitBlock 对齐对照版 §4.2：框高 1.32/1.16/1.38、层间 +2/+4、行间隙 26；
  // +10s 偏差已修正为实际 +6s（见 paginate.cpp 注释），故块高 206.28。
  auto near = [](double a, double b) { return std::fabs(a - b) < 1e-9; };
  CHECK(near(m.pinSize, 34) && near(m.enSize, 42));
  CHECK(near(m.blockHeight, 206.28) && near(m.totalHeight, 438.56));
  CHECK(near(m.gapAfterPinyin, 2) && near(m.gapAfterLyrics, 4) && near(m.lineGap, 26));
  auto mt = fitBlock(720, 1, 110, true, true, 26, 36, 48);  // 歌名页基准
  // 任务A：间隙随 zh 等比（110 时拼音间隙 110*2/84、英文间隙
  // 110*4/84），块高 247.36 -> 249.217；zh=84 歌词页逐值不变。
  CHECK(near(mt.blockHeight, 249.21714285714286));
  auto mn = fitBlock(720, 2, 84, false, false);
  CHECK(near(mn.blockHeight, 97.44) && near(mn.totalHeight, 220.88));
  // 译文透传：Line.translation / 歌名译文 -> Page.translations 平行数组
  song.titleTranslation = "You Make All Things New";
  song.sections[0].lines[0].translation = "When I open up my eyes";
  auto pagesT = paginate(song);
  CHECK(pagesT[0].translations.size() == pagesT[0].lines.size());
  CHECK_EQ(pagesT[0].translations[0], std::string("You Make All Things New"));
  CHECK_EQ(pagesT[1].translations[0], std::string("When I open up my eyes"));
  CHECK(pagesT[1].translations.size() == pagesT[1].lines.size());
  // RTF 三坑
  RtfStyle st; st.fontName = "Microsoft YaHei"; st.size = 84;
  st.color = {1, 0.835, 0.31}; st.strokeColor = {0, 0.39, 0}; st.strokeWidth = 12.6; st.boxWidth = 1140;
  std::string rtf = makeRtf("As the deer 祢", st);
  CHECK(rtf.find("\\expandedcolortbl;\\csgenericrgb\\c100000\\c83500\\c31000\\c100000;\\csgenericrgb\\c0\\c39000\\c0\\c100000;\\csgenericrgb\\c100000\\c100000\\c100000\\c0;") != std::string::npos);
  CHECK(rtf.find("\\cb3 As") != std::string::npos);       // 分隔空格防首词被吃
  CHECK(rtf.find("\\fs168") != std::string::npos);        // fs=字号*2
  CHECK(rtf.find("\\strokewidth252") != std::string::npos);
  CHECK(rtf.find("\\paperw22800") != std::string::npos);
  CHECK(rtf.find("\\u31074 ?") != std::string::npos);     // 祢 U+7962
  // .pro 生成非空且含歌名（结构回验见 tools/verify_pro.py）
  std::vector<std::string> uuids;
  for (int i = 0; i < 200; ++i) uuids.push_back("00000000-0000-4000-8000-" + std::string(12 - std::to_string(i).size(), '0') + std::to_string(i));
  ProOptions opt; opt.withPinyin = true;
  auto pro = exportPro(song, pages, opt, uuids);
  CHECK(pro.size() > 1000);
  std::string proStr(pro.begin(), pro.end());
  CHECK(proStr.find("祢使一切都更新") != std::string::npos);
  CHECK(proStr.find("\\cb3 n") != std::string::npos);     // 拼音首字不被吃
  // 默认无转场/媒体/装饰/英文（结构回验见 tools/verify_pro.py --expect-full）
  CHECK(proStr.find("Fly In") == std::string::npos);
  CHECK(proStr.find("Corner Line") == std::string::npos);
  CHECK(proStr.find("English") == std::string::npos);
  // 四项齐全：转场预设身份、媒体引用+label、四角装饰、英文层
  ProOptions full; full.withPinyin = true; full.withEnglish = true;
  full.transition = TransitionKind::FlyIn;
  full.decoration = DecorationKind::Corners;
  MediaRef media; media.absolutePath = "D:\\Media\\Assets\\background.mp4";
  media.relativePath = "Media/Assets/background.mp4";
  media.durationSec = 10.0; media.format = "h264";
  full.media = media;  // displayName 由文件名推导为 background
  auto proFull = exportPro(song, pagesT, full, uuids);
  std::string fullStr(proFull.begin(), proFull.end());
  CHECK(fullStr.find("Fly In") != std::string::npos);
  CHECK(fullStr.find("ADF02083-C3B8-4A47-BC9A-BA57A887C404") != std::string::npos);
  CHECK(fullStr.find("28d08e74-5e4c-4ef6-a039-a28d5e928ba8") != std::string::npos);
  CHECK(fullStr.find("Media/Assets/background.mp4") != std::string::npos);
  CHECK(fullStr.find("background") != std::string::npos);
  CHECK(fullStr.find("Top Corner Line") != std::string::npos);
  CHECK(fullStr.find("Bottom Corner Line") != std::string::npos);
  CHECK(fullStr.find("English") != std::string::npos);
  CHECK(fullStr.find("\\cb3 You Make All Things New") != std::string::npos);
  CHECK(fullStr.find("MicrosoftYaHei-Bold") != std::string::npos);
  // 其余转场/装饰/音频种类可生成（字段级断言在 verify_pro.py）
  for (auto tk : {TransitionKind::Door, TransitionKind::Amoeba,
                  TransitionKind::KaleidoscopeWipe}) {
    ProOptions o; o.transition = tk;
    CHECK(exportPro(song, pages, o, uuids).size() > 1000);
  }
  for (auto dk : {DecorationKind::HorizontalLines, DecorationKind::VerticalLine,
                  DecorationKind::Frame}) {
    ProOptions o; o.decoration = dk; o.withPinyin = true; o.withEnglish = true;
    CHECK(exportPro(song, pagesT, o, uuids).size() > 1000);
  }
  ProOptions audioOpt;
  MediaRef audio; audio.kind = MediaRef::Kind::Audio;
  audio.absolutePath = "D:\\Media\\Assets\\bgm.wav";
  audio.relativePath = "Media/Assets/bgm.wav";
  audio.durationSec = 325.52; audio.format = "pcm_s24le";
  audioOpt.media = audio;
  auto proAudio = exportPro(song, pages, audioOpt, uuids);
  std::string audioStr(proAudio.begin(), proAudio.end());
  CHECK(audioStr.find("bgm.wav") != std::string::npos);  // 音频名保留扩展名
  // 日志轮转：只留最近 1000 条
  Logger lg;
  for (int i = 0; i < 1005; ++i) lg.log(LogLevel::Info, "ev" + std::to_string(i));
  CHECK(lg.size() == 1000);
  CHECK_EQ(lg.entries().front().event, std::string("ev5"));
  if (failures == 0) std::printf("ALL TESTS PASSED\n");
  return failures ? 1 : 0;
}
