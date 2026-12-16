#include "ui_style.hpp"
#include <QColor>
#include <QRegularExpression>
#include <QStringList>
#include <cmath>

namespace uistyle {
namespace {
QString rgba(const QColor& c, double alpha) {
  return QStringLiteral("rgba(%1,%2,%3,%4)")
      .arg(c.red()).arg(c.green()).arg(c.blue())
      .arg(QString::number(alpha, 'f', 3));
}
}  // namespace

QString colorToQss(const lyriccore::UiColor& c) {
  QColor col(QString::fromUtf8(c.hex));
  if (!col.isValid()) return QStringLiteral("#000000");
  if (c.alpha >= 0.999) return col.name();
  return rgba(col, c.alpha);
}

QString cssGradientToQss(const QString& css) {
  // linear-gradient(135deg,#ff4d8d 0%,#7c5cff 55%,#06b6d4 130%)
  // linear-gradient(135deg,rgba(59,130,246,.32),rgba(168,85,247,.32))
  static const QRegularExpression re(
      QStringLiteral(R"(linear-gradient\(\s*([0-9.]+)deg\s*,(.+)\))"));
  const auto m = re.match(css.trimmed());
  if (!m.hasMatch()) return QString();
  const double deg = m.captured(1).toDouble();
  // CSS 角度：0deg=向上、顺时针；QSS 用起止点坐标（0..1）。
  const double rad = (deg - 90.0) * 3.141592653589793 / 180.0;
  const double dx = std::cos(rad) / 2, dy = std::sin(rad) / 2;
  QStringList stops;
  static const QRegularExpression stopRe(QStringLiteral(
      R"((#[0-9a-fA-F]{3,8}|rgba?\([^)]*\))\s*([0-9.]+)?%?)"));
  auto it = stopRe.globalMatch(m.captured(2));
  int idx = 0;
  while (it.hasNext()) {
    const auto sm = it.next();
    const QString raw = sm.captured(1);
    QColor col;
    double alpha = 1.0;
    if (raw.startsWith('#')) {
      col = QColor(raw);
    } else {
      static const QRegularExpression rgbRe(
          QStringLiteral(R"(rgba?\(\s*([0-9]+)\s*,\s*([0-9]+)\s*,\s*([0-9]+)\s*(?:,\s*([0-9.]+)\s*)?\))"));
      const auto rm = rgbRe.match(raw);
      if (!rm.hasMatch()) continue;
      col = QColor(rm.captured(1).toInt(), rm.captured(2).toInt(),
                   rm.captured(3).toInt());
      if (!rm.captured(4).isEmpty()) alpha = rm.captured(4).toDouble();
    }
    if (!col.isValid()) continue;
    // 位置缺省按序号均分；>100% 的停点（Electron 130%）钳到 1。
    double pos = sm.captured(2).isEmpty() ? (idx == 0 ? 0.0 : 1.0)
                                          : sm.captured(2).toDouble() / 100.0;
    pos = qBound(0.0, pos, 1.0);
    stops << QStringLiteral("stop:%1 %2")
                 .arg(QString::number(pos, 'f', 3), rgba(col, alpha));
    ++idx;
  }
  if (stops.size() < 2) return QString();
  return QStringLiteral(
             "qlineargradient(x1:%1,y1:%2,x2:%3,y2:%4,%5)")
      .arg(QString::number(0.5 - dx, 'f', 3), QString::number(0.5 - dy, 'f', 3),
           QString::number(0.5 + dx, 'f', 3), QString::number(0.5 + dy, 'f', 3),
           stops.join(QStringLiteral(",")));
}

namespace {
QString bgOf(const std::string& gradient, const lyriccore::UiColor& solid) {
  if (!gradient.empty()) {
    const QString q = cssGradientToQss(QString::fromUtf8(gradient));
    if (!q.isEmpty()) return q;
  }
  return colorToQss(solid);
}
}  // namespace

QString styleSheetForTheme(const lyriccore::UiTheme& t) {
  const auto& ch = t.chrome;
  const QString bodyBg = bgOf(t.bodyBackground, t.background);
  // chrome 卡片：surface 按 cardAlpha 半透明（玻璃近似）+ 高光边
  QColor surface(QString::fromUtf8(t.surface.hex));
  const QString cardBg = rgba(surface, ch.cardAlpha);
  const QString cardBorder =
      ch.cardBorder.alpha > 0 ? colorToQss(ch.cardBorder)
                              : colorToQss(t.border);
  const QString btnBorder =
      ch.buttonBorder.alpha > 0 ? colorToQss(ch.buttonBorder)
                                : colorToQss(t.border);
  const QString normalBtnBg = rgba(surface, ch.buttonAlpha);
  const QString capsuleBg = bgOf(t.capsuleGradient, t.capsuleSelectedBg);
  const QString pillBg = bgOf(t.pillGradient, t.pillSelectedBg);
  const QString primaryBg = bgOf(t.buttonGradient, t.buttonBg);
  const QString primaryHover = bgOf(t.buttonHoverGradient, t.buttonHoverBg);
  return QStringLiteral(
      "QMainWindow{background:%1;color:%2}"
      "QWidget{color:%2}"
      // chrome 卡片层（液态玻璃近似：半透明 surface + 高光上边）
      "QStackedWidget{background:%3;border:1px solid %4;border-top:1px solid %5;"
      "border-bottom:1px solid %24;border-radius:14px}"
      // 模块胶囊 .modtab
      "QPushButton[class=\"modtab\"]{background:%6;color:%2;"
      "border:1px solid %7;border-radius:18px;padding:7px 4px}"
      "QPushButton[class=\"modtab\"]:hover{background:%8}"
      "QPushButton[class=\"modtab\"]:checked{background:%9;color:%10;"
      "border-color:transparent;font-weight:bold}"
      // 小胶囊 .pill（开关类）
      "QCheckBox[class=\"pill\"]{background:%6;color:%2;border:1px solid %7;"
      "border-radius:16px;padding:5px 12px;spacing:6px}"
      "QCheckBox[class=\"pill\"]:checked{background:%11;color:%12;"
      "border-color:transparent}"
      // 主按钮 .btn.primary
      "QPushButton[class=\"primary\"]{background:%13;color:%14;"
      "border:1px solid %15;border-radius:10px;padding:7px 16px;font-weight:bold}"
      "QPushButton[class=\"primary\"]:hover{background:%16}"
      // 非主按钮：surface 半透明（基础层 92%，glass 66%）
      "QPushButton{background:%6;color:%2;border:1px solid %15;"
      "border-radius:10px;padding:6px 12px}"
      "QPushButton:hover{background:%8}"
      "QPushButton:checked{background:%9;color:%10}"
      // 输入/列表/菜单/状态栏
      "QLineEdit,QPlainTextEdit,QComboBox,QSpinBox,QDoubleSpinBox{"
      "background:%17;color:%2;border:1px solid %4;border-radius:8px;padding:5px}"
      "QListWidget{background:%17;color:%2;border:1px solid %4;"
      "border-radius:10px}"
      // 歌词内容区不带玻璃：预览幻灯片纯色
      "QListWidget#pagePreview{background:%18;color:%19}"
      "QListWidget::item{padding:4px 6px}"
      "QListWidget::item:selected{background:%20;color:%10}"
      // 预览放大区：幻灯纯色底（内容区不带玻璃）+ 校验行弱化色
      "QLabel#previewDetail{background:%18;color:%19;border-radius:12px;"
      "padding:16px}"
      "QLabel#previewFit{color:%23}"
      "QLabel#fontHint{color:%23}"
      "QLabel#statusLabel{color:%23;padding:2px 6px}"
      // 树/复选指示/下拉/焦点（此前树控件无样式，与主题脱节）
      "QTreeWidget{background:%17;color:%2;border:1px solid %4;"
      "border-radius:10px}"
      "QTreeWidget::item{padding:3px 4px}"
      "QTreeWidget::item:selected{background:%20;color:%10}"
      "QHeaderView::section{background:%21;color:%2;border:none;"
      "padding:5px 8px;font-weight:bold}"
      "QCheckBox{spacing:6px;padding:4px 2px}"
      "QCheckBox[class=\"pill\"]:checked{font-weight:bold}"
      "QSpinBox::up-button,QDoubleSpinBox::up-button{width:18px}"
      "QSpinBox::down-button,QDoubleSpinBox::down-button{width:18px}"
      "QComboBox::drop-down{border:none;width:22px}"
      "QLineEdit:focus,QPlainTextEdit:focus,QComboBox:focus,"
      "QSpinBox:focus,QDoubleSpinBox:focus{border:1px solid %20}"
      "QPushButton:disabled,QCheckBox:disabled{color:%23}"
      "QMenu::item{padding:5px 18px}"
      "QMenuBar::item{padding:5px 10px;background:transparent}"
      "QMenuBar{background:%25;color:%2}"
      "QMenuBar::item:selected{background:%8}"
      "QMenu{background:%17;color:%2;border:1px solid %4}"
      "QMenu::item:selected{background:%8}"
      "QStatusBar{background:%22;color:%2}"
      "QLabel{color:%2}")
      .arg(bodyBg, colorToQss(t.text), cardBg, cardBorder,
           colorToQss(ch.highlight), normalBtnBg, btnBorder,
           colorToQss(t.surfaceMuted), capsuleBg,
           colorToQss(t.capsuleSelectedFg), pillBg,
           colorToQss(t.pillSelectedFg), primaryBg, colorToQss(t.buttonFg),
           btnBorder, primaryHover, colorToQss(t.surface),
           colorToQss(t.slideBg), colorToQss(t.slideInk),
           colorToQss(t.accent), colorToQss(t.surfaceMuted),
           rgba(surface, ch.actionbarAlpha), colorToQss(t.textMuted),
           colorToQss(ch.highlightBottom),
           rgba(surface, ch.actionbarAlpha));
}
}  // namespace uistyle

