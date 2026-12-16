#pragma once
#include <QPixmap>
#include <QString>
#include <QWidget>
#include "lyriccore/decoration.hpp"
#include "lyriccore/layout_const.hpp"
#include "lyriccore/model.hpp"
#include "lyriccore/theme.hpp"

// 所见即所得预览画布（0.2.0）：按导出同一几何（fitBlock 整块紧贴 +
// fitDecorationCentered 装饰）绘制主题文字色/字体/粗斜/描边/阴影/渐变、
// 装饰图形、背景图（可选）、逐字拼音（居中于每字正上方）与译文紧贴。
// 画布坐标 = 所选输出屏幕像素，控件内等比缩放铺满留边距；不另写排版。
class PreviewCanvas : public QWidget {
  Q_OBJECT
 public:
  explicit PreviewCanvas(QWidget* parent = nullptr);
  struct Options {
    bool withPinyin = true;
    bool pinyinTone = true;
    bool withEnglish = true;
    double zhBaseSizeAt720 = 84.0;
    QString fontFamily = QStringLiteral("Microsoft YaHei");
    QString textColorHex = QStringLiteral("#ffffff");
    bool bold = true;
    bool italic = false;
    int align = 2;  // 0左 1右 2居中
    double zoom = 1.0;
    QString emptyText;
    // 0.4.0：主题形状几何/通用形状/下一句（与导出同一口径）
    QString themeId;
    QString shapeKind = QStringLiteral("none");
    QString shapeFill = QStringLiteral("#000000");
    double shapeFillAlpha = 0.5;
    bool shapeStrokeOn = true;
    double shapeStrokeW = 3;
    QString shapeStrokeColor = QStringLiteral("#ffffff");
    QString shapePos = QStringLiteral("text");
    QString nextLine;
  };
  void setPage(const lyriccore::Page* page, const lyriccore::ThemeStyle* theme,
               lyriccore::DecorationKind decoration,
               lyriccore::CanvasSize canvas, const Options& opt);
  void clearPage(const QString& emptyText);
  bool setBackgroundImage(const QString& path);  // 空=清除；读不到返回 false
  void setBackgroundFrame(const QPixmap& frame);  // 背景视频帧（空=清除）
  QString backgroundPath() const { return bgPath_; }
  bool hasPage() const { return hasPage_; }
  QSize sizeHint() const override { return QSize(880, 495); }
 protected:
  void paintEvent(QPaintEvent* event) override;
 private:
  lyriccore::Page page_;
  bool hasPage_ = false;
  const lyriccore::ThemeStyle* theme_ = nullptr;
  lyriccore::DecorationKind decoration_ = lyriccore::DecorationKind::Corners;
  lyriccore::CanvasSize canvas_{};
  Options opt_;
  QPixmap bg_;
  QPixmap bgFrame_;
  QString bgPath_;
};
