#pragma once
// help_tip.hpp — 可复用「❓ 悬浮教程」组件（1.1.0 子任务 C）。
//
// 行为口径（用户定）：
//  - 每个主要功能按钮/控件后加 ❓；鼠标悬浮 ❓ 或点击 ❓ 显示悬浮说明窗，
//    鼠标离开（按钮与说明窗都不在）或点说明窗右上角关闭后不显示；
//    点击 ❓ 为「钉住」，再点一次或点关闭才收起，方便读长说明。
//  - 点击功能按钮本身后也悬浮显示该功能说明（自动收起；若点击打开了
//    模态对话框则不叠加显示，避免压在文件选择框等上面）。
//  - 五语 zh-CN/zh-TW/en/ja/ko，文案表在本组件内（help_tip.cpp），
//    显示时按当前界面语言取文案，切语言后下一次悬浮即新语言。
//
// 接入方式：
//  - helptip::installAll(root, langCodeGetter)：按 objectName 注册表扫描
//    root 子树，给命中控件包一层「控件 + ❓」横排（QLayout::replaceWidget
//    原位替换，box/grid/form 布局都适用；控件 objectName/父子关系不变，
//    findChild 仍可达）。重复调用幂等（已接入控件打 property 标记）。
//  - helptip::installGlobal(langCodeGetter)：在 qApp 上装事件过滤器，
//    之后任何 QDialog 显示时自动 installAll（OCR 设置/高级设置/画布/
//    GitHub 同步/中央歌库/反馈等对话框无需逐个改 builder）。
//  - helptip::withHelp(widget, key, langCodeGetter)：手动包装单个控件
//    （对话框表单行等需要显式摆放时用），返回包装 widget。
//
// 覆盖清单 = helptip::registeredKeys()（objectName 列表）；
// helptip::installedCount(root) 数已接入的 ❓ 个数（测试/汇报用）。
#include <QString>
#include <QStringList>
#include <functional>

class QWidget;

namespace helptip {

// 当前界面语言代码提供者（"zh-CN"/"zh-TW"/"en"/"ja"/"ko"）。
using LangGetter = std::function<QString()>;

// 注册表全部 key（= 目标控件 objectName）。
QStringList registeredKeys();
// 某 key 在指定语言下的标题/正文；key 不存在返回空串。
QString titleFor(const QString& key, const QString& langCode);
QString bodyFor(const QString& key, const QString& langCode);
// 关闭按钮文案（五语）。
QString closeText(const QString& langCode);
// 菜单动作悬浮说明（批4-A/E09：菜单内放不了 ❓，用 statusTip/toolTip
// 显示对应控件的 ❓ 正文；无映射返回空串）。
QString menuTipFor(const QString& actionName, const QString& langCode);

// 给 root 子树内注册表命中的控件接入 ❓；返回本次新接入个数。
// 包装口径（审计 B31，2026-12-21）：目标控件保留正常 sizeHint——
// 按钮水平策略恢复 Minimum（本就 Expanding 的导航胶囊除外）、
// 不清 minimumWidth、不设 Ignored/零宽上限；❓ 固定 16 宽紧跟其后，
// 不挤压目标控件。入口先调用 uistyle::repairControlSizing 回补
// 整窗打磨覆盖掉的宽度上限/最小高/嵌套边距（审计 E03）。
int installAll(QWidget* root, LangGetter langCode);
// 包装宽度违例清单（空=合规）：目标被压零宽、按钮策略 Ignored、
// 包装最小宽装不下「目标 sizeHint + ❓」等；供测试/CI 断言
// （实际宽度项仅在 root 可见且已布局时判定）。
QStringList wrappedWidthViolations(const QWidget* root);
// 全局对话框自动接入（重复调用只更新语言提供者）。
void installGlobal(LangGetter langCode);
// 手动包装：返回含 widget + ❓ 的横排 widget（widget 改挂到包装下）。
QWidget* withHelp(QWidget* widget, const QString& key, LangGetter langCode);
// root 子树内已接入 ❓ 个数。
int installedCount(const QWidget* root);
// ❓ 字色随界面明暗切换（批4集成对比度：固定深粉 #c2255c 在
// 深色液态玻璃卡片上仅 3.00 不达 AA；深色档换浅粉）。主窗
// setUiThemeId 调用；已安装按钮即时刷新，新按钮用当前色。
void setDarkTheme(bool dark);

}  // namespace helptip
