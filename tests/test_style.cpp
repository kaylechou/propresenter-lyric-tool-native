// 独立测试：主题样式库（34 主题抽查）+ 主题转 Pro/PptxOptions +
// 对齐/行距贯通 .pro paragraph_style 与 .pptx algn/lnSpc +
// .proTheme zip 结构与双层（基准主题原值 / RTF 生效层）字节断言。
// Theme 文档的 schema 级解析回验见 tools/verify_protheme.py。
// 用法：test_style [sample.proTheme 输出路径]（npcc + 生效层覆盖样例）
#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pptx_export.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/protheme_export.hpp"
#include "lyriccore/theme.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)
using namespace lyriccore;
static bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }
static bool contains(const std::vector<uint8_t>& data, const std::string& needle) {
  return std::search(data.begin(), data.end(), needle.begin(), needle.end()) !=
         data.end();
}
static bool containsBytes(const std::vector<uint8_t>& data,
                          const std::vector<uint8_t>& needle) {
  return std::search(data.begin(), data.end(), needle.begin(), needle.end()) !=
         data.end();
}
// paragraph_style 消息字节：{1 alignment varint, 5 line_height_multiple
// double, 8 line_spacing double=0}（tag 0x08 / 0x29 / 0x41）。
static std::vector<uint8_t> paraBytes(int alignment, double lh) {
  std::vector<uint8_t> o = {0x08, static_cast<uint8_t>(alignment), 0x29};
  uint8_t b[8];
  std::memcpy(b, &lh, 8);
  o.insert(o.end(), b, b + 8);
  o.push_back(0x41);
  double zero = 0;
  std::memcpy(b, &zero, 8);
  o.insert(o.end(), b, b + 8);
  return o;
}
static bool writeFile(const std::string& path, const std::vector<uint8_t>& data) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
  std::fclose(f);
  return ok;
}

