// 0.4.0 收尾批 core 测试：语义建议/导入 .pro/.proTheme/.probundle/
// 拆页模式/形状/逐行/CCLI/逐页主题/下一句/主题形状几何。
#include <cstdio>
#include <string>
#include "lyriccore/extras040.hpp"
#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/pptx_export.hpp"
#include "lyriccore/protheme_export.hpp"
#include "lyriccore/theme.hpp"
using namespace lyriccore;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)
static bool contains(const std::vector<uint8_t>& b, const std::string& s) {
  return std::search(b.begin(), b.end(), s.begin(), s.end()) != b.end();
}
int main() {
  Song song;
  song.title = "测试歌"; song.artist = "歌手";
  Section sec; sec.name = "主歌";
  sec.lines = {Line{"祢的慈爱永远长存"}, Line{"祢的信实直到万代"}, Line{"我要歌唱祢的恩典"}};
  song.sections = {sec};
  PaginateOptions po; po.maxCharsPerPage = 24; po.maxLinesPerPage = 2;
  auto pages = paginate(song, po);
  CHECK(pages.size() >= 2);

  // 拆页模式：只按行数 / 只按字数 / 连续排满 / 段落名作正文
  {
    PaginateOptions o = po; o.pageBy = "lines"; o.maxLinesPerPage = 1;
    CHECK(paginate(song, o).size() == 4);  // 歌名+3
    o = po; o.pageBy = "chars"; o.maxCharsPerPage = 8;
    CHECK(paginate(song, o).size() >= 3);
    o = po; o.mode = "flow";
    CHECK(!paginate(song, o).empty());
    o = po; o.labelAsTag = false;
    auto p2 = paginate(song, o);
    bool hasLabel = false;
    for (auto& pg : p2) for (auto& ln : pg.lines) if (ln == "主歌") hasLabel = true;
    CHECK(hasLabel);
    // 默认口径不变
    CHECK(paginate(song, po).size() == pages.size());
  }

  // .pro 全项导出后重导入（导入 .pro 闭环）
  {
    ProOptions opt;
    opt.shape.kind = "round";
    opt.revealMode = "line";
    opt.showNextLine = true;
    opt.ccli.author = "作者甲"; opt.ccli.number = 1234567;
    opt.ccli.year = 2026; opt.ccli.publisher = "出版方";
    opt.labelColors["主歌"] = Rgb{1, 0, 0};
    opt.labelHotKeys["主歌"] = "V";
    opt.charSpacing = 2; opt.paraSpacing = 10;
    opt.marginL = 20; opt.textTransform = 1;
    PageStyleOverride po2; po2.themeId = "gen-bottom-bar";
    po2.color = Rgb{1, 0.9, 0.5};
    opt.pageStyles[1] = po2;
    auto bytes = exportPro(song, pages, opt);
    CHECK(!bytes.empty());
    auto imp = parseProImport(bytes);
    CHECK(imp.ok);
    CHECK(!imp.pages.empty());
    bool found = false;
    for (auto& pg : imp.pages)
      for (auto& ln : pg.lines)
        if (ln.find("慈爱") != std::string::npos) found = true;
    CHECK(found);
    CHECK(imp.ccli.number == 1234567);
    CHECK(imp.ccli.author == "作者甲");
    // .probundle 结构
    auto bundle = buildProBundle(song.title, bytes, "bg.mp4",
                                 std::vector<uint8_t>{1, 2, 3});
    std::vector<ZipReadEntry> entries; std::string err;
    CHECK(zipRead(bundle, &entries, &err));
    bool hasPro = false, hasMedia = false, hasPdf = false;
    for (auto& e : entries) {
      if (e.name == "测试歌.pro") hasPro = true;
      if (e.name == "Media/bg.mp4") hasMedia = true;
      if (e.name == "PDF/") hasPdf = true;
    }
    CHECK(hasPro && hasMedia && hasPdf);
  }

  // 逐词滚动 + 背景媒体每页
  {
    ProOptions opt; opt.revealMode = "word";
    MediaRef media; media.absolutePath = "D:\\Media\\bg.mp4";
    media.displayName = "bg";
    opt.backgroundMedia = media;
    auto bytes = exportPro(song, pages, opt);
    CHECK(contains(bytes, "bg.mp4") || contains(bytes, "bg"));
  }

  // pptx 形状/下一句/背景图/逐页主题
  {
    PptxOptions opt;
    opt.shape.kind = "ellipse";
    opt.showNextLine = true;
    opt.backgroundImage = {0x89, 'P', 'N', 'G'};
    opt.backgroundImageExt = "png";
    PageStyleOverride po2; po2.themeId = "gen-corner";
    opt.pageStyles[1] = po2;
    auto bytes = exportPptx(song, pages, opt);
    CHECK(contains(bytes, "ellipse"));
    CHECK(contains(bytes, "NextLine"));
    CHECK(contains(bytes, "ppt/media/background.png"));
  }

  // 主题形状几何：gen-* 有形状、非 gen 无
  CHECK(!themeShapes("gen-bottom-bar").empty());
  CHECK(themeShapes("topograph").empty());  // 非 gen-* 主题无形状（恒真断言改真）
  {
    auto r = shapeRectFor("full", 1280, 720, 400, 200, 0, 0);
    CHECK(r.w == 1280 && r.h == 720);
    auto r2 = shapeRectFor("text", 1280, 720, 400, 200, 0, 0);
    CHECK(r2.w > 400 && r2.x >= 0 && r2.x + r2.w <= 1280);
  }

  // 导入 .proTheme：先导出再导入文字样式
  {
    auto* t = themeById("gen-bottom-bar");
    if (!t) t = &builtinThemes()[0];
    auto bytes = exportProTheme(*t, 1280, 720);
    auto imp = parseProThemeImport(bytes);
    CHECK(imp.ok);
    CHECK(!imp.styles.empty());
  }

  // 语义建议：形近错字应给出建议，正常行不误报（至少不崩、结构完整）
  {
    auto s = semanticSuggestionsText("祢的慈爱永远长存\n我要歌唱祢的恩典");
    for (auto& x : s) CHECK(!x.suggestion.empty() && x.suggestion != x.orig);
    auto s2 = semanticSuggestionsText("主歌\nHello world this is English");
    CHECK(s2.empty());  // 段落标签/英文行跳过
  }

  if (failures == 0) std::printf("test_040 OK\n");
  return failures ? 1 : 0;
}
