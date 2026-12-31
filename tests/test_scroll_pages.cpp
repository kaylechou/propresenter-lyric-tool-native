// 滚动按页 + 滚动文本分页（用户定）：歌名歌词不滚，只新增的
// 滚动文本页滚；某页/几页可单独强制滚/不滚。真解析 .pro
// text_scroller 断言，不只看字节差异。
#include "lyriccore/extras040.hpp"
#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pptx_export.hpp"
#include "lyriccore/pro_export.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <vector>
using namespace lyriccore;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)

struct Field { int num = 0, wire = 0; uint64_t var = 0; double dbl = 0; float flt = 0; std::string bytes; };
static std::vector<Field> parseMsg(const std::string& data) {
  std::vector<Field> out; size_t i = 0;
  auto varint = [&]() { uint64_t v = 0; int sh = 0;
    while (i < data.size()) { uint8_t b = (uint8_t)data[i++];
      v |= uint64_t(b & 0x7F) << sh; if (!(b & 0x80)) break; sh += 7; }
    return v; };
  while (i < data.size()) {
    uint64_t tag = varint(); Field f; f.num = (int)(tag >> 3); f.wire = (int)(tag & 7);
    if (f.wire == 0) f.var = varint();
    else if (f.wire == 1) { std::memcpy(&f.dbl, data.data() + i, 8); i += 8; }
    else if (f.wire == 5) { std::memcpy(&f.flt, data.data() + i, 4); i += 4; }
    else if (f.wire == 2) { uint64_t len = varint(); f.bytes = data.substr(i, (size_t)len); i += (size_t)len; }
    else break;
    out.push_back(f);
  }
  return out;
}
static std::vector<Field> fieldsOf(const std::vector<Field>& m, int n) {
  std::vector<Field> o; for (auto& f : m) if (f.num == n) o.push_back(f); return o;
}
static std::optional<Field> firstOf(const std::vector<Field>& m, int n) {
  for (auto& f : m) if (f.num == n) return f; return std::nullopt;
}
static std::vector<Field> subOf(const std::vector<Field>& m, int n) {
  auto f = firstOf(m, n); return f ? parseMsg(f->bytes) : std::vector<Field>{};
}
struct Elem { std::string name; std::string rtf; std::vector<Field> wrap, el, text, attr; };
struct PageInfo { std::string cueName; std::vector<Elem> elems; };
static std::vector<PageInfo> parsePro(const std::vector<uint8_t>& data) {
  std::vector<PageInfo> pages;
  auto pres = parseMsg(std::string(data.begin(), data.end()));
  for (auto& cueF : fieldsOf(pres, 13)) {
    auto cue = parseMsg(cueF.bytes);
    for (auto& actF : fieldsOf(cue, 10)) {
      auto act = parseMsg(actF.bytes);
      auto type = firstOf(act, 9);
      if (!type || type->var != 11) continue;
      PageInfo pg;
      if (auto nm = firstOf(cue, 2)) pg.cueName = nm->bytes;
      auto slide = subOf(subOf(subOf(act, 23), 2), 1);
      for (auto& wrapF : fieldsOf(slide, 1)) {
        Elem e; e.wrap = parseMsg(wrapF.bytes); e.el = subOf(e.wrap, 1);
        if (auto nm = firstOf(e.el, 2)) e.name = nm->bytes;
        e.text = subOf(e.el, 13); e.attr = subOf(e.text, 3);
        if (auto rf = firstOf(e.text, 5)) e.rtf = rf->bytes;
        pg.elems.push_back(e);
      }
      pages.push_back(pg);
    }
  }
  return pages;
}
static const Elem* lyrics(const PageInfo& pg) {
  for (auto& e : pg.elems) if (e.name == "Lyrics") return &e;
  return nullptr;
}
static bool scrolls(const PageInfo& pg) {
  const Elem* e = lyrics(pg);
  if (!e) return false;
  auto sc = subOf(e->wrap, 9);
  return !sc.empty() && firstOf(sc, 1) && firstOf(sc, 1)->var == 1;
}
static double fontSize(const PageInfo& pg) {
  const Elem* e = lyrics(pg);
  return e ? firstOf(subOf(e->attr, 1), 2)->dbl : 0;
}
static bool contains(const std::vector<uint8_t>& b, const std::string& s) {
  return std::string(b.begin(), b.end()).find(s) != std::string::npos;
}
// Lyrics 纯色填充 attr.3 = color{1 r,2 g,3 b}（float）
static bool lyricsColorIs(const PageInfo& pg, double r, double g, double b) {
  const Elem* e = lyrics(pg);
  if (!e) return false;
  auto c = subOf(e->attr, 3);
  auto f1 = firstOf(c, 1), f2 = firstOf(c, 2), f3 = firstOf(c, 3);
  return f1 && f2 && f3 && std::fabs(f1->flt - r) < 1e-6 &&
         std::fabs(f2->flt - g) < 1e-6 && std::fabs(f3->flt - b) < 1e-6;
}
static const Elem* elemNamed(const PageInfo& pg, const std::string& name) {
  for (auto& e : pg.elems) if (e.name == name) return &e;
  return nullptr;
}

