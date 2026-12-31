#include "lyriccore/pptx_export.hpp"
#include "lyriccore/layout_const.hpp"
#include "lyriccore/char_format.hpp"
#include "lyriccore/theme.hpp"  // rgbToHex
#include "lyriccore/zip.hpp"
#include "lyriccore/decoration.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pinyin.hpp"
#include "lyriccore/utf8.hpp"
#include "lyriccore/extras040.hpp"
#include "export_sanitize.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <utility>
namespace lyriccore {
namespace {

// ---------- XML helpers ----------
std::string esc(const std::string& sIn) {
  const std::string s = sanitizeUtf8(sIn);  // 非法UTF8/控制字先净化
  std::string o;
  for (char c : s) {
    switch (c) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      case '\'': o += "&apos;"; break;
      default:
        if (static_cast<unsigned char>(c) >= 0x20 || c == '\t') o += c;
    }
  }
  return o;
}
const char* kXmlDecl = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
const char* kNsA = "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\"";
const char* kNsP = "xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\"";
const char* kNsR = "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"";
const char* kRelBase = "http://schemas.openxmlformats.org/officeDocument/2006/relationships/";

// zip stored 写入见 lyriccore/zip.hpp（与 protheme_export 共用）。

// ---------- geometry (同 .pro，见 PRO_EXPORT_GAPS §4.2) ----------
constexpr double kMobileLine = 1.58;   // 手机 PowerPoint/WPS 单倍行距倍数
double boxH(double size, double geomMult) { return std::max(geomMult, kMobileLine) * size; }
using CharFormats = std::vector<std::optional<CharFormat>>;
const CharFormats& formatsAt(const Page& page, size_t i) {
  static const CharFormats kEmpty;
  return i < page.charFormats.size() ? page.charFormats[i] : kEmpty;
}
double charScaleAt(const CharFormats& fmts, size_t i) {
  if (i < fmts.size() && fmts[i] && fmts[i]->sizeScale &&
      std::isfinite(*fmts[i]->sizeScale) && *fmts[i]->sizeScale > 0)
    return std::clamp(*fmts[i]->sizeScale, 0.1, 3.0);
  return 1.0;
}
// 逐段字号倍率（ParaFormat.zhSizeScale，口径同 .pro）：歌名页不套、
// 非正按 1、!=1 即生效；整块随基准同缩，shrink 防溢出口径不变。
double paraZhScale(const Page& page) {
  if (page.isTitlePage) return 1.0;
  double v = page.format.zhSizeScale;
  return std::isfinite(v) ? std::clamp(v, 0.3, 3.0) : 1.0;
}
// 估宽（§4.2 fit_size）：汉字 1.02em、空格 0.32em、ASCII 0.54em、其余 1.02em；
// 逐字 sizeScale 乘入占宽（放大字整页 shrink 保证入框），无格式不变。
double estWidth(const std::string& text, double size,
                const CharFormats& fmts = {}) {
  double w = 0;
  auto cps = decodeUtf8(text);
  for (size_t i = 0; i < cps.size(); ++i)
    w += charCellEm(cps[i]) * 1.02 * size * charScaleAt(fmts, i);
  return w;
}
double fitWidth(const std::string& text, double size, double boxW, double step,
                double minSize, const CharFormats& fmts = {}) {
  size = std::isfinite(size) ? std::clamp(size, 0.5, 2000.0) : kBaseZhSizeAt720;
  if (std::isfinite(boxW) && boxW > 0 && step > 0) {
    const double w0 = estWidth(text, size, fmts);
    if (w0 > boxW && size > minSize) {
      const double target = size * boxW / w0;
      const double threshold = std::max(minSize, target);
      size -= step * std::ceil((size - threshold) / step);
    }
  }
  size = std::max(size, minSize);
  // 任务A 保入画布：极长行到下限仍超框时继续等比缩到刚好入框
  // （估宽与字号线性），不溢出左右。
  const double w = estWidth(text, size, fmts);
  if (w > boxW && w > 0 && boxW > 0) size *= boxW / w;
  return size;
}

struct Shape {
  std::string name, text, color, stroke;  // color/stroke: RRGGBB，stroke 空=无描边
  double x, y, w, h, size;                // 画布坐标；size 为画布单位字号
  bool bold = true;
  const char* align = "ctr";
  double strokePt = 0;
  bool italic = false;
  double lineHeight = 1.0;                 // lnSpc spcPct = lineHeight*100000
  std::optional<TextShadow> shadow;        // outerShdw（offset/radius 为 pt）
  bool fillRect = false;                   // 装饰矩形：实心填充、无文本
  // 逐字/逐句 run（空 = 单 run 用 shape 字段，旧路径逐字节不变）；
  // 非空时逐 run 成独立 a:r，几何/框高/行高余量不变。
  struct Run {
    std::string text, color;               // color: RRGGBB
    double size = 0;                       // 画布单位字号（已乘 sizeScale）
    bool bold = true, italic = false;
    std::optional<std::string> font;       // typeface；空用 options 字体
    double offsetX = 0, offsetY = 0;
    std::optional<std::string> stroke;
    std::optional<double> strokePt;
    std::optional<TextShadow> shadow;
    bool shadowOff = false;
    std::optional<std::pair<std::string,std::string>> gradient;
    bool gradientOff = false;
    std::optional<int> textTransform;
    std::optional<double> charSpacing;
  };
  std::vector<Run> runs;
  std::string prst = "rect";       // prstGeom（形状）
  std::string bgColor;             // 文本框背景 RRGGBB（段落标签）
  double fillAlpha = 1.0;
  std::string shapeStroke;         // 形状描边色 hex（空=无）
  double shapeStrokePt = 0;
  int shapeDash = 0;
  std::optional<std::pair<std::string, std::string>> gradFill;
};
const char* alignCode(TextAlign a) {
  return a == TextAlign::Left ? "l" : a == TextAlign::Right ? "r" : "ctr";
}
// 中文 shape（歌名/歌词）：样式全取 options（主题应用后即主题样式；
// 默认 options 时与旧硬编码 FFFFFF/000000/粗体/居中/1.5pt 一致）。
Shape zhShape(const PptxOptions& opt, const std::string& name,
              const std::string& text, double x, double y, double w, double h,
              double size) {
  Shape sh;
  sh.name = name; sh.text = text;
  sh.color = rgbToHex(opt.color); sh.stroke = rgbToHex(opt.strokeColor);
  sh.x = x; sh.y = y; sh.w = w; sh.h = h; sh.size = size;
  sh.bold = opt.bold; sh.italic = opt.italic;
  sh.align = alignCode(opt.align); sh.lineHeight = opt.lineHeight;
  sh.strokePt = opt.strokeWidthPt; sh.shadow = opt.shadow;
  return sh;
}
// 逐字/逐句多 run 填充（歌词/歌名/歌手共用，补丁 B 歌名页贯通）：
// 无有效格式时不填 runs，走旧单 run 路径逐字节不变；整行同值即单
// run 带覆盖。pptx 无渐变字段，逐字颜色照常生效（.pro 渐变让位
// 口径见 pro_export）。
void addRuns(Shape& sh, const std::string& text, const CharFormats& fmts,
             double baseSize, double canvasScale = 1.0) {
  if (fmts.empty()) return;
  auto runs = resolvedRuns(text, fmts);
  if (runs.size() == 1 && runs[0].plain()) return;
  if (runs.size() == 1) {
    sh.x += runs[0].offsetX * canvasScale;
    sh.y += runs[0].offsetY * canvasScale;
    if (runs[0].lineHeight) sh.lineHeight = *runs[0].lineHeight;
  }
  for (const auto& r : runs) {
    Shape::Run run;
    run.text = r.text;
    run.color = r.color ? rgbToHex(*r.color) : sh.color;
    run.size = baseSize * r.sizeScale;
    run.bold = r.bold.value_or(sh.bold);
    run.italic = r.italic.value_or(sh.italic);
    run.font = r.fontFamily;
    run.offsetX = r.offsetX * canvasScale;
    run.offsetY = r.offsetY * canvasScale;
    if (r.strokeColor) run.stroke = rgbToHex(*r.strokeColor);
    if (r.strokeWidth) run.strokePt = *r.strokeWidth * run.size / 100.0 * 0.75;
    if (r.shadowOn && *r.shadowOn) {
      TextShadow shd; shd.angle = r.shadowAngle.value_or(315);
      shd.offset = r.shadowOffset.value_or(5) * 0.75;
      shd.radius = r.shadowRadius.value_or(5) * 0.75;
      shd.opacity = r.shadowOpacity.value_or(0.75);
      shd.color = r.shadowColor.value_or(Rgb{0,0,0}); run.shadow = shd;
    } else if (r.shadowOn) run.shadowOff = true;
    if (r.gradientOn && *r.gradientOn && r.gradientFrom && r.gradientTo)
      run.gradient = {rgbToHex(*r.gradientFrom), rgbToHex(*r.gradientTo)};
    else if (r.gradientOn) run.gradientOff = true;
    run.textTransform = r.textTransform;
    run.charSpacing = r.charSpacing;
    sh.runs.push_back(run);
  }
}
struct Ctx {
  PptxOptions opt;  // 副本：逐页覆盖可改
  double s;                 // canvasH/720
  double emuX, emuY;        // EMU per canvas unit
  double ptPerUnit;         // pt per canvas unit
  double songTextW = 0, songBlockH = 0;  // 装饰全歌统一基准
  long long emu(double v, double per) const { return std::llround(v * per); }
  long long sz100(double sizeUnits) const { return std::llround(sizeUnits * ptPerUnit * 100.0); }
};

std::string shapeXml(const Ctx& ctx, const Shape& sh, int id) {
  std::string o = "<p:sp><p:nvSpPr><p:cNvPr id=\"" + std::to_string(id) + "\" name=\"" +
                  esc(sh.name) + "\"/><p:cNvSpPr txBox=\"1\"/><p:nvPr/></p:nvSpPr><p:spPr>";
  o += "<a:xfrm><a:off x=\"" + std::to_string(ctx.emu(sh.x, ctx.emuX)) + "\" y=\"" +
       std::to_string(ctx.emu(sh.y, ctx.emuY)) + "\"/><a:ext cx=\"" +
       std::to_string(ctx.emu(sh.w, ctx.emuX)) + "\" cy=\"" +
       std::to_string(ctx.emu(sh.h, ctx.emuY)) + "\"/></a:xfrm>";
  o += "<a:prstGeom prst=\"" + sh.prst + "\"><a:avLst/></a:prstGeom>";
  auto alphaXml = [](double a) {
    return a < 0.999 ? "<a:alpha val=\"" +
        std::to_string(std::llround(a * 100000.0)) + "\"/>" : std::string();
  };
  if (sh.gradFill)
    o += "<a:gradFill rotWithShape=\"1\"><a:gsLst>"
         "<a:gs pos=\"0\"><a:srgbClr val=\"" + sh.gradFill->first + "\">" +
         alphaXml(sh.fillAlpha) + "</a:srgbClr></a:gs>"
         "<a:gs pos=\"100000\"><a:srgbClr val=\"" + sh.gradFill->second + "\">" +
         alphaXml(sh.fillAlpha) + "</a:srgbClr></a:gs></a:gsLst>"
         "<a:lin ang=\"5400000\" scaled=\"1\"/></a:gradFill>";
  else if (sh.fillRect)
    o += "<a:solidFill><a:srgbClr val=\"" + sh.color + "\">" +
         alphaXml(sh.fillAlpha) + "</a:srgbClr></a:solidFill>";
  else if (!sh.bgColor.empty())
    o += "<a:solidFill><a:srgbClr val=\"" + sh.bgColor +
         "\"/></a:solidFill>";
  else
    o += "<a:noFill/>";
  if (!sh.shapeStroke.empty() && sh.shapeStrokePt > 0) {
    static const char* kDash[4] = {"solid", "dash", "sysDot", "lgDash"};
    o += "<a:ln w=\"" + std::to_string(std::llround(sh.shapeStrokePt * 12700.0)) +
         "\"><a:solidFill><a:srgbClr val=\"" + sh.shapeStroke +
         "\"/></a:solidFill><a:prstDash val=\"" +
         kDash[std::clamp(sh.shapeDash, 0, 3)] + "\"/></a:ln>";
  } else o += "<a:ln><a:noFill/></a:ln>";
  o += "</p:spPr><p:txBody>";
  // spAutoFit=展开以适应文本（不自动缩字）；框高已含 1.58 行高余量，正常不扩张
  o += "<a:bodyPr wrap=\"square\" anchor=\"ctr\" lIns=\"0\" tIns=\"0\" rIns=\"0\" bIns=\"0\">"
       "<a:spAutoFit/></a:bodyPr><a:lstStyle/><a:p><a:pPr algn=\"";
  o += sh.align;
  // lnSpc 照 Electron ebParaXml：spcPct = lh*100000（默认 1.0 -> 100000，旧值）
  o += "\"><a:lnSpc><a:spcPct val=\"" +
       std::to_string(std::llround(sh.lineHeight * 100000.0)) +
       "\"/></a:lnSpc></a:pPr>";
  // 逐字多 run：每 run 独立 a:r（颜色/粗斜/字号/字体各自）；描边宽随
  // run 字号等比（同 .pro 铁律），阴影全 run 共用 shape 设置。
  std::vector<Shape::Run> runs = sh.runs;
  if (runs.empty())
    runs.push_back({sh.text, sh.color, sh.size, sh.bold, sh.italic,
                    std::nullopt});
  for (const auto& run : runs) {
  o += "<a:r><a:rPr lang=\"zh-CN\" sz=\"";
  o += std::to_string(ctx.sz100(run.size));
  o += "\"";
  if (run.bold) o += " b=\"1\"";
  if (run.italic) o += " i=\"1\"";
  {
    const double spc = run.charSpacing.value_or(ctx.opt.charSpacing) +
                       (sh.runs.size() > 1 ? run.offsetX / ctx.s : 0);
    if (spc != 0 && (sh.name == "Lyrics" || sh.name == "Title"))
      o += " spc=\"" + std::to_string(std::llround(spc * 100)) + "\"";
  }
  if (sh.runs.size() > 1 && run.offsetY != 0 && run.size > 0)
    o += " baseline=\"" +
         std::to_string(std::llround(-run.offsetY / run.size * 100000.0)) +
         "\"";
  // 审计 F13：大小写只作用歌词/歌名（同 .pro），拼音/英文/歌手/
  // 标签/下一句不套；2=全小写、3=首字母大写为真文本变换（下方），
  // 不再用 cap=small 冒充小写、3 不再无映射。
  const bool capScope = sh.name == "Lyrics" || sh.name == "Title";
  const int transform = run.textTransform.value_or(ctx.opt.textTransform);
  if (capScope && transform == 1) o += " cap=\"all\"";
  o += " dirty=\"0\">";
  double runStrokePt = run.strokePt.value_or(
      sh.size > 0 ? sh.strokePt * run.size / sh.size : sh.strokePt);
  const std::string runStroke = run.stroke.value_or(sh.stroke);
  if (!runStroke.empty() && runStrokePt > 0) {
    o += "<a:ln w=\"" + std::to_string(std::llround(runStrokePt * 12700.0)) +
         "\"><a:solidFill><a:srgbClr val=\"" + runStroke + "\"/></a:solidFill></a:ln>";
  }
  if ((run.gradient || (ctx.opt.gradient && !run.gradientOff)) &&
      (sh.name == "Lyrics" || sh.name == "Title")) {
    const std::string g0 = run.gradient ? run.gradient->first
                                        : rgbToHex(ctx.opt.gradient->start);
    const std::string g1 = run.gradient ? run.gradient->second
                                        : rgbToHex(ctx.opt.gradient->end);
    o += "<a:gradFill rotWithShape=\"1\"><a:gsLst>"
         "<a:gs pos=\"0\"><a:srgbClr val=\"" + g0 + "\"/></a:gs>"
         "<a:gs pos=\"100000\"><a:srgbClr val=\"" + g1 + "\"/></a:gs>"
         "</a:gsLst><a:lin ang=\"" +
         std::to_string(std::llround(
             (ctx.opt.gradient ? ctx.opt.gradient->angle : 315) * 60000.0)) +
         "\" scaled=\"1\"/></a:gradFill>";
  }
  else
    o += "<a:solidFill><a:srgbClr val=\"" + run.color + "\"/></a:solidFill>";
  if (run.shadow || (sh.shadow && !run.shadowOff)) {
    const TextShadow& runShadow = run.shadow ? *run.shadow : *sh.shadow;
    // outerShdw 照 Electron ebRunXml：blurRad/dist 为 pt*12700 EMU，
    // dir 为角度*60000，alpha 为 opacity*100000；子元素顺序 ln->solidFill
    // ->effectLst->latin 符合 CT_TextCharacterProperties 序列。
    const TextShadow& s = runShadow;
    double angle = std::fmod(s.angle, 360.0);
    if (angle < 0) angle += 360.0;
    o += "<a:effectLst><a:outerShdw blurRad=\"" +
         std::to_string(std::llround(s.radius * 12700.0)) + "\" dist=\"" +
         std::to_string(std::llround(s.offset * 12700.0)) + "\" dir=\"" +
         std::to_string(std::llround(angle * 60000.0)) +
         "\" rotWithShape=\"0\"><a:srgbClr val=\"" + rgbToHex(s.color) +
         "\"><a:alpha val=\"" +
         std::to_string(std::llround(s.opacity * 100000.0)) +
         "\"/></a:srgbClr></a:outerShdw></a:effectLst>";
  }
  std::string font = esc(run.font.value_or(ctx.opt.fontName));
  std::string runText = run.text;
  if (capScope && transform == 2) {
    for (char& c : runText)
      if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  } else if (capScope && transform == 3) {
    bool wordStart = true;
    for (char& c : runText) {
      if (c >= 'a' && c <= 'z' && wordStart) c = char(c - 'a' + 'A');
      wordStart = !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
                  !(c >= '0' && c <= '9') && (unsigned char)c < 0x80;
    }
  }
  o += "<a:latin typeface=\"" + font + "\"/><a:ea typeface=\"" + font +
       "\"/><a:cs typeface=\"" + font + "\"/></a:rPr><a:t>" + esc(runText) +
       "</a:t></a:r>";
  }  // runs
  o += "<a:endParaRPr lang=\"zh-CN\" sz=\"" + std::to_string(ctx.sz100(sh.size)) +
       "\"/></a:p></p:txBody></p:sp>";
  return o;
}
std::string grpSpPr() {
  return "<p:nvGrpSpPr><p:cNvPr id=\"1\" name=\"\"/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr>"
         "<p:grpSpPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"0\" cy=\"0\"/>"
         "<a:chOff x=\"0\" y=\"0\"/><a:chExt cx=\"0\" cy=\"0\"/></a:xfrm></p:grpSpPr>";
}
std::string slideXml(const Ctx& ctx, const std::vector<Shape>& shapes) {
  std::string o = kXmlDecl;
  o += "<p:sld "; o += kNsA; o += " "; o += kNsP; o += " "; o += kNsR;
  o += "><p:cSld><p:bg><p:bgPr>";
  if (!ctx.opt.backgroundImage.empty())
    o += "<a:blipFill rotWithShape=\"1\"><a:blip r:embed=\"rId3\"/>"
         "<a:stretch><a:fillRect/></a:stretch></a:blipFill>";
  else
    o += "<a:solidFill><a:srgbClr val=\"000000\"/></a:solidFill>";
  o += "<a:effectLst/></p:bgPr></p:bg><p:spTree>";
  o += grpSpPr();
  int id = 2;
  for (const auto& sh : shapes) o += shapeXml(ctx, sh, id++);
  o += "</p:spTree></p:cSld><p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr></p:sld>";
  return o;
}

// 逐字拼音层：cw=charCellEm*zh（2026-12-31 中英混排修复，ASCII
// 0.54em/空格 0.32em/汉字 1.0em，与 .pro/预览共用 core 几何）。
// 任务A 成组联动：左右内缩 inset=zh*3/84 随中文字号等比，bounds
// x=cx+inset、w=cw-2inset，音节上限同扣 2inset，框高>=1.32pin
// （boxH 手机行高余量 1.58 倍，见 boxH）。
void addPinyinLayer(const Ctx& ctx, std::vector<Shape>& shapes, const std::string& line,
                    double y, double zh, double pin,
                    const CharFormats& fmts = {}) {
  auto chars = pinyinPerChar(line, PinyinOptions{ctx.opt.pinyinWithTone});
  auto cps = decodeUtf8(line);
  auto cwOf = [&](size_t i) {
    // 逐字字号倍率进字格宽，拼音仍居中于该字正上方（紧贴铁律）；
    // 审计 C②：字距同进槽宽（spc 同值），空格格不加。
    double cell = zh * charScaleAt(fmts, i);
    const char32_t cp = i < cps.size() ? cps[i] : U' ';
    return cell * charCellEm(cp) +
           (cp == U' ' ? 0.0 : ctx.opt.charSpacing * ctx.s);
  };
  double lineW = 0;
  for (size_t i = 0; i < chars.size(); ++i) lineW += cwOf(i);
  // 审计 C②：起点随 align+边距（中文框同界），不恒画布中心。
  const double marginX = 70 * ctx.s + ctx.opt.marginL * ctx.s;
  const double boxW = ctx.opt.canvasW - 140 * ctx.s -
                      (ctx.opt.marginL + ctx.opt.marginR) * ctx.s;
  double cx = ctx.opt.align == TextAlign::Left ? marginX
            : ctx.opt.align == TextAlign::Right ? marginX + boxW - lineW
            : marginX + boxW / 2 - lineW / 2;
  // 全行统一拼音字号（1.1.1，与 .pro/预览同一口径）。
  const double inset = zh * 3.0 / kAuxRatioBaseZh;
  double linePs = pin;
  for (size_t i = 0; i < chars.size(); ++i)
    if (!chars[i].py.empty()) {
      double syllChars = static_cast<double>(
          std::max<size_t>(1, charCount(chars[i].py)));
      linePs = std::min(linePs,
                        (cwOf(i) - 2 * inset) / (syllChars * 0.68));
    }
  for (size_t i = 0; i < chars.size(); ++i) {
    double cw = cwOf(i);
    if (!chars[i].py.empty()) {
      double ps = linePs;
      const double offX = i < fmts.size() && fmts[i] && fmts[i]->offsetX
                              ? *fmts[i]->offsetX * ctx.s : 0;
      const double offY = i < fmts.size() && fmts[i] && fmts[i]->offsetY
                              ? *fmts[i]->offsetY * ctx.s : 0;
      // 拼音描边可选默认关（auxStrokeOn）：关时 strokePt=0 不写 a:ln
      shapes.push_back({"Pinyin", chars[i].py, "FFD54F", "402900",
                        cx + inset + offX, y + offY, cw - 2 * inset,
                        boxH(pin, kPinBoxRatio), ps,
                        true, "ctr", ctx.opt.auxStrokeOn ? 0.75 : 0.0,
                        false, 1.0, std::nullopt, false, {}});
    }
    cx += cw;
  }
}

std::string translationAt(const PptxOptions& opt, size_t page, size_t line) {
  if (!opt.withEnglish || page >= opt.translations.size()) return "";
  if (line >= opt.translations[page].size()) return "";
  return trim(opt.translations[page][line]);
}

struct PageLayout {
  std::vector<Shape> shapes;
  std::string notes;
  Ctx ctx;  // 审计 F13：本页有效 ctx（逐页主题），写出时用它不用全局
  PageLayout() : ctx{PptxOptions{}, 1, 1, 1, 1} {}
};

// 装饰矩形（几何同 .pro/预览 decoration.hpp，随字号缩放）；Frame 只画
// 上下左右四边细矩形近似边框。插入 shapes 头部（文本之前）。
DecoFit addDecorations(const Ctx& ctx, std::vector<Shape>& shapes, double top,
                    double total, double zh, double textW, bool isTitle = false) {
  DecoFit fit;
  if (ctx.opt.decoration == DecorationKind::None) return fit;
  const bool own = isTitle && !ctx.opt.titleFollowsSongRule;
  // 纵向以本页块中心对称（疑点 2）；跟随全歌时装饰字号恒歌词基准
  // （歌名大字不参与，双直线严格统一，疑点 3）。
  fit = fitDecorationCentered(ctx.opt.decoration, ctx.opt.canvasW,
                         ctx.opt.canvasH, top, total,
                         own ? total
                           : (ctx.songBlockH > 0 ? ctx.songBlockH : total),
                         own ? zh : ctx.opt.baseZhSizeAt720 * ctx.s,
                         own ? textW
                           : (ctx.songTextW > 0 ? ctx.songTextW : textW));
  const auto& g = fit.geometry;
  std::vector<Shape> deco;
  for (const auto& r : g.rects) {
    auto mk = [&](double x, double y, double w, double h) {
      // 审计 C①：装饰色随主题文字色（预览/.pro 同口径），不恒白；
      // Frame 边框同色（.pro Frame 样件黑半透，pptx 近似四边同主题色）。
      Shape sh; sh.name = r.name; sh.color = rgbToHex(ctx.opt.color);
      sh.fillAlpha = 200.0 / 255.0;
      sh.x = x; sh.y = y;
      sh.w = w; sh.h = h; sh.size = 1; sh.fillRect = true; deco.push_back(sh);
    };
    if (r.isFrame) {
      const double t = r.thickness, x0 = r.cx - r.length / 2, y0 = r.cy - g.frameH / 2;
      mk(x0, y0, r.length, t); mk(x0, y0 + g.frameH - t, r.length, t);
      mk(x0, y0, t, g.frameH); mk(x0 + r.length - t, y0, t, g.frameH);
    } else if (r.rotation == 90) {
      mk(r.cx - r.length / 2, r.cy - r.thickness / 2, r.length, r.thickness);
    } else {
      mk(r.cx - r.thickness / 2, r.cy - r.length / 2, r.thickness, r.length);
    }
  }
  shapes.insert(shapes.begin(), deco.begin(), deco.end());
  return fit;
}
PageLayout layoutTitlePage(const Ctx& ctx, const Song& song, const Page& page,
                           size_t pageIdx, size_t pageCount) {
  const double s = ctx.s, W = ctx.opt.canvasW, H = ctx.opt.canvasH;
  std::string title = page.lines.empty() ? song.title : page.lines[0];
  std::string artist = page.lines.size() > 1 ? page.lines[1] : song.artist;
  // 歌名/歌手逐字格式（补丁 B）：优先 Page.charFormats 透传值，
  // 手工构造 Page 缺项时回退 Song 字段。
  CharFormats titleFmts = page.lines.empty() ? song.titleCharFormats
                                             : formatsAt(page, 0);
  CharFormats artistFmts = page.lines.size() > 1 ? formatsAt(page, 1)
                                                 : song.artistCharFormats;
  const double effTitle = maxCharSizeScale(titleFmts);
  const double effArtist = maxCharSizeScale(artistFmts);
  std::string en = translationAt(ctx.opt, pageIdx, 0);
  bool hasPin = ctx.opt.withPinyin, hasEn = !en.empty(), hasArtist = !artist.empty();
  double boxW = W - 140 * s - (ctx.opt.marginL + ctx.opt.marginR) * s, x = 70 * s + ctx.opt.marginL * s;
  // 歌名单行 120（样件 115-130，2026-12-31）；拼音/英文按
  // 36/84、48/84 比例随基准（与 .pro 同口径，zh=120 时
  // pin≈42.9/en≈57.1，即 zh*5/14、zh*10/21），歌手 zh*44/110。
  double zh = kTitleZhSingleAt720 * s * (ctx.opt.titleSizeScale > 0 ? ctx.opt.titleSizeScale : 1.0) * ctx.opt.baseZhSizeAt720 / kBaseZhSizeAt720;
  auto sizes = [&] {
    return std::array<double, 4>{zh, hasPin ? zh * 5.0 / 14.0 : 0,
                                 hasEn ? zh * 10.0 / 21.0 : 0,
                                 hasArtist ? zh * 44.0 / 110.0 : 0};
  };
  auto total = [&] {
    auto [z, pin, e, art] = sizes();
    double t = boxH(z * effTitle, kZhBoxRatio);  // 放大字框高按最大倍率
    // 间隙随歌名字号等比（任务A，同 fitBlock gap*ForZh 口径）
    if (pin > 0) t += boxH(pin, kPinBoxRatio) + gapAfterPinyinForZh(z);
    if (e > 0) t += gapAfterLyricsForZh(z) + boxH(e, kEnBoxRatio);
    if (art > 0) t += lineGapForZh(z) + boxH(art * effArtist, kZhBoxRatio);
    return t;
  };
  double limit = std::min(H * 0.92, H - 80 * s);
  // 放大时预留装饰上下间距+安全边距（同 fitBlock 口径），包住整块。
  auto limitFor = [&] {
    if (effTitle <= 1.0 && effArtist <= 1.0) return limit;
    const double k = std::clamp(zh / (kBaseZhSizeAt720 * s), 0.4, 2.5);
    return std::min(limit, H - 56 * s - 2.0 * (30.0 * s * k + 12.0 * s));
  };
  for (int g = 0; total() > limitFor() && zh > 26 * s && g < 64; ++g) {
    const double lim = limitFor(), tot = total();
    zh = std::max(26 * s, zh * std::min(0.98, lim / tot));
  }
  for (int g = 0; total() > limitFor() && zh > 1.0 && g < 64; ++g)
    zh *= 0.95;
  zh = fitWidth(title, zh, boxW, 2 * s, 26 * s, titleFmts);
  auto [z, pin, e, art] = sizes();
  if (e > 0) e = fitWidth(en, e, boxW, 2 * s, 18 * s);
  if (art > 0) art = fitWidth(artist, art, boxW, 2 * s, 18 * s, artistFmts);
  double y = std::max(10 * s, (H - 56 * s - total()) / 2);
  PageLayout out;
  addDecorations(ctx, out.shapes, y, total(), z,
                 std::max(estWidth(title, z, titleFmts),
                          art > 0 ? estWidth(artist, art, artistFmts) : 0.0),
                 true);
  if (pin > 0) { addPinyinLayer(ctx, out.shapes, title, y, z, pin, titleFmts); y += boxH(pin, kPinBoxRatio) + gapAfterPinyinForZh(z); }
  Shape titleShape = zhShape(ctx.opt, "Title", title, x, y, boxW,
                             boxH(z * effTitle, kZhBoxRatio), z);
  addRuns(titleShape, title, titleFmts, z, ctx.s);  // 歌名逐字多 run
  out.shapes.push_back(titleShape);
  y += boxH(z * effTitle, kZhBoxRatio);
  if (e > 0) {
    y += gapAfterLyricsForZh(z);
    out.shapes.push_back({"English", en, "ADE7FF", "001F40", x, y, boxW, boxH(e, kEnBoxRatio), e,
                          true, alignCode(ctx.opt.align),
                          ctx.opt.auxStrokeOn ? 0.75 : 0.0, false,
                          ctx.opt.lineHeight, std::nullopt, false, {}});
    y += boxH(e, kEnBoxRatio);
  }
  if (art > 0) {
    y += lineGapForZh(z);
    // 歌手：恒灰色不粗体，描边宽为歌词的 2/3（默认 1.0pt，旧值）；
    // 斜体/对齐/行距/阴影跟 options。
    Shape artistShape = zhShape(ctx.opt, "Artist", artist, x, y, boxW,
                                boxH(art * effArtist, kZhBoxRatio), art);
    artistShape.color = "D9D9D9"; artistShape.bold = false;
    artistShape.strokePt = ctx.opt.strokeWidthPt * 2.0 / 3.0;
    addRuns(artistShape, artist, artistFmts, art, ctx.s);  // 歌手逐字多 run
    out.shapes.push_back(artistShape);
    y += boxH(art * effArtist, kZhBoxRatio);
  }
  // 审计 F12：歌名页第 3 行起此前静默丢弃（.pro 全写）——以歌手
  // 字号续排，逐字格式同透传；超画布时 spAutoFit 展开兜底不丢字。
  for (size_t li = 2; li < page.lines.size(); ++li) {
    if (page.lines[li].empty()) continue;
    double extra = art > 0 ? art : zh * 44.0 / 110.0;  // 歌手比例不变
    y += zh * 8.0 / kBaseZhSizeAt720;
    Shape extraShape = zhShape(ctx.opt, "TitleExtra", page.lines[li], x, y,
                               boxW, boxH(extra, kZhBoxRatio), extra);
    extraShape.color = "D9D9D9"; extraShape.bold = false;
    addRuns(extraShape, page.lines[li], formatsAt(page, li), extra, ctx.s);
    out.shapes.push_back(extraShape);
    y += boxH(extra, kZhBoxRatio);
  }
  out.notes = "段落：歌名页\n歌名：" + song.title;
  if (!song.artist.empty()) out.notes += "\n歌手：" + song.artist;
  out.notes += "\n页码：" + std::to_string(pageIdx + 1) + "/" + std::to_string(pageCount);
  return out;
}

PageLayout layoutLyricPage(const Ctx& ctx, const Song& song, const Page& page,
                           size_t pageIdx, size_t pageCount,
                           bool firstOfSection = true) {
  const double s = ctx.s, W = ctx.opt.canvasW, H = ctx.opt.canvasH;
  int n = static_cast<int>(page.lines.size());
  bool hasPin = ctx.opt.withPinyin && !page.isScrollPage, hasEn = false;
  for (int i = 0; i < n; ++i) hasEn = hasEn || !translationAt(ctx.opt, pageIdx, i).empty();
  double boxW = W - 140 * s - (ctx.opt.marginL + ctx.opt.marginR) * s, x = 70 * s + ctx.opt.marginL * s;
  // fitBlock 同源比例起步，再按含 1.58 行高余量的真实框高复核 shrink
  // （fitBlock 本身用 1.15 中文框高、不含层间隙，直接用会低估 PPT 占用）。
  // 逐字倍率防护（补丁 B）：与 .pro/预览同一 fitBlock 最大倍率口径。
  const double effScale = maxCharSizeScale(page);
  double zh = n > 0 ? fitBlock(H, n, ctx.opt.baseZhSizeAt720 * s * paraZhScale(page),
                               hasPin, hasEn, 26.0, 0.0, 0.0, effScale, ctx.opt.marginT,
                               ctx.opt.marginB, ctx.opt.paraSpacing).zhSize
                    : ctx.opt.baseZhSizeAt720 * s;
  auto pinOf = [&] { return hasPin ? zh * 34.0 / kAuxRatioBaseZh : 0.0; };
  auto enOf = [&] { return hasEn ? zh * 42.0 / kAuxRatioBaseZh : 0.0; };
  auto total = [&] {
    if (n == 0) return 0.0;
    double per = boxH(zh * effScale, kZhBoxRatio);  // 放大字框高按最大倍率
    // 间隙随 zh 等比（任务A，同 fitBlock）；paraSpacing 为用户
    // 显式段距、按画布 s 计，不随字号自动变。
    if (hasPin) per += boxH(pinOf(), kPinBoxRatio) + gapAfterPinyinForZh(zh);
    if (hasEn) per += gapAfterLyricsForZh(zh) + boxH(enOf(), kEnBoxRatio);
    return per * n + (lineGapForZh(zh) + ctx.opt.paraSpacing * s) * (n - 1);
  };
  double limit = std::min({H * 0.92, H - 80 * s,
      H - (std::max(0.0, ctx.opt.marginT) +
           std::max(0.0, ctx.opt.marginB)) * s});  // 边距进限高
  auto limitFor = [&] {  // 放大时预留装饰间距+安全边距（同 fitBlock）
    if (effScale <= 1.0) return limit;
    const double k = std::clamp(zh / (kBaseZhSizeAt720 * s), 0.4, 2.5);
    return std::min(limit, H - 56 * s - 2.0 * (30.0 * s * k + 12.0 * s));
  };
  for (int g = 0; total() > limitFor() && zh > 26 * s && g < 64; ++g) {
    const double lim = limitFor(), tot = total();
    zh = std::max(26 * s, zh * std::min(0.98, lim / tot));
  }
  for (int g = 0; total() > limitFor() && zh > 1.0 && g < 64; ++g)
    zh *= 0.95;
  double pin = pinOf(), en = enOf();
  // 单行歌词垂直居中（beta.6）：不预留 56s 偏移，整块中心=画布中心
  // （上下边距差折半，与 .pro 同口径）；多行保留原预留。
  auto centeredY = [&] {
    return n == 1 ? std::max(0.0, (H - total()) / 2 +
                                 (ctx.opt.marginT - ctx.opt.marginB) * s / 2)
                  : std::max(10 * s, (H - 56 * s - total()) / 2);
  };
  double y = centeredY();
  PageLayout out;
  double textW = 0;
  for (size_t i = 0; i < page.lines.size(); ++i)
    textW = std::max(textW, estWidth(page.lines[i], zh, formatsAt(page, i)));
  {
    // 审计 C①：先探装饰 fit，缩小则整页字号同比例缩后重算 y/装饰，
    // 装饰不压拼音（与 .pro/预览同口径）。探针不入 shapes。
    std::vector<Shape> probe;
    const double decoZh = ctx.opt.baseZhSizeAt720 * s;
    DecoFit fit = addDecorations(ctx, probe, y, total(), zh, textW);
    if (fit.shrunk && decoZh > 0) {
      const double f = fit.zhSize / decoZh;
      if (f > 0 && f < 1.0) {
        zh *= f; pin = pinOf(); en = enOf(); textW *= f;
        y = centeredY();
      }
    }
  }
  addDecorations(ctx, out.shapes, y, total(), zh, textW);
  double zhPage = zh;  // 整页统一字号（疑点 4，同 .pro）
  for (size_t i = 0; i < page.lines.size(); ++i)
    zhPage = std::min(zhPage, fitWidth(page.lines[i], zh,
        decorationTextBoxWidth(ctx.opt.decoration, W, H, zh), 2 * s, 26 * s,
        formatsAt(page, i)));
  for (int i = 0; i < n; ++i) {
    const std::string& line = page.lines[i];
    double zhActual = zhPage;
    const CharFormats& fmts = formatsAt(page, (size_t)i);
    if (hasPin) {
      // 拼音层高按 pin（非 shrink 后）计，与整块 total 一致；定位 cw 用 zhActual
      addPinyinLayer(ctx, out.shapes, line, y, zhActual, pin * zhActual / zh,
                     fmts);
      y += boxH(pin, kPinBoxRatio) + gapAfterPinyinForZh(zh);
    }
    Shape zhSh = zhShape(ctx.opt, "Lyrics", line, x, y, boxW,
                         boxH(zh * effScale, kZhBoxRatio), zhActual);
    // 逐字/逐句多 run（addRuns）；框高已含最大倍率（见 total）。
    addRuns(zhSh, line, fmts, zhActual, s);
    if (page.format.customized) {
      zhSh.align = page.format.alignment == 0 ? "l"
                   : page.format.alignment == 1 ? "r" : "ctr";
      zhSh.lineHeight = page.format.lineHeightMultiple;
    }
    out.shapes.push_back(zhSh);
    y += boxH(zh * effScale, kZhBoxRatio);
    if (hasEn) {
      y += gapAfterLyricsForZh(zh);
      std::string t = translationAt(ctx.opt, pageIdx, i);
      if (!t.empty()) {
        double enActual = fitWidth(t, en, boxW, 2 * s, 18 * s);
        out.shapes.push_back({"English", t, "ADE7FF", "001F40", x, y, boxW, boxH(en, kEnBoxRatio),
                              enActual, true, alignCode(ctx.opt.align),
                              ctx.opt.auxStrokeOn ? 0.75 : 0.0,
                              false, ctx.opt.lineHeight, std::nullopt, false, {}});
      }
      y += boxH(en, kEnBoxRatio);
    }
    if (i + 1 < n) y += lineGapForZh(zh) + ctx.opt.paraSpacing * s;
  }
  if (!page.sectionName.empty() && firstOfSection) {
    // 差异化配色（beta.7）：页角标签底色按段落类解析（与预览/.pro
    // 分组色同源），文字色对比不足自动黑/白保可读。
    std::map<std::string, std::array<double, 3>> overrides;
    for (const auto& [k, v] : ctx.opt.labelClassColors)
      overrides[k] = {v.r, v.g, v.b};
    if (ctx.opt.labelBgColor &&
        overrides.find("other") == overrides.end() &&
        !classifySectionLabel(page.sectionName).found &&
        !classifySectionMarker(page.sectionName).found)
      overrides["other"] = {ctx.opt.labelBgColor->r,
                            ctx.opt.labelBgColor->g,
                            ctx.opt.labelBgColor->b};
    double br = 0, bgc = 0, bb = 0;
    resolveSectionLabelColor(page.sectionName, overrides, &br, &bgc, &bb);
    const Rgb labBg{br, bgc, bb};
    const Rgb pref = ctx.opt.labelTextColor ? *ctx.opt.labelTextColor
                                            : Rgb{1, 1, 1};
    const auto fg = readableLabelTextColor(
        {labBg.r, labBg.g, labBg.b}, {pref.r, pref.g, pref.b});
    // 标签框 expand-to-fit：长段落名框向左展开（右缘锚定），展开到
    // 可用宽仍放不下才缩字号，绝不裁字/溢出画布；框高 >=1.45 倍
    // 字号留 descender，整框钳进画布。
    const std::string labText =
        localizedSectionLabel(page.sectionName, ctx.opt.labelLang);
    const double labNeed =
        nextLineTextUnits(labText) * 16 * s * 1.06 + 24 * s;
    const double labW =
        std::min(std::max(260 * s, labNeed), std::max(60 * s, W - 140 * s));
    const auto labFit = fitNextLine(labText, 16 * s, labW - 24 * s);
    const double labH = std::max(30 * s, labFit.fontSize * 1.45);
    Shape lab{"SectionLabel", labFit.text,
              rgbToHex(Rgb{fg[0], fg[1], fg[2]}),
              "", W - 70 * s - labW,
              std::max(0.0, H - 10 * s - labH), labW, labH,
              labFit.fontSize,
              false, "r", 0, false, 1.0, std::nullopt, false, {}};
    lab.bgColor = rgbToHex(labBg);
    out.shapes.push_back(lab);
  }
  out.notes = "段落：" + (page.sectionName.empty() ? std::string("（无）") : page.sectionName);
  out.notes += "\n歌名：" + song.title;
  out.notes += "\n页码：" + std::to_string(pageIdx + 1) + "/" + std::to_string(pageCount);
  if (n > 0) {
    out.notes += "\n歌词：";
    for (const auto& ln : page.lines) out.notes += "\n" + ln;
  }
  return out;
}

// ---------- fixed parts: theme / master / layout / notesMaster ----------
std::string themeXml(const std::string& font) {
  std::string f = esc(font);
  std::string o = kXmlDecl;
  o += "<a:theme "; o += kNsA; o += " name=\"Office Theme\"><a:themeElements>";
  o += "<a:clrScheme name=\"Office\">"
       "<a:dk1><a:sysClr val=\"windowText\" lastClr=\"000000\"/></a:dk1>"
       "<a:lt1><a:sysClr val=\"window\" lastClr=\"FFFFFF\"/></a:lt1>"
       "<a:dk2><a:srgbClr val=\"44546A\"/></a:dk2>"
       "<a:lt2><a:srgbClr val=\"E7E6E6\"/></a:lt2>"
       "<a:accent1><a:srgbClr val=\"4472C4\"/></a:accent1>"
       "<a:accent2><a:srgbClr val=\"ED7D31\"/></a:accent2>"
       "<a:accent3><a:srgbClr val=\"A5A5A5\"/></a:accent3>"
       "<a:accent4><a:srgbClr val=\"FFC000\"/></a:accent4>"
       "<a:accent5><a:srgbClr val=\"5B9BD5\"/></a:accent5>"
       "<a:accent6><a:srgbClr val=\"70AD47\"/></a:accent6>"
       "<a:hlink><a:srgbClr val=\"0563C1\"/></a:hlink>"
       "<a:folHlink><a:srgbClr val=\"954F72\"/></a:folHlink></a:clrScheme>";
  o += "<a:fontScheme name=\"Office\"><a:majorFont><a:latin typeface=\"" + f +
       "\"/><a:ea typeface=\"" + f + "\"/><a:cs typeface=\"" + f +
       "\"/></a:majorFont><a:minorFont><a:latin typeface=\"" + f +
       "\"/><a:ea typeface=\"" + f + "\"/><a:cs typeface=\"" + f +
       "\"/></a:minorFont></a:fontScheme>";
  o += "<a:fmtScheme name=\"Office\">"
       "<a:fillStyleLst>"
       "<a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
       "<a:gradFill rotWithShape=\"1\"><a:gsLst>"
       "<a:gs pos=\"0\"><a:schemeClr val=\"phClr\"><a:lumMod val=\"110000\"/></a:schemeClr></a:gs>"
       "<a:gs pos=\"100000\"><a:schemeClr val=\"phClr\"><a:lumMod val=\"90000\"/></a:schemeClr></a:gs>"
       "</a:gsLst><a:lin ang=\"5400000\" scaled=\"0\"/></a:gradFill>"
       "<a:solidFill><a:schemeClr val=\"phClr\"><a:lumMod val=\"95000\"/></a:schemeClr></a:solidFill>"
       "</a:fillStyleLst>"
       "<a:lnStyleLst>"
       "<a:ln w=\"6350\" cap=\"flat\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
       "<a:prstDash val=\"solid\"/></a:ln>"
       "<a:ln w=\"12700\" cap=\"flat\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
       "<a:prstDash val=\"solid\"/></a:ln>"
       "<a:ln w=\"19050\" cap=\"flat\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
       "<a:prstDash val=\"solid\"/></a:ln>"
       "</a:lnStyleLst>"
       "<a:effectStyleLst>"
       "<a:effectStyle><a:effectLst/></a:effectStyle>"
       "<a:effectStyle><a:effectLst/></a:effectStyle>"
       "<a:effectStyle><a:effectLst/></a:effectStyle>"
       "</a:effectStyleLst>"
       "<a:bgFillStyleLst>"
       "<a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
       "<a:solidFill><a:schemeClr val=\"phClr\"><a:lumMod val=\"95000\"/></a:schemeClr></a:solidFill>"
       "<a:solidFill><a:schemeClr val=\"phClr\"><a:lumMod val=\"90000\"/></a:schemeClr></a:solidFill>"
       "</a:bgFillStyleLst></a:fmtScheme>";
  o += "</a:themeElements><a:objectDefaults/><a:extraClrSchemeLst/></a:theme>";
  return o;
}
std::string clrMap() {
  return "<p:clrMap bg1=\"lt1\" tx1=\"dk1\" bg2=\"lt2\" tx2=\"dk2\" accent1=\"accent1\" "
         "accent2=\"accent2\" accent3=\"accent3\" accent4=\"accent4\" accent5=\"accent5\" "
         "accent6=\"accent6\" hlink=\"hlink\" folHlink=\"folHlink\"/>";
}
std::string txStyle(const char* tag, const std::string& font, int sz) {
  return std::string("<p:") + tag + "><a:lvl1pPr algn=\"l\"><a:defRPr sz=\"" +
         std::to_string(sz) + "\"><a:latin typeface=\"" + esc(font) +
         "\"/></a:defRPr></a:lvl1pPr></p:" + tag + ">";
}
std::string masterXml(const std::string& font) {
  std::string o = kXmlDecl;
  o += "<p:sldMaster "; o += kNsA; o += " "; o += kNsP; o += " "; o += kNsR;
  o += "><p:cSld><p:bg><p:bgPr><a:solidFill><a:srgbClr val=\"000000\"/></a:solidFill>"
       "<a:effectLst/></p:bgPr></p:bg><p:spTree>";
  o += grpSpPr();
  o += "</p:spTree></p:cSld>";
  o += clrMap();
  o += "<p:sldLayoutIdLst><p:sldLayoutId id=\"2147483649\" r:id=\"rId1\"/></p:sldLayoutIdLst>";
  o += "<p:txStyles>" + txStyle("titleStyle", font, 4400) + txStyle("bodyStyle", font, 1800) +
       txStyle("otherStyle", font, 1800) + "</p:txStyles></p:sldMaster>";
  return o;
}
std::string layoutXml() {
  std::string o = kXmlDecl;
  o += "<p:sldLayout "; o += kNsA; o += " "; o += kNsP; o += " "; o += kNsR;
  o += " type=\"blank\" preserve=\"1\"><p:cSld name=\"Blank\"><p:spTree>";
  o += grpSpPr();
  o += "</p:spTree></p:cSld><p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr></p:sldLayout>";
  return o;
}
// 备注占位形状（sldImg + body idx=1，python-pptx placeholders[1] 读正文）
std::string notesPlaceholder(int id, const char* name, const char* type, int idx,
                             long long x, long long y, long long cx, long long cy,
                             const std::string& text, const std::string& font) {
  std::string o = "<p:sp><p:nvSpPr><p:cNvPr id=\"" + std::to_string(id) + "\" name=\"" + name +
                  "\"/><p:cNvSpPr><a:spLocks noGrp=\"1\"/></p:cNvSpPr><p:nvPr><p:ph type=\"" +
                  type + "\"";
  if (idx >= 0) o += " idx=\"" + std::to_string(idx) + "\"";
  o += "/></p:nvPr></p:nvSpPr><p:spPr><a:xfrm><a:off x=\"" + std::to_string(x) + "\" y=\"" +
       std::to_string(y) + "\"/><a:ext cx=\"" + std::to_string(cx) + "\" cy=\"" +
       std::to_string(cy) + "\"/></a:xfrm><a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom>"
       "</p:spPr><p:txBody><a:bodyPr/><a:lstStyle/>";
  if (text.empty()) {
    o += "<a:p><a:endParaRPr lang=\"zh-CN\"/></a:p>";
  } else {
    size_t pos = 0;
    while (pos <= text.size()) {
      size_t nl = text.find('\n', pos);
      std::string line = text.substr(pos, nl == std::string::npos ? nl : nl - pos);
      o += "<a:p><a:r><a:rPr lang=\"zh-CN\" sz=\"1400\" dirty=\"0\"><a:latin typeface=\"" +
           esc(font) + "\"/><a:ea typeface=\"" + esc(font) + "\"/></a:rPr><a:t>" + esc(line) +
           "</a:t></a:r><a:endParaRPr lang=\"zh-CN\" sz=\"1400\"/></a:p>";
      if (nl == std::string::npos) break;
      pos = nl + 1;
    }
  }
  o += "</p:txBody></p:sp>";
  return o;
}
std::string notesMasterXml(const std::string& font) {
  std::string o = kXmlDecl;
  o += "<p:notesMaster "; o += kNsA; o += " "; o += kNsP; o += " "; o += kNsR;
  o += "><p:cSld><p:spTree>";
  o += grpSpPr();
  o += notesPlaceholder(2, "Slide Image Placeholder", "sldImg", -1, 1371600, 685800, 4114800,
                        2313432, "", font);
  o += notesPlaceholder(3, "Notes Placeholder", "body", 1, 685800, 4114800, 5486400, 4114800,
                        "", font);
  o += "</p:spTree></p:cSld>";
  o += clrMap();
  o += "<p:notesStyle><a:lvl1pPr algn=\"l\"><a:defRPr sz=\"1400\"><a:latin typeface=\"" +
       esc(font) + "\"/></a:defRPr></a:lvl1pPr></p:notesStyle></p:notesMaster>";
  return o;
}
std::string notesSlideXml(const std::string& text, const std::string& font) {
  std::string o = kXmlDecl;
  o += "<p:notes "; o += kNsA; o += " "; o += kNsP; o += " "; o += kNsR;
  o += "><p:cSld><p:spTree>";
  o += grpSpPr();
  o += notesPlaceholder(2, "Slide Image Placeholder", "sldImg", -1, 1371600, 685800, 4114800,
                        2313432, "", font);
  o += notesPlaceholder(3, "Notes Placeholder", "body", 1, 685800, 4114800, 5486400, 4114800,
                        text, font);
  o += "</p:spTree></p:cSld><p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr></p:notes>";
  return o;
}
std::string relsXml(const std::vector<std::array<std::string, 3>>& rels) {
  std::string o = kXmlDecl;
  o += "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
  for (const auto& r : rels)
    o += "<Relationship Id=\"" + r[0] + "\" Type=\"" + kRelBase + r[1] + "\" Target=\"" +
         r[2] + "\"/>";
  o += "</Relationships>";
  return o;
}
std::string nowUtc() {
  std::time_t t = std::time(nullptr);
  std::tm tmv{};
#if defined(_WIN32)
  gmtime_s(&tmv, &t);
#else
  gmtime_r(&t, &tmv);
#endif
  char buf[32];
  std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tmv);
  return buf;
}
}  // namespace

