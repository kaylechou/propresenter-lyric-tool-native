#pragma once
#include <QImage>
#include <QString>
#include <string>
#include <vector>
#include <QStringList>
#include <QWidget>
#include "lyriccore/ui_theme.hpp"
// 界面主题渲染（app 层）：把 core UiTheme 对齐数据（UI_ALIGN.md）转成
// Qt 样式表。液态玻璃只在界面外壳层（导航胶囊/卡片/按钮/底栏），
// 歌词内容区（预览列表）用 slideBg/slideInk 纯色，不带玻璃参数。
// Qt 样式表无 backdrop-filter：务实实现分两层——
// 1) GlassBackdrop（中央区底）把 body 背景（渐变+主题色光晕）经
//    QGraphicsBlurEffect 真模糊 + saturate 饱和度提升后铺底；
// 2) 界面外壳卡片/胶囊/按钮在 QSS 里用半透明 surface
//    （alpha 按界面外壳参数 cardAlpha/buttonAlpha）盖在其上，透出的即
//    已模糊的背景层，视觉等效 backdrop blur。模糊对象是 body 背景
//    层本身（其下再无内容），不是任意下层控件；歌词内容区纯色不变。
// 真机视觉以截图核对为准（未验 Win/Mac 渲染）。
//
// 批2-D（2026-12-21，审计 B28/B29/G33/G34）：
// - 新增深色液态玻璃档（半透明深色浮层/圆角/渐变/高光边，参考用户
//   2026-12-17 参考图）：数据定义在本文件（app 层），不改 core 的
//   5 主题对齐数据；菜单/顶栏/设置恢复已在批2收口改走
//   allUiThemes() + resolveUiTheme()，深色档可选可存不回退。
// - 对比度 AA 在渲染层保证：core 色值逐值对齐 Electron 不动，QSS
//   生成时把不达标的弱化字/选中胶囊/小胶囊/主按钮底色沿原色相
//   加深（浅色字）或提亮（深色字）到 WCAG AA 正文 4.5:1，渐变
//   逐停点验（活力粉青白字压青端原 2.43、胶囊 3.14，审计 G33）。
// - 玻璃质感推广到分组框/页签/菜单/下拉/提示/滚动条/进度条等
//   界面外壳控件（半透明浮层+高光边+圆角），歌词内容区仍纯色。
namespace uistyle {
// CSS linear-gradient(...) -> QSS qlineargradient；解析失败返回空串。
QString cssGradientToQss(const QString& css);
// UiColor -> QSS rgba()/hex。
QString colorToQss(const lyriccore::UiColor& c);
// 整窗样式表：body 背景（glass 渐变）、界面外壳卡片、模块胶囊
// （.modtab）、小胶囊（.pill）、主按钮（.btn.primary）/非主按钮、
// 输入框、列表、菜单、状态栏，全部取主题配套色；文字/底色对比度
// 在此层校到 WCAG AA（见上），core 对齐色值本身不改。
QString styleSheetForTheme(const lyriccore::UiTheme& t);

// 深色液态玻璃档（批2-D 新增，id="dark-glass"）：深蓝灰 body 渐变 +
// 半透明深色浮层（卡片 surface alpha .62）+ 蓝紫渐变选中胶囊/主
// 按钮（白字逐停点 AA）+ 白高光边。字段口径与 core UiTheme 一致，
// slideBg/slideInk 与其余主题同为深底白字（歌词内容区不随外壳变）。
const lyriccore::UiTheme& darkGlassTheme();
// 全部界面主题：core 5 主题（Electron 对齐顺序）+ 深色液态玻璃。
// 菜单/顶栏遍历本表而非 core builtinUiThemes()（批2收口已接线）。
const std::vector<lyriccore::UiTheme>& allUiThemes();
// 按 id 查主题（含 dark-glass 与 core 的 Qt id/Electron key 双认）；
// 找不到回退 core 默认主题（同 uiThemeOrDefault 口径）。持久化存
// id 后重启恢复必须走本函数，否则 dark-glass 会被回退成活力粉青。
const lyriccore::UiTheme& resolveUiTheme(const std::string& id);
// 是否深色档（body 背景相对亮度 < 0.2）：外壳控件的明暗分支用，
// 不按 id 硬编码，未来新增深色变体自动适用。
bool isDarkTheme(const lyriccore::UiTheme& t);
// WCAG 相对亮度对比度（1..21）；半透明色先按 under 合成再算。
// 供测试/截图核对断言 AA，不参与正常渲染路径之外的决策。
double contrastRatio(const lyriccore::UiColor& fg,
                     const lyriccore::UiColor& bg,
                     const lyriccore::UiColor& under);

// 全局打磨回补（审计 B31/E03，2026-12-21）：整窗打磨在 mainwindow
// 构造里无条件覆盖各页已设的控件尺寸（spin/combo 宽度上限被统一
// 重置为 220/240/480、导航胶囊最小高 38 被统一 34 覆盖、36x28
// 色块被撑高、每个嵌套布局都被塞 12/10 边距）。打磨先于
// helptip::installAll 执行，故 installAll 入口调用本函数回补；
// 将来打磨本身改成「只收紧不放宽」后，本函数仍可安全保留（幂等、
// 只收紧上限/恢复下限，不放宽任何已设尺寸）。
//  - 宽度上限：通用上限 spin<=220 / double<=240 / combo<=480 只
//    收紧（qMin），各页按 objectName 的设计上限（见 ui_style.cpp
//    表，与各页 setMaximumWidth 同步维护）同样只收紧恢复；
//  - 最小高：导航胶囊 nav0..nav8 恢复 38；色块（*Swatch，设计
//    36x28）恢复高 28；其余按钮 minimumHeight 不得超过其
//    maximumHeight（固定高设计不被统一最小高撑开）；
//  - 边距：嵌套布局（父级是布局）若带打磨指纹边距 (12,10,12,10)
//    则清零，页级/分组级布局（父级是 widget）的卡片内边距保留。
void repairControlSizing(QWidget* root);
// 上述口径的违例清单（空=合规）；供测试/CI 断言，repair 后应为空。
QStringList controlSizingViolations(const QWidget* root);

// 真模糊 + 饱和度：QGraphicsBlurEffect 渲染（边缘复制填充防暗边），
// saturate 按 HSL 饱和度倍率（Electron saturate(1.6/1.8) 口径，钳 0..1）。
// radius<=0 时只做饱和度；saturate<=0 或 =1 时只做模糊。
QImage blurSaturateImage(const QImage& src, double radius, double saturate);

// 中央区液态玻璃底：铺模糊后的 body 背景，子控件（导航胶囊/页栈卡片）
// 半透明盖在其上。半分辨率缓存（模糊后放大无可见损失），主题/尺寸
// 变化时失效重算。
class GlassBackdrop : public QWidget {
  Q_OBJECT
 public:
  explicit GlassBackdrop(QWidget* parent = nullptr);
  void setGlassTheme(const lyriccore::UiTheme& t);
  double blurRadius() const { return theme_.chrome.blurRadius; }
  double saturate() const { return theme_.chrome.saturate; }
  bool liquidGlass() const { return theme_.chrome.liquidGlass; }
  // 当前主题下 size 尺寸的模糊背景层（不含子控件；测试/截图核对用）。
  QImage renderBackdrop(const QSize& size) const;

 protected:
  void paintEvent(QPaintEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;

 private:
  lyriccore::UiTheme theme_;
  mutable QImage cache_;
  mutable QSize cacheSize_;
};
}  // namespace uistyle
