#pragma once
#include <QImage>
#include <QString>
#include <QWidget>
#include "lyriccore/ui_theme.hpp"
// 界面主题渲染（app 层）：把 core UiTheme 对齐数据（UI_ALIGN.md）转成
// Qt 样式表。液态玻璃只在 chrome 层（导航胶囊/卡片/按钮/底栏），
// 歌词内容区（预览列表）用 slideBg/slideInk 纯色，不带玻璃参数。
// Qt 样式表无 backdrop-filter：务实实现分两层——
// 1) GlassBackdrop（中央区底）把 body 背景（渐变+主题色光晕）经
//    QGraphicsBlurEffect 真模糊 + saturate 饱和度提升后铺底；
// 2) chrome 卡片/胶囊/按钮在 QSS 里用半透明 surface
//    （alpha 按 chrome.cardAlpha/buttonAlpha）盖在其上，透出的即
//    已模糊的背景层，视觉等效 backdrop blur。模糊对象是 body 背景
//    层本身（其下再无内容），不是任意下层控件；歌词内容区纯色不变。
// 真机视觉以截图核对为准（未验 Win/Mac 渲染）。
namespace uistyle {
// CSS linear-gradient(...) -> QSS qlineargradient；解析失败返回空串。
QString cssGradientToQss(const QString& css);
// UiColor -> QSS rgba()/hex。
QString colorToQss(const lyriccore::UiColor& c);
// 整窗样式表：body 背景（glass 渐变）、chrome 卡片、模块胶囊
// （.modtab）、小胶囊（.pill）、主按钮（.btn.primary）/非主按钮、
// 输入框、列表、菜单、状态栏，全部取主题配套色。
QString styleSheetForTheme(const lyriccore::UiTheme& t);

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
