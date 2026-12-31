// 装饰随字号缩放测试（2026-12-16 用户细节要求）：同一页字号两档，
// 臂长/线宽/间距按比例变化，包住文本块、不压字、不出画布。
#include <cmath>
#include <cstdio>
#include "lyriccore/decoration.hpp"
#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/pptx_export.hpp"
#include "lyriccore/theme.hpp"
using namespace lyriccore;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)
static bool near(double a, double b) { return std::fabs(a - b) < 1e-6; }
int main() {
  // 1280x720、两行整块：字号 56（k=2/3）与 112（k=4/3），比例应为 2
  auto block = [](double zh) {
    auto m = fitBlock(720, 2, zh, true, true);
    return std::pair<double, double>{(720 - m.totalHeight) / 2, m.totalHeight};
  };
  for (auto kind : {DecorationKind::Corners, DecorationKind::HorizontalLines,
                    DecorationKind::VerticalLine, DecorationKind::Frame}) {
    auto [top1, tot1] = block(56);
    auto [top2, tot2] = block(112);
    // 文本宽随字号：8 汉字
    auto g1 = computeDecoration(kind, 1280, 720, top1, tot1, 56, 8 * 56 * 1.02);
    auto g2 = computeDecoration(kind, 1280, 720, top2, tot2, 112, 8 * 112 * 1.02);
    CHECK(!g1.rects.empty() && g1.rects.size() == g2.rects.size());
    CHECK(near(g2.thickness / g1.thickness, 2.0));        // 线宽随字号
    if (kind == DecorationKind::Corners) {
      CHECK(near(g2.arm / g1.arm, 2.0));                  // 臂长随字号
      CHECK(near(g2.gapV / g1.gapV, 2.0));                // 上下间距随字号
      CHECK(g2.right - g2.left > g1.right - g1.left);     // 「」距离变大
      CHECK(g1.left < 640 - 8 * 56 * 1.02 / 2);           // 包住文本左
      CHECK(g1.right > 640 + 8 * 56 * 1.02 / 2);          // 包住文本右
    }
    if (kind == DecorationKind::HorizontalLines)
      CHECK(near(g2.gapV / g1.gapV, 2.0));
    if (kind == DecorationKind::VerticalLine)
      CHECK(g2.arm > g1.arm);                             // 竖线长=块高随字号
    if (kind == DecorationKind::Frame)
      CHECK(g2.gapV > g1.gapV);                           // 边框距离随字号
    // 不压字、不出画布（视觉范围）
    for (auto* g : {&g1, &g2}) {
      double top = (g == &g1 ? top1 : top2), tot = (g == &g1 ? tot1 : tot2);
      if (kind == DecorationKind::Corners ||
          kind == DecorationKind::HorizontalLines) {
        CHECK(g->topRow < top);                           // 上装饰在块外
        CHECK(g->bottomRow > top + tot);                  // 下装饰在块外
      }
      for (const auto& r : g->rects) {
        double hw = (r.rotation == 90 || r.isFrame) ? r.length / 2 : r.thickness / 2;
        double hh = r.isFrame ? g->frameH / 2
                    : (r.rotation == 90 ? r.thickness / 2 : r.length / 2);
        CHECK(r.cx - hw >= -1e-6 && r.cx + hw <= 1280 + 1e-6);
        CHECK(r.cy - hh >= -1e-6 && r.cy + hh <= 720 + 1e-6);
      }
    }
  }
  // 基准字号 100（2026-12-31）时 k=1 与对照版数值一致
  auto [top, tot] = block(100);
  auto g = computeDecoration(DecorationKind::Corners, 1280, 720, top, tot, 100, 700);
  CHECK(near(g.arm, 150) && near(g.thickness, 5.333) && near(g.gapV, 30));
  // 导出贯通：pro/pptx 两档字号字节不同且含装饰
  Song song; song.title = "所有的荣耀归于祢";
  Section sec; sec.name = "副歌";
  sec.lines = {{"所有的荣耀归于祢"}, {"所有的荣耀归于祢"}};
  song.sections = {sec};
  auto pages = paginate(song);
  ProOptions po; po.decoration = DecorationKind::Corners; po.withPinyin = true;
  po.baseZhSizeAt720 = 56; auto pro1 = exportPro(song, pages, po);
  po.baseZhSizeAt720 = 112; auto pro2 = exportPro(song, pages, po);
  CHECK(pro1.size() > 1000 && pro2.size() > 1000 && pro1 != pro2);
  PptxOptions xo; xo.decoration = DecorationKind::Corners; xo.withPinyin = true;
  xo.baseZhSizeAt720 = 56; auto x1 = exportPptx(song, pages, xo);
  xo.baseZhSizeAt720 = 112; auto x2 = exportPptx(song, pages, xo);
  CHECK(x1.size() > 1000 && x2.size() > 1000 && x1 != x2);
  std::string xs(x2.begin(), x2.end());
  CHECK(xs.find("Corner Line") != std::string::npos ||
        xs.find("Top Corner") != std::string::npos);

  // 防溢出（2026-12-16《所有的荣耀归于祢》例）：字号 100 正好在「」内，
  // 160 须外扩括号距离/位置包住文本，不出画布；极端长行大字号自动缩。
  {
    auto blk = [](double zh){ auto m = fitBlock(720, 2, zh, true, true);
      return std::pair<double,double>{(720 - m.totalHeight) / 2, m.totalHeight}; };
    auto [t100, h100] = blk(100);
    auto f100 = fitDecoration(DecorationKind::Corners, 1280, 720, t100, h100,
                              100, 8 * 100 * 1.02);
    auto [t160, h160] = blk(160);
    auto f160 = fitDecoration(DecorationKind::Corners, 1280, 720, t160, h160,
                              160, 8 * 160 * 1.02);
    CHECK(f160.geometry.right - f160.geometry.left >
          f100.geometry.right - f100.geometry.left);  // 括号距离外扩
    CHECK(f160.geometry.left < 640 - f160.textWidth / 2);   // 文字在括号内左
    CHECK(f160.geometry.right > 640 + f160.textWidth / 2);  // 文字在括号内右
    CHECK(f160.geometry.left >= 12 && f160.geometry.right <= 1280 - 12);
    CHECK(f160.geometry.topRow >= 12 && f160.geometry.bottomRow <= 720 - 12);
    // 极端：24 字长行 + 160 字号，包不住须自动缩字号
    auto fBig = fitDecoration(DecorationKind::Corners, 1280, 720, t160, h160,
                              160, 24 * 160 * 1.02);
    CHECK(fBig.shrunk && fBig.zhSize < 160);
    CHECK(fBig.geometry.left < 640 - fBig.textWidth / 2);
    CHECK(fBig.geometry.right > 640 + fBig.textWidth / 2);
    CHECK(fBig.geometry.left >= 12 && fBig.geometry.right <= 1280 - 12);
    // 导出同几何：160 档 pro/pptx 仍生成且与 100 档不同
    ProOptions po2; po2.decoration = DecorationKind::Corners; po2.withPinyin = true;
    po2.baseZhSizeAt720 = 100; auto pr100 = exportPro(song, pages, po2);
    po2.baseZhSizeAt720 = 160; auto pr160 = exportPro(song, pages, po2);
    CHECK(pr100.size() > 1000 && pr160.size() > 1000 && pr100 != pr160);
    PptxOptions xo2; xo2.decoration = DecorationKind::Corners; xo2.withPinyin = true;
    xo2.baseZhSizeAt720 = 160; auto x160 = exportPptx(song, pages, xo2);
    CHECK(x160.size() > 1000);
  }

  // 全歌统一基准（2026-12-16《圣灵请祢来》双直线）：长短行多页，
  // 各页装饰尺寸一致且由最长行决定；字号两档统一缩放。
  {
    Song s2; s2.title = "圣灵请祢来";
    Section a; a.name = "主歌"; a.lines = {{"短行"}, {"这是整首歌最长的一行歌词啊"}};
    Section b; b.name = "副歌"; b.lines = {{"短"}, {"也短"}};
    s2.sections = {a, b};
    auto pgs = paginate(s2);
    // 同一最长行宽喂给不同页的块高，几何应一致（双直线长/线宽）
    double longest = 14 * 84 * 1.02;
    auto gA = fitDecoration(DecorationKind::HorizontalLines, 1280, 720,
                            300, 200, 84, longest).geometry;
    auto gB = fitDecoration(DecorationKind::HorizontalLines, 1280, 720,
                            320, 200, 84, longest).geometry;
    CHECK(near(gA.arm, gB.arm) && near(gA.thickness, gB.thickness));
    CHECK(gA.arm > 14 * 84);  // 由最长行决定，非短行
    auto gC = fitDecoration(DecorationKind::HorizontalLines, 1280, 720,
                            300, 200, 42, longest / 2).geometry;
    CHECK(gC.arm < gA.arm);  // 字号减半统一缩
    // 导出贯通：含长短行的歌 pro/pptx 均生成
    ProOptions po3; po3.decoration = DecorationKind::HorizontalLines;
    CHECK(exportPro(s2, pgs, po3).size() > 1000);
    PptxOptions xo3; xo3.decoration = DecorationKind::HorizontalLines;
    CHECK(exportPptx(s2, pgs, xo3).size() > 1000);
  }

  // 总则跨主题（2026-12-16）：所有主题样式/元素按整首最长行变动，
  // 全歌视觉一致。抽多个主题×装饰，长短行多页几何一致且由最长行决定。
  {
    Song s3; s3.title = "圣灵请祢来";
    Section a; a.name = "主歌"; a.lines = {{"短"}, {"这是整首歌最长的一行歌词啊"}};
    Section b; b.name = "副歌"; b.lines = {{"也短"}, {"短"}};
    s3.sections = {a, b};
    auto pgs = paginate(s3);
    double longest = 14 * 84 * 1.02;
    int checked = 0;
    for (size_t ti = 0; ti < builtinThemes().size(); ti += 7) {
      const auto& th = builtinThemes()[ti];
      for (auto kind : {DecorationKind::Corners, DecorationKind::HorizontalLines,
                        DecorationKind::VerticalLine, DecorationKind::Frame}) {
        // 不同页块高/位置，同一最长行基准 -> 尺寸一致
        auto g1 = fitDecoration(kind, 1280, 720, 280, 240, 84, longest).geometry;
        auto g2 = fitDecoration(kind, 1280, 720, 320, 240, 84, longest).geometry;
        CHECK(near(g1.arm, g2.arm) && near(g1.thickness, g2.thickness));
        CHECK(near(g1.left, g2.left) && near(g1.right, g2.right));
        ProOptions po; po.decoration = kind; applyTheme(th, po);
        CHECK(exportPro(s3, pgs, po).size() > 1000);
        PptxOptions xo; xo.decoration = kind; applyTheme(th, xo);
        CHECK(exportPptx(s3, pgs, xo).size() > 1000);
        ++checked;
      }
    }
    CHECK(checked >= 16);
  }

  // 歌名页可选一致/不一致（2026-12-16 更正）：默认跟随整首最长行；
  // 不一致时歌名页按自身文本，歌词页仍全歌统一；歌名页本身保留。
  {
    Song s4; s4.title = "圣灵";  // 歌名短，最长行在歌词
    Section a; a.name = "主歌"; a.lines = {{"这是整首歌最长的一行歌词啊"}, {"短"}};
    s4.sections = {a};
    auto pgs = paginate(s4);
    CHECK(!pgs.empty() && pgs[0].isTitlePage);
    ProOptions on; on.decoration = DecorationKind::HorizontalLines;
    ProOptions off = on; off.titleFollowsSongRule = false;
    auto proOn = exportPro(s4, pgs, on), proOff = exportPro(s4, pgs, off);
    CHECK(proOn.size() > 1000 && proOff.size() > 1000 && proOn != proOff);
    PptxOptions xon; xon.decoration = DecorationKind::HorizontalLines;
    PptxOptions xoff = xon; xoff.titleFollowsSongRule = false;
    auto xOn = exportPptx(s4, pgs, xon), xOff = exportPptx(s4, pgs, xoff);
    CHECK(xOn.size() > 1000 && xOff.size() > 1000 && xOn != xOff);
    // 几何层：歌名自身宽 << 最长行宽，双直线长随之不同
    auto gSong = fitDecoration(DecorationKind::HorizontalLines, 1280, 720,
                               300, 200, 110, 14 * 84 * 1.02).geometry;
    auto gOwn = fitDecoration(DecorationKind::HorizontalLines, 1280, 720,
                              300, 200, 110, 2 * 110 * 1.02).geometry;
    CHECK(gSong.arm > gOwn.arm + 200);
  }

  // 样件疑点 2 修正：全歌统一基准纵向以本页块中心对称展开，
  // 单行页下括号不再远离文字贴画布底。
  {
    auto m1 = fitBlock(720, 1, 84, true, true);
    auto m2 = fitBlock(720, 2, 84, true, true);
    auto g = fitDecorationCentered(DecorationKind::Corners, 1280, 720,
        (720 - m1.totalHeight) / 2, m1.totalHeight, m2.totalHeight, 84, 700).geometry;
    CHECK(near((g.topRow + g.bottomRow) / 2, 360));
    CHECK(g.bottomRow < 700);
    auto gl = fitDecorationCentered(DecorationKind::HorizontalLines, 1280, 720,
        (720 - m1.totalHeight) / 2, m1.totalHeight, m2.totalHeight, 84, 700).geometry;
    CHECK(near((gl.topRow + gl.bottomRow) / 2, 360));
  }
  // 逐字倍率 3x 防护（补丁 B）：整块按最大倍率重算、自动缩整页
  // 字号，拼音/中文/英文层不重叠、不出画布，装饰包住；倍率<=1
  // 几何与补丁 B 前逐值一致。
  {
    auto m1 = fitBlock(720, 2, 84, true, true);
    auto m1b = fitBlock(720, 2, 84, true, true, 26.0, 0.0, 0.0, 1.0);
    CHECK(near(m1.zhSize, 84) && near(m1.totalHeight, m1b.totalHeight));
    CHECK(near(m1.zhBoxHeight, 84 * 1.16));
    auto m3 = fitBlock(720, 2, 84, true, true, 26.0, 0.0, 0.0, 3.0);
    CHECK(m3.zhSize < 84 && m3.fitsCanvas);
    CHECK(near(m3.zhBoxHeight, m3.zhSize * 1.16 * 3.0));
    const double top = (720 - m3.totalHeight) / 2;
    CHECK(top >= 0 && top + m3.totalHeight <= 720);
    double textW = 6.0 * 1.02 * m3.zhSize;  // 一字 3x + 三字 1x
    for (auto kind : {DecorationKind::Corners,
                      DecorationKind::HorizontalLines,
                      DecorationKind::VerticalLine}) {
      auto f = fitDecorationCentered(kind, 1280, 720, top, m3.totalHeight,
                                     m3.totalHeight, m3.zhSize, textW);
      for (const auto& r : f.geometry.rects) {
        double hw = r.rotation == 90 ? r.length / 2 : r.thickness / 2;
        double hh = r.rotation == 90 ? r.thickness / 2 : r.length / 2;
        CHECK(r.cx - hw >= -1e-6 && r.cx + hw <= 1280 + 1e-6);
        CHECK(r.cy - hh >= -1e-6 && r.cy + hh <= 720 + 1e-6);
      }
      if (kind != DecorationKind::VerticalLine) {
        CHECK(f.geometry.topRow < top);
        CHECK(f.geometry.bottomRow > top + m3.totalHeight);
        CHECK(f.geometry.topRow >= 12 - 1e-9);
        CHECK(f.geometry.bottomRow <= 720 - 12 + 1e-9);
      }
      if (kind == DecorationKind::Corners) {
        CHECK(f.geometry.left < 640 - textW / 2);
        CHECK(f.geometry.right > 640 + textW / 2);
      }
    }
  }
  {
    // 1.1.1 回归：上下横线不压拼音行——块很高时 fit 缩小，几何行
    // 必须在缩小后文字块之外，线宽保持细线（非粗实心条）。
    auto m = fitBlock(720, 3, 84, true, true);
    const double top = (720 - m.totalHeight) / 2;
    auto f = fitDecorationCentered(DecorationKind::HorizontalLines, 1280,
                                   720, top, m.totalHeight, m.totalHeight,
                                   m.zhSize, 10 * 1.02 * m.zhSize);
    CHECK(f.geometry.thickness <= 6.0);
    CHECK(f.geometry.topRow < f.blockTop);
    CHECK(f.geometry.bottomRow > f.blockTop + f.totalHeight);
    CHECK(f.geometry.topRow >= 12 - 1e-9);
    CHECK(f.geometry.bottomRow <= 720 - 12 + 1e-9);
  }
  if (!failures) std::printf("DECORATION TESTS PASSED\n");
  return failures ? 1 : 0;
}
