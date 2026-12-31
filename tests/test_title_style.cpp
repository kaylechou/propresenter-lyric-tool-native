// 歌名页样式同步测试（2026-12-16 用户规则）：歌名页全部样式属性
// （字体/填充渐变双处/描边色宽/阴影开关参数/滚动/转场）与歌词页/主题
// 统一同步；跟随/不跟随只改装饰几何基准、不影响样式；描边宽随字号等比；
// 滚动仅启用时写 text_scroller；歌名单独覆盖入口逐项生效、歌词不受影响。
// 用法：test_title_style [sample.pro 输出路径]（供 tools/verify_pro.py
// --expect-full 回验：转场+媒体+四角+拼音+英文+渐变+滚动+阴影）
#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/theme.hpp"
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
static bool near(double a, double b, double tol = 1e-9) {
  return std::fabs(a - b) < tol;
}

// ---- 最小 protobuf wire 解析（只读断言用）--------------------------------
struct Field {
  int num = 0, wire = 0;
  uint64_t var = 0;
  double dbl = 0;
  float flt = 0;
  std::string bytes;
};
static std::vector<Field> parseMsg(const std::string& data) {
  std::vector<Field> out;
  size_t i = 0;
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
    else if (f.wire == 5) { std::memcpy(&f.flt, data.data() + i, 4); i += 4; }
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
static std::string strOf(const std::vector<Field>& m, int num) {
  auto f = firstOf(m, num);
  return f ? f->bytes : std::string{};
}

struct Elem {
  std::string name;
  int info = 0;
  std::vector<Field> wrap, el, text, attr;
};
struct PageInfo {
  std::vector<Elem> elems;
  bool hasTransition = false;
  std::vector<Field> transition;
};
static std::vector<PageInfo> parsePro(const std::vector<uint8_t>& data) {
  std::vector<PageInfo> pages;
  auto pres = parseMsg(std::string(data.begin(), data.end()));
  for (auto& cueF : fieldsOf(pres, 13)) {
    auto cue = parseMsg(cueF.bytes);
    for (auto& actF : fieldsOf(cue, 10)) {
      auto act = parseMsg(actF.bytes);
      auto type = firstOf(act, 9);
      if (!type || type->var != 11) continue;  // slide action
      auto presSlide = subOf(subOf(act, 23), 2);
      PageInfo pg;
      if (auto tr = firstOf(presSlide, 5)) {
        pg.hasTransition = true;
        pg.transition = parseMsg(tr->bytes);
      }
      auto slide = subOf(presSlide, 1);
      for (auto& wrapF : fieldsOf(slide, 1)) {
        Elem e;
        e.wrap = parseMsg(wrapF.bytes);
        e.info = (int)firstOf(e.wrap, 4)->var;
        e.el = subOf(e.wrap, 1);
        e.name = strOf(e.el, 2);
        e.text = subOf(e.el, 13);
        e.attr = subOf(e.text, 3);
        pg.elems.push_back(e);
      }
      pages.push_back(pg);
    }
  }
  return pages;
}
static const Elem* findElem(const PageInfo& pg, const std::string& name) {
  for (auto& e : pg.elems) if (e.name == name) return &e;
  return nullptr;
}
// Color {1 red,2 green,3 blue,4 alpha} float
static bool colorNear(const std::vector<Field>& color, double r, double g,
                      double b) {
  auto ch = [&](int n) {
    auto f = firstOf(color, n);
    return f ? (double)f->flt : 0.0;
  };
  return near(ch(1), r, 1e-6) && near(ch(2), g, 1e-6) && near(ch(3), b, 1e-6);
}
// GradientFill 断言：angle、两色 stops、position 不写；返回 gradient 字节
static std::string checkGradient(const std::vector<Field>& fill,
                                 double angle) {
  auto gradient = subOf(fill, 1);
  CHECK(!firstOf(fill, 2));               // stretch 不写
  CHECK(!firstOf(gradient, 1));           // type 不写（默认 LINEAR）
  CHECK(!firstOf(gradient, 3));           // length 不写
  auto ang = firstOf(gradient, 2);
  CHECK(ang && near(ang->dbl, angle));
  auto stops = fieldsOf(gradient, 4);
  CHECK(stops.size() == 2);
  for (auto& stF : stops) {
    auto st = parseMsg(stF.bytes);
    CHECK(firstOf(st, 1).has_value());    // color
    CHECK(!firstOf(st, 2));               // position 不写（铁律）
    CHECK(!firstOf(st, 3));               // blend_point 不写
  }
  if (stops.size() == 2) {
    CHECK(colorNear(subOf(parseMsg(stops[0].bytes), 1), 0, 0.39215687, 0));
    CHECK(colorNear(subOf(parseMsg(stops[1].bytes), 1), 0, 0.98039216,
                    0.6039216));
  }
  auto g = firstOf(fill, 1);
  return g ? g->bytes : std::string{};
}
// 主文本样式快照（歌名/歌词/两档互比；字号与描边宽单独按比例断言）
struct Snapshot {
  std::string fontName, fontFamily, face, gradientBytes;
  bool bold = false, hasSolid = false, hasGradient = false;
  int align = -1;
  double lineHeight = 0, fontSize = 0, strokeW = 0;
  std::vector<Field> strokeColor;
};
static Snapshot snapshot(const Elem& e) {
  Snapshot sn;
  auto font = subOf(e.attr, 1);
  sn.fontName = strOf(font, 1);
  sn.fontFamily = strOf(font, 9);
  sn.face = strOf(font, 10);
  sn.bold = firstOf(font, 8) && firstOf(font, 8)->var != 0;
  sn.fontSize = firstOf(font, 2)->dbl;
  sn.hasSolid = firstOf(e.attr, 3).has_value();
  if (auto gf = firstOf(e.attr, 14)) {
    sn.hasGradient = true;
    sn.gradientBytes = checkGradient(parseMsg(gf->bytes), 315);
  }
  sn.strokeW = firstOf(e.attr, 11)->dbl;
  sn.strokeColor = subOf(e.attr, 12);
  auto para = subOf(e.attr, 6);
  sn.align = (int)firstOf(para, 1)->var;
  sn.lineHeight = firstOf(para, 5)->dbl;
  // 逐段级渐变：custom_attributes 里恰一条 field5，与元素级字节一致
  int gradCustom = 0;
  for (auto& caF : fieldsOf(e.attr, 13)) {
    auto ca = parseMsg(caF.bytes);
    if (auto gf = firstOf(ca, 5)) {
      ++gradCustom;
      CHECK(checkGradient(parseMsg(gf->bytes), 315) == sn.gradientBytes);
      auto range = subOf(ca, 1);
      CHECK(firstOf(range, 1)->var == 0 && firstOf(range, 2)->var > 0);
    }
  }
  CHECK(gradCustom == (sn.hasGradient ? 1 : 0));
  return sn;
}
static void checkSameStyle(const Snapshot& a, const Snapshot& b) {
  CHECK(a.fontName == b.fontName && a.fontFamily == b.fontFamily);
  CHECK(a.face == b.face && a.bold == b.bold);
  CHECK(a.hasSolid == b.hasSolid && a.hasGradient == b.hasGradient);
  CHECK(a.gradientBytes == b.gradientBytes);
  CHECK(a.align == b.align && near(a.lineHeight, b.lineHeight));
  CHECK(colorNear(a.strokeColor, 0, 0, 0) ==
        colorNear(b.strokeColor, 0, 0, 0));
  // 描边宽随字号等比：strokeW/fontSize 两页一致
  CHECK(near(a.strokeW / a.fontSize, b.strokeW / b.fontSize, 1e-9));
}
// 阴影断言：on 时 Text.shadow enable=true 且参数齐、元素 shadow 无 enable；
// off 时 Text.shadow{enable=false}、无元素 shadow。返回参数串供互比。
static std::string checkShadow(const Elem& e, bool on) {
  auto textShadow = subOf(e.text, 4);
  auto enable = firstOf(textShadow, 7);
  if (!on) {
    CHECK(enable && enable->var == 0);
    CHECK(!firstOf(e.el, 11));
    return "off";
  }
  CHECK(enable && enable->var == 1);      // 开必须显式 enable=true（样件）
  auto elemShadow = subOf(e.el, 11);
  CHECK(!elemShadow.empty() && !firstOf(elemShadow, 7));  // 元素级不写
  for (int n : {2, 3, 4, 6}) {            // angle/offset/radius/opacity
    auto t = firstOf(textShadow, n), g = firstOf(elemShadow, n);
    CHECK(t && g && near(t->dbl, g->dbl));
  }
  CHECK(colorNear(subOf(textShadow, 5), 0x45 / 255.0, 0x45 / 255.0,
                  0x45 / 255.0));
  char buf[128];
  std::snprintf(buf, sizeof(buf), "%.17g/%.17g/%.17g/%.17g",
                firstOf(textShadow, 2)->dbl, firstOf(textShadow, 3)->dbl,
                firstOf(textShadow, 4)->dbl, firstOf(textShadow, 6)->dbl);
  return buf;
}
static double decoArm(const PageInfo& pg) {  // Upper Line 未旋转 bounds 高=长
  const Elem* e = findElem(pg, "Upper Line");
  if (!e) return 0;
  return firstOf(subOf(subOf(e->el, 3), 2), 2)->dbl;
}
static std::vector<std::string> fixedUuids() {
  std::vector<std::string> u;
  for (int i = 0; i < 2000; ++i) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "00000000-0000-4000-8000-%012d", i);
    u.emplace_back(buf);
  }
  return u;
}

