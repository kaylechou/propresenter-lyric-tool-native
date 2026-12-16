#pragma once
#include <QString>
#include "lyriccore/i18n.hpp"
#include "lyriccore/i18n_dynamic.hpp"
// app 层 i18n 绑定补充表：core 文案表（1420 条）未覆盖的 Qt 界面文案
// （Qt 独有控件/状态模板）在此补齐五语，不改 core 条数断言。
// 查文案先 core uiText、后本表；动态状态文案先 core translateDynamic
// （336 条模板），未命中再按本表 zh 模板（%1/%2 占位）匹配渲染，
// 保证切语言后状态/提示不残留上一语言。中文用过审叫法（备用线路/网络工具）。
namespace qti18n {
// key -> 当前语言文案；core 与补充表都没有时原样返回 key（便于发现漏键）。
QString text(const QString& key, lyriccore::UiLang lang);
bool has(const QString& key);
// 动态文案（已拼好的中文状态/提示，含变量）：translateDynamic 优先。
QString dynamic(const QString& zhText, lyriccore::UiLang lang,
                lyriccore::DynamicChannel channel =
                    lyriccore::DynamicChannel::Any);
// 补充表条数（测试断言覆盖规模用）。
int supplementCount();
}  // namespace qti18n
