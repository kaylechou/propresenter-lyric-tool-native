// 2026-12-31 整合审计 core 回归：P0 文本变换字段、9 中英混排拼音
// 锚点、10 pptx 非法 XML 字符、11 proTheme 渐变、13 控制字符空
// 守卫、14 超长行不可读评估、21 默认字号、22 拼音/英文描边可选、
// 23 分组对齐样件。真解析导出字节断言；真机渲染未验。
#include "lyriccore/extras040.hpp"
#include "lyriccore/layout_const.hpp"
#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pptx_export.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/protheme_export.hpp"
#include "lyriccore/theme.hpp"
#include "lyriccore/txt_export.hpp"
#include "lyriccore/utf8.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <optional>
#include <string>
#include <vector>
using namespace lyriccore;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)
static bool near(double a, double b, double tol = 1e-6) {
  return std::fabs(a - b) <= tol;
}
static bool contains(const std::vector<uint8_t>& b, const std::string& s) {
  return std::string(b.begin(), b.end()).find(s) != std::string::npos;
}

// ---- 最小 protobuf wire 解析 ----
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
  std::string name, rtf;
  double x = 0, y = 0, w = 0, h = 0, fontSize = 0, strokeW = -1;
  int caps = -1;
  bool hasText10 = false;
};
static std::vector<std::vector<Elem>> parseProPages(
    const std::vector<uint8_t>& data) {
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
        auto el = subOf(parseMsg(wrapF.bytes), 1);
        Elem e;
        if (auto n = firstOf(el, 2)) e.name = n->bytes;
        auto bounds = subOf(el, 3);
        auto origin = subOf(bounds, 1), size = subOf(bounds, 2);
        if (auto v = firstOf(origin, 1)) e.x = v->dbl;
        if (auto v = firstOf(origin, 2)) e.y = v->dbl;
        if (auto v = firstOf(size, 1)) e.w = v->dbl;
        if (auto v = firstOf(size, 2)) e.h = v->dbl;
        auto text = subOf(el, 13);
        e.hasText10 = firstOf(text, 10).has_value();
        if (auto v = firstOf(text, 5)) e.rtf = v->bytes;
        auto attr = subOf(text, 3);
        if (auto v = firstOf(attr, 2)) e.caps = (int)v->var;
        if (auto v = firstOf(attr, 11)) e.strokeW = v->dbl;
        auto font = subOf(attr, 1);
        if (auto v = firstOf(font, 2)) e.fontSize = v->dbl;
        elems.push_back(e);
      }
      pages.push_back(elems);
    }
  }
  return pages;
}
static std::vector<Elem> named(const std::vector<Elem>& pg,
                               const std::string& name) {
  std::vector<Elem> o;
  for (auto& e : pg) if (e.name == name) o.push_back(e);
  return o;
}
static Song mkSong(std::initializer_list<std::pair<const char*, const char*>> secs,
                   const char* title = "测试歌") {
  Song song; song.title = title;
  for (auto& [name, line] : secs) {
    Section sec; sec.name = name; sec.lines = {Line{line}};
    song.sections.push_back(sec);
  }
  return song;
}