int main() {
  Song song; song.title = "测试歌"; song.artist = "歌手";
  Section v; v.name = "主歌";
  v.lines = {Line{"第一行歌词"}, Line{"第二行歌词"}, Line{"第三行歌词"}};
  song.sections = {v};
  PaginateOptions po; po.maxLinesPerPage = 1;
  auto pages = paginate(song, po);  // 歌名 + 3 歌词页
  CHECK(pages.size() == 4 && pages[0].isTitlePage);

  // 1) 歌名歌词不滚（全歌关）+ 添加滚动文本分页：只有新增页滚，
  //    插在第 2 页（第一行歌词页）之后，长文本不缩字号。
  {
    ProOptions opt;
    opt.textScroller.enabled = false;
    opt.textScroller.rate = 0.15;
    ScrollTextPage sp; sp.afterPage = 1;
    sp.text = "温馨提示：请将手机调至静音，聚会结束后请留步参加茶话会，"
              "愿神赐福大家平安喜乐满满当当每一天都蒙恩惠怜悯";
    opt.scrollPages = {sp};
    auto parsed = parsePro(exportPro(song, pages, opt));
    CHECK(parsed.size() == 5);
    CHECK(!scrolls(parsed[0]));  // 歌名不滚
    CHECK(!scrolls(parsed[1]));  // 歌词不滚
    CHECK(scrolls(parsed[2]));   // 新增滚动页滚
    CHECK(!scrolls(parsed[3]) && !scrolls(parsed[4]));
    CHECK(parsed[2].cueName == "滚动文本");
    // 长文本保持基准字号（100），不缩塞框
    CHECK(std::fabs(fontSize(parsed[2]) - 100.0) < 1e-6);
    auto sc = subOf(lyrics(parsed[2])->wrap, 9);
    CHECK(std::fabs(firstOf(sc, 2)->dbl - 0.15) < 1e-9);  // 全歌速度参数
  }
  // 2) 歌末追加 + 自定义标签 + 空文本跳过 + 越界钳歌末
  {
    ProOptions opt;
    opt.scrollPages = {{-1, "结尾提示文字", "提示"},
                       {99, "越界也到歌末", ""},
                       {0, "   ", ""}};
    auto parsed = parsePro(exportPro(song, pages, opt));
    CHECK(parsed.size() == 6);
    CHECK(parsed[4].cueName == "提示" && scrolls(parsed[4]));
    CHECK(parsed[5].cueName == "滚动文本" && scrolls(parsed[5]));
    CHECK(!scrolls(parsed[0]) && !scrolls(parsed[1]));
  }
  // 3) 逐页强制：全歌关时指定第 2、4 页滚，其余不滚
  {
    ProOptions opt; opt.textScroller.enabled = false;
    opt.pageStyles[1].scroll = true;
    opt.pageStyles[3].scroll = true;
    auto parsed = parsePro(exportPro(song, pages, opt));
    CHECK(parsed.size() == 4);
    CHECK(!scrolls(parsed[0]) && scrolls(parsed[1]) &&
          !scrolls(parsed[2]) && scrolls(parsed[3]));
  }
  // 4) 逐页强制不滚：全歌开（歌词+歌名）时指定页不滚；
  //    逐词 reveal 也不覆盖显式不滚
  {
    ProOptions opt; opt.textScroller.enabled = true;
    opt.pageStyles[0].scroll = false;
    opt.pageStyles[2].scroll = false;
    auto parsed = parsePro(exportPro(song, pages, opt));
    CHECK(!scrolls(parsed[0]) && scrolls(parsed[1]) &&
          !scrolls(parsed[2]) && scrolls(parsed[3]));
    opt.textScroller.enabled = false;
    opt.revealMode = "word";
    parsed = parsePro(exportPro(song, pages, opt));
    CHECK(!scrolls(parsed[2]));  // 显式不滚压过 reveal
    CHECK(scrolls(parsed[1]));   // 未设页 reveal 逐词滚（旧行为）
  }
  // 5) 插入后逐页样式重映射：原第 3 页红色不串到插入页/邻页
  {
    ProOptions opt;
    opt.pageStyles[2].color = Rgb{1, 0, 0};
    opt.scrollPages = {{1, "插入的滚动提示", ""}};
    auto bytes = exportPro(song, pages, opt);
    auto parsed = parsePro(bytes);
    CHECK(parsed.size() == 5);
    CHECK(scrolls(parsed[2]) && !scrolls(parsed[3]));
    // 原第 3 页（第二行歌词，插入后为 parsed[3]）红色保留；
    // 插入页与邻页不串红（默认白）
    CHECK(lyricsColorIs(parsed[3], 1, 0, 0));
    CHECK(!lyricsColorIs(parsed[2], 1, 0, 0));
    CHECK(!lyricsColorIs(parsed[1], 1, 0, 0));
    CHECK(!lyricsColorIs(parsed[4], 1, 0, 0));
  }
  // 6) pptx：滚动页静态成页，文本在包内；页数多一页
  {
    PptxOptions opt;
    opt.scrollPages = {{-1, "结尾滚动提示文本", ""}};
    auto with = exportPptx(song, pages, opt);
    auto without = exportPptx(song, pages, PptxOptions{});
    // 真解析 zip 部件：滚动页静态多一页（slide5），文本在该页 XML；
    // 无滚动页版 4 页且无此文本。
    auto slideTexts = [](const std::vector<uint8_t>& pptx) {
      std::vector<ZipReadEntry> entries;
      std::string err;
      std::vector<std::string> slides;
      if (!zipRead(pptx, &entries, &err)) return slides;
      for (auto& e : entries)
        if (e.name.rfind("ppt/slides/slide", 0) == 0 &&
            e.name.find("_rels") == std::string::npos)
          slides.push_back(std::string(e.data.begin(), e.data.end()));
      return slides;
    };
    auto withSlides = slideTexts(with);
    auto withoutSlides = slideTexts(without);
    CHECK(withSlides.size() == 5);
    CHECK(withoutSlides.size() == 4);
    if (withSlides.size() == 5) {
      CHECK(withSlides[4].find("结尾滚动提示文本") != std::string::npos);
      for (size_t i = 0; i < 4; ++i)
        CHECK(withSlides[i].find("结尾滚动提示文本") == std::string::npos);
    }
    for (auto& sl : withoutSlides)
      CHECK(sl.find("结尾滚动提示文本") == std::string::npos);
  }
  // 7) 下一句不指向滚动页：showNextLine 时插入页前一页的下一句
  //    应跳过滚动页取下一歌词行
  {
    ProOptions opt; opt.showNextLine = true;
    opt.scrollPages = {{1, "滚动提示不应成为下一句", ""}};
    auto bytes = exportPro(song, pages, opt);
    // RTF 内文本为 \u 转义，明文查不到；用导入回读查元素名计数：
    auto parsed = parsePro(bytes);
    CHECK(parsed.size() == 5);  // 歌名/第一行/滚动页/第二行/第三行
    // 恰 2 个下一句：第一行页（跳过滚动页指第二行）+ 第二行页（指
    // 第三行）；歌名页/滚动页/末行页无下一句。
    int nextLines = 0;
    for (auto& pg : parsed)
      for (auto& e : pg.elems) if (e.name == "NextLine") ++nextLines;
    CHECK(nextLines == 2);
    CHECK(elemNamed(parsed[0], "NextLine") == nullptr);
    CHECK(elemNamed(parsed[2], "NextLine") == nullptr);
    CHECK(elemNamed(parsed[4], "NextLine") == nullptr);
    const Elem* nl1 = elemNamed(parsed[1], "NextLine");
    const Elem* nl2 = elemNamed(parsed[3], "NextLine");
    CHECK(nl1 != nullptr && nl2 != nullptr);
    if (nl1) {
      // RTF \u 码点：第二行歌词（第31532 二20108），不含滚28378
      CHECK(nl1->rtf.find("\\u31532") != std::string::npos);
      CHECK(nl1->rtf.find("\\u20108") != std::string::npos);
      CHECK(nl1->rtf.find("\\u28378") == std::string::npos);
    }
    if (nl2) {  // 第三行歌词（三19977）
      CHECK(nl2->rtf.find("\\u31532") != std::string::npos);
      CHECK(nl2->rtf.find("\\u19977") != std::string::npos);
    }
  }
  if (failures) std::printf("scroll_pages: %d FAIL\n", failures);
  else std::printf("scroll_pages: all ok\n");
  return failures ? 1 : 0;
}
