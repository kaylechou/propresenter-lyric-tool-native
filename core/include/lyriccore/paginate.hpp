#pragma once
#include "lyriccore/model.hpp"
#include <string>
namespace lyriccore {
struct PaginateOptions {
  int maxCharsPerPage = 24;   // 默认 24 字（整行装页不拆行）
  int maxLinesPerPage = 2;    // 真实样件每页通常 2 行
  bool titlePage = true;      // 歌名页开关
  // 0.4.0 拆页模式（Electron pageBy/mode/labelAsTag）：
  // pageBy: "both"=行数+字数（旧行为默认）/"lines"=只按行数/"chars"=只按字数
  // mode: "section"=按段落不跨页（旧行为）/"flow"=连续拆页跨段排满
  // labelAsTag: true=段落名作标签不上屏（旧行为）/false=段落名作正文首行
  std::string pageBy = "both";
  std::string mode = "section";
  bool labelAsTag = true;
};
// 整行装页：逐行累加字数，超上限或超行数则新起一页；单行本身超上限时
// 独占一页（不拆行，由导出层缩字号处理）。空白页不产生。
// Line.translation 透传到 Page.translations（与 lines 平行）；歌名页透传
// Song.titleTranslation / artistTranslation 与
// Song.titleCharFormats / artistCharFormats（补丁 B，歌名页逐字格式）。
std::vector<Page> paginate(const Song& song, const PaginateOptions& opt = {});
// 整块高度（多语铁律）：原文+拼音+译文整块计算，间距随字号走。
struct BlockMetrics {
  double zhSize, pinSize, enSize;      // 字号（画布坐标）
  double blockHeight;                  // 单行整块高（含层间紧贴间距）
  double totalHeight;                  // 全部行 + 行间距
  bool fitsCanvas;
  double gapAfterPinyin = 0;           // 拼音框→中文框间隙（导出层与此共用，防公式漂移）
  double gapAfterLyrics = 0;           // 中文框→英文框间隙
  double lineGap = 0;                  // 行间隙
  // 逐字倍率防护（补丁 B）：本页最大逐字 sizeScale（<1 按 1 计）与
  // 中文框高（= zhSize*1.16*maxCharScale）。导出/预览一律用
  // zhBoxHeight 推进纵向，放大字不再压拼音/英文/下一行。
  double maxCharScale = 1.0;
  double zhBoxHeight = 0;
};
// 本页/本行最大逐字 sizeScale（无格式/非正按 1；返回值 >=1，
// 缩小字不缩小框高，保持既有几何不回归）。
double maxCharSizeScale(
    const std::vector<std::optional<CharFormat>>& charFormats);
double maxCharSizeScale(const Page& page);
// 给定画布高与行数，自动缩小字号直至整块入画布。minZhSize 是
// 常规 shrink 下限；到下限仍放不下（行数过多等）时继续等比缩
// 直至整块入画布——不溢出/不裁优先于字号下限（任务A）。
// 比例/框高/间隙对齐 2026-12-15 对照版比例（拼音→中文 zh*2/84、
// 中文→英文 zh*4/84、行间隙 zh*26/84，框高中文 1.16/拼音 1.32/英文 1.38）；
// 间隙与拼音/英文字号随 zh 等比（layout_const.hpp 单一来源），
// 用户改字号与整块 shrink 时成组联动。
// basePinSize/baseEnSize >0 时用显式基准（歌名页 pin 36s/en 48s），
// shrink 时与 zh 等比缩；=0 时按歌词页比例 pin=zh*34/84、en=zh*42/84。
// maxCharScale>1（补丁 B）：中文框高按最大倍率重算（zh*1.16*倍率），
// 整块超画布可用高时自动缩整页字号（拼音/英文等比），层间不重叠、
// 不出画布；另预留装饰上下间距+安全边距，装饰能包住整块。
// maxCharScale<=1 时比例口径不变（基准字号 2026-12-31 抬到 100）。
BlockMetrics fitBlock(double canvasH, int lineCount, double baseZhSize,
                      bool withPinyin, bool withEnglish, double minZhSize = 26.0,
                      double basePinSize = 0.0, double baseEnSize = 0.0,
                      double maxCharScale = 1.0,
                      double marginTop720 = 0.0, double marginBottom720 = 0.0,
                      double paraSpacing720 = 0.0);

// 全文本 expand-to-fit 评估（beta.7 用户定）：所有文本元素框随字号
// 展开、不溢出不裁字（.pro scale_behavior=1 / .pptx spAutoFit /
// 预览同几何）；放不下自动缩字号，但缩到影响观感时必须明确提示
// 用户、不静默。assessTextFit 全歌逐页算实际字号（整块高 shrink +
// 长行宽 shrink 同口径），返回需提示的问题（无问题返回空）。
enum class TextFitIssueKind {
  Small = 1,      // 自动缩后字号偏小（<44@720），观感受影响
  Tiny = 2,       // 缩到极小（<32@720），建议重分页/减行/拆行
  Unreadable = 3, // 低于可读下限（<20@720，2026-12-31）：超长单行
                  // 缩到极小仍导出成功的问题项，app 必须明确弹窗
                  // 提示重分页/拆行，不得静默报成功
};
struct TextFitIssue {
  int page = 0;              // 页序（0 基，含歌名页）
  TextFitIssueKind kind = TextFitIssueKind::Small;
  double zhSizeAt720 = 0;    // 该页实际中文基准字号（720 口径）
};
std::vector<TextFitIssue> assessTextFit(const std::vector<Page>& pages,
                                        double canvasW, double canvasH,
                                        double baseZhSizeAt720,
                                        bool withPinyin, bool withEnglish,
                                        double marginTop720 = 0.0,
                                        double marginBottom720 = 0.0,
                                        double paraSpacing720 = 0.0);
}
