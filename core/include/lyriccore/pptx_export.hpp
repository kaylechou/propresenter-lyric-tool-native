#pragma once
#include "lyriccore/export_options.hpp"  // PptxOptions（原 API 兼容）
#include "lyriccore/model.hpp"
#include <cstdint>
#include <string>
#include <vector>
namespace lyriccore {
// 真实 .pptx 导出（Office Open XML，core 零第三方依赖，手写 zip + XML）。
// zip 用 stored 方法（method 0，不压缩）：合法 zip，PowerPoint/WPS/LibreOffice
// 均可打开；文件比 deflate 大（纯 XML 文本，量级几十 KB），换取零依赖与可审计。
// CRC32 自写（IEEE 多项式）。不是 HTML 改后缀。
//
// 几何与 .pro 同源（PRO_EXPORT_GAPS.md §4.2，720 高基准，s = canvasH/720）：
// 中文 84s / 拼音 34s / 英文 42s，歌名页 110s/36s/48s；框高倍数
// 中文 1.16 / 拼音 1.32 / 英文 1.38，层间 拼音->中文 +2s、中文->英文 +4s，
// 行间 26s，横向 x=70s、w=canvasW-140s；逐字拼音 cw 定位照 §4.2。
// PPT 行高余量（AGENTS.md 教训：手机 PowerPoint/WPS 单倍行距约 1.58 倍字号，
// 远大于 LibreOffice）：每个文本框高度取 max(几何倍数, 1.58) * 字号，
// spAutoFit（展开以适应文本，不自动缩字）、wrap 开；整块按含余量的高度
// 复核并 shrink 字号，保证完整入画布（并预留页角段落名位置）。
// 逐字/逐句格式（Page.charFormats，paginate 透传）：逐字颜色/粗体/
// 斜体/字号/字体成独立 a:r run（描边宽随 run 字号等比），逐句整行
// 同值即单 run 带覆盖；逐段对齐/行距（customized 时）+ zhSizeScale
// 字号倍率（整块同缩）。几何/框高/1.58 行高余量不变；逐字字号倍率
// 进宽度估算与拼音字格（放大整页 shrink 入框）。
// pages 原样成页（歌名页由 paginate 的 isTitlePage 标记；不擅自增删页）。
// 无有效歌词页（hasExportableLyricPages=false）返回空，调用方报错不写文件。
// 段落名写进每页备注（notesSlide）并在页角小字标注。
std::vector<uint8_t> exportPptx(const Song& song, const std::vector<Page>& pages,
                                const PptxOptions& opt = {});
}
