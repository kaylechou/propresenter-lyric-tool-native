// 拼音成组联动测试（任务A）：逐字锚点/拼音字号/层间隙随中文字号
// 等比（84/100/150 三档比例恒定）、文本 scale_behavior=1、拼音框高
// >=1.32 倍/英文 >=1.38 倍、多语整块（拼音+中文+译文）不溢出
// 不裁不重叠、长行/多行突破常规下限仍整块入画布。
// 真机 ProPresenter 渲染未验（本测试只验导出几何与 wire 字段）。
#include "lyriccore/layout_const.hpp"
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
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)
using namespace lyriccore;
static bool near(double a, double b, double tol = 1e-6) {
  return std::fabs(a - b) <= tol;
}

// ---- 最小 protobuf wire 解析（只读断言，同 test_title_style 口径）----
struct Field { int num = 0, wire = 0; uint64_t var = 0; double dbl = 0; std::string bytes; };
static std::vector<Field> parseMsg(const std::string& data) {
  std::vector<Field> out; size_t i = 0;
  auto varint = [&]() {
    uint64_t v = 0; int shift = 0;
    while (i < data.size()) {
      uint8_t b = (uint8_t)data[i++];
      v |= uint64_t(b & 0x7F) << shift;
      if (!(b & 0x80)) break;
      shift += 7;
    }
    return v;
  };
  while (i < data.size()) {
    uint64_t tag = varint();
    Field f; f.num = (int)(tag >> 3); f.wire = (int)(tag & 7);
    if (f.wire == 0) f.var = varint();
    else if (f.wire == 1) { std::memcpy(&f.dbl, data.data() + i, 8); i += 8; }
    else if (f.wire == 5) { i += 4; }
    else if (f.wire == 2) {
      uint64_t len = varint();
      f.bytes = data.substr(i, (size_t)len); i += (size_t)len;
    } else break;
    out.push_back(f);
  }
  return out;
}
static std::vector<Field> fieldsOf(const std::vector<Field>& m, int num) {
  std::vector<Field> o;
  for (auto& f : m) if (f.num == num) o.push_back(f);
  return o;
}
static std::optional<Field> firstOf(const std::vector<Field>& m, int num) {
  for (auto& f : m) if (f.num == num) return f;
  return std::nullopt;
}
static std::vector<Field> subOf(const std::vector<Field>& m, int num) {
  auto f = firstOf(m, num);
  return f ? parseMsg(f->bytes) : std::vector<Field>{};
}
struct Elem {
  std::string name;
  double x = 0, y = 0, w = 0, h = 0, fontSize = 0;
  int scaleBehavior = -1;
};
static std::vector<std::vector<Elem>> parsePro(const std::vector<uint8_t>& data) {
  std::vector<std::vector<Elem>> pages;
  auto pres = parseMsg(std::string(data.begin(), data.end()));
  for (auto& cueF : fieldsOf(pres, 13)) {
    auto cue = parseMsg(cueF.bytes);
    for (auto& actF : fieldsOf(cue, 10)) {
      auto act = parseMsg(actF.bytes);
      auto type = firstOf(act, 9);
      if (!type || type->var != 11) continue;
      auto slide = subOf(subOf(subOf(act, 23), 2), 1);
      std::vector<Elem> elems;
      for (auto& wrapF : fieldsOf(slide, 1)) {
        auto wrap = parseMsg(wrapF.bytes);
        auto el = subOf(wrap, 1);
        Elem e;
        if (auto n = firstOf(el, 2)) e.name = n->bytes;
        auto bounds = subOf(el, 3);
        auto origin = subOf(bounds, 1), size = subOf(bounds, 2);
        if (auto v = firstOf(origin, 1)) e.x = v->dbl;
        if (auto v = firstOf(origin, 2)) e.y = v->dbl;
        if (auto v = firstOf(size, 1)) e.w = v->dbl;
        if (auto v = firstOf(size, 2)) e.h = v->dbl;
        auto text = subOf(el, 13);
        if (auto v = firstOf(text, 7)) e.scaleBehavior = (int)v->var;
        auto font = subOf(subOf(text, 3), 1);
        if (auto v = firstOf(font, 2)) e.fontSize = v->dbl;
        elems.push_back(e);
      }
      pages.push_back(elems);
    }
  }
  return pages;
}
static std::vector<Elem> elemsNamed(const std::vector<Elem>& pg,
                                    const std::string& name) {
  std::vector<Elem> o;
  for (auto& e : pg) if (e.name == name) o.push_back(e);
  return o;
}
static bool inCanvas(const Elem& e, double W = 1280, double H = 720) {
  return e.x >= -1e-6 && e.y >= -1e-6 && e.x + e.w <= W + 1e-6 &&
         e.y + e.h <= H + 1e-6;
}

