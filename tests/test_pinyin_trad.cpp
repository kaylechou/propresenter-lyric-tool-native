// 繁体逐字拼音测试（Big5 + 敬拜繁体字表、override、带调/不带调）。
// 自带 main，未接 tests/CMakeLists.txt（接线由父代理处理）。
// 手动编译：g++ -std=c++17 -Icore/include tests/test_pinyin_trad.cpp \
//             core/src/pinyin.cpp core/src/utf8.cpp -o /tmp/test_pinyin_trad
#include "lyriccore/pinyin.hpp"
#include "lyriccore/utf8.hpp"
#include <cstdio>
#include <string>
#include <vector>
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)
#define CHECK_EQ(a, b) do { auto va = (a); auto vb = (b); if (!(va == vb)) { std::printf("FAIL %s:%d [%s] != [%s]\n", __FILE__, __LINE__, std::string(va).c_str(), std::string(vb).c_str()); ++failures; } } while (0)
int main() {
  using namespace lyriccore;
  // 对照版/样件繁体歌词抽查：整行逐字拼音（带调，默认）
  CHECK_EQ(pinyinLine("約書亞"), std::string("yuē shū yà"));
  CHECK_EQ(pinyinLine("約書亞樂團"), std::string("yuē shū yà yuè tuán"));
  CHECK_EQ(pinyinLine("讚美"), std::string("zàn měi"));
  CHECK_EQ(pinyinLine("祢的恩惠慈愛"), std::string("nǐ de ēn huì cí ài"));
  // 不再：不 在四声（再 zài）前变调 bú
  CHECK_EQ(pinyinLine("過去不再限制我"), std::string("guò qù bú zài xiàn zhì wǒ"));
  CHECK_EQ(pinyinLine("每當我哭泣時候祢來擁抱我"),
           std::string("měi dāng wǒ kū qì shí hòu nǐ lái yōng bào wǒ"));
  CHECK_EQ(pinyinLine("哈利路亞"), std::string("hā lì lù yà"));
  CHECK_EQ(pinyinLine("們這裡為著麼讚美詩歌"),
           std::string("men zhè lǐ wèi zhe me zàn měi shī gē"));
  CHECK_EQ(pinyinLine("聖靈請祢來"), std::string("shèng líng qǐng nǐ lái"));
  CHECK_EQ(pinyinLine("所有的榮耀歸於祢"),
           std::string("suǒ yǒu de róng yào guī yú nǐ"));
  CHECK_EQ(pinyinLine("哀哭變跳舞"), std::string("āi kū biàn tiào wǔ"));
  CHECK_EQ(pinyinLine("祢是用以色列讚美為寶座的"),
           std::string("nǐ shì yòng yǐ sè liè zàn měi wéi bǎo zuò de"));
  // 逐字一一对应且逐字都有拼音（繁体整行无空缺）
  const std::vector<std::string> lines = {
      "約書亞樂團", "讚美詩歌", "祢的恩惠慈愛", "過去不再限制我",
      "每當我哭泣時候祢來擁抱我", "哈利路亞", "們這裡為著麼",
      "當我睜開我雙眼", "祢的復活盼望在我裡面", "祢使一切都更新了是新的",
      "耶穌基督十字架", "耶和華是我的牧者", "以馬內利", "和散那",
  };
  for (const auto& line : lines) {
    auto pc = pinyinPerChar(line);
    CHECK(pc.size() == charCount(line));
    for (const auto& c : pc) CHECK(!c.py.empty());
  }
  // 不带调（带调可选，默认带调）
  CHECK_EQ(pinyinLine("約書亞樂團", PinyinOptions{false}),
           std::string("yue shu ya yue tuan"));
  CHECK_EQ(pinyinLine("祢的恩惠慈愛", PinyinOptions{false}),
           std::string("ni de en hui ci ai"));
  CHECK_EQ(pinyinLine("哈利路亞", PinyinOptions{false}),
           std::string("ha li lu ya"));
  CHECK_EQ(pinyinLine("什麼怎麼這裡", PinyinOptions{false}),
           std::string("shen me zen me zhe li"));
  // override 抽查：樂/為/著/麼/裡（繁体多音字）
  CHECK_EQ(pinyinLine("樂歌"), std::string("yuè gē"));    // 樂讀 yuè
  CHECK_EQ(pinyinLine("音樂"), std::string("yīn yuè"));
  CHECK_EQ(pinyinLine("快樂"), std::string("kuài lè"));   // 樂默認 lè
  CHECK_EQ(pinyinLine("喜樂"), std::string("xǐ lè"));
  CHECK_EQ(pinyinLine("為了"), std::string("wèi le"));    // 為默認 wèi
  CHECK_EQ(pinyinLine("因為"), std::string("yīn wèi"));
  CHECK_EQ(pinyinLine("成為"), std::string("chéng wéi")); // 為讀 wéi
  CHECK_EQ(pinyinLine("以為"), std::string("yǐ wéi"));
  CHECK_EQ(pinyinLine("看著"), std::string("kàn zhe"));   // 著默認 zhe
  CHECK_EQ(pinyinLine("跟著祢"), std::string("gēn zhe nǐ"));
  CHECK_EQ(pinyinLine("著名"), std::string("zhù míng"));  // 著讀 zhù
  CHECK_EQ(pinyinLine("什麼"), std::string("shén me"));   // 麼 me
  CHECK_EQ(pinyinLine("怎麼"), std::string("zěn me"));
  CHECK_EQ(pinyinLine("這裡"), std::string("zhè lǐ"));    // 裡 lǐ
  CHECK_EQ(pinyinLine("裡面"), std::string("lǐ miàn"));
  CHECK_EQ(pinyinLine("裏面"), std::string("lǐ miàn"));   // 裏（异体）lǐ
  CHECK_EQ(pinyinLine("耶穌"), std::string("yē sū"));     // 耶讀 yē 非 yé
  CHECK_EQ(pinyinLine("耶和華"), std::string("yē hé huá"));
  CHECK_EQ(pinyinLine("重生"), std::string("chóng shēng"));
  CHECK_EQ(pinyinLine("興起"), std::string("xīng qǐ"));
  CHECK_EQ(pinyinLine("應許"), std::string("yìng xǔ"));
  // 祢 nǐ 与一/不变调不得回归（繁简同字）
  CHECK_EQ(pinyinLine("祢"), std::string("nǐ"));
  CHECK_EQ(pinyinLine("祂"), std::string("tā"));
  CHECK_EQ(pinyinLine("祢使一切都更新"), std::string("nǐ shǐ yí qiè dōu gēng xīn"));
  CHECK_EQ(pinyinLine("一宿"), std::string("yí sù"));
  CHECK_EQ(pinyinLine("一天"), std::string("yì tiān"));   // 一在一声前 yì
  CHECK_EQ(pinyinLine("不要"), std::string("bú yào"));    // 不在四声前 bú
  CHECK_EQ(pinyinLine("乐歌"), std::string("yuè gē"));    // 简体乐歌不回归
  // 非汉字占位：一一对应不塌陷
  auto pc = pinyinPerChar("讚A美");
  CHECK(pc.size() == 3 && pc[1].py.empty());
  CHECK_EQ(pc[0].py, std::string("zàn"));
  CHECK_EQ(pc[2].py, std::string("měi"));
  if (failures == 0) std::printf("ALL PINYIN TRAD TESTS PASSED\n");
  return failures ? 1 : 0;
}