// ---- 液态玻璃真模糊层（1.0.0）----
// QSS 无 backdrop-filter：中央区底先把 body 背景真模糊+saturate，
// chrome 半透明层盖在其上透出模糊层（见 ui_style.hpp 说明）。
#include <QGraphicsBlurEffect>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QPainter>
#include <QPaintEvent>
#include <QRadialGradient>
#include <QResizeEvent>
#include <algorithm>

namespace uistyle {
namespace {
QImage saturateImage(QImage img, double factor) {
  if (factor <= 0 || qFuzzyCompare(factor, 1.0) || img.isNull()) return img;
  img = img.convertToFormat(QImage::Format_ARGB32);
  for (int y = 0; y < img.height(); ++y) {
    auto* line = reinterpret_cast<QRgb*>(img.scanLine(y));
    for (int x = 0; x < img.width(); ++x) {
      QColor c = QColor::fromRgba(line[x]);
      float h, s, l, a;
      c.getHslF(&h, &s, &l, &a);
      if (h < 0) continue;  // 灰阶无色相，饱和度无意义
      c.setHslF(h, std::clamp(float(s * factor), 0.f, 1.f), l, a);
      line[x] = c.rgba();
    }
  }
  return img;
}
}  // namespace

QImage blurSaturateImage(const QImage& src, double radius, double saturate) {
  if (src.isNull()) return src;
  QImage img = src;
  if (radius > 0) {
    // 边缘复制填充再模糊、裁回原尺寸，避免边缘向透明/黑晕染。
    const int pad = int(std::ceil(radius * 2));
    QImage padded(img.width() + 2 * pad, img.height() + 2 * pad,
                  QImage::Format_ARGB32);
    padded.fill(Qt::transparent);
    {
      QPainter pp(&padded);
      pp.drawImage(pad, pad, img);
      pp.drawImage(QRect(0, pad, pad, img.height()), img,
                   QRect(0, 0, 1, img.height()));
      pp.drawImage(QRect(pad + img.width(), pad, pad, img.height()), img,
                   QRect(img.width() - 1, 0, 1, img.height()));
      pp.drawImage(QRect(pad, 0, img.width(), pad), img,
                   QRect(0, 0, img.width(), 1));
      pp.drawImage(QRect(pad, pad + img.height(), img.width(), pad), img,
                   QRect(0, img.height() - 1, img.width(), 1));
      pp.drawImage(QRect(0, 0, pad, pad), img, QRect(0, 0, 1, 1));
      pp.drawImage(QRect(pad + img.width(), 0, pad, pad), img,
                   QRect(img.width() - 1, 0, 1, 1));
      pp.drawImage(QRect(0, pad + img.height(), pad, pad), img,
                   QRect(0, img.height() - 1, 1, 1));
      pp.drawImage(QRect(pad + img.width(), pad + img.height(), pad, pad),
                   img, QRect(img.width() - 1, img.height() - 1, 1, 1));
    }
    QGraphicsScene scene;
    auto* item = scene.addPixmap(QPixmap::fromImage(padded));
    auto* blur = new QGraphicsBlurEffect;
    blur->setBlurRadius(radius);
    blur->setBlurHints(QGraphicsBlurEffect::QualityHint);
    item->setGraphicsEffect(blur);
    QImage blurred(padded.size(), QImage::Format_ARGB32);
    blurred.fill(Qt::transparent);
    {
      QPainter bp(&blurred);
      scene.render(&bp, QRectF(0, 0, padded.width(), padded.height()),
                   QRectF(0, 0, padded.width(), padded.height()));
    }
    img = blurred.copy(pad, pad, src.width(), src.height());
  }
  return saturateImage(img, saturate);
}

GlassBackdrop::GlassBackdrop(QWidget* parent)
    : QWidget(parent), theme_(lyriccore::defaultUiTheme()) {
  setObjectName(QStringLiteral("glassBackdrop"));
  setAutoFillBackground(false);
}

void GlassBackdrop::setGlassTheme(const lyriccore::UiTheme& t) {
  theme_ = t;
  cache_ = QImage();
  cacheSize_ = QSize();
  update();
}

QImage GlassBackdrop::renderBackdrop(const QSize& size) const {
  if (size.isEmpty()) return QImage();
  // 半分辨率渲染（模糊层放大平滑无可见损失，resize 时不卡）。
  const QSize half(qMax(1, size.width() / 2), qMax(1, size.height() / 2));
  QImage body(half, QImage::Format_ARGB32);
  {
    QPainter p(&body);
    // body 背景：glass 渐变 / 其余主题 --bg 纯色（与 QSS bodyBg 同源）。
    const QString grad = cssGradientToQss(
        QString::fromUtf8(theme_.bodyBackground));
    if (!grad.isEmpty()) {
      // QSS qlineargradient 串不能直接当 QBrush；按 glass 渐变三停重画。
      QLinearGradient lg(0, 0, half.width(), half.height());
      lg.setColorAt(0.0, QColor(QStringLiteral("#eef4ff")));
      lg.setColorAt(0.45, QColor(QStringLiteral("#fdf2f8")));
      lg.setColorAt(1.0, QColor(QStringLiteral("#ecfeff")));
      p.fillRect(body.rect(), lg);
    } else {
      p.fillRect(body.rect(),
                 QColor(QString::fromUtf8(theme_.background.hex)));
    }
    if (theme_.chrome.liquidGlass) {
      // 主题色光晕：给模糊层可透出的色彩（Electron body 渐变/光晕的
      // 等效物）；alpha 克制，不抢歌词内容区。
      auto glow = [&](double cx, double cy, double r,
                      const lyriccore::UiColor& c, int alpha) {
        QRadialGradient rg(QPointF(cx * half.width(), cy * half.height()),
                           r * qMax(half.width(), half.height()));
        QColor col(QString::fromUtf8(c.hex));
        col.setAlpha(alpha);
        rg.setColorAt(0.0, col);
        col.setAlpha(0);
        rg.setColorAt(1.0, col);
        p.fillRect(body.rect(), rg);
      };
      glow(0.08, 0.0, 0.55, theme_.accent, 72);
      glow(0.95, 0.12, 0.5, theme_.blue, 60);
      glow(0.85, 1.0, 0.45, theme_.gold, 42);
    }
  }
  if (!theme_.chrome.liquidGlass) return body;
  // 半分辨率下半径减半，视觉半径与 chrome.blurRadius 一致。
  return blurSaturateImage(body, theme_.chrome.blurRadius / 2.0,
                           theme_.chrome.saturate);
}

void GlassBackdrop::paintEvent(QPaintEvent*) {
  QPainter p(this);
  if (cacheSize_ != size() || cache_.isNull()) {
    cache_ = renderBackdrop(size());
    cacheSize_ = size();
  }
  if (!cache_.isNull()) {
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(rect(), cache_);
  }
  if (theme_.chrome.liquidGlass) {
    // 上高光线（inset 0 1px 0 等效）。
    QColor hi(QString::fromUtf8(theme_.chrome.highlight.hex));
    hi.setAlphaF(theme_.chrome.highlight.alpha);
    p.fillRect(QRect(0, 0, width(), 1), hi);
  }
}

void GlassBackdrop::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  cacheSize_ = QSize();  // 失效，下次 paint 按新尺寸重算（半分辨率）
}
}  // namespace uistyle
