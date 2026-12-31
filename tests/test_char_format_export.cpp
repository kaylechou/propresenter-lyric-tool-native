// 逐字/逐句/逐段格式贯通导出测试（.pro RTF 多段 + .pptx 多 run）。
// 用法：test_char_format_export [charfmt.pro] [charfmt.pptx] [charfmt_grad.pro]
// 生成文件供 tools/verify_pro.py / verify_pptx.py 回验
// （parse->serialize 一致、框在画布、scale_behavior=1 / 三重验证）。
#include "lyriccore/char_format.hpp"
#include "lyriccore/decoration.hpp"
#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pptx_export.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/rtf.hpp"
#include "lyriccore/export_options.hpp"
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
static std::string strOf(const std::vector<uint8_t>& d) {
  return std::string(d.begin(), d.end());
}
static int countOf(const std::string& s, const std::string& needle) {
  int n = 0;
  for (size_t p = s.find(needle); p != std::string::npos;
       p = s.find(needle, p + needle.size())) ++n;
  return n;
}
static bool zhBoxHeightCovers(const lyriccore::BlockMetrics& m, double scale) {
  return m.zhBoxHeight >= m.zhSize * scale * 1.16 - 1e-9;
}
static bool has(const std::string& s, const std::string& needle) {
  return s.find(needle) != std::string::npos;
}

