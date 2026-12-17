// 1.1.0 子任务 D：.proTheme 详细化测试（独立文件，未接 tests/CMakeLists，
// 由集成方接线；本机可手动编译：
//   g++ -std=c++17 -Icore/include tests/test_protheme110.cpp \
//       -Lbuild-qt/core -llyriccore -o /tmp/test_protheme110
// 用法：test_protheme110 [sample.proTheme 输出路径]
// 输出样例可再过 tools/verify_protheme.py（默认检查；npcc 样例另加
// --expect-npcc-sample 时须用 test_style 的生效层覆盖样例，本文件
// 写的是无覆盖的 npcc，勿混用该开关）。
//
// 断言口径：15 页名/顺序不变；非歌词 13 页示例文本覆盖歌名页、拼音、
// 译文、装饰与全部段落（前奏/主歌/预副歌/副歌/后副歌/桥段/Rap/间奏/
// 结尾）；RTF 多段 run（多字号、多颜色、粗体、反斜杠+换行行间）；
// 歌词页双层不回归（npcc 基准 fs70、无生效层 fs96）；Lower Third
// 歌词框贴底；全部 34 主题可生成且可被 parseProThemeImport 回读 15 样式。
#include "lyriccore/extras040.hpp"
#include "lyriccore/protheme_export.hpp"
#include "lyriccore/theme.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)
using namespace lyriccore;
static bool contains(const std::vector<uint8_t>& data, const std::string& needle) {
  return std::search(data.begin(), data.end(), needle.begin(), needle.end()) !=
         data.end();
}
static size_t findPos(const std::vector<uint8_t>& data, const std::string& needle) {
  auto it = std::search(data.begin(), data.end(), needle.begin(), needle.end());
  return it == data.end() ? std::string::npos : size_t(it - data.begin());
}
static std::string bs() { return std::string(1, char(92)); }  // 反斜杠
static bool writeFile(const std::string& path, const std::vector<uint8_t>& data) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
  std::fclose(f);
  return ok;
}

int main(int argc, char** argv) {
  const ThemeStyle* npcc = themeById("npcc");
  CHECK(npcc != nullptr);
  if (!npcc) return 1;
  std::vector<std::string> uuids;
  for (int i = 0; i < 30; ++i) uuids.push_back("00000000-0000-4000-8000-" +
                                               std::to_string(100000000000LL + i));
  auto bytes = exportProTheme(*npcc, 1920, 1080, std::nullopt, uuids);
  CHECK(bytes.size() > 6000);  // 详细化后明显大于旧版约 3.7KB
  CHECK(bytes[0] == 'P' && bytes[1] == 'K');
  CHECK(contains(bytes, "NPCC Styles/Theme"));
  CHECK(contains(bytes, "NPCC Styles/Assets/"));

  // 15 页名齐全且按 PROTHEME_SLIDE_NAMES 顺序出现
  const char* names[15] = {"Title", "Alternate Title", "Main Point", "List",
                           "General Text", "Two Columns", "Media",
                           "Media + General Text", "Scripture", "Quote",
                           "Countdown", "Fullscreen Lyrics",
                           "Lower Third Lyrics", "Lower Third Title",
                           "Lower Third Scripture"};
  size_t prev = 0;
  for (const char* n : names) {
    size_t pos = findPos(bytes, n);
    CHECK(pos != std::string::npos);
    CHECK(pos >= prev);
    prev = pos;
  }

  // 示例覆盖：段落（英文标签为 RTF 明文）+ 歌名页/拼音/译文/倒计时
  for (const char* kw : {"Intro", "Verse", "Pre-Chorus", "Chorus",
                         "Post-Chorus", "Bridge", "Rap", "Interlude", "Outro",
                         "Song Title", "Artist", "Translation",
                         "Your love endures forever",
                         "Hallelujah, praise Your name", "05:00",
                         "Psalm 119:105", "Background Media"})
    CHECK(contains(bytes, kw));
  // 中文示例在 RTF 里为 u 转义：主歌 = U+4E3B U+6B4C，拼音金行含明文音节
  CHECK(contains(bytes, bs() + "u20027 ?" + bs() + "u27468 ?"));  // 主歌
  CHECK(contains(bytes, "de c"));  // 拼音行 Nǐ de cí'ài… 的明文部分

  // RTF 多段 run：首行 slide 名（cb3 分隔空格）、行间反斜杠+换行、
  // 多字号（中性 44=fs88、示例派生字号）、多颜色（cf4 起）、粗体 run
  CHECK(contains(bytes, bs() + "cb3 Title"));
  CHECK(contains(bytes, bs() + "cb3 Scripture"));
  CHECK(contains(bytes, bs() + "\n"));       // RTF line break
  CHECK(contains(bytes, bs() + "fs88"));     // 中性标签行 44*2
  CHECK(contains(bytes, bs() + "cf4"));      // 示例色进扩展色表
  CHECK(contains(bytes, bs() + "b" + bs() + "fs"));  // 粗体示例 run
  CHECK(contains(bytes, "expandedcolortbl"));
  CHECK(contains(bytes, bs() + "c100000" + bs() + "c100000" + bs() +
                            "c100000" + bs() + "c0;"));  // 背景透明项

  // 歌词页双层不回归：无覆盖时 RTF = npcc 基准（35=fs70、右对齐），
  // 示例页派生字号不得冒充生效层 fs96（48*2）
  CHECK(contains(bytes, bs() + "cb3 Lyrics"));
  CHECK(contains(bytes, bs() + "fs70"));
  CHECK(contains(bytes, bs() + "qr"));
  CHECK(!contains(bytes, bs() + "fs96"));
  CHECK(contains(bytes, bs() + "paperw32400"));  // 歌词框宽 1620*20

  // Lower Third 歌词框贴底：bounds y=780 的 double 出现在包内
  {
    std::vector<uint8_t> needle;
    double y = 780.0;
    uint8_t b[8];
    std::memcpy(b, &y, 8);
    needle.insert(needle.end(), b, b + 8);
    CHECK(std::search(bytes.begin(), bytes.end(), needle.begin(),
                      needle.end()) != bytes.end());
  }

  // 确定性：同 uuids 两次生成逐字节一致
  CHECK(exportProTheme(*npcc, 1920, 1080, std::nullopt, uuids) == bytes);

  // 全部 34 主题：可生成、包名正确、回读导入得 15 张样式
  for (const auto& t : builtinThemes()) {
    auto b = exportProTheme(t, 1280, 720, std::nullopt, uuids);
    CHECK(b.size() > 6000);
    CHECK(contains(b, t.name + "/Theme"));
    auto imp = parseProThemeImport(b);
    CHECK(imp.ok);
    CHECK(imp.styles.size() == 15);
  }

  if (argc > 1) {
    CHECK(writeFile(argv[1], bytes));
    std::printf("wrote %s (%zu bytes)\n", argv[1], bytes.size());
  }
  if (failures == 0) std::printf("ALL PROTHEME110 TESTS PASSED\n");
  return failures ? 1 : 0;
}
