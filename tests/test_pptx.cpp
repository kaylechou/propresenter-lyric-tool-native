// 独立测试：生成样例 .pptx（歌名页/主歌/副歌/逐字拼音带调与不带调/英文），
// 断言 zip 魔数与 OOXML 部件名存在（stored zip，部件名与 XML 明文可查）。
// 用法：test_pptx [带调版路径=/tmp/sample.pptx] [不带调版路径]
#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pptx_export.hpp"
#include <cstdio>
#include <string>
#include <vector>
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)
static bool writeFile(const std::string& path, const std::vector<uint8_t>& data) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
  std::fclose(f);
  return ok;
}
static bool contains(const std::vector<uint8_t>& data, const std::string& needle) {
  std::string s(data.begin(), data.end());
  return s.find(needle) != std::string::npos;
}
int main(int argc, char** argv) {
  using namespace lyriccore;
  std::string outPath = argc > 1 ? argv[1] : "/tmp/sample.pptx";
  std::string outNoTone = argc > 2 ? argv[2] : "";

  Song song;
  song.title = "祢使一切都更新";
  song.artist = "约书亚乐团";
  song.sections = {
      {"主歌一", {{"当我睁开我双眼"}, {"祢的复活盼望在我里面"}}},
      {"副歌", {{"祢使一切都更新"}, {"过去不再限制我"}}},
  };
  auto pages = paginate(song);  // 歌名页 + 主歌页 + 副歌页
  CHECK(pages.size() == 3);
  CHECK(pages[0].isTitlePage);

  PptxOptions opt;
  opt.withPinyin = true;
  opt.pinyinWithTone = true;
  opt.withEnglish = true;
  opt.translations = {
      {"You Make All Things New", ""},
      {"When I open up my eyes", "Your resurrection hope is in me"},
      {"You make all things new", "The past no longer limits me"},
  };
  auto pptx = exportPptx(song, pages, opt);
  CHECK(pptx.size() > 5000);
  // zip 魔数 PK\x03\x04（stored 方法）
  CHECK(pptx.size() > 4 && pptx[0] == 'P' && pptx[1] == 'K' && pptx[2] == 3 && pptx[3] == 4);
  // OOXML 部件齐全
  for (const char* part : {"[Content_Types].xml", "_rels/.rels", "ppt/presentation.xml",
                           "ppt/_rels/presentation.xml.rels", "ppt/slides/slide1.xml",
                           "ppt/slides/slide2.xml", "ppt/slides/slide3.xml",
                           "ppt/slides/_rels/slide1.xml.rels",
                           "ppt/notesSlides/notesSlide1.xml",
                           "ppt/notesSlides/notesSlide3.xml",
                           "ppt/notesSlides/_rels/notesSlide1.xml.rels",
                           "ppt/slideMasters/slideMaster1.xml",
                           "ppt/slideLayouts/slideLayout1.xml",
                           "ppt/notesMasters/notesMaster1.xml", "ppt/theme/theme1.xml",
                           "docProps/core.xml", "docProps/app.xml"})
    CHECK(contains(pptx, part));
  // 内容：歌名/歌手/歌词/带调拼音（祢 nǐ）/英文/段落名/金色/浅蓝/幻灯片尺寸
  for (const char* text : {"祢使一切都更新", "约书亚乐团", "当我睁开我双眼", "过去不再限制我",
                           "nǐ", "You Make All Things New", "You make all things new",
                           "主歌一", "副歌", "FFD54F", "ADE7FF",
                           "cx=\"12192000\" cy=\"6858000\"", "spAutoFit"})
    CHECK(contains(pptx, text));
  CHECK(writeFile(outPath, pptx));
  std::printf("wrote %s (%zu bytes, %zu slides)\n", outPath.c_str(), pptx.size(), pages.size());

  // 不带调版：拼音无声调（>ni<），且不应出现 nǐ
  PptxOptions opt2 = opt;
  opt2.pinyinWithTone = false;
  auto pptx2 = exportPptx(song, pages, opt2);
  CHECK(contains(pptx2, ">ni<"));
  CHECK(!contains(pptx2, "nǐ"));
  CHECK(pptx2 != pptx);
  if (!outNoTone.empty()) {
    CHECK(writeFile(outNoTone, pptx2));
    std::printf("wrote %s (%zu bytes, no-tone)\n", outNoTone.c_str(), pptx2.size());
  }

  // 无拼音/无英文的最小导出也合法（部件仍齐全）
  auto pptx3 = exportPptx(song, pages, PptxOptions{});
  CHECK(pptx3.size() > 4 && pptx3[0] == 'P' && pptx3[1] == 'K');
  CHECK(contains(pptx3, "ppt/slides/slide3.xml"));
  CHECK(!contains(pptx3, "You make all things new"));

  if (failures == 0) std::printf("ALL PPTX TESTS PASSED\n");
  return failures ? 1 : 0;
}