int main(int argc, char** argv) {
  // ---- 34 主题：24 命名 + 10 gen-*，id 唯一 ----
  const auto& themes = builtinThemes();
  CHECK(themes.size() == 34);
  int genCount = 0;
  std::set<std::string> ids;
  for (const auto& t : themes) {
    ids.insert(t.id);
    if (t.id.rfind("gen-", 0) == 0) ++genCount;
    CHECK(!t.name.empty() && !t.fontName.empty() && t.size > 0);
    CHECK(t.hasShadow);
  }
  CHECK(genCount == 10);
  CHECK(ids.size() == 34);
  CHECK(themeById("不存在") == nullptr);
  CHECK(themeById("") == nullptr);

  // ---- 抽查字段（与 index.html THEME_STYLES/THEME_PS_MAP 原值一致）----
  const ThemeStyle* npcc = themeById("npcc");
  CHECK(npcc && npcc->name == "NPCC Styles" && near(npcc->size, 35));
  CHECK(npcc->fontName == "ProximaNova-Regular");
  CHECK(npcc->fontFamily == "Proxima Nova");       // THEME_FAMILY_MAP
  CHECK(npcc->psName == "ProximaNova-Regular");    // THEME_PS_MAP
  CHECK(npcc->align == TextAlign::Right && near(npcc->lineHeight, 1.2));
  CHECK(near(npcc->strokeWidth, 1.0) && npcc->strokeColorHex == "#000000");
  CHECK(near(npcc->shadow.offset, 3) && near(npcc->shadow.radius, 20));
  CHECK(near(npcc->shadow.opacity, 1.0) && npcc->shadow.colorHex == "#454545");
  CHECK(!npcc->bold && !npcc->italic);

  const ThemeStyle* dark = themeById("darkdistortion");
  CHECK(dark && near(dark->size, 120) && dark->bold);
  CHECK(dark->psName == "GaramondPremrPro-Bd");
  CHECK(near(dark->shadow.angle, 130) && near(dark->shadow.offset, 10));
  CHECK(dark->shadow.colorHex == "#9d44b8");

  const ThemeStyle* family = themeById("family");
  CHECK(family && family->italic && !family->bold);
  CHECK(family->psName == "Shrikhand-Regular");

  const ThemeStyle* grainy = themeById("grainyentslight");
  CHECK(grainy && grainy->colorHex == "#000000");
  CHECK(near(grainy->color().r, 0) && near(grainy->color().g, 0));

  const ThemeStyle* genTitle = themeById("gen-title-frame");
  CHECK(genTitle && genTitle->fontName == "Georgia" && near(genTitle->size, 100));
  CHECK(genTitle->psName == "Georgia");  // 无 PS 映射时 = fontFamily
  CHECK(near(genTitle->lineHeight, 1.2));
  // 标准阴影 themeShadowStd
  CHECK(near(genTitle->shadow.angle, 315) && near(genTitle->shadow.offset, 5));
  CHECK(near(genTitle->shadow.radius, 5) && near(genTitle->shadow.opacity, 0.75));

  // themeMainPt 放大：npcc 35 -> 57（拼音 round(57*50/120)=24 达下限），
  // 大主题不变
  CHECK(near(themeMainPt(*npcc), 57));
  CHECK(near(themeMainPt(*dark), 120));
  CHECK(rgbToHex(Rgb{1, 0.835, 0.31}) == "FFD54F");
  CHECK(near(hexToRgb("#9d44b8").r, 0x9d / 255.0));

  // ---- 主题转 options ----
  ProOptions proOpt;
  proOpt.withPinyin = true;  // 非样式字段应保留
  applyTheme(*npcc, proOpt);
  CHECK(proOpt.withPinyin);
  CHECK(proOpt.fontName == "ProximaNova");       // family 去空格
  CHECK(proOpt.fontFamily == "Proxima Nova");
  CHECK(near(proOpt.color.r, 1) && near(proOpt.strokeColor.r, 0));
  CHECK(near(proOpt.strokeWidthAt720, 100.0 / 35.0));
  CHECK(!proOpt.bold && !proOpt.italic);
  CHECK(proOpt.align == TextAlign::Right && near(proOpt.lineHeight, 1.2));
  CHECK(proOpt.shadow && near(proOpt.shadow->radius, 20));
  CHECK(near(proOpt.shadow->color.r, 0x45 / 255.0));

  PptxOptions pptxOpt;
  applyTheme(*npcc, pptxOpt);
  CHECK(pptxOpt.fontName == "Proxima Nova");
  CHECK(near(pptxOpt.strokeWidthPt, 75.0 / 35.0));  // 75pt=100单位
  CHECK(pptxOpt.align == TextAlign::Right && near(pptxOpt.lineHeight, 1.2));
  CHECK(pptxOpt.shadow && near(pptxOpt.shadow->offset, 3));

  // ---- 对齐/行距贯通 .pro：paragraph_style + RTF \qr/\sl288 ----
  Song song;
  song.title = "祢使一切都更新";
  song.artist = "约书亚乐团";
  song.sections = {{"副歌", {{"祢使一切都更新"}, {"过去不再限制我"}}}};
  auto pages = paginate(song);
  std::vector<std::string> uuids;
  for (int i = 0; i < 200; ++i)
    uuids.push_back("00000000-0000-4000-8000-" +
                    std::string(12 - std::to_string(i).size(), '0') +
                    std::to_string(i));

  auto proThemed = exportPro(song, pages, proOpt, uuids);
  CHECK(containsBytes(proThemed, paraBytes(1, 1.2)));   // alignment=1 右
  CHECK(contains(proThemed, "\\qr"));                   // RTF 右对齐
  CHECK(contains(proThemed, "\\sl288"));                // 1.2*240
  CHECK(contains(proThemed, "ProximaNova"));
  CHECK(contains(proThemed, "\\cb3 "));                 // RTF 三坑分隔空格

  // 默认 options 回归：居中/行距 1.0（旧行为）
  auto proDefault = exportPro(song, pages, ProOptions{}, uuids);
  CHECK(containsBytes(proDefault, paraBytes(2, 1.0)));
  CHECK(contains(proDefault, "\\qc") && contains(proDefault, "\\sl240"));
  CHECK(!contains(proDefault, "\\qr"));

  // 斜体主题：face=Italic + RTF \i（family 主题）
  ProOptions familyOpt;
  applyTheme(*family, familyOpt);
  auto proFamily = exportPro(song, pages, familyOpt, uuids);
  CHECK(contains(proFamily, "Italic"));
  CHECK(contains(proFamily, "\\b0\\i\\ul0"));

  // ---- 对齐/行距贯通 .pptx：algn="r" + lnSpc 120000 + 阴影/描边 ----
  auto pptxThemed = exportPptx(song, pages, pptxOpt);
  CHECK(contains(pptxThemed, "algn=\"r\""));
  CHECK(contains(pptxThemed, "<a:spcPct val=\"120000\"/>"));
  CHECK(contains(pptxThemed, "outerShdw"));
  CHECK(contains(pptxThemed, "Proxima Nova"));
  // 描边宽 75/35≈2.143pt -> w=27214（2.142857*12700）
  CHECK(contains(pptxThemed, "<a:ln w=\"27214\">"));

  auto pptxDefault = exportPptx(song, pages, PptxOptions{});
  CHECK(contains(pptxDefault, "algn=\"ctr\""));
  CHECK(contains(pptxDefault, "<a:spcPct val=\"100000\"/>"));
  CHECK(!contains(pptxDefault, "outerShdw"));
  CHECK(!contains(pptxDefault, "algn=\"r\"") ||
        contains(pptxDefault, "SectionLabel"));  // 页角段落名恒右对齐

  // 斜体 + 阴影色贯通 pptx（darkdistortion 紫阴影）
  PptxOptions darkOpt;
  applyTheme(*dark, darkOpt);
  auto pptxDark = exportPptx(song, pages, darkOpt);
  CHECK(contains(pptxDark, "9D44B8"));
  PptxOptions familyPptx;
  applyTheme(*family, familyPptx);
  CHECK(contains(exportPptx(song, pages, familyPptx), " i=\"1\""));

  // ---- .proTheme：zip 结构 + 双层字节断言 ----
  // npcc 基准（35/右/1.2）+ 生效层覆盖（48/红/左/1.5/粗体）
  ProThemeEffectiveStyle eff;
  eff.size = 48;
  eff.color = Rgb{1, 0, 0};
  eff.bold = true;
  eff.align = TextAlign::Left;
  eff.lineHeight = 1.5;
  auto proTheme = exportProTheme(*npcc, 1920, 1080, eff, uuids);
  CHECK(proTheme.size() > 1000);
  CHECK(proTheme[0] == 'P' && proTheme[1] == 'K' && proTheme[2] == 3 &&
        proTheme[3] == 4);
  // STORED 方法（本地头偏移 8 处 method=0）+ 两条目名
  CHECK(proTheme[8] == 0 && proTheme[9] == 0);
  CHECK(contains(proTheme, "NPCC Styles/Theme"));
  CHECK(contains(proTheme, "NPCC Styles/Assets/"));
  // 15 张 slide 名齐全
  for (const char* name : {"Title", "Alternate Title", "Main Point", "List",
                           "General Text", "Two Columns", "Media",
                           "Media + General Text", "Scripture", "Quote",
                           "Countdown", "Fullscreen Lyrics",
                           "Lower Third Lyrics", "Lower Third Title",
                           "Lower Third Scripture"})
    CHECK(contains(proTheme, name));
  // 基准层主题原值：paragraph alignment=1（右）/ lh=1.2 的 para 字节
  // （proTheme para 为 {1 align, 5 lh, 13 text_list空}，与 .pro 版不同）
  {
    std::vector<uint8_t> para = {0x08, 0x01, 0x29};
    double lh = 1.2;
    uint8_t b[8];
    std::memcpy(b, &lh, 8);
    para.insert(para.end(), b, b + 8);
    para.insert(para.end(), {0x6A, 0x00});  // field13 len0
    CHECK(containsBytes(proTheme, para));
  }
  // 基准字号 35 与生效字号 48 的 Font size double（tag 0x11）都在
  for (double sz : {35.0, 48.0, 44.0}) {  // 44 = 中性 slide
    std::vector<uint8_t> needle = {0x11};
    uint8_t b[8];
    std::memcpy(b, &sz, 8);
    needle.insert(needle.end(), b, b + 8);
    CHECK(containsBytes(proTheme, needle));
  }
  // 生效层 RTF：红字扩展色表首项、\cb3 Lyrics、fs=96、左对齐、\sl360
  CHECK(contains(proTheme, "\\expandedcolortbl;\\csgenericrgb\\c100000\\c0\\c0\\c100000;"));
  CHECK(contains(proTheme, "\\cb3 Lyrics"));
  CHECK(contains(proTheme, "\\fs96"));
  CHECK(contains(proTheme, "\\ql"));
  CHECK(contains(proTheme, "\\sl360"));
  // paperw = 歌词框宽 1620*20
  CHECK(contains(proTheme, "\\paperw32400"));
  // 中性 slide RTF 文本 = slide 名
  CHECK(contains(proTheme, "\\cb3 Scripture"));

  // 无生效覆盖时 RTF = 基准值（npcc 35 -> fs70、右对齐）
  auto proThemeBase = exportProTheme(*npcc, 1920, 1080, std::nullopt, uuids);
  CHECK(contains(proThemeBase, "\\fs70"));
  CHECK(contains(proThemeBase, "\\qr"));
  CHECK(!contains(proThemeBase, "\\fs96"));

  // 全部 34 主题都能生成 .proTheme 且包名正确
  for (const auto& t : themes) {
    auto bytes = exportProTheme(t, 1920, 1080, std::nullopt, uuids);
    CHECK(bytes.size() > 1000);
    CHECK(contains(bytes, t.name + "/Theme"));
    CHECK(contains(bytes, t.name + "/Assets/"));
  }

  if (argc > 1) {
    CHECK(writeFile(argv[1], proTheme));
    std::printf("wrote %s (%zu bytes)\n", argv[1], proTheme.size());
  }
  if (failures == 0) std::printf("ALL STYLE TESTS PASSED\n");
  return failures ? 1 : 0;
}
