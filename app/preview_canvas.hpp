#pragma once
#include <QMap>
#include <QPixmap>
#include <QStringList>
#include <QString>
#include <QWidget>
#include <QRectF>
#include <vector>
#include "lyriccore/decoration.hpp"
#include "lyriccore/export_options.hpp"
#include "lyriccore/layout_const.hpp"
#include "lyriccore/model.hpp"
#include "lyriccore/theme.hpp"

// 所见即所得预览画布（0.2.0）：按导出同一几何（fitBlock 整块紧贴 +
// fitDecorationCentered 装饰）绘制主题文字色/字体/粗斜/描边/阴影/渐变、
// 装饰图形、背景图（可选）、逐字拼音（居中于每字正上方）与译文紧贴。
// 画布坐标 = 所选输出屏幕像素，控件内等比缩放铺满留边距；不另写排版。
class QPainter;
class PreviewCanvas : public QWidget {
  Q_OBJECT
 public:
  explicit PreviewCanvas(QWidget* parent = nullptr);
  struct Options {
    bool withPinyin = true;
    bool pinyinTone = true;
    bool withEnglish = true;
    double zhBaseSizeAt720 = lyriccore::kBaseZhSizeAt720;  // 默认100
    bool auxStrokeOn = false;  // 拼音/英文描边可选默认关（审计22）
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
    double nextLineSize = 36.0;
    QString nextLineColor;
    QString nextLinePos = QStringLiteral("bottom");
    // 审计 C⑥：全歌装饰基准（整首最长行/最大块）+ 歌名页跟随档 +
    // 字距。0=未传（按本页，旧行为）；caller 传全歌基准后预览装饰
    // 与导出同源、翻页不跳动。接线在 mainwindow_preview（并行路）。
    double songTextW = 0;
    double songBlockH = 0;
    bool titleFollowsSongRule = true;
    double charSpacing = 0;  // 720 基准画布单位，同导出 kerning
    bool manualFont = false, manualColor = false, manualBold = false;
    bool manualItalic = false, manualAlign = false;
    double lineHeight = 1.0;
    double marginL = 0, marginT = 0, marginR = 0, marginB = 0;
    double paraSpacing = 0;
    bool nextLineStrokeFollow = true;
    bool gradientOn = false;
    QString gradientFrom, gradientTo;
    double gradientAngle = 315;
    int textTransform = 0;
    bool strokeOn = false;
    double strokeWidth = 0;
    QString strokeColor;
    bool shadowOn = false;
    QString shadowColor;
    double shadowAngle = 315, shadowOffset = 5, shadowRadius = 5;
    double shadowOpacity = 0.75;
    int selectedLine = -1, selectedChar = -1;
    bool selectedWholeLine = false;
  };
  struct Hit { int line = -1, ch = -1; QRectF rect; };
  void setPage(const lyriccore::Page* page, const lyriccore::ThemeStyle* theme,
               lyriccore::DecorationKind decoration,
               lyriccore::CanvasSize canvas, const Options& opt);
  void clearPage(const QString& emptyText);
  bool setBackgroundImage(const QString& path);  // 空=清除；读不到返回 false
  void setBackgroundFrame(const QPixmap& frame);  // 背景视频帧（空=清除）
  QString backgroundPath() const { return bgPath_; }
  bool hasPage() const { return hasPage_; }
  std::vector<Hit> textHits() const { return hits_; }
  QSize sizeHint() const override { return QSize(880, 495); }
 signals:
  void textClicked(int lineIdx, int charIdx, bool wholeLine);
 protected:
  void paintEvent(QPaintEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
 private:
  void paintContent(QPainter& p);
  // 渲染缓存（批4-C 性能 + 批4集成多页）：同页/同样式/同尺寸重复
  // paint 直接贴图；多页 LRU 式保留最近 16 帧，翻页来回不重绘
  // （单帧缓存时切页每页都全量绘制，实测 ~50ms/次）。背景视频帧
  // 在播时不缓存。key 含全部绘制输入；超限整表清（简单有界，
  // 内存上限约 16 帧画布图）。
  QMap<QString, QPixmap> cacheMap_;
  QStringList cacheOrder_;
  lyriccore::Page page_;
  bool hasPage_ = false;
  const lyriccore::ThemeStyle* theme_ = nullptr;
  lyriccore::DecorationKind decoration_ = lyriccore::DecorationKind::Corners;
  lyriccore::CanvasSize canvas_{};
  Options opt_;
  QPixmap bg_;
  quint64 bgVersion_ = 0;  // 同路径背景图内容变更也失效缓存
  QPixmap bgFrame_;
  QString bgPath_;
  std::vector<Hit> hits_;
};
