#pragma once
#include <array>
#include <string>
#include <vector>
#include "lyriccore/i18n.hpp"
namespace lyriccore {
// 动态文案翻译（Electron index.html 的 FIXB2_TABLE + TRILANG 模式表）。
//
// 背景：Electron 运行时拼出来的状态/toast 文案（如「已导出到文件夹（3 个
// 文件）」）没有 key，靠段模板匹配整句翻译：中文段 s 依次在句中出现，段间
// 夹的变量原样保留，译文按同序号段拼接。本文件把该机制原样搬到 core，
// 数据由 tools/gen/gen_i18n_dynamic.js 从 Electron index.html 实读生成
// （core/src/i18n_dynamic_data.inc），不要手改数据文件。
//
// 表构成（顺序即匹配优先级，首命中即停，与 Electron 一致）：
//   1. FIXB2_TABLE 初表 296 条（index.html L24725）
//   2. TITLEPAGE 运行时 push 的 9 条（L24842-24852）
//      => FIXB2 运行时共 305 条（不是 296，296 只是初表字面量条数）
//   3. TRILANG_TOASTS 24 条（L24235，toast 专用）
//   4. TRILANG_LIVEPROG 7 条（L24275，liveProg 专用）
// Electron 实际调用链：FIXB2 包装在最外层先译，未命中（仍为中文）才落到
// TRILANG 的 toast/liveProg 包装。故 channel 决定 3/4 是否参与：
//   Toast  -> FIXB2 + TRILANG_TOASTS
//   Live   -> FIXB2 + TRILANG_LIVEPROG
//   Status -> 只有 FIXB2（setStatus/setXfStatus/cloudStatus/wmSetStatus 等）
//   Any    -> 全部（Qt 侧不区分来源的通用状态文本用）
//
// 匹配语义（逐条对齐 Electron fixb2Match/fixb2RenderParallel/
// fixb2RenderTpl/fixb2Translate 与 trilnagTranslateToast/Live）：
//   - 首段 s[0] 必须为句首前缀（s[0] 为空串时无前缀要求，变量在首段前）；
//   - 其余段按序找首次出现位置，段间文本即变量 gap，原样带入译文；
//   - optional[i]=true 的段找不到则跳过（译文也不出该段），其余段找不到
//     整条不命中；
//   - tail=true 时末段后可带任意变量尾巴（原样保留）；tail=false 时末段
//     后还有剩余文本则不命中；
//   - tpl（调序模板，仅 ja/ko 有）非空时按模板渲染：{v:i} 替换为第 i 段
//     后的变量（末段后变量即 tail，tail=false 时为空串），未知序号替换为
//     空串；无 tpl 时按平行段拼接；
//   - suffixMatch=true（TRILANG 表）：首段为前缀、末段必须为后缀，中间
//     整体为单个变量（与 FIXB2 的「首次出现」不同，变量内可含末段文本）；
//   - zh-CN：不翻译，原样返回，但 hit 仍报告是否命中（Electron 同）；
//   - 未命中：原样返回，hit=false，index=-1，绝不改写未知文本。
enum class DynamicSource { Fixb2, TrilangToast, TrilangLive };
enum class DynamicChannel { Any, Toast, Live, Status };

struct DynamicTextPattern {
  DynamicSource source;
  int sourceIndex;  // 在来源表内的序号（FIXB2 0..304，含 push 的 296..304）
  bool tail;        // 末段后可带变量尾巴（FIXB2 的 t）
  bool suffixMatch; // TRILANG 前缀+后缀匹配（见上）
  // 五语段，顺序同 allUiLangs：zh-CN(s) / zh-TW(tw) / en / ja / ko。
  // 每语段数与 zh-CN 段数相同（个别段可为空串，系语序需要，非缺译）。
  std::array<std::vector<std::string>, 5> segments;
  std::vector<bool> optional;  // 与 zh-CN 段同长；空表示全非可选
  std::array<std::string, 5> tpl;  // 调序模板，空串=无（实际仅 ja/ko 有）
};

// 全部动态模板（336 条，顺序即优先级）。
const std::vector<DynamicTextPattern>& dynamicTextPatterns();

struct DynamicTranslateResult {
  std::string text;  // 译文；未命中或 zh-CN 时为原文
  bool hit = false;  // 是否命中某条模板
  int index = -1;    // 命中模板在 dynamicTextPatterns() 中的下标，未命中 -1
};

// 翻译一条动态文案。lang 为目标界面语言；channel 见文件头说明。
DynamicTranslateResult translateDynamic(const std::string& text, UiLang lang,
                                        DynamicChannel channel =
                                            DynamicChannel::Any);
// 完整性自检：返回段数不一致/缺段的 "index@langCode" 列表；内置表应为空。
std::vector<std::string> missingDynamicTexts(
    const std::vector<DynamicTextPattern>& patterns = dynamicTextPatterns());
}  // namespace lyriccore