int main(int argc, char** argv) {
  using namespace lyriccore;
  std::string proPath = argc > 1 ? argv[1] : "/tmp/charfmt.pro";
  std::string pptxPath = argc > 2 ? argv[2] : "/tmp/charfmt.pptx";
  std::string gradPath = argc > 3 ? argv[3] : "";

  // ---- parseHexColor / resolvedRuns 解析口径 ----
  auto red = parseHexColor("#FF0000");
  CHECK(red && red->r == 1 && red->g == 0 && red->b == 0);
  CHECK(parseHexColor("00ff00").has_value());
  CHECK(!parseHexColor("#GG0000"));
  CHECK(!parseHexColor("red"));
  CHECK(!parseHexColor("#FFF"));
  {
    // 无效颜色按继承、空格式与 nullopt 合并 -> 单个 plain run
    std::vector<std::optional<CharFormat>> fmts(3);
    CharFormat bad; bad.colorHex = "not-a-color";
    fmts[0] = bad; fmts[1] = CharFormat{};
    auto runs = resolvedRuns("圣灵来", fmts);
    CHECK(runs.size() == 1 && runs[0].plain() && runs[0].text == "圣灵来");
  }

  // ---- RTF 多段单元：色表/分隔空格/单段字节不变 ----
  RtfStyle st; st.fontName = "MicrosoftYaHei"; st.size = 84;
  st.color = {1, 1, 1}; st.strokeColor = {0, 0, 0}; st.strokeWidth = 3.36;
  st.boxWidth = 1140;
  CHECK(makeRtfRuns({RtfRun{"圣灵请祢来"}}, st) == makeRtf("圣灵请祢来", st));
  {
    RtfRun a; a.text = "As "; a.color = Rgb{1, 0, 0};
    RtfRun b; b.text = "the";
    std::string rtf = makeRtfRuns({a, b}, st);
    // \cb3 分隔空格后首段控制字，英文首词 As 不被吃；回基准 \cf1
    CHECK(has(rtf, "\\cb3 \\cf4As \\cf1the}"));
    CHECK(has(rtf, "{\\colortbl;\\red255\\green255\\blue255;"
                   "\\red0\\green0\\blue0;\\red255\\green255\\blue255;"
                   "\\red255\\green0\\blue0;}"));
    // 扩展色表：基准/描边/背景透明/run 红，顺序与 colortbl 一致
    CHECK(has(rtf, "\\expandedcolortbl;"
                   "\\csgenericrgb\\c100000\\c100000\\c100000\\c100000;"
                   "\\csgenericrgb\\c0\\c0\\c0\\c100000;"
                   "\\csgenericrgb\\c100000\\c100000\\c100000\\c0;"
                   "\\csgenericrgb\\c100000\\c0\\c0\\c100000;}"));
  }
  {
    // 以字母结尾的控制字 \i 后补分隔空格，英文首词不粘连被吃
    RtfRun a; a.text = "Hello"; a.italic = true;
    std::string rtf = makeRtfRuns({a}, st);
    CHECK(has(rtf, "\\cb3 \\i Hello}"));
  }

  // ---- 模型：逐字混合 + 逐句整行 + 逐段（对齐/行距/字号倍率） ----
  Song song;
  song.title = "圣灵请祢来";
  song.artist = "敬拜团";
  Section verse; verse.name = "主歌一";
  Line l1; l1.text = "圣灵请祢来"; l1.translation = "Holy Spirit come";
  l1.charFormats.assign(5, std::nullopt);
  CharFormat head; head.colorHex = "#FF0000"; head.bold = false;
  head.italic = true; head.sizeScale = 1.25; head.fontFamily = "KaiTi";
  l1.charFormats[0] = head; l1.charFormats[1] = head;
  Line l2; l2.text = "充满这地";
  verse.lines = {l1, l2};
  song.sections = {verse};
  // 逐句：整行绿色/半号/不粗体
  CharFormat whole; whole.colorHex = "#00FF00"; whole.sizeScale = 0.5;
  whole.bold = false;
  CHECK(applyLineFormat(song, 0, 1, whole));
  Section chorus; chorus.name = "副歌";
  chorus.format.customized = true;
  chorus.format.alignment = 0;              // 左对齐
  chorus.format.lineHeightMultiple = 1.5;
  chorus.format.zhSizeScale = 0.5;          // 逐段字号倍率
  chorus.lines = {Line{"副歌行"}};
  song.sections.push_back(chorus);

  auto pages = paginate(song);  // 歌名页 + 主歌页 + 副歌页
  CHECK(pages.size() == 3);
  CHECK(pages[1].charFormats.size() == 2);
  CHECK(pages[1].charFormats[0].size() == 5);
  CHECK(pages[1].charFormats[0][0] &&
        pages[1].charFormats[0][0]->colorHex == "#FF0000");
  CHECK(pages[2].charFormats.size() == 1 && pages[2].charFormats[0].empty());
  CHECK(pages[0].charFormats.size() == pages[0].lines.size());

  // paginate trim 切片：首尾空白去掉后格式与文本仍码点对齐
  {
    Song s2; Section sec; sec.name = "主歌";
    Line ln; ln.text = "  圣灵来  ";
    ln.charFormats.assign(7, std::nullopt);
    CharFormat f; f.colorHex = "#FF0000";
    ln.charFormats[2] = f;
    sec.lines = {ln}; s2.sections = {sec};
    auto p2 = paginate(s2, PaginateOptions{24, 2, false});
    CHECK(p2.size() == 1 && p2[0].lines[0] == "圣灵来");
    CHECK(p2[0].charFormats[0].size() == 3);
    CHECK(p2[0].charFormats[0][0] &&
          p2[0].charFormats[0][0]->colorHex == "#FF0000");
    CHECK(!p2[0].charFormats[0][1]);
  }

  std::vector<std::string> uuids;
  for (int i = 0; i < 400; ++i)
    uuids.push_back("00000000-0000-4000-8000-" +
                    std::string(12 - std::to_string(i).size(), '0') +
                    std::to_string(i));

  // ---- .pro：RTF 多段 + 逐句折叠 + 逐段贯通 ----
  ProOptions opt; opt.withPinyin = true; opt.withEnglish = true;
  opt.strokeWidthAt720 = 4;  // 描边默认关（beta.7），本节显式开描边验 RTF 等比
  auto pro = exportPro(song, pages, opt, uuids);
  std::string ps = strOf(pro);
  CHECK(writeFile(proPath, pro));
  std::printf("wrote %s (%zu bytes)\n", proPath.c_str(), pro.size());
  // 逐字首段：字体 \f1、不粗、斜体、fs=100*1.25*2=250、描边等比
  // strokewidth=4*1.25*20=100、\cf4 红；\cb3 后分隔空格
  CHECK(has(ps, "\\cb3 \\f1\\b0\\i\\fs250\\strokewidth100\\strokec2\\cf4\\u"));
  // 回基准段：\f0 粗体非斜 fs200 描边 80 \cf1
  CHECK(has(ps, "\\f0\\b\\i0\\fs200\\strokewidth80\\strokec2\\cf1\\u"));
  CHECK(has(ps, "\\f1\\fnil KaiTi;"));
  CHECK(countOf(ps, "KaiTi") == 3);  // RTF 字体表 + original_font name/family
  CHECK(countOf(ps, "\\cf4") == 1);
  CHECK(has(ps, "\\red255\\green0\\blue0"));
  CHECK(has(ps, "\\csgenericrgb\\c100000\\c0\\c0\\c100000;"));   // 红进扩展表
  CHECK(has(ps, "\\csgenericrgb\\c100000\\c100000\\c100000\\c0;"));  // 背景透明
  // 逐句折叠：绿色成元素基准色（扩展表第 1 项）、fs=50*2=100
  CHECK(has(ps, "\\csgenericrgb\\c0\\c100000\\c0\\c100000;"));
  CHECK(has(ps, "\\fs100"));
  // 逐段：左对齐 \ql、行距 \sl360（1.5*240）、字号倍率 0.5 -> fs100
  CHECK(countOf(ps, "\\ql") == 1);
  CHECK(countOf(ps, "\\sl360") == 1);
  // 英文首词不被吃、拼音层在
  CHECK(has(ps, "\\cb3 Holy Spirit come"));
  CHECK(has(ps, "Pinyin"));

  // ---- .pro 渐变共存：双处写不被逐字颜色覆盖 ----
  ProOptions gopt = opt;
  gopt.gradient = TextGradient{Rgb{1, 0, 0}, Rgb{0, 0, 1}, 315};
  auto proGrad = exportPro(song, pages, gopt, uuids);
  std::string gs = strOf(proGrad);
  if (!gradPath.empty()) CHECK(writeFile(gradPath, proGrad));
  // 逐字颜色不进 RTF（无 \cf4、无红/绿扩展表项），其余逐字属性照常
  CHECK(!has(gs, "\\cf4"));
  CHECK(!has(gs, "\\csgenericrgb\\c100000\\c0\\c0\\c100000;"));
  CHECK(!has(gs, "\\csgenericrgb\\c0\\c100000\\c0\\c100000;"));
  CHECK(has(gs, "\\cb3 \\f1\\b0\\i\\fs250\\strokewidth100\\strokec2\\u"));
  CHECK(proGrad.size() > pro.size());  // 渐变双处写使文件变大

  // ---- .pro 放大防溢出：整行 2 倍字号时整页 shrink 入框 ----
  {
    Song s3; s3.title = "长行";
    Section sec; sec.name = "主歌";
    sec.lines = {Line{"圣灵请祢来充满这地更新我心"}};  // 13 字
    s3.sections = {sec};
    CharFormat big; big.sizeScale = 2.0;
    CHECK(applyLineFormat(s3, 0, 0, big));
    auto p3 = paginate(s3);
    auto pro3 = exportPro(s3, p3, ProOptions{}, uuids);
    std::string s3s = strOf(pro3);
    // em=13*1.02*2=26.52，zhPage 缩到 42（26.52*42=1114<=1140<26.52*44），
    // 折叠字号 84 -> fs168；未 shrink 会是 fs336
    CHECK(has(s3s, "\\fs168"));
    CHECK(!has(s3s, "\\fs336"));
  }

  // ---- .pptx：多 run + 逐句单 run + 逐段 ----
  PptxOptions popt; popt.withPinyin = true;
  auto pptx = exportPptx(song, pages, popt);
  std::string xs = strOf(pptx);
  CHECK(writeFile(pptxPath, pptx));
  std::printf("wrote %s (%zu bytes)\n", pptxPath.c_str(), pptx.size());
  // 逐字两 run 分开成 a:t；首 run 红/斜/不粗/字号 125 单位=93.75pt sz9375
  CHECK(has(xs, ">圣灵</a:t>"));
  CHECK(has(xs, ">请祢来</a:t>"));
  CHECK(has(xs, "sz=\"9375\" i=\"1\""));
  CHECK(has(xs, "<a:srgbClr val=\"FF0000\"/>"));
  CHECK(has(xs, "typeface=\"KaiTi\""));
  // 基准 run 白/粗 sz7500（100 单位=75pt）
  CHECK(has(xs, "sz=\"7500\" b=\"1\""));
  // 逐句整行单 run 绿/半号 sz3750；逐段半号同 sz3750 + 左对齐 + 行距 150%
  CHECK(has(xs, ">充满这地</a:t>"));
  CHECK(has(xs, "<a:srgbClr val=\"00FF00\"/>"));
  CHECK(countOf(xs, "sz=\"3750\"") == 3);  // 逐句 run + 副歌 run + 副歌 endPara
  CHECK(has(xs, "algn=\"l\""));
  CHECK(has(xs, "<a:spcPct val=\"150000\"/>"));
  // 框高含 1.58 行高余量且按最大逐字倍率重算（补丁 B）：
  // 本页最大倍率 1.25，cy=1.58*100*1.25*9525=1881188（放大字不压层）
  CHECK(has(xs, "cy=\"1881188\""));

  // ---- 歌名页逐字格式（补丁 B）：模型/paginate 透传/pro/pptx 贯通 ----
  {
    // 默认空 = 无格式向后兼容
    Song plain; plain.title = "歌名"; plain.artist = "歌手";
    Section sec; sec.lines = {Line{"歌词行"}}; plain.sections = {sec};
    auto pp = paginate(plain);
    CHECK(pp[0].charFormats.size() == 2 && pp[0].charFormats[0].empty() &&
          pp[0].charFormats[1].empty());

    Song ts; ts.title = "所有的荣耀"; ts.artist = "约书亚乐团";
    ts.titleTranslation = "All the glory";
    Section v; v.name = "主歌"; v.lines = {Line{"圣灵请祢来"}};
    ts.sections = {v};
    CharFormat tf; tf.colorHex = "#FF0000"; tf.italic = true;
    tf.bold = false; tf.sizeScale = 1.25; tf.fontFamily = "KaiTi";
    CHECK(applyTitleCharFormat(ts, false, 0, 2, tf));
    CharFormat af; af.colorHex = "#0000FF"; af.sizeScale = 1.5;
    CHECK(applyTitleCharFormat(ts, true, 0, 2, af));
    CHECK(!applyTitleCharFormat(ts, false, 5, 5, tf));  // 空区间拒绝
    auto tp = paginate(ts);
    CHECK(tp[0].isTitlePage && tp[0].charFormats.size() == 2);
    CHECK(tp[0].charFormats[0].size() == 5 &&
          tp[0].charFormats[0][0] &&
          tp[0].charFormats[0][0]->colorHex == "#FF0000" &&
          !tp[0].charFormats[0][2]);
    CHECK(tp[0].charFormats[1].size() == 5 &&
          tp[0].charFormats[1][0] &&
          tp[0].charFormats[1][0]->sizeScale == 1.5);

    ProOptions topt; topt.withPinyin = true; topt.withEnglish = true;
    auto tpro = exportPro(ts, tp, topt, uuids);
    std::string tps = strOf(tpro);
    CHECK(writeFile(proPath + ".title.pro", tpro));
    // 歌名页 zh115（两行）+拼音/英文+逐字放大 1.5 倍整块 shrink
    // 到 zh≈99.6：歌名首段 fs=99.6*1.25*2=249、红进扩展表；
    // 歌手首段 fs=99.6*1.5*2=299、蓝进扩展表；RTF 多段分隔空格在
    CHECK(has(tps, "\\fs249"));
    CHECK(has(tps, "\\fs299"));
    CHECK(has(tps, "\\csgenericrgb\\c100000\\c0\\c0\\c100000;"));
    CHECK(has(tps, "\\csgenericrgb\\c0\\c0\\c100000\\c100000;"));
    CHECK(has(tps, "KaiTi"));
    // 渐变时歌名/歌手逐字颜色让位于渐变（同歌词页口径），字号照常
    ProOptions tgopt = topt;
    tgopt.gradient = TextGradient{Rgb{1, 0, 0}, Rgb{0, 0, 1}, 315};
    std::string tgs = strOf(exportPro(ts, tp, tgopt, uuids));
    CHECK(!has(tgs, "\\cf4") && !has(tgs, "\\cf5"));
    CHECK(has(tgs, "\\fs249"));

    PptxOptions txopt; txopt.withPinyin = true;
    auto tpptx = exportPptx(ts, tp, txopt);
    std::string txs = strOf(tpptx);
    CHECK(writeFile(pptxPath + ".title.pptx", tpptx));
    // 歌名多 run：所有/的荣耀分开，首 run 150 单位 sz11250 红斜 KaiTi；
    // 歌手多 run：约书/亚乐团，首 run 72 单位 sz5400 蓝
    CHECK(has(txs, ">所有</a:t>") && has(txs, ">的荣耀</a:t>"));
    CHECK(has(txs, "sz=\"11250\" i=\"1\""));
    CHECK(has(txs, ">约书</a:t>") && has(txs, ">亚乐团</a:t>"));
    CHECK(has(txs, "sz=\"5400\""));
    CHECK(has(txs, "<a:srgbClr val=\"0000FF\"/>"));
  }

  // ---- 逐字倍率 3x 纵向防护（补丁 B）：缩整页字号、层不重叠 ----
  {
    Song bs; bs.title = "圣灵";
    Section sec; sec.name = "主歌";
    Line b1; b1.text = "圣灵请祢"; b1.translation = "Holy Spirit";
    Line b2; b2.text = "充满这地"; b2.translation = "Fill this place";
    sec.lines = {b1, b2}; bs.sections = {sec};
    CharFormat big; big.sizeScale = 3.0; big.colorHex = "#FF0000";
    CHECK(applyCharFormat(bs, 0, 0, 0, 1, big));
    CHECK(applyCharFormat(bs, 0, 1, 0, 1, big));
    auto bp = paginate(bs);
    CHECK(maxCharSizeScale(bp[1]) == 3.0);
    auto m = fitBlock(720, 2, 84, true, true, 26.0, 0.0, 0.0, 3.0);
    CHECK(m.zhSize < 84);                 // 整页字号已缩
    CHECK(m.fitsCanvas);
    CHECK(m.zhBoxHeight == m.zhSize * 1.16 * 3.0);
    const double top = (720 - m.totalHeight) / 2;
    CHECK(top >= 0 && top + m.totalHeight <= 720);
    // 层框顺序推进互不重叠：拼音框/间隙/中文框/间隙/英文框/行间隙
    double y = top;
    for (int i = 0; i < 2; ++i) {
      double pinBottom = y + m.pinSize * 1.32;
      double zhTop = pinBottom + m.gapAfterPinyin;
      double zhBottom = zhTop + m.zhBoxHeight;
      double enTop = zhBottom + m.gapAfterLyrics;
      double enBottom = enTop + m.enSize * 1.38;
      CHECK(pinBottom <= zhTop && zhBottom <= enTop);
      CHECK(zhBoxHeightCovers(m, 3.0));
      y = enBottom + (i == 0 ? m.lineGap : 0);
    }
    CHECK(y <= 720);
    // 装饰包住整块且不出画布（四角，文本宽含 3x 字）
    double textW = (3.0 + 3.0) * 1.02 * m.zhSize;
    auto deco = fitDecorationCentered(DecorationKind::Corners, 1280, 720,
                                      top, m.totalHeight, m.totalHeight,
                                      m.zhSize, textW);
    CHECK(deco.geometry.topRow < top);
    CHECK(deco.geometry.bottomRow > top + m.totalHeight);
    CHECK(deco.geometry.topRow >= 12 - 1e-9);
    CHECK(deco.geometry.bottomRow <= 720 - 12 + 1e-9);
    CHECK(deco.geometry.left < 640 - textW / 2);
    CHECK(deco.geometry.right > 640 + textW / 2);
    // .pro：zh 缩到 m.zhSize，3x run fs=m.zhSize*3*2，未缩会是 504
    ProOptions bopt; bopt.withPinyin = true; bopt.withEnglish = true;
    bopt.decoration = DecorationKind::Corners;
    auto bpro = exportPro(bs, bp, bopt, uuids);
    std::string bps = strOf(bpro);
    CHECK(writeFile(proPath + ".big3x.pro", bpro));
    // 审计 C①（批4-C）：装饰 fit 缩小时整页同缩，3x run fs
    // <= fitBlock 口径值（可能再被装饰 shrink 缩小），且远小于未缩 504。
    {
      int maxFs = 0;
      for (size_t pos = 0; (pos = bps.find("\\fs", pos)) != std::string::npos;
           pos += 3) {
        int v = std::atoi(bps.c_str() + pos + 3);
        if (v > maxFs) maxFs = v;
      }
      CHECK(maxFs > 0 && maxFs <= (int)(m.zhSize * 3.0 * 2.0) + 1);
    }
    CHECK(!has(bps, "\\fs504"));
    // .pptx：字号同样已缩（3x run 小于未缩的 252 单位 sz18900）
    PptxOptions bxopt; bxopt.withPinyin = true; bxopt.withEnglish = true;
    bxopt.decoration = DecorationKind::Corners;
    bxopt.translations = {{}, {"Holy Spirit", "Fill this place"}};
    auto bpptx = exportPptx(bs, bp, bxopt);
    std::string bxs = strOf(bpptx);
    CHECK(writeFile(pptxPath + ".big3x.pptx", bpptx));
    CHECK(!has(bxs, "sz=\"18900\""));
    CHECK(has(bxs, ">圣</a:t>") && has(bxs, ">灵请祢</a:t>"));
  }


  // ---- beta.2：下一句六位置 + 预览逐字位置/字体效果导出 ----
  {
    CHECK(nextLinePlacement("bottom",1280,720).align == TextAlign::Center);
    CHECK(nextLinePlacement("top",1280,720).top);
    CHECK(nextLinePlacement("bottom-left",1280,720).align == TextAlign::Left);
    CHECK(nextLinePlacement("bottom-right",1280,720).align == TextAlign::Right);
    CHECK(nextLinePlacement("top-left",1280,720).top);
    CHECK(nextLinePlacement("top-right",1280,720).align == TextAlign::Right);
    // beta.6 下一句防溢出：长句缩字号、超长截断省略、边距钳进画布
    {
      const std::string longLine(60, 'x');
      auto fit = fitNextLine(longLine, 36, 1140);
      CHECK(fit.fontSize < 36 && fit.fontSize >= 16);
      CHECK(nextLineTextUnits(fit.text) * fit.fontSize * 1.06 <= 1140.5);
      std::string cjk; for (int i=0;i<80;++i) cjk += "\xe4\xb8\xbb";
      auto fit2 = fitNextLine(cjk, 36, 1140);
      CHECK(fit2.text.size() < cjk.size());
      CHECK(nextLineTextUnits(fit2.text) * fit2.fontSize * 1.06 <= 1140.5);
      CHECK(nextLineDisplayText("abc").rfind("\xe4\xb8\x8b\xe4\xb8\x80\xe5\x8f\xa5 \xe2\x86\x92 abc",0)==0);
      CHECK(nextLineDisplayText(nextLineDisplayText("abc")) == nextLineDisplayText("abc"));
      auto place = nextLinePlacement("bottom",1280,720,0,0,0,900);
      CHECK(place.y >= 0 && place.y + 50 <= 720);
      auto place2 = nextLinePlacement("top",1280,720,2000,900,0,0);
      CHECK(place2.x + place2.w <= 1280.5 && place2.y + 50 <= 720);
    }
    CHECK(normalizeNextLinePos("bad") == "bottom");
    Song es; es.title = "Title";
    Section sec; sec.name = "主歌";
    sec.lines = {Line{"Hello world"}, Line{"Next line"}};
    es.sections = {sec};
    CharFormat f;
    f.colorHex = "#AA007F"; f.fontFamily = "KaiTi"; f.sizeScale = 1.2;
    f.offsetX = 12; f.offsetY = 8;
    f.strokeColorHex = "#00FF00"; f.strokeWidth = 6;
    f.shadowOn = true; f.shadowColorHex = "#0000FF";
    f.shadowOffset = 7; f.shadowRadius = 9; f.shadowOpacity = 0.5;
    f.gradientOn = true; f.gradientFromHex = "#FF0000";
    f.gradientToHex = "#FFFF00"; f.gradientAngle = 90;
    f.textTransform = 1; f.charSpacing = 3; f.lineHeight = 1.4;
    CHECK(applyCharFormat(es, 0, 0, 0, 5, f));
    PaginateOptions epo; epo.maxLinesPerPage = 1;
    auto ep = paginate(es, epo);
    CHECK(ep[1].sourceSections[0] == 0 && ep[1].sourceLines[0] == 0);
    ProOptions po; po.showNextLine = true; po.nextLinePos = "bottom-left";
    std::string ps = strOf(exportPro(es, ep, po, uuids));
    CHECK(has(ps, "\\dn16"));       // offsetY 8 -> RTF half-points
    CHECK(has(ps, "\\caps"));
    CHECK(has(ps, "\\red0\\green255\\blue0"));  // 逐字描边色进色表
    PptxOptions xo; xo.showNextLine = true; xo.nextLinePos = "bottom-left";
    std::string xs = strOf(exportPptx(es, ep, xo));
    CHECK(has(xs, "name=\"NextLine\""));
    CHECK(has(xs, "algn=\"l\""));
    CHECK(has(xs, "baseline=\"-"));
    CHECK(has(xs, "cap=\"all\""));
    CHECK(has(xs, "FF0000") && has(xs, "FFFF00"));
    CHECK(has(xs, "outerShdw"));
  }

  if (failures == 0) std::printf("ALL CHAR FORMAT EXPORT TESTS PASSED\\n");
  return failures ? 1 : 0;
}
