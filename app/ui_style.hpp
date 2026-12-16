#pragma once
#include <QString>
#include "lyriccore/ui_theme.hpp"
// 界面主题渲染（app 层）：把 core UiTheme 对齐数据（UI_ALIGN.md）转成
// Qt 样式表。液态玻璃只在 chrome 层（导航胶囊/卡片/按钮/底栏），
// 歌词内容区（预览列表）用 slideBg/slideInk 纯色，不带玻璃参数。
// Qt 样式表无 backdrop-filter：玻璃以半透明 surface 混合色近似
// （alpha 按 chrome.cardAlpha/buttonAlpha），blur/saturate 数值保留在
// 数据层，真机视觉以截图核对为准（未验 Win/Mac 渲染）。
namespace uistyle {
// CSS linear-gradient(...) -> QSS qlineargradient；解析失败返回空串。
QString cssGradientToQss(const QString& css);
// UiColor -> QSS rgba()/hex。
QString colorToQss(const lyriccore::UiColor& c);
// 整窗样式表：body 背景（glass 渐变）、chrome 卡片、模块胶囊
// （.modtab）、小胶囊（.pill）、主按钮（.btn.primary）/非主按钮、
// 输入框、列表、菜单、状态栏，全部取主题配套色。
QString styleSheetForTheme(const lyriccore::UiTheme& t);
}  // namespace uistyle
