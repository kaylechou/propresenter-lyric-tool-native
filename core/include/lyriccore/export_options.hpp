#pragma once
#include "lyriccore/decoration.hpp"
#include "lyriccore/layout_const.hpp"
#include "lyriccore/rtf.hpp"  // Rgb / TextAlign / TextShadow
#include <optional>
#include <string>
#include <cstdint>
#include <map>
#include <vector>
#include <algorithm>
#include <cmath>
namespace lyriccore {
// 导出 options 独立头（ARCHITECTURE.md §8-C1 解耦）：ProOptions/PptxOptions
// 及依赖类型住这里，theme/settings 只依赖本头、不再反向拖入导出实现头；
// pro_export.hpp/pptx_export.hpp include 本头，原公开 API 名字/默认值不变，
// 现有 include 方不改也能编译。数值口径见各字段注释与 layout_const.hpp。
// 歌名页转场（预设身份照 2026-12-15 真实样件：render_id/favorite_uuid 跨文件一致，
// 见 PRO_EXPORT_GAPS.md §1.2；从零写是否被 ProPresenter 原样接受未真机验）。
enum class TransitionKind { None, Door, Amoeba, KaleidoscopeWipe, FlyIn };
// 中文渐变填充（真实样件实证：元素级 attributes.text_gradient_fill 与逐段
// custom_attributes 里的 text_gradient_fill 两处同时写、内容一致；
// Gradient 只写 angle + 两色 stops，type/length/stretch 与 stops.position
// 均不写（proto3 默认 0，位置不靠 position 区分）。angle 默认 315。
// 有渐变时不再写 text_solid_fill（fill oneof）；ProOptions.color 仍作
// RTF 扩展色表文字色（对照版 keep_gradient 时 RTF 用白色，调用方自定）。
struct TextGradient {
  Rgb start{1, 1, 1};
  Rgb end{1, 1, 1};
  double angle = 315;
};
// 滚动文本（Slide.Element.text_scroller，字段号见 slide.proto：
// 1 should_scroll / 2 scroll_rate / 3 should_repeat / 4 repeat_distance /
// 5 scrolling_direction / 6 starts_off_screen / 7 fade_left / 8 fade_right）。
// 仅用户启用（enabled=true）时才写 text_scroller；未启用不写该字段
// （真实样件未启用元素带默认 scroller 只是模板残留，不滚即等效）。
// 启用时照样件口径：direction=Left / starts_off_screen=false / fade=0
// 为默认值不写，其余全写。默认值 rate=0.5/repeat=true 照样件默认态，
// repeatDistance 默认照 Electron proTheme 样本值。
enum class ScrollDirection { Left = 0, Right = 1, Up = 2, Down = 3 };
struct TextScrollerSettings {
  bool enabled = false;
  // 可选对象（beta.8 用户定）：歌词/歌名/下一句/段落标签/自定义提示
  // 各自可选启用；默认歌词+歌名（旧行为：主文本同步滚动）。
  bool onLyrics = true;
  bool onTitle = true;
  bool onNextLine = false;
  bool onLabel = false;
  bool onCustom = false;
  double rate = 0.5;
  ScrollDirection direction = ScrollDirection::Left;
  bool repeat = true;
  double repeatDistance = 0.06172839506172839;
  double fadeLeft = 0;
  double fadeRight = 0;
  bool startsOffScreen = false;
};
// 歌名页单独样式覆盖入口（预留）：逐项 optional，未设项与歌词页/主题
// 样式统一同步；设了哪项歌名页哪项单独生效、歌词页不受影响。
// gradient/shadow 用双层 optional 区分「未覆盖」与「覆盖为无」：
//   外层未设 = 同步全歌；外层设、内层空 = 歌名页明确纯色/无阴影；
//   外层设、内层有值 = 歌名页用该渐变/阴影。
//   注意「覆盖为无」须写 gradient.emplace(std::nullopt)（直接赋
//   nullopt 会把外层也构造为空 = 未覆盖）。
// transition/scroller 同理：未设同步全歌设置，设了只改歌名页
// （转场本就只挂歌名页；滚动默认歌名+歌词主文本同步，覆盖可单独关/改）。
struct TitleStyleOverride {
  std::optional<std::string> fontName;
  std::optional<std::string> fontFamily;
  std::optional<Rgb> color;
  std::optional<std::optional<TextGradient>> gradient;
  std::optional<Rgb> strokeColor;
  std::optional<double> strokeWidthAt720;  // 同 ProOptions 口径（zh=100 时宽）
  std::optional<bool> bold;
  std::optional<bool> italic;
  std::optional<TextAlign> align;
  std::optional<double> lineHeight;
  std::optional<std::optional<TextShadow>> shadow;
  std::optional<TextScrollerSettings> scroller;
  std::optional<TransitionKind> transition;
  std::optional<double> transitionDuration;
};
// 装饰元素样式（随文本块+字号，几何见 decoration.hpp；默认无）。
// 歌名页背景媒体引用（本体不在 .pro 内，只写引用；结构见 PRO_EXPORT_GAPS.md §2.1）。
// durationSec/frameRate/naturalW/H/format 应由调用方探测真实文件后填入；
// 默认值是样件典型占位（1920x1080/30fps），写错时 loop/淡出行为未真机验。
struct MediaRef {
  enum class Kind { Video, Audio };
  Kind kind = Kind::Video;
  std::string absolutePath;   // 如 D:\...\ProPresenter\Media\Assets\bg.mp4
  std::string relativePath;   // 如 Media/Assets/bg.mp4；空则按 Media/Assets/<文件名> 推导
  double durationSec = 0;     // transport out_point/end_point
  double frameRate = 30;      // 仅视频
  double naturalW = 1920, naturalH = 1080;  // 仅视频 drawing.natural_size
  std::string format;         // 如 h264 / pcm_s24le；空则不写 metadata.format
  std::string displayName;    // Action.name + slide label；空则由文件名推导
                              // （视频去扩展名、音频保留全名，照样件）
};

// 0.4.0 收尾：逐页主题样式覆盖（app 按主题 id 解析后填入；未设项继承全歌）
struct PageStyleOverride {
  std::optional<std::string> fontName, fontFamily;
  std::optional<Rgb> color;
  std::optional<std::optional<TextGradient>> gradient;
  std::optional<Rgb> strokeColor;
  std::optional<double> strokeWidthAt720;
  std::optional<bool> bold, italic;
  std::optional<TextAlign> align;
  std::optional<double> lineHeight;
  std::optional<std::optional<TextShadow>> shadow;
  // 逐页滚动覆盖（用户定：不是所有分页都需要滚动）：未设=跟随全歌
  // 滚动开关+对象；true=本页主文本强制滚动（全歌关也滚，用全歌
  // 速度/方向/重复/淡化参数）；false=本页强制不滚（全歌开也不滚，
  // 逐词 reveal 也不覆盖）。只管主文本，下一句/标签/自定义提示
  // 仍按全歌对象开关。
  std::optional<bool> scroll;
  std::string themeId;  // 主题形状几何按此 id（gen-*）
};
// 下一句提示位置（真机 2026-12-21）：bottom/top 为居中，
// bottom-left/bottom-right/top-left/top-right 为四角；未知值回退 bottom。
// 预览/.pro/.pptx 共用此几何，边距均为 720 基准画布单位，避免三处
// 各算一份导致位置/对齐不一致。框高由各导出格式按自身行高口径决定。
struct NextLinePlacement {
  double x = 0, y = 0, w = 0, h = 0;
  TextAlign align = TextAlign::Center;
  bool top = false;
};
inline bool isValidNextLinePos(const std::string& pos) {
  return pos == "bottom" || pos == "top" || pos == "bottom-left" ||
         pos == "bottom-right" || pos == "top-left" ||
         pos == "top-right";
}
inline std::string normalizeNextLinePos(const std::string& pos) {
  return isValidNextLinePos(pos) ? pos : std::string("bottom");
}
inline NextLinePlacement nextLinePlacement(
    const std::string& pos, double canvasW, double canvasH,
    double marginL = 0, double marginT = 0, double marginR = 0,
    double marginB = 0, double fontSizeAt720 = 36.0) {
  const std::string p = normalizeNextLinePos(pos);
  const double s = canvasH / kCanvasBaseH;
  NextLinePlacement out;
  out.x = std::clamp(70.0 * s + marginL * s, 0.0, std::max(0.0, canvasW - 40.0 * s));
  out.w = std::max(40.0 * s, std::min(canvasW - out.x,
                   canvasW - 140.0 * s - (marginL + marginR) * s));
  out.top = p.rfind("top", 0) == 0;
  // 防底部裁切（beta.7 真机）：框高随字号走——至少 50、且 >=1.45 倍
  // 字号（descender p/g/y + 行高余量；旧固定 50 在字号 >36 时裁字，
  // 默认 36 时 50 仅 1.39 倍也贴边）。底边距画布底 34，整框钳进
  // 画布：y+h <= canvasH，边距/字号再大也不溢出。预览/.pro/.pptx
  // 共用此 h，禁止各处再写死框高。
  out.h = std::min(canvasH,
                   std::max(50.0, fontSizeAt720 * 1.45) * s);
  out.y = std::clamp(out.top ? 34.0 * s + marginT * s
                             : canvasH - 34.0 * s - out.h - marginB * s,
                     0.0, std::max(0.0, canvasH - out.h));
  out.align = p.size() >= 5 && p.compare(p.size() - 5, 5, "-left") == 0
                  ? TextAlign::Left
              : p.size() >= 6 && p.compare(p.size() - 6, 6, "-right") == 0
                  ? TextAlign::Right
                  : TextAlign::Center;
  return out;
}

// 下一句防溢出（beta.6 真机）：长句按估算宽度缩字号塞进框宽单行，
// 缩到下限仍放不下才省略号截断；预览/.pro/.pptx 共用，绝不溢出画布。
// 宽度估算：CJK/全角 1em、ASCII 0.55em、空格 0.3em（粗体留 6% 余量）。
inline double nextLineTextUnits(const std::string& t) {
  double u = 0;
  for (size_t i = 0; i < t.size();) {
    const unsigned char c = static_cast<unsigned char>(t[i]);
    size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : 4;
    if (i + len > t.size()) len = 1;
    u += len == 1 ? (c == ' ' ? 0.3 : 0.55) : 1.0;
    i += len;
  }
  return u;
}
// 下一句显示格式（beta.6 用户定）：「下一句 → XXXXX」，预览/.pro/.pptx
// 共用；已带前缀不重复加。箭头 U+2192。
// 段末下一句三档解析（预览/.pro/.pptx 共用，beta.7）：返回本页应显示
// 的下一句原文（不含「下一句 →」前缀），空串=不显示。mode/custom
// 以段落名为键；非段末页恒取下一非空非歌名页首行。
struct Page;
std::string resolveNextLineText(const std::vector<Page>& pages, size_t pageIdx,
    const std::map<std::string, std::string>& custom,
    const std::map<std::string, std::string>& mode);
inline std::string nextLineDisplayText(const std::string& text) {
  const std::string prefix = "\xe4\xb8\x8b\xe4\xb8\x80\xe5\x8f\xa5 \xe2\x86\x92 ";
  if (text.empty() || text.rfind(prefix, 0) == 0) return text;
  return prefix + text;
}
struct NextLineFit { double fontSize; std::string text; };
inline NextLineFit fitNextLine(const std::string& text, double baseSize,
                               double boxW) {
  const double units = nextLineTextUnits(text);
  if (units <= 0 || boxW <= 0) return {baseSize, text};
  const double fitSize = boxW / (units * 1.06);
  if (fitSize >= baseSize) return {baseSize, text};
  const double minSize = std::max(12.0, baseSize * 0.45);
  if (fitSize >= minSize) return {fitSize, text};
  // 截断到 minSize 能放下的宽度 + 省略号
  const double maxUnits = boxW / (minSize * 1.06) - 1.0;
  std::string out; double u = 0;
  for (size_t i = 0; i < text.size();) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : 4;
    if (i + len > text.size()) len = 1;
    const double w = len == 1 ? (c == ' ' ? 0.3 : 0.55) : 1.0;
    if (u + w > maxUnits) break;
    out.append(text, i, len); u += w; i += len;
  }
  return {minSize, out + "\xe2\x80\xa6"};
}
// 通用背景形状 + 逐行显示 + 下一句 + 版权（Electron shape*/revealMode/
// nextLine/CCLI 口径）
struct ShapeSettings {
  std::string kind = "none";  // none/rect/round/ellipse/triangle/rtriangle/diamond/star/polygon/arrow
  Rgb fill{0,0,0};
  double fillAlpha = 0.5;
  bool strokeOn = true;
  double strokeW = 3;
  Rgb strokeColor{1,1,1};
  int strokeStyle = 0;  // 0实线 1方虚线 2短虚线 3长虚线
  std::string pos = "text";  // text/full/bottom/top
  double round = 0.2;
  int sides = 6;
  double w = 0, h = 0;  // 0=随文本块
};
struct CcliSettings {
  std::string author, artist, songTitle, publisher;
  int year = 0, number = 0;
  bool empty() const { return author.empty() && artist.empty() &&
    songTitle.empty() && publisher.empty() && year == 0 && number == 0; }
};
// 编排（Arrangement，Presentation 11/10）：一组 cue_groups 的顺序视图。
// 实读依据：presentation.proto Arrangement{1 uuid,2 name,
// 3 group_identifiers[]}、Presentation.selected_arrangement=10；
// Electron .pro 写单个 "Master" 含全部分组并 selected 指向它
// （index.html L15681/L15813-15830），sample-zanmei.pro 同形；
// 21.4.2 真实样件只有 selected_arrangement、无 arrangements 本体
// （ProPresenter 打开时自建 Master 的推断，未真机验）。
// groupNames 空 = 全部分组按导出顺序；写不认识的分组名跳过。
struct ArrangementSettings {
  std::string name = "Master";
  std::vector<std::string> groupNames;
};
// 时间线触发点（Timeline.Cue）：trigger_time 秒 + cue_id 指向导出 cue。
// pageIndex 为导出 cue 序（0=歌名页，含空白页跳过后的实际序）；
// 越界跳过。name 空则用该页分组名。
struct TimelineCueSettings {
  double triggerTime = 0;  // 秒
  int pageIndex = -1;
  std::string name;
};
// 滚动文本分页（用户定：在该首歌添加一个需要滚动的文本分页）：
// 导出时作为独立一页插入（.pro 该页主文本强制滚动、长文本不缩
// 字号塞框；.pptx 静态成页、缩字号入画布）。afterPage 为原分页
// 0 基页序（插在该页之后，含歌名页）；-1=歌末追加，-2=歌首
// （歌名页之前慎用）；越界钳到歌末。label 为分组/段落名，空=
// 「滚动文本」。text 空跳过不插。插入后逐页样式/译文索引自动
// 按新页序重映射，原页设置不串页。
struct ScrollTextPage {
  int afterPage = -1;
  std::string text;
  std::string label;
};
struct ProOptions {
  double canvasW = kCanvasBaseW, canvasH = kCanvasBaseH;  // 画布随输出屏幕
  // 首次设置/设置里改画布后统一入口：只换画布尺寸，字号/装饰/防溢出
  // 由导出内部按 s=canvasH/720 重算（baseZhSizeAt720 不动）。
  void setCanvas(const CanvasSize& c) { canvasW = c.width; canvasH = c.height; }
  std::string fontName = "Microsoft YaHei";
  std::string fontFamily = "Microsoft YaHei";
  Rgb color{1,1,1};
  // 全歌中文渐变（歌名+歌词同步双处写）；空 = 纯色 color。
  // 主题应用 applyTheme 同步此项（主题无渐变则清掉，防残留）。
  std::optional<TextGradient> gradient;
  Rgb strokeColor{0,0,0};
  double strokeWidthAt720 = 0;  // 默认无描边（beta.7 用户定）           // 中文描边宽：按 zhActual/100 等比（720 基准）
  // 中文（歌名/歌词）样式，默认值与加字段前行为一致；主题应用见
  // theme.hpp applyTheme。拼音层恒居中/行距 1.0（逐字定位），英文层
  // 跟 align/lineHeight 但字体/粗细/阴影保持对照版固定样式。
  // 歌名页全部样式属性（字体/填充渐变/描边色宽/阴影/滚动/转场）默认
  // 与此处全歌样式同步，不分跟随/不跟随档（不跟随只改几何基准）；
  // 单独改歌名页走 titleStyle 覆盖入口。
  bool bold = true;
  bool italic = false;
  TextAlign align = TextAlign::Center;   // paragraph_style.alignment + RTF \ql/\qr/\qc
  double lineHeight = 1.0;               // paragraph_style.line_height_multiple + RTF \sl
  std::optional<TextShadow> shadow;      // 中文阴影（Text.shadow enable=true +
                                         // 元素 shadow 不写 enable，照样件；
                                         // offset/radius 为 720 基准画布单位，
                                         // 导出乘 s）；空 = 明确关
                                         // （Text.shadow{enable=false}，不强制开）
  TextScrollerSettings textScroller;     // 全歌主文本滚动（歌名+歌词同步；
                                         // 拼音/英文/装饰不写；默认关不写字段）
  bool withPinyin = false;               // 逐字拼音元素（金色，汉字正上方，含歌名页）
  bool pinyinWithTone = true;            // 带调开关（默认带调）
  bool withEnglish = false;              // 英文译文行（浅蓝，中文下方，含歌名页；
                                         // 译文取 Page.translations，空行只占位不写元素）
  bool auxStrokeOn = false;              // 拼音/英文描边可选（2026-12-31 用户定：
                                         // 默认关、不豁免；true 才按对照版描边色/宽写，
                                         // app UI 后续接 tqQtAuxStrokeOn）
  TransitionKind transition = TransitionKind::None;  // 只挂歌名页
  double transitionDuration = 1.0;                   // 秒
  DecorationKind decoration = DecorationKind::None;  // 每页装饰，放在文本之前
  double baseZhSizeAt720 = kBaseZhSizeAt720;  // 歌词中文基准字号（720 高）；调字号时
                                // 装饰臂长/线宽/间距随之等比（decoration.hpp），
                                // 文本 scale_behavior 恒 1（展开以适应文本）
  bool titleFollowsSongRule = true;  // 歌名页跟随整首最长行规则（默认一致）；
                                     // false=歌名页几何基准按自身文本计算，
                                     // 其余页仍全歌统一；样式两档都同步
  TitleStyleOverride titleStyle;     // 歌名页单独覆盖（默认全未设 = 全同步）
  // 0.4.0
  double charSpacing = 0;       // 字距（kerning，画布单位）
  double paraSpacing = 0;       // 段距（行间额外，720 基准）
  double marginL = 0, marginT = 0, marginR = 0, marginB = 0;  // 边距（720 基准）
  int textTransform = 0;        // 0无 1全大写 2全小写 3首字母大写
  double titleSizeScale = 1.0;  // 歌名页字号倍率（单独字号入口）
  ShapeSettings shape;
  std::string revealMode = "none";  // none/line/word
  bool showNextLine = false;        // 下一句小字（页底）
  std::map<std::string, std::string> nextLineCustom;  // 段落名->自定义下一句
  // 段末下一句三档（段落名->"auto"/"none"/"custom"，beta.7）：
  // auto=显示下一段首句；none=段末页不显示；custom=显示自定义文本
  // （空则不显示）。未设档时有自定义文本按 custom（旧设置迁移），
  // 否则 auto。非段末页不受影响，恒取下一页首行。
  std::map<std::string, std::string> nextLineMode;
  double nextLineSize = 36.0;       // 720 基准
  std::optional<Rgb> nextLineColor;
  std::string nextLinePos = "bottom";  // bottom/top/bottom-left/bottom-right/top-left/top-right
  bool nextLineStrokeFollow = true;  // 下一句描边跟随主描边开关（beta.8）
  std::string customNoticeText;      // 自定义提示（滚动对象可选，.pro 底部元素）
  std::map<std::string, Rgb> labelColors;
  std::map<std::string, std::string> labelHotKeys;
  // 输出段落标签（1.1.1）：语言（空=原文）+ 背景色/文字色覆盖。
  // .pro 分组色=背景色（样件 Group color）；文字色预览/pptx 用。
  std::string labelLang;
  // 差异化配色（beta.7）：按段落类覆盖背景色（键=classId/other），
  // 未设类用单表类色；labelBgColor 降为未知段落回退（旧单一色迁移）。
  std::map<std::string, Rgb> labelClassColors;
  std::optional<Rgb> labelBgColor;
  std::optional<Rgb> labelTextColor;
  std::map<int, PageStyleOverride> pageStyles;  // 页序(0基,含歌名页)->覆盖
  std::vector<ScrollTextPage> scrollPages;  // 滚动文本分页（插入导出）
  CcliSettings ccli;
  std::optional<MediaRef> backgroundMedia;  // 背景视频：每页挂载
  std::optional<MediaRef> media;                     // 只挂歌名页 cue；无则行为不变
  // 编排 + 时间线（1.0.0；字段号实读 presentation.proto，见上）。
  // 默认写单个 Master 编排（全部分组）+ selected 指向它，照 Electron；
  // arrangements 非空时按表写多编排，selectedArrangement 按名选
  // （空/不匹配选第一个）。writeArrangement=false 则两字段都不写
  // （旧行为）。
  bool writeArrangement = true;
  std::vector<ArrangementSettings> arrangements;
  std::string selectedArrangement;
  // 时间线（Presentation 17 Timeline{1 cues,5 duration,6 loop,
  // 8 audio_action,9 timecode_enable,10 timecode_offset,11 cues_v2}）：
  // 21.4.2 真实样件 timeline 只有 duration=300（6 份一致），故默认
  // 写 duration=300、无触发点，与样件同形。触发点只写 cues_v2(11)
  // 不写旧 cues(1)，避免 ProPresenter 两表合并重复触发（无带触发点
  // 的真实样件，此取舍未真机验）；导入侧两表都读并去重。
  // loop/timecode 默认关/0 不写（proto3 默认值口径，同 duration=0 不写）。
  bool writeTimeline = true;
  double timelineDuration = 300;  // 秒；<=0 不写该字段
  bool timelineLoop = false;
  bool timelineTimecodeEnable = false;
  double timelineTimecodeOffset = 0;  // 秒
  std::vector<TimelineCueSettings> timelineCues;
};
struct PptxOptions {
  double canvasW = kCanvasBaseW, canvasH = kCanvasBaseH;   // 画布坐标（同 .pro，默认 16:9）
  void setCanvas(const CanvasSize& c) { canvasW = c.width; canvasH = c.height; }
  // 幻灯片宽固定 13.333 inch（12192000 EMU），高按画布比例换算；
  // 1280x720 时即标准 13.333x7.5 inch。EMU 914400/inch。
  std::string fontName = "Microsoft YaHei";
  // 中文（歌名/歌词/歌手）样式，默认值与加字段前行为一致；主题应用见
  // theme.hpp applyTheme。拼音层恒居中/行距 1.0/金色，英文层跟
  // align/lineHeight 但颜色/粗细保持固定样式，歌手恒不粗体、灰色。
  Rgb color{1, 1, 1};                     // 歌名/歌词文字色
  Rgb strokeColor{0, 0, 0};               // 歌名/歌词/歌手描边色
  double strokeWidthPt = 0;  // 默认无描边（beta.7）             // 歌名/歌词描边宽（pt）；歌手为其 2/3
  bool bold = true;                       // 歌名/歌词粗体
  bool italic = false;                    // 歌名/歌词/歌手斜体
  TextAlign align = TextAlign::Center;    // a:pPr algn（l/ctr/r）
  double lineHeight = 1.0;                // a:lnSpc spcPct = lineHeight*100000
  std::optional<TextShadow> shadow;       // 歌名/歌词/歌手阴影（outerShdw，
                                          // offset/radius 为 pt，照 Electron
                                          // ebRunXml）；空 = 不写（旧行为）
  DecorationKind decoration = DecorationKind::None;  // 装饰（几何同 .pro/预览）
  double baseZhSizeAt720 = kBaseZhSizeAt720;  // 歌词中文基准字号（720 高），装饰随之缩放
  bool withPinyin = false;                // 逐字拼音（金色，汉字正上方居中）
  bool pinyinWithTone = true;             // 带调开关（默认带调，铁律）
  bool withEnglish = false;               // 英文译文行（浅蓝，中文正下方）
  bool auxStrokeOn = false;               // 同 ProOptions：拼音/英文描边默认关、可选开
  // 英文译文：与 pages 平行的二维数组 translations[页][行]，可稀疏
  // （缺页/缺行/空串 = 该行无译文；某页任一行有译文时整页预留英文层高）。
  // 注：2026-12-16 写此文件时 model::Page 尚无 translations 字段
  // （已 grep 确认），故译文经 options 传入；model 加上 Page.translations
  // 后，集成方一行循环填充本字段即可，或届时改 exportPptx 内部来源。
  bool titleFollowsSongRule = true;  // 歌名页跟随整首最长行规则（默认一致）；
                                     // false=歌名页按自身文本计算，其余页仍全歌统一
  std::vector<std::vector<std::string>> translations;
  // 0.4.0
  double charSpacing = 0;
  double paraSpacing = 0;
  double marginL = 0, marginT = 0, marginR = 0, marginB = 0;
  int textTransform = 0;
  double titleSizeScale = 1.0;
  ShapeSettings shape;
  bool showNextLine = false;
  std::map<std::string, std::string> nextLineCustom;
  std::map<std::string, std::string> nextLineMode;  // 同 ProOptions 三档
  double nextLineSize = 36.0;
  std::optional<Rgb> nextLineColor;
  std::string nextLinePos = "bottom";  // 同 ProOptions 六位置
  bool nextLineStrokeFollow = true;  // 同 ProOptions（beta.8）
  std::string labelLang;
  std::map<std::string, Rgb> labelClassColors;  // 同 ProOptions 差异化
  std::optional<Rgb> labelBgColor;
  std::optional<Rgb> labelTextColor;
  std::map<int, PageStyleOverride> pageStyles;
  std::vector<ScrollTextPage> scrollPages;  // 同 ProOptions（静态成页）
  std::vector<uint8_t> backgroundImage;  // 背景图字节（png/jpg）
  std::string backgroundImageExt;        // png/jpg
  std::optional<TextGradient> gradient;
};
}  // namespace lyriccore