int main() {
  // ---- fitBlock 三档字号：比例恒定、整块入画布 ----
  for (double zhBase : {84.0, 100.0, 150.0}) {
    auto m = fitBlock(720, 1, zhBase, true, true);
    CHECK(near(m.zhSize, zhBase));
    CHECK(near(m.pinSize / m.zhSize, 34.0 / 84.0, 1e-9));
    CHECK(near(m.enSize / m.zhSize, 42.0 / 84.0, 1e-9));
    CHECK(near(m.gapAfterPinyin / m.zhSize, 2.0 / 84.0, 1e-9));
    CHECK(near(m.gapAfterLyrics / m.zhSize, 4.0 / 84.0, 1e-9));
    CHECK(near(m.lineGap / m.zhSize, 26.0 / 84.0, 1e-9));
    CHECK(near(m.zhBoxHeight, m.zhSize * kZhBoxRatio, 1e-9));
    // 整块高 = 拼音框(1.32)+间隙+中文框+间隙+英文框(1.38)，层层紧贴
    CHECK(near(m.blockHeight,
               m.pinSize * kPinBoxRatio + m.gapAfterPinyin + m.zhBoxHeight +
                   m.gapAfterLyrics + m.enSize * kEnBoxRatio, 1e-9));
    CHECK(m.fitsCanvas && m.totalHeight <= 720 * 0.92);
    CHECK((720 - m.totalHeight) / 2 >= 0);
  }
  // 150 两行放不下自动 shrink，比例仍恒定、整块入画布
  {
    auto m = fitBlock(720, 2, 150, true, true);
    CHECK(m.zhSize < 150 && m.fitsCanvas && m.totalHeight <= 720 * 0.92);
    CHECK(near(m.pinSize / m.zhSize, 34.0 / 84.0, 1e-9));
    CHECK(near(m.gapAfterPinyin / m.zhSize, 2.0 / 84.0, 1e-9));
    CHECK(near(m.lineGap / m.zhSize, 26.0 / 84.0, 1e-9));
  }
  // 多行突破常规下限仍入画布（此前 zh 停在 26、整块溢出）
  {
    auto m = fitBlock(720, 10, 150, true, true);
    CHECK(m.fitsCanvas && m.totalHeight <= 720 * 0.92);
    CHECK(m.zhSize < 26);
    CHECK(near(m.pinSize / m.zhSize, 34.0 / 84.0, 1e-9));
  }

  // ---- .pro 三档字号：锚点/间隙/框高/scale_behavior ----
  Song song;
  song.title = "祢使一切都更新";
  song.artist = "约书亚乐团";
  song.titleTranslation = "You Make All Things New";
  Page title; title.isTitlePage = true;
  title.lines = {song.title, song.artist};
  title.translations = {song.titleTranslation, ""};
  Page lyric; lyric.sectionName = "副歌";
  lyric.lines = {"祢使一切都更新"};
  lyric.translations = {"You make all things new"};
  for (double base : {84.0, 100.0, 150.0}) {
    ProOptions opt;
    opt.withPinyin = true; opt.withEnglish = true;
    opt.baseZhSizeAt720 = base;
    auto pages = parsePro(exportPro(song, {title, lyric}, opt));
    CHECK(pages.size() == 2);
    if (pages.size() != 2) continue;
    // 全部文本元素 scale_behavior=1（展开以适应文本）
    for (auto& pg : pages)
      for (auto& e : pg)
        if (e.name == "Pinyin" || e.name == "Lyrics" || e.name == "English")
          CHECK(e.scaleBehavior == 1);
    // 歌名页：拼音/英文随歌名字号等比（此前恒 36/48 不联动）
    {
      auto pins = elemsNamed(pages[0], "Pinyin");
      auto zhs = elemsNamed(pages[0], "Lyrics");
      auto ens = elemsNamed(pages[0], "English");
      CHECK(!pins.empty() && zhs.size() == 2 && ens.size() == 1);
      if (!pins.empty() && zhs.size() == 2 && ens.size() == 1) {
        // 歌名两行 zh=115*base/100、pin=36*base/84、en=48*base/84
        // （2026-12-31 基准；150 档整块 shrink，比例不变）
        CHECK(near(pins[0].fontSize / zhs[0].fontSize,
                   (36.0 / 84.0) / (115.0 / 100.0), 1e-6));
        CHECK(near(ens[0].fontSize / zhs[0].fontSize,
                   (48.0 / 84.0) / (115.0 / 100.0), 1e-6));
        CHECK(pins[0].h >= pins[0].fontSize * kPinBoxRatio - 1e-6);
        CHECK(ens[0].h >= ens[0].fontSize * kEnBoxRatio - 1e-6);
      }
      for (auto& e : pages[0]) CHECK(inCanvas(e));
    }
    // 歌词页单行：zhActual=base，逐字锚点等比
    {
      auto pins = elemsNamed(pages[1], "Pinyin");
      auto zhs = elemsNamed(pages[1], "Lyrics");
      auto ens = elemsNamed(pages[1], "English");
      CHECK(pins.size() == 7 && zhs.size() == 1 && ens.size() == 1);
      if (pins.size() == 7 && zhs.size() == 1 && ens.size() == 1) {
        const double zh = base;
        CHECK(near(zhs[0].fontSize, zh));
        CHECK(near(pins[0].fontSize, pinSizeForZh(zh), 1e-6));
        CHECK(near(ens[0].fontSize, enSizeForZh(zh), 1e-6));
        // 锚点：相邻拼音中心距 = zh；首字中心相对画布中心等比
        for (size_t i = 1; i < pins.size(); ++i)
          CHECK(near((pins[i].x + pins[i].w / 2) -
                         (pins[i - 1].x + pins[i - 1].w / 2), zh, 1e-6));
        CHECK(near((pins[0].x + pins[0].w / 2 - 640) / zh, -3.0, 1e-6));
        // 拼音框宽 = cell + 2*pad（pad=zh*8/84），框高 = pin*1.32
        CHECK(near(pins[0].w, zh + 2 * zh * 8.0 / 84.0, 1e-6));
        CHECK(near(pins[0].h, pins[0].fontSize * kPinBoxRatio, 1e-6));
        // 层间紧贴不重叠：拼音底->中文顶 = zh*2/84，中文底->英文顶 = zh*4/84
        CHECK(near(zhs[0].y - (pins[0].y + pins[0].h),
                   gapAfterPinyinForZh(zh), 1e-6));
        CHECK(near(ens[0].y - (zhs[0].y + zhs[0].h),
                   gapAfterLyricsForZh(zh), 1e-6));
        CHECK(near(ens[0].h, ens[0].fontSize * kEnBoxRatio, 1e-6));
      }
      for (auto& e : pages[1]) CHECK(inCanvas(e));
    }
  }
  // .pro 长行（60 字）：突破 26 下限，锚点与文本全入画布
  {
    Page longPage; longPage.sectionName = "主歌";
    std::string line;
    for (int i = 0; i < 60; ++i) line += "祢";
    longPage.lines = {line};
    longPage.translations = {"You make all things new"};
    ProOptions opt; opt.withPinyin = true; opt.withEnglish = true;
    auto pages = parsePro(exportPro(song, {longPage}, opt));
    CHECK(pages.size() == 1);
    if (pages.size() == 1) {
      auto pins = elemsNamed(pages[0], "Pinyin");
      auto zhs = elemsNamed(pages[0], "Lyrics");
      CHECK(pins.size() == 60 && zhs.size() == 1);
      if (zhs.size() == 1) CHECK(zhs[0].fontSize < 26);
      for (auto& e : pages[0]) CHECK(inCanvas(e));
    }
  }
  // .pro 多行（10 行）：整块入画布不溢出
  {
    Page many; many.sectionName = "主歌";
    for (int i = 0; i < 10; ++i) {
      many.lines.push_back("祢使一切都更新");
      many.translations.push_back("You make all things new");
    }
    ProOptions opt; opt.withPinyin = true; opt.withEnglish = true;
    opt.baseZhSizeAt720 = 150;
    auto pages = parsePro(exportPro(song, {many}, opt));
    CHECK(pages.size() == 1);
    if (pages.size() == 1)
      for (auto& e : pages[0]) CHECK(inCanvas(e));
  }

  // ---- .pptx 三档字号：锚点/间隙/框高（EMU，9525/画布单位）----
  auto pptxShapes = [](const std::vector<uint8_t>& data,
                       const std::string& name) {
    std::string xml(data.begin(), data.end());
    std::vector<Elem> out;
    const std::string needle = "name=\"" + name + "\"";
    for (size_t p = xml.find(needle); p != std::string::npos;
         p = xml.find(needle, p + needle.size())) {
      auto numAfter = [&](const std::string& key, size_t from) {
        size_t q = xml.find(key, from);
        return q == std::string::npos ? 0.0
                                      : std::stod(xml.substr(q + key.size()));
      };
      Elem e; e.name = name;
      // 以 a:off/a:ext 为锚（裸 x=" 会误匹配 txBox="1"）
      e.x = numAfter("<a:off x=\"", p); e.y = numAfter(" y=\"", p);
      e.w = numAfter("<a:ext cx=\"", p); e.h = numAfter(" cy=\"", p);
      out.push_back(e);
    }
    return out;
  };
  const double emu = 12192000.0 / 1280.0;  // 9525
  for (double base : {84.0, 100.0, 150.0}) {
    PptxOptions opt; opt.withPinyin = true; opt.withEnglish = true;
    opt.baseZhSizeAt720 = base;
    opt.translations = {{"You make all things new"}};
    auto data = exportPptx(song, {lyric}, opt);
    auto pins = pptxShapes(data, "Pinyin");
    auto zhs = pptxShapes(data, "Lyrics");
    auto ens = pptxShapes(data, "English");
    CHECK(pins.size() == 7 && zhs.size() == 1 && ens.size() == 1);
    if (pins.size() == 7 && zhs.size() == 1 && ens.size() == 1) {
      const double zh = base;
      for (size_t i = 1; i < pins.size(); ++i)
        CHECK(near(((pins[i].x + pins[i].w / 2) -
                    (pins[i - 1].x + pins[i - 1].w / 2)) / emu, zh, 0.01));
      // 拼音框宽 = cell - 2*inset（inset=zh*3/84），框高 >=1.32*pin
      CHECK(near(pins[0].w / emu, zh - 2 * zh * 3.0 / 84.0, 0.01));
      CHECK(pins[0].h / emu >= pinSizeForZh(zh) * kPinBoxRatio - 0.01);
      CHECK(ens[0].h / emu >= enSizeForZh(zh) * kEnBoxRatio - 0.01);
      // 层间间隙随 zh 等比
      CHECK(near((zhs[0].y - (pins[0].y + pins[0].h)) / emu,
                 gapAfterPinyinForZh(zh), 0.01));
      CHECK(near((ens[0].y - (zhs[0].y + zhs[0].h)) / emu,
                 gapAfterLyricsForZh(zh), 0.01));
    }
  }
  // .pptx 长行+多行：全部 shape 入幻灯片
  {
    Page many; many.sectionName = "主歌";
    std::string line;
    for (int i = 0; i < 60; ++i) line += "祢";
    for (int i = 0; i < 10; ++i) many.lines.push_back(line);
    PptxOptions opt; opt.withPinyin = true; opt.withEnglish = true;
    opt.baseZhSizeAt720 = 150;
    opt.translations.assign(1, std::vector<std::string>(
        10, "You make all things new"));
    auto data = exportPptx(song, {many}, opt);
    for (const char* name : {"Pinyin", "Lyrics", "English"}) {
      auto shapes = pptxShapes(data, name);
      CHECK(!shapes.empty());
      for (auto& e : shapes) {
        CHECK(e.x >= -1 && e.y >= -1);
        CHECK(e.x + e.w <= 12192000 + 1);
        CHECK(e.y + e.h <= 6858000 + 1);  // 1280x720 -> 13.333x7.5 inch
      }
    }
  }

  if (failures) std::printf("%d failures\n", failures);
  else std::printf("pinyin linkage tests passed\n");
  return failures ? 1 : 0;
}