int main(int argc, char** argv) {
  Song song;
  song.title = "圣灵";  // 歌名短；最长行在歌词（几何两档差异明显）
  song.titleTranslation = "Holy Spirit";
  song.sections = {{"主歌",
                    {{"这是整首歌最长行啊", "This is the longest line"},
                     {"短行", "Short"}}}};
  auto pages = paginate(song);
  CHECK(pages.size() == 2 && pages[0].isTitlePage);

  // 主题（npcc：右对齐/行距1.2/描边/阴影）+ 主题渐变（照如鹿两色）
  ThemeStyle theme = *themeById("npcc");
  theme.gradient = TextGradient{{0, 0.39215687, 0},
                                {0, 0.98039216, 0.6039216}, 315};
  ProOptions opt;
  applyTheme(theme, opt);
  CHECK(opt.gradient && near(opt.gradient->angle, 315));
  CHECK(opt.shadow.has_value());
  // 无渐变主题清残留（样式同步不串主题）
  ProOptions cleared = opt;
  applyTheme(*themeById("npcc"), cleared);
  CHECK(!cleared.gradient);

  opt.decoration = DecorationKind::HorizontalLines;
  opt.withPinyin = true;
  opt.withEnglish = true;
  opt.transition = TransitionKind::FlyIn;
  opt.transitionDuration = 1.25;
  opt.textScroller.enabled = true;
  opt.textScroller.rate = 0.15;
  opt.textScroller.direction = ScrollDirection::Right;
  opt.textScroller.repeat = false;
  opt.textScroller.repeatDistance = 0.078125;
  opt.textScroller.fadeLeft = 0.0872;
  opt.textScroller.fadeRight = 0.0872;
  opt.textScroller.startsOffScreen = true;

  Snapshot titleSnap[2], lyricSnap[2];
  double titleArm[2], lyricArm[2];
  for (int mode = 0; mode < 2; ++mode) {  // 0=跟随 1=不跟随
    ProOptions o = opt;
    o.titleFollowsSongRule = (mode == 0);
    auto parsed = parsePro(exportPro(song, pages, o, fixedUuids()));
    CHECK(parsed.size() == 2);
    const Elem* title = findElem(parsed[0], "Lyrics");
    const Elem* lyric = findElem(parsed[1], "Lyrics");
    CHECK(title && lyric);
    titleSnap[mode] = snapshot(*title);
    lyricSnap[mode] = snapshot(*lyric);
    // 歌名 vs 歌词：字体/渐变双处/描边/对齐行距全一致（字号按设计不同）
    checkSameStyle(titleSnap[mode], lyricSnap[mode]);
    CHECK(titleSnap[mode].fontName == "ProximaNova");
    CHECK(titleSnap[mode].hasGradient && !titleSnap[mode].hasSolid);
    CHECK(near(titleSnap[mode].fontSize, 120) &&
          near(lyricSnap[mode].fontSize, 100));
    // 描边宽等比于字号：strokeWidthAt720=100/35，宽=该值*字号/100
    CHECK(near(titleSnap[mode].strokeW, (100.0 / 35) * 120 / 100, 1e-9));
    CHECK(near(lyricSnap[mode].strokeW, (100.0 / 35) * 100 / 100, 1e-9));
    // 阴影开关+参数两页一致
    CHECK(checkShadow(*title, true) == checkShadow(*lyric, true));
    // 转场只挂歌名页、两档一致；歌词页无
    CHECK(parsed[0].hasTransition && !parsed[1].hasTransition);
    auto tr = parsed[0].transition;
    CHECK(near(firstOf(tr, 1)->dbl, 1.25));
    CHECK(strOf(subOf(tr, 3), 3) == "Fly In");
    // 滚动启用：歌名+歌词主文本写全字段；拼音/英文/装饰不写
    for (const Elem* e : {title, lyric}) {
      auto sc = subOf(e->wrap, 9);
      CHECK(!sc.empty());
      CHECK(firstOf(sc, 1)->var == 1);                    // should_scroll
      CHECK(near(firstOf(sc, 2)->dbl, 0.15));             // rate
      CHECK(firstOf(sc, 3) && firstOf(sc, 3)->var == 0);  // repeat=false 显式
      CHECK(near(firstOf(sc, 4)->dbl, 0.078125));         // repeat_distance
      CHECK(firstOf(sc, 5)->var == 1);                    // direction=Right
      CHECK(firstOf(sc, 6)->var == 1);                    // starts_off_screen
      CHECK(near(firstOf(sc, 7)->dbl, 0.0872));           // fade_left
      CHECK(near(firstOf(sc, 8)->dbl, 0.0872));           // fade_right
    }
    for (auto& pg : parsed)
      for (auto& e : pg.elems) {
        if (e.name != "Lyrics") CHECK(!firstOf(e.wrap, 9));
        if (e.info == 3)  // 展开以适应文本恒生效（两档）
          CHECK(firstOf(e.text, 7)->var == 1);
      }
    titleArm[mode] = decoArm(parsed[0]);
    lyricArm[mode] = decoArm(parsed[1]);
  }
  // 两档几何差异（歌名装饰长随最长行 vs 自身）不影响样式同步
  CHECK(titleArm[0] > titleArm[1] + 200);
  CHECK(near(lyricArm[0], lyricArm[1]));  // 歌词页两档几何不变
  checkSameStyle(titleSnap[0], titleSnap[1]);
  checkSameStyle(lyricSnap[0], lyricSnap[1]);
  CHECK(near(titleSnap[0].strokeW, titleSnap[1].strokeW));

  // 阴影关 + 滚动关 + 纯色：明确关、不写 scroller、纯色填充两页一致
  {
    ProOptions o = opt;
    o.shadow.reset();
    o.gradient.reset();
    o.textScroller.enabled = false;
    auto parsed = parsePro(exportPro(song, pages, o, fixedUuids()));
    const Elem* title = findElem(parsed[0], "Lyrics");
    const Elem* lyric = findElem(parsed[1], "Lyrics");
    CHECK(checkShadow(*title, false) == checkShadow(*lyric, false));
    auto ts = snapshot(*title), ls = snapshot(*lyric);
    CHECK(ts.hasSolid && !ts.hasGradient);
    checkSameStyle(ts, ls);
    for (auto& pg : parsed)
      for (auto& e : pg.elems) CHECK(!firstOf(e.wrap, 9));  // 未启用不写
  }
  // 滚动默认方向 Left：启用但方向/淡化为默认值时不写（样件口径）
  {
    ProOptions o = opt;
    o.textScroller = TextScrollerSettings{};
    o.textScroller.enabled = true;
    auto parsed = parsePro(exportPro(song, pages, o, fixedUuids()));
    auto sc = subOf(findElem(parsed[0], "Lyrics")->wrap, 9);
    CHECK(firstOf(sc, 1)->var == 1 && near(firstOf(sc, 2)->dbl, 0.5));
    CHECK(firstOf(sc, 3)->var == 1);       // repeat 默认 true 显式写
    CHECK(!firstOf(sc, 5) && !firstOf(sc, 6));  // Left/starts 默认不写
    CHECK(!firstOf(sc, 7) && !firstOf(sc, 8));  // fade=0 不写
  }

  // 歌名单独覆盖：字体/渐变/描边宽/阴影关/滚动关/转场/对齐只改歌名页
  {
    ProOptions o = opt;
    o.titleStyle.fontName = "Georgia";
    o.titleStyle.fontFamily = "Georgia";
    o.titleStyle.gradient = std::optional<TextGradient>{
        TextGradient{{0.64705884, 0.16470589, 0.16470589}, {1, 0, 0}, 315}};
    o.titleStyle.strokeWidthAt720 = 10;
    o.titleStyle.shadow = std::optional<TextShadow>{std::nullopt};
    TextScrollerSettings off;  // enabled=false
    o.titleStyle.scroller = off;
    o.titleStyle.transition = TransitionKind::Door;
    o.titleStyle.transitionDuration = 2.0;
    o.titleStyle.align = TextAlign::Left;
    auto parsed = parsePro(exportPro(song, pages, o, fixedUuids()));
    const Elem* title = findElem(parsed[0], "Lyrics");
    const Elem* lyric = findElem(parsed[1], "Lyrics");
    // 覆盖渐变两色与全歌不同，手动断言结构（snapshot 按全歌两色查）
    CHECK(strOf(subOf(title->attr, 1), 1) == "Georgia");
    CHECK(firstOf(title->attr, 14).has_value());
    CHECK(!firstOf(title->attr, 3));  // 渐变时无纯色
    {
      auto stops = fieldsOf(subOf(subOf(title->attr, 14), 1), 4);
      CHECK(stops.size() == 2);
      CHECK(colorNear(subOf(parseMsg(stops[0].bytes), 1), 0.64705884,
                      0.16470589, 0.16470589));
      CHECK(colorNear(subOf(parseMsg(stops[1].bytes), 1), 1, 0, 0));
      int gradCustom = 0;
      for (auto& caF : fieldsOf(title->attr, 13))
        if (firstOf(parseMsg(caF.bytes), 5)) ++gradCustom;
      CHECK(gradCustom == 1);  // 逐段级也写覆盖渐变
    }
    CHECK(near(firstOf(title->attr, 11)->dbl, 10.0 * 120 / 100));
    CHECK((int)firstOf(subOf(title->attr, 6), 1)->var == 0);  // 左对齐
    checkShadow(*title, false);
    CHECK(!firstOf(title->wrap, 9));                 // 歌名滚动单独关
    CHECK(strOf(subOf(parsed[0].transition, 3), 3) == "Door");
    CHECK(near(firstOf(parsed[0].transition, 1)->dbl, 2.0));
    // 歌词页保持全歌样式
    auto ls = snapshot(*lyric);
    checkSameStyle(ls, lyricSnap[0]);
    checkShadow(*lyric, true);
    CHECK(firstOf(lyric->wrap, 9).has_value());
  }
  // 覆盖为纯色（gradient 外层设、内层空）：歌名纯色、歌词仍渐变
  {
    ProOptions o = opt;
    o.titleStyle.gradient.emplace(std::nullopt);  // 外层设、内层空=纯色
    auto parsed = parsePro(exportPro(song, pages, o, fixedUuids()));
    auto ts = snapshot(*findElem(parsed[0], "Lyrics"));
    auto ls = snapshot(*findElem(parsed[1], "Lyrics"));
    CHECK(ts.hasSolid && !ts.hasGradient);
    CHECK(ls.hasGradient && !ls.hasSolid);
    CHECK(ts.fontName == ls.fontName);  // 其余样式仍同步
  }

  if (argc > 1) {  // verify_pro.py --expect-full 样例
    ProOptions o = opt;
    o.decoration = DecorationKind::Corners;
    MediaRef media;
    media.kind = MediaRef::Kind::Video;
    media.absolutePath =
        "D:\\Media\\"
        "Assets\\background.mp4";
    media.relativePath = "Media/Assets/background.mp4";
    media.durationSec = 10.0;
    media.frameRate = 30.0;
    media.format = "h264";
    media.displayName = "background";
    o.media = media;
    auto pro = exportPro(song, pages, o, fixedUuids());
    FILE* f = std::fopen(argv[1], "wb");
    CHECK(f != nullptr);
    if (f) {
      CHECK(std::fwrite(pro.data(), 1, pro.size(), f) == pro.size());
      std::fclose(f);
      std::printf("wrote %s (%zu bytes)\n", argv[1], pro.size());
    }
  }
  if (!failures) std::printf("TITLE STYLE TESTS PASSED\n");
  return failures ? 1 : 0;
}