int main() {
  // ---- 21 默认字号 ----
  CHECK(kBaseZhSizeAt720 == 100);
  CHECK(kTitleZhSingleAt720 >= 115 && kTitleZhSingleAt720 <= 130);
  CHECK(kTitleZhMultiAt720 >= 115 && kTitleZhMultiAt720 <= 130);
  CHECK(near(pinSizeForZh(100), 100 * 34.0 / 84.0));
  CHECK(near(enSizeForZh(100), 50.0));
  {
    Song song = mkSong({{"主歌一", "奇异恩典何等甘甜"}});
    auto pages = paginate(song);
    auto parsed = parseProPages(exportPro(song, pages, ProOptions{}));
    CHECK(parsed.size() == 2);
    CHECK(near(named(parsed[0], "Lyrics")[0].fontSize, 120));  // 歌名单行
    CHECK(near(named(parsed[1], "Lyrics")[0].fontSize, 100));  // 歌词
    song.artist = "歌手";
    pages = paginate(song);
    parsed = parseProPages(exportPro(song, pages, ProOptions{}));
    CHECK(near(named(parsed[0], "Lyrics")[0].fontSize, 115));  // 歌名多行
  }

  // ---- P0 文本变换：字段10 不写，大小写生效 ----
  for (int tf : {1, 2, 3}) {
    Song song = mkSong({{"主歌", tf == 3 ? "hello world 你好"
                                         : "Hello World 你好"}});
    auto pages = paginate(song);
    ProOptions opt; opt.textTransform = tf;
    auto parsed = parseProPages(exportPro(song, pages, opt));
    for (auto& pg : parsed)
      for (auto& e : pg) CHECK(!e.hasText10);
    auto lyric = named(parsed[1], "Lyrics")[0];
    if (tf == 1) {
      CHECK(lyric.caps == 1);
      CHECK(lyric.rtf.find("\\caps") != std::string::npos);
      CHECK(lyric.rtf.find("Hello World") != std::string::npos);
    } else if (tf == 2) {
      CHECK(lyric.caps == 0);
      CHECK(lyric.rtf.find("hello world") != std::string::npos);
      CHECK(lyric.rtf.find("Hello") == std::string::npos);
    } else {
      CHECK(lyric.caps == 0);
      CHECK(lyric.rtf.find("Hello World") != std::string::npos);
    }
  }

  // ---- 9 中英混排拼音锚点 ----
  {
    Song song = mkSong({{"主歌", "Hello 世界你好"}});
    auto pages = paginate(song);
    ProOptions opt; opt.withPinyin = true;
    auto parsed = parseProPages(exportPro(song, pages, opt));
    auto pins = named(parsed[1], "Pinyin");
    CHECK(pins.size() == 4);
    // 总推进宽 (5*0.54+0.32+4)*100=702，居中起点 289；
    // 世中心 = 289+(2.7+0.32)*100+50 = 641（旧口径偏约 2 字宽）
    if (pins.size() == 4) {
      CHECK(near(pins[0].x + pins[0].w / 2, 641, 1e-6));
      CHECK(near(pins[1].x + pins[1].w / 2, 741, 1e-6));
      CHECK(near(pins[3].x + pins[3].w / 2, 941, 1e-6));
    }
    // 极端长混排行：拼音元素不出画布
    std::string longLine;
    for (int i = 0; i < 12; ++i) longLine += "Hallelujah 哈利路亚 ";
    Song s2 = mkSong({{"副歌", longLine.c_str()}});
    auto p2 = paginate(s2);
    auto parsed2 = parseProPages(exportPro(s2, p2, opt));
    for (auto& pg : parsed2)
      for (auto& e : named(pg, "Pinyin"))
        CHECK(e.x >= -1e-6 && e.x + e.w <= 1280 + 1e-6);
    // pptx 同锚点口径：拼音 shape 存在且包非空（几何同 charCellEm）
    PptxOptions xo; xo.withPinyin = true;
    CHECK(!exportPptx(song, pages, xo).empty());
  }

  // ---- 10 非法 XML 字符净化 ----
  {
    std::string bad = "奇异";
    bad += encodeUtf8(0xFFFE); bad += encodeUtf8(0xFFFF);
    bad += "\x01\x02\x7f恩典";
    CHECK(sanitizeUtf8(bad) == "奇异恩典");
    Song song = mkSong({{"主歌", bad.c_str()}});
    auto pages = paginate(song);
    auto pptx = exportPptx(song, pages, PptxOptions{});
    CHECK(!pptx.empty());
    CHECK(!contains(pptx, encodeUtf8(0xFFFE)));
    CHECK(!contains(pptx, encodeUtf8(0xFFFF)));
    CHECK(contains(pptx, "奇异恩典"));
  }

  // ---- 13 控制字符空守卫 ----
  {
    Page pg; pg.sectionName = "主歌"; pg.lines = {"\x01\x02\x1f"};
    Song song; song.title = "空歌";
    CHECK(exportPro(song, {pg}, ProOptions{}).empty());
    CHECK(exportPptx(song, {pg}, PptxOptions{}).empty());
    CHECK(exportTxt({pg}).empty());
    ThemeStyle theme = builtinThemes().front();
    ProThemeEffectiveStyle eff; eff.text = "\x01\x02";
    CHECK(exportProTheme(theme, 1920, 1080, eff).empty());
    theme.name = "\x01\x02";
    CHECK(exportProTheme(theme, 1920, 1080).empty());
  }

  // ---- 14 超长单行不可读 ----
  {
    Page pg; pg.sectionName = "主歌";
    std::string line;
    for (int i = 0; i < 100; ++i) line += "恩";
    pg.lines = {line};
    auto issues = assessTextFit({pg}, 1280, 720, kBaseZhSizeAt720,
                                false, false);
    CHECK(issues.size() == 1);
    if (!issues.empty()) {
      CHECK(issues[0].kind == TextFitIssueKind::Unreadable);
      CHECK(issues[0].zhSizeAt720 < 20);
    }
    Page ok; ok.lines = {"奇异恩典何等甘甜"};
    CHECK(assessTextFit({ok}, 1280, 720, kBaseZhSizeAt720,
                        false, false).empty());
  }

  // ---- 22 拼音/英文描边可选 ----
  {
    Song song = mkSong({{"主歌一", "奇异恩典何等甘甜"}});
    auto pages = paginate(song);
    pages[1].translations = {"Amazing grace"};
    for (bool on : {false, true}) {
      ProOptions opt; opt.withPinyin = true; opt.withEnglish = true;
      opt.auxStrokeOn = on;
      auto parsed = parseProPages(exportPro(song, pages, opt));
      for (auto& e : named(parsed[1], "Pinyin"))
        CHECK(on ? e.strokeW > 0 : e.strokeW == 0);
      for (auto& e : named(parsed[1], "English"))
        CHECK(on ? e.strokeW > 0 : e.strokeW == 0);
      PptxOptions xo; xo.withPinyin = true; xo.withEnglish = true;
      xo.auxStrokeOn = on;
      xo.translations = {{}, {"Amazing grace"}};
      auto pptx = exportPptx(song, pages, xo);
      // 描边色只在写 a:ln 时出现（拼音 402900 / 英文 001F40）
      CHECK(contains(pptx, "402900") == on);
      CHECK(contains(pptx, "001F40") == on);
    }
  }

  // ---- 11 proTheme 渐变 ----
  {
    ThemeStyle theme = builtinThemes().front();
    TextGradient g; g.start = Rgb{1, 0, 0}; g.end = Rgb{0, 0, 1};
    g.angle = 315;
    theme.gradient = g;
    auto bytes = exportProTheme(theme, 1920, 1080);
    CHECK(!bytes.empty());
    // 解 stored zip 取 Theme 条目，真解析 attrs
    std::string all(bytes.begin(), bytes.end());
    std::string doc;
    for (size_t i = 0; i + 30 < all.size();) {
      if (all.compare(i, 4, "PK\x03\x04") != 0) break;
      auto u32 = [&](size_t o) {
        return (uint32_t)(uint8_t)all[o] | ((uint32_t)(uint8_t)all[o+1] << 8) |
               ((uint32_t)(uint8_t)all[o+2] << 16) |
               ((uint32_t)(uint8_t)all[o+3] << 24);
      };
      auto u16 = [&](size_t o) {
        return (uint16_t)((uint8_t)all[o] | ((uint8_t)all[o+1] << 8));
      };
      uint32_t csize = u32(i + 18);
      uint16_t nlen = u16(i + 26), elen = u16(i + 28);
      std::string name = all.substr(i + 30, nlen);
      std::string data = all.substr(i + 30 + nlen + elen, csize);
      if (name.size() > 6 && name.substr(name.size() - 6) == "/Theme")
        doc = data;
      i += 30 + nlen + elen + csize;
    }
    CHECK(!doc.empty());
    int gradSlides = 0;
    for (auto& slideF : fieldsOf(parseMsg(doc), 3)) {
      auto slide = parseMsg(slideF.bytes);
      auto nameF = firstOf(slide, 2);
      if (!nameF || (nameF->bytes != "Fullscreen Lyrics" &&
                     nameF->bytes != "Lower Third Lyrics"))
        continue;
      auto base = subOf(slide, 1);
      auto wrap = subOf(base, 1);
      auto el = subOf(wrap, 1);
      auto attr = subOf(subOf(el, 13), 3);
      CHECK(firstOf(attr, 14).has_value());   // 元素级渐变
      CHECK(!firstOf(attr, 3).has_value());   // fill oneof 不写纯色
      bool customGrad = false;
      for (auto& c : fieldsOf(attr, 13))
        if (firstOf(parseMsg(c.bytes), 5)) customGrad = true;
      CHECK(customGrad);                       // 逐段渐变
      ++gradSlides;
    }
    CHECK(gradSlides == 2);
    // 生效层显式纯色覆盖渐变
    ProThemeEffectiveStyle eff; eff.color = Rgb{0, 1, 0};
    CHECK(!exportProTheme(theme, 1920, 1080, eff).empty());
  }

  // ---- 23 分组对齐 ----
  {
    Song song = mkSong({{"主歌一", "第一行"}, {"主歌二", "第二行"},
                        {"主歌三", "第三行"}, {"副歌", "副歌行"},
                        {"桥段", "桥段行"}, {"我的段落", "自定义行"}});
    PaginateOptions po; po.maxLinesPerPage = 1;
    auto pages = paginate(song, po);
    ProOptions opt;
    opt.labelColors["主歌一"] = Rgb{1, 0, 0};   // 用户色优先
    opt.labelHotKeys["副歌"] = "V";             // 用户快捷键优先
    auto bytes = exportPro(song, pages, opt);
    auto pres = parseMsg(std::string(bytes.begin(), bytes.end()));
    struct G { std::string appId; bool hasColor = false; int hot = 0; };
    std::map<std::string, G> groups;
    for (auto& cgF : fieldsOf(pres, 12)) {
      auto g = subOf(parseMsg(cgF.bytes), 1);
      std::string name = firstOf(g, 2)->bytes;
      G info;
      info.hasColor = firstOf(g, 3).has_value();
      if (auto hk = firstOf(g, 4))
        info.hot = (int)firstOf(parseMsg(hk->bytes), 1)->var;
      if (auto id = firstOf(g, 5))
        info.appId = firstOf(parseMsg(id->bytes), 1)->bytes;
      CHECK(firstOf(g, 6) && firstOf(g, 6)->bytes == name);
      groups[name] = info;
    }
    CHECK(groups.count("主歌1") && groups.count("主歌2") &&
          groups.count("主歌3") && groups.count("副歌") &&
          groups.count("歌名"));
    CHECK(groups["主歌1"].appId == "5ada53c4-9740-4af8-b530-463f4f530474");
    CHECK(groups["主歌2"].appId == "4648c021-6b48-4106-9749-7f67429491ec");
    CHECK(groups["主歌3"].appId == "37d4ad01-5d36-4282-8b06-e4506dcf4d56");
    CHECK(groups["副歌"].appId == "4fe45212-25cf-4c21-a66d-4703bf88037a");
    CHECK(groups["歌名"].appId == "d80c5c5e-e699-43b8-88f2-4a4902634077");
    CHECK(!groups["歌名"].hasColor && groups["歌名"].hot == 0);
    CHECK(groups["主歌1"].hot == 1);            // A
    CHECK(groups["副歌"].hot == 22);            // 用户 V 优先于样件 C
    CHECK(groups.count("桥段") && groups["桥段"].appId.empty());
    CHECK(groups.count("我的段落") && groups["我的段落"].appId.empty());
    // 导入侧：主歌1 归一为内部主歌一，同一类不重复
    auto imp = parseProImport(bytes);
    CHECK(imp.ok);
    CHECK(imp.hotKeys.count("主歌一") && !imp.hotKeys.count("主歌1"));
    auto a = classifySectionLabel("主歌1");
    auto b = classifySectionLabel("主歌一");
    CHECK(a.found && b.found && a.classId == b.classId &&
          a.number == b.number);
  }

  if (failures == 0) std::printf("ALL AUDIT1231 CORE TESTS PASSED\n");
  else std::printf("%d FAILURES\n", failures);
  return failures ? 1 : 0;
}
