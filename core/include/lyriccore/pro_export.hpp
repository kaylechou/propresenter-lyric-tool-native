#pragma once
#include "lyriccore/export_options.hpp"  // ProOptions 等（原 API 兼容）
#include "lyriccore/model.hpp"
#include <cstdint>
#include <string>
#include <vector>
namespace lyriccore {
// 生成最小可用 .pro（21.4.2 schema 子集，手写 protobuf wire，字段号见
// PREPARATION.md 第 4 节与 PRO_EXPORT_GAPS.md）。
// 布局对齐 2026-12-15 对照版（s=canvasH/720，横向 x=70s、w=canvasW-140s）：
// 歌词页中文基准 100s、拼音/英文按 34/84、42/84 比例，歌名页中文
// 单行 120s、多行 115s（样件 115-130，2026-12-31 用户定）；
// 逐行 Pinyin→Lyrics→English 三层紧贴（层间 +2s/+4s），整块垂直居中，
// 放不下整块 shrink（fitBlock）。所有文本元素 scale_behavior=1
// （展开以适应文本）；装饰元素 info=1、不写 scale_behavior。
// 样式同步（2026-12-16）：歌名页字体/填充渐变/描边/阴影/滚动/转场与
// 歌词页/主题统一，titleFollowsSongRule 只影响装饰几何基准；防溢出与
// scale_behavior=1 两档恒生效。描边宽随实际字号等比（歌名大字描边同比例）。
// 逐字/逐句/逐段格式（Page.charFormats / Page.format，paginate 透传）：
// 逐字多段进 RTF（颜色/粗体/斜体/字号/字体分别成段，扩展色表按每段
// 真实文字色追加、背景恒透明，\cb3 后分隔空格；original_font 按 run
// 分段 range）；逐句整行同值折叠进元素级样式（与 RTF 同值）；逐段
// 对齐/行距（customized 时）+ zhSizeScale 字号倍率（整块同缩、
// fitBlock shrink 防溢出）。有渐变时元素级+逐段级双处写不被逐字
// 格式覆盖：逐字颜色让位于渐变（照对照版 keep_gradient 时 RTF
// 文字色用基准色的口径），粗斜/字号/字体仍逐字生效。逐字字号倍率
// 进宽度估算与拼音字格（放大整页 shrink 入框）；框高几何不变，
// 倍率过大时展开以适应文本可能与相邻层重叠（未真机验）。
// 不考虑 7.16、不做 .pro6。无有效歌词（净化后为空）返回空字节=
// 失败信号，调用方报错不写文件。uuid 由调用方注入以便测试确定性；空则内部生成。
std::vector<uint8_t> exportPro(const Song& song, const std::vector<Page>& pages,
                               const ProOptions& opt = {},
                               const std::vector<std::string>& uuids = {});
}