std::vector<uint8_t> exportPptx(const Song& songIn,
                                const std::vector<Page>& pagesIn,
                                const PptxOptions& optIn) {
  Song song = songIn;
  PptxOptions opt = optIn;
  {
    using namespace exportsanitize;
    sanitizeSong(song);
    clampCanvas(opt.canvasW, opt.canvasH);
    opt.fontName = sanitizeUtf8(opt.fontName);
    if (opt.fontName.empty()) opt.fontName = "Microsoft YaHei";
    opt.color = clampRgb(opt.color);
    opt.strokeColor = clampRgb(opt.strokeColor);
    opt.strokeWidthPt = clampD(opt.strokeWidthPt, 0, 50, 0);
    opt.align = clampAlign(opt.align);
    opt.lineHeight = clampD(opt.lineHeight, 0.5, 3.0, 1.0);
    sanitizeShadow(opt.shadow);
    sanitizeGradient(opt.gradient);
    sanitizeShape(opt.shape);
    sanitizePageStyles(opt.pageStyles, false);
    opt.baseZhSizeAt720 = clampD(opt.baseZhSizeAt720, 8, 400, kBaseZhSizeAt720);
    opt.charSpacing = clampD(opt.charSpacing, -50, 200, 0);
    opt.paraSpacing = clampD(opt.paraSpacing, -100, 400, 0);
    opt.marginL = clampD(opt.marginL, -400, 400, 0);
    opt.marginT = clampD(opt.marginT, -400, 400, 0);
    opt.marginR = clampD(opt.marginR, -400, 400, 0);
    opt.marginB = clampD(opt.marginB, -400, 400, 0);
    opt.textTransform = clampI(opt.textTransform, 0, 3);
    opt.titleSizeScale = clampD(opt.titleSizeScale, 0.2, 4.0, 1.0);
    opt.nextLineSize = clampD(opt.nextLineSize, 8, 200, 36);
    opt.nextLinePos = normalizeNextLinePos(opt.nextLinePos);
    if (opt.nextLineColor) opt.nextLineColor = clampRgb(*opt.nextLineColor);
    for (auto& [k, v] : opt.nextLineCustom) v = sanitizeUtf8(v);
    for (auto& [k, v] : opt.labelClassColors) v = clampRgb(v);
    if (opt.labelBgColor) opt.labelBgColor = clampRgb(*opt.labelBgColor);
    if (opt.labelTextColor) opt.labelTextColor = clampRgb(*opt.labelTextColor);
    opt.labelLang = sanitizeUtf8(opt.labelLang);
    for (auto& row : opt.translations)
      for (auto& v : row) v = sanitizeUtf8(v);
    if ((int)opt.decoration < 0 || (int)opt.decoration > 4)
      opt.decoration = DecorationKind::None;
    if (opt.backgroundImageExt != "png" && opt.backgroundImageExt != "jpg" &&
        opt.backgroundImageExt != "jpeg")
      opt.backgroundImage.clear();
  }
  // 无有效歌词页返回空字节=失败信号，调用方报错不写文件。守卫在
  // 净化后判（控制字符歌词净化后为空不得报成功，2026-12-31）。
  std::vector<Page> pages = pagesIn;
  exportsanitize::sanitizePages(pages);
  if (!hasExportableLyricPages(pages)) return {};
  // 滚动文本分页静态成页 + 逐页样式/译文索引重映射
  exportsanitize::insertScrollPages(pages, opt.scrollPages,
                                    opt.pageStyles, &opt.translations);
  const int nSlides = static_cast<int>(pages.size());
  const long long slideW = 12192000;  // 13.333 inch * 914400
  const long long slideH = std::llround(slideW * opt.canvasH / opt.canvasW);
  Ctx ctx{opt, opt.canvasH / kCanvasBaseH, slideW / opt.canvasW, slideH / opt.canvasH,
          (slideH / 12700.0) / opt.canvasH};
  // 装饰基准：整首歌最长行/最大块（全歌统一）
  for (const auto& pg : pages) {
    if (pg.isScrollPage) continue;  // 长文本不进装饰基准
    double zhPg = pg.isTitlePage ? (pg.lines.size() <= 1 ? kTitleZhSingleAt720 : kTitleZhMultiAt720) * ctx.s * opt.baseZhSizeAt720 / kBaseZhSizeAt720
                                 : opt.baseZhSizeAt720 * ctx.s * paraZhScale(pg);
    auto mm = fitBlock(opt.canvasH, (int)pg.lines.size(), zhPg,
                       opt.withPinyin, opt.withEnglish, 26.0, 0.0, 0.0,
                       maxCharSizeScale(pg), opt.marginT, opt.marginB,
                       opt.paraSpacing);
    ctx.songBlockH = std::max(ctx.songBlockH, mm.totalHeight);
    for (size_t i = 0; i < pg.lines.size(); ++i)
      ctx.songTextW = std::max(ctx.songTextW,
          estWidth(pg.lines[i], mm.zhSize, formatsAt(pg, i)));
  }

  // 审计 F12：空白页不出口幻灯片（同 .pro/txt）；全空白时保留一页。
  // 译文/逐页主题仍按原页序索引，页码备注按实际幻灯序。
  std::vector<int> keepIdx;
  for (int i = 0; i < nSlides; ++i)
    if (!pages[i].blank()) keepIdx.push_back(i);
  if (keepIdx.empty()) keepIdx.push_back(0);
  const int outSlides = static_cast<int>(keepIdx.size());
  std::vector<PageLayout> layouts;
  for (int slideNo = 0; slideNo < outSlides; ++slideNo) {
    const int i = keepIdx[slideNo];
    Ctx pctx = ctx;
    std::string pageThemeId;
    if (auto pit = opt.pageStyles.find(i); pit != opt.pageStyles.end()) {
      const auto& po = pit->second;
      pageThemeId = po.themeId;
      if (po.fontFamily) pctx.opt.fontName = *po.fontFamily;
      if (po.fontName) pctx.opt.fontName = *po.fontName;
      if (po.align) pctx.opt.align = *po.align;
      if (po.lineHeight) pctx.opt.lineHeight = *po.lineHeight;
      if (po.color) pctx.opt.color = *po.color;
      if (po.gradient) pctx.opt.gradient = *po.gradient;
      if (po.strokeColor) pctx.opt.strokeColor = *po.strokeColor;
      if (po.strokeWidthAt720) pctx.opt.strokeWidthPt = *po.strokeWidthAt720 / 10.0;
      if (po.bold) pctx.opt.bold = *po.bold;
      if (po.italic) pctx.opt.italic = *po.italic;
      if (po.shadow) pctx.opt.shadow = *po.shadow;
    }
    const bool firstOfSection =
        i == 0 || pages[i - 1].isTitlePage ||
        pages[i - 1].sectionName != pages[i].sectionName;
    PageLayout lay = pages[i].isTitlePage
        ? layoutTitlePage(pctx, song, pages[i], i, outSlides)
        : layoutLyricPage(pctx, song, pages[i], i, outSlides,
                          firstOfSection);
    lay.ctx = pctx;
    // 主题形状 + 通用形状垫底（文本之前）
    std::vector<Shape> under;
    auto prstOf = [](const std::string& k) {
      if (k == "round") return std::string("roundRect");
      if (k == "ellipse" || k == "circle") return std::string("ellipse");
      if (k == "triangle") return std::string("triangle");
      if (k == "rtriangle") return std::string("rtTriangle");
      if (k == "diamond") return std::string("diamond");
      if (k == "star") return std::string("star5");
      if (k == "polygon") return std::string("hexagon");
      if (k == "arrow") return std::string("rightArrow");
      return std::string("rect");
    };
    double sx = opt.canvasW / 1920.0, sy = opt.canvasH / 1080.0;
    for (const auto& sh : themeShapes(pageThemeId)) {
      Shape g; g.name = sh.name; g.color = sh.fillHex.substr(1);
      g.x = sh.x * sx; g.y = sh.y * sy; g.w = sh.w * sx; g.h = sh.h * sy;
      g.size = 1; g.fillRect = true; g.fillAlpha = sh.fillAlpha;
      g.prst = prstOf(sh.kind == "frame" || sh.kind == "vbar" || sh.kind == "line" ? "rect" : sh.kind);
      if (sh.strokeOn) { g.shapeStroke = sh.strokeHex.substr(1); g.shapeStrokePt = sh.strokeW / 10.0; }
      under.push_back(g);
    }
    if (opt.shape.kind != "none" && !opt.shape.kind.empty()) {
      auto rect = shapeRectFor(opt.shape.pos, opt.canvasW, opt.canvasH,
                               ctx.songTextW, ctx.songBlockH,
                               opt.shape.w * ctx.s, opt.shape.h * ctx.s);
      Shape g; g.name = "Shape"; g.color = rgbToHex(opt.shape.fill);
      g.x = rect.x; g.y = rect.y; g.w = rect.w; g.h = rect.h; g.size = 1;
      g.fillRect = true; g.fillAlpha = opt.shape.fillAlpha;
      g.prst = prstOf(opt.shape.kind);
      if (opt.shape.strokeOn) {
        g.shapeStroke = rgbToHex(opt.shape.strokeColor);
        g.shapeStrokePt = opt.shape.strokeW / 10.0;
        g.shapeDash = opt.shape.strokeStyle;
      }
      under.push_back(g);
    }
    lay.shapes.insert(lay.shapes.begin(), under.begin(), under.end());
    if (opt.showNextLine && !pages[i].isTitlePage &&
        !pages[i].isScrollPage) {
      std::string nxText = resolveNextLineText(
          pages, (size_t)i, opt.nextLineCustom, opt.nextLineMode);
      if (!nxText.empty()) {
        Shape nx; nx.name = "NextLine"; nx.text = nxText;
        Rgb dim = opt.nextLineColor ? *opt.nextLineColor : pctx.opt.color;
        if (!opt.nextLineColor) {
          dim.r *= 0.75; dim.g *= 0.75; dim.b *= 0.75;
        }
        nx.color = rgbToHex(dim); nx.stroke = rgbToHex(pctx.opt.strokeColor);
        const auto nxPlace = nextLinePlacement(
            opt.nextLinePos, opt.canvasW, opt.canvasH, opt.marginL,
            opt.marginT, opt.marginR, opt.marginB, opt.nextLineSize);
        nx.x = nxPlace.x;
        nx.y = nxPlace.y;
        nx.w = nxPlace.w;
        const auto nxFit = fitNextLine(nextLineDisplayText(nxText), opt.nextLineSize * ctx.s, nxPlace.w);
        nx.text = nxFit.text;
        nx.h = nxPlace.h;  // 与预览/.pro 同框高，防底部裁切
        nx.size = nxFit.fontSize; nx.bold = false;
        nx.align = alignCode(nxPlace.align);
        nx.strokePt = !opt.nextLineStrokeFollow
            ? 0.75
            : (pctx.opt.strokeWidthPt > 0 ? pctx.opt.strokeWidthPt : 0.0);
        lay.shapes.push_back(nx);
      }
    }
    layouts.push_back(std::move(lay));
  }

  std::vector<std::pair<std::string, std::string>> parts;
  // [Content_Types].xml
  {
    std::string o = kXmlDecl;
    o += "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
         "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
         "<Default Extension=\"xml\" ContentType=\"application/xml\"/>";
    if (!opt.backgroundImage.empty())
      o += "<Default Extension=\"" + opt.backgroundImageExt +
           "\" ContentType=\"image/" + (opt.backgroundImageExt == "jpg" ? "jpeg" : opt.backgroundImageExt) + "\"/>";
    auto ov = [&](const std::string& part, const std::string& type) {
      o += "<Override PartName=\"/" + part + "\" ContentType=\"" + type + "\"/>";
    };
    const std::string pre = "application/vnd.openxmlformats-officedocument.presentationml.";
    ov("ppt/presentation.xml", pre + "presentation.main+xml");
    for (int i = 1; i <= outSlides; ++i) {
      ov("ppt/slides/slide" + std::to_string(i) + ".xml", pre + "slide+xml");
      ov("ppt/notesSlides/notesSlide" + std::to_string(i) + ".xml", pre + "notesSlide+xml");
    }
    ov("ppt/slideMasters/slideMaster1.xml", pre + "slideMaster+xml");
    ov("ppt/slideLayouts/slideLayout1.xml", pre + "slideLayout+xml");
    ov("ppt/notesMasters/notesMaster1.xml", pre + "notesMaster+xml");
    ov("ppt/theme/theme1.xml", "application/vnd.openxmlformats-officedocument.theme+xml");
    ov("docProps/core.xml", "application/vnd.openxmlformats-package.core-properties+xml");
    ov("docProps/app.xml", "application/vnd.openxmlformats-officedocument.extended-properties+xml");
    o += "</Types>";
    parts.push_back({"[Content_Types].xml", o});
  }
  parts.push_back({"_rels/.rels", relsXml({{"rId1", "officeDocument", "ppt/presentation.xml"},
                                            {"rId2", "metadata/core-properties", "docProps/core.xml"},
                                            {"rId3", "extended-properties", "docProps/app.xml"}})});
  // docProps
  {
    std::string now = nowUtc();
    std::string core = kXmlDecl;
    core += "<cp:coreProperties "
            "xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" "
            "xmlns:dc=\"http://purl.org/dc/elements/1.1/\" "
            "xmlns:dcterms=\"http://purl.org/dc/terms/\" "
            "xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\">"
            "<dcterms:created xsi:type=\"dcterms:W3CDTF\">" + now + "</dcterms:created>"
            "<dc:creator>lyriccore</dc:creator>"
            "<cp:lastModifiedBy>lyriccore</cp:lastModifiedBy>"
            "<dcterms:modified xsi:type=\"dcterms:W3CDTF\">" + now + "</dcterms:modified>"
            "<dc:title>" + esc(song.title) + "</dc:title></cp:coreProperties>";
    parts.push_back({"docProps/core.xml", core});
    (void)nSlides;
    std::string app = kXmlDecl;
    app += "<Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\" "
           "xmlns:vt=\"http://schemas.openxmlformats.org/officeDocument/2006/docPropsVTypes\">"
           "<TotalTime>0</TotalTime><Words>0</Words>"
           "<Application>Microsoft Office PowerPoint</Application>"
           "<PresentationFormat>16:9</PresentationFormat><Paragraphs>0</Paragraphs>"
           "<Slides>" + std::to_string(outSlides) + "</Slides>"
           "<Notes>" + std::to_string(outSlides) + "</Notes>"
           "<HiddenSlides>0</HiddenSlides><MMClips>0</MMClips><ScaleCrop>false</ScaleCrop>"
           "<Company></Company><LinksUpToDate>false</LinksUpToDate>"
           "<SharedDoc>false</SharedDoc><HyperlinksChanged>false</HyperlinksChanged>"
           "<AppVersion>16.0000</AppVersion></Properties>";
    parts.push_back({"docProps/app.xml", app});
  }
  // presentation.xml + rels（rId1 master, rId2 notesMaster, rId3.. slides）
  {
    std::string o = kXmlDecl;
    o += "<p:presentation "; o += kNsA; o += " "; o += kNsP; o += " "; o += kNsR; o += ">";
    o += "<p:sldMasterIdLst><p:sldMasterId id=\"2147483648\" r:id=\"rId1\"/></p:sldMasterIdLst>";
    o += "<p:notesMasterIdLst><p:notesMasterId r:id=\"rId2\"/></p:notesMasterIdLst>";
    o += "<p:sldIdLst>";
    for (int i = 0; i < outSlides; ++i)
      o += "<p:sldId id=\"" + std::to_string(256 + i) + "\" r:id=\"rId" +
           std::to_string(3 + i) + "\"/>";
    o += "</p:sldIdLst>";
    bool is169 = std::abs(opt.canvasW / opt.canvasH - 16.0 / 9.0) < 0.01;
    o += "<p:sldSz cx=\"" + std::to_string(slideW) + "\" cy=\"" + std::to_string(slideH) +
         "\"" + (is169 ? " type=\"screen16x9\"" : " type=\"custom\"") + "/>";
    o += "<p:notesSz cx=\"6858000\" cy=\"9144000\"/></p:presentation>";
    parts.push_back({"ppt/presentation.xml", o});
    std::vector<std::array<std::string, 3>> rels = {
        {"rId1", "slideMaster", "slideMasters/slideMaster1.xml"},
        {"rId2", "notesMaster", "notesMasters/notesMaster1.xml"}};
    for (int i = 1; i <= outSlides; ++i)
      rels.push_back({"rId" + std::to_string(2 + i), "slide",
                      "slides/slide" + std::to_string(i) + ".xml"});
    parts.push_back({"ppt/_rels/presentation.xml.rels", relsXml(rels)});
  }
  for (int i = 1; i <= outSlides; ++i) {
    std::string si = std::to_string(i);
    // 审计 F13：用本页 ctx 写出，逐页主题字体/渐变/字距不再被全局覆盖
    parts.push_back({"ppt/slides/slide" + si + ".xml",
                     slideXml(layouts[i - 1].ctx, layouts[i - 1].shapes)});
    std::vector<std::array<std::string, 3>> srels = {
        {"rId1", "slideLayout", "../slideLayouts/slideLayout1.xml"},
        {"rId2", "notesSlide", "../notesSlides/notesSlide" + si + ".xml"}};
    if (!opt.backgroundImage.empty())
      srels.push_back({"rId3", "image", "../media/background." + opt.backgroundImageExt});
    parts.push_back({"ppt/slides/_rels/slide" + si + ".xml.rels", relsXml(srels)});
    parts.push_back({"ppt/notesSlides/notesSlide" + si + ".xml",
                     notesSlideXml(layouts[i - 1].notes, opt.fontName)});
    parts.push_back({"ppt/notesSlides/_rels/notesSlide" + si + ".xml.rels",
                     relsXml({{"rId1", "slide", "../slides/slide" + si + ".xml"},
                              {"rId2", "notesMaster", "../notesMasters/notesMaster1.xml"}})});
  }
  parts.push_back({"ppt/slideMasters/slideMaster1.xml", masterXml(opt.fontName)});
  parts.push_back({"ppt/slideMasters/_rels/slideMaster1.xml.rels",
                   relsXml({{"rId1", "slideLayout", "../slideLayouts/slideLayout1.xml"},
                            {"rId2", "theme", "../theme/theme1.xml"}})});
  parts.push_back({"ppt/slideLayouts/slideLayout1.xml", layoutXml()});
  parts.push_back({"ppt/slideLayouts/_rels/slideLayout1.xml.rels",
                   relsXml({{"rId1", "slideMaster", "../slideMasters/slideMaster1.xml"}})});
  parts.push_back({"ppt/notesMasters/notesMaster1.xml", notesMasterXml(opt.fontName)});
  parts.push_back({"ppt/notesMasters/_rels/notesMaster1.xml.rels",
                   relsXml({{"rId1", "theme", "../theme/theme1.xml"}})});
  parts.push_back({"ppt/theme/theme1.xml", themeXml(opt.fontName)});
  if (!opt.backgroundImage.empty())
    parts.push_back({"ppt/media/background." + opt.backgroundImageExt,
                     std::string(opt.backgroundImage.begin(), opt.backgroundImage.end())});
  std::vector<ZipEntry> entries;
  for (auto& [name, data] : parts)
    entries.push_back({name, std::vector<uint8_t>(data.begin(), data.end()),
                       false});
  return zipStored(entries);  // 当前时间戳（旧行为）
}
}  // namespace lyriccore
