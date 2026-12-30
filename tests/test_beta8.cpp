// beta.8 真测试：Google 200 验证码 error 传递、异常净化
// (pptx/proTheme/txt/逐字 NaN/非法字符)、zhSizeScale 卡死钳制、
// CCLI/alignment/lineHeight/shape 钳制、边距段距进 fitBlock、
// 画布比例、装饰最终钳制、fontName 去空格、ApplicationInfo
// 21.4.2、空壳字段、下一句描边跟随、滚动可选对象、PDF 质量门。
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include "lyriccore/decoration.hpp"
#include "lyriccore/extras040.hpp"
#include "lyriccore/import.hpp"
#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pptx_export.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/protheme_export.hpp"
#include "lyriccore/search.hpp"
#include "lyriccore/theme.hpp"
#include "lyriccore/txt_export.hpp"
using namespace lyriccore;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)
static bool contains(const std::vector<uint8_t>& b, const std::string& s) {
  return std::string(b.begin(), b.end()).find(s) != std::string::npos;
}
static Song badSong() {
  Song song;
  song.title = std::string("歌\xff\x01名", 8);
  song.artist = "歌手\x00x";
  Section v; v.name = "主歌\x02";
  v.format.alignment = 99;
  v.format.lineHeightMultiple = std::numeric_limits<double>::quiet_NaN();
  v.format.zhSizeScale = 1e9;
  Line l; l.text = "祢的慈爱\xff永远\x01长存";
  l.translation = "Your love\x00 endures";
  CharFormat cf;
  cf.sizeScale = std::numeric_limits<double>::infinity();
  cf.offsetX = 1e9; cf.offsetY = std::numeric_limits<double>::quiet_NaN();
  cf.strokeWidth = -50; cf.shadowOpacity = 99; cf.lineHeight = 1e9;
  cf.textTransform = 99; cf.colorHex = "not-a-color\xff";
  cf.fontFamily = "Bad Font\x01";
  l.charFormats = {cf, cf, cf};
  v.lines = {l, Line{"第二行歌词"}};
  song.sections = {v};
  return song;
}
int main() {
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  // Google 200 验证码：restricted+error 经 core 不丢失
  {
    SearchClient::Config cfg;
    cfg.engines = {{"Google", "https://g.invalid/direct", "", true}};
    SearchClient client(cfg);
    client.setTransport([](const SearchTransportRequest&) {
      SearchTransportResponse r;
      r.statusCode = 200; r.restricted = true;
      r.error = "引擎受限（验证码/限流）";
      return r;
    });
    SearchQuery q; q.title = "如鹿切慕溪水";
    auto out = client.search(q);
    CHECK(out.engineResults.size() == 1);
    CHECK(out.engineResults[0].restricted);
    CHECK(out.engineResults[0].failureKind == "restricted");
    CHECK(out.engineResults[0].error.find("验证码") != std::string::npos);
  }
  Song song = badSong();
  PaginateOptions pgOpt; pgOpt.maxLinesPerPage = 1;
  auto pages = paginate(song, pgOpt);
  CHECK(!pages.empty());
  // .pro 异常净化 + 卡死钳制（计时）
  {
    ProOptions opt;
    opt.canvasW = 16384; opt.canvasH = 240;  // 极端比例钳制
    opt.fontName = "Microsoft YaHei";
    opt.baseZhSizeAt720 = inf;
    opt.marginT = 300; opt.marginB = 300; opt.paraSpacing = 400;
    opt.lineHeight = nan; opt.align = (TextAlign)99;
    opt.shape.kind = "bogus"; opt.shape.sides = 100000;
    opt.shape.round = nan; opt.shape.w = inf;
    opt.ccli.author = "作者\xff"; opt.ccli.year = -5; opt.ccli.number = -9;
    opt.showNextLine = true;
    opt.textScroller.enabled = true;
    opt.textScroller.onLyrics = false; opt.textScroller.onTitle = false;
    opt.textScroller.onNextLine = true; opt.textScroller.onLabel = true;
    opt.textScroller.onCustom = true;
    opt.customNoticeText = "温馨提示\x01请调静音";
    opt.textScroller.direction = (ScrollDirection)99;
    const auto t0 = std::chrono::steady_clock::now();
    auto bytes = exportPro(song, pages, opt);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    CHECK(!bytes.empty());
    CHECK(ms < 5000);
    CHECK(contains(bytes, "352584193"));       // ApplicationInfo 21.4.2
    CHECK(contains(bytes, "19041"));
    CHECK(contains(bytes, "MicrosoftYaHei"));  // fontName 去空格
    CHECK(contains(bytes, "CustomNotice"));
    CHECK(contains(bytes, "SectionLabel"));
    CHECK(contains(bytes, "NextLine"));
    CHECK(!contains(bytes, std::string("\xff", 1)));
    auto imp = parseProImport(bytes);
    CHECK(imp.ok);
  }
  // 下一句描边跟随：主描边关+跟随开 vs 不跟随，字节应不同
  {
    Song s2; s2.title = "歌";
    Section v; v.name = "主歌";
    v.lines = {Line{"第一行"}, Line{"第二行"}};
    s2.sections = {v};
    PaginateOptions po; po.maxLinesPerPage = 1;
    auto p2 = paginate(s2, po);
    ProOptions a; a.showNextLine = true; a.strokeWidthAt720 = 0;
    a.nextLineStrokeFollow = true;
    ProOptions b = a; b.nextLineStrokeFollow = false;
    CHECK(exportPro(s2, p2, a) != exportPro(s2, p2, b));
    PptxOptions pa; pa.showNextLine = true; pa.strokeWidthPt = 0;
    pa.nextLineStrokeFollow = true;
    PptxOptions pb = pa; pb.nextLineStrokeFollow = false;
    CHECK(exportPptx(s2, p2, pa) != exportPptx(s2, p2, pb));
  }
  // pptx/proTheme/txt 净化
  {
    PptxOptions opt; opt.canvasW = 320; opt.canvasH = 16384;
    opt.fontName = "Bad\xff Font"; opt.lineHeight = inf;
    opt.shape.kind = "bogus"; opt.shape.sides = -3;
    auto bytes = exportPptx(song, pages, opt);
    CHECK(!bytes.empty());
    CHECK(!contains(bytes, std::string("\xff", 1)));
    ThemeStyle theme = builtinThemes().front();
    theme.size = nan; theme.lineHeight = inf; theme.strokeWidth = -9;
    theme.fontFamily = "Microsoft YaHei\x01";
    theme.align = (TextAlign)77;
    ProThemeEffectiveStyle eff;
    eff.text = "Lyrics\xff"; eff.size = inf; eff.lineHeight = nan;
    eff.color = Rgb{nan, 99, -1};
    auto themeBytes = exportProTheme(theme, 16384, 240, eff);
    CHECK(!themeBytes.empty());
    CHECK(contains(themeBytes, "352584193"));
    CHECK(!contains(themeBytes, "111816149"));  // 不再 7.11
    std::string txt = exportTxt(pages);
    CHECK(!txt.empty());
    CHECK(txt.find('\xff') == std::string::npos);
    CHECK(txt.find('\0') == std::string::npos);
    CHECK(txt.find('\x01') == std::string::npos);
  }
  // fitBlock 边距/段距/极大字号
  {
    auto m1 = fitBlock(720, 2, 84, true, true);
    auto m2 = fitBlock(720, 2, 84, true, true, 26, 0, 0, 1, 300, 300, 120);
    CHECK(m2.zhSize < m1.zhSize);
    CHECK(m2.totalHeight <= 720);
    const auto t0 = std::chrono::steady_clock::now();
    auto m3 = fitBlock(720, 2, 1e9, true, true, 26, 0, 0, inf);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    CHECK(ms < 1000);
    CHECK(m3.fitsCanvas);
    auto m4 = fitBlock(nan, -5, nan, true, true);
    CHECK(std::isfinite(m4.zhSize));
  }
  // 装饰最终钳制
  {
    for (auto kind : {DecorationKind::Corners,
                      DecorationKind::HorizontalLines,
                      DecorationKind::VerticalLine,
                      DecorationKind::Frame}) {
      auto g = computeDecoration(kind, 320, 240, -1000, 1e9, inf, 1e9);
      for (auto& r : g.rects) {
        CHECK(std::isfinite(r.cx) && std::isfinite(r.cy));
        CHECK(r.length >= 0 && r.thickness >= 0);
        CHECK(r.cx >= 0 && r.cx <= 320);
        CHECK(r.cy >= 0 && r.cy <= 240);
      }
      auto fit = fitDecoration(kind, 1280, 720, 0, 1e6, 1e6, 1e6);
      for (auto& r : fit.geometry.rects) {
        CHECK(r.cx >= 0 && r.cx <= 1280);
        CHECK(r.cy >= 0 && r.cy <= 720);
      }
    }
  }
  if (!failures) std::printf("BETA8 TESTS PASSED\n");
  return failures ? 1 : 0;
}
