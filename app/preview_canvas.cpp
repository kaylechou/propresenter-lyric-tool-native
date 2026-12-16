// 所见即所得预览画布实现（0.2.0）。几何单一来源：core fitBlock +
// fitDecorationCentered，与 .pro/.pptx 导出同一公式；此处只做画布坐标
// 到控件坐标的等比映射与 QPainter 绘制，不另算排版。
#include "preview_canvas.hpp"
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include "lyriccore/char_format.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pinyin.hpp"
#include "lyriccore/extras040.hpp"

namespace {
QColor qcolor(const std::string& hex, const QColor& fallback) {
  QColor c(QString::fromUtf8(hex));
  return c.isValid() ? c : fallback;
}
double luminance(const QColor& c) {
  return 0.2126 * c.redF() + 0.7152 * c.greenF() + 0.0722 * c.blueF();
}
}  // namespace

PreviewCanvas::PreviewCanvas(QWidget* parent) : QWidget(parent) {
  setObjectName(QStringLiteral("previewCanvas"));
  setMinimumSize(480, 270);
  setAutoFillBackground(false);
}

void PreviewCanvas::setPage(const lyriccore::Page* page,
                            const lyriccore::ThemeStyle* theme,
                            lyriccore::DecorationKind decoration,
                            lyriccore::CanvasSize canvas,
                            const Options& opt) {
  hasPage_ = page != nullptr;
  if (page) page_ = *page;
  theme_ = theme;
  decoration_ = decoration;
  canvas_ = canvas;
  opt_ = opt;
  update();
}
void PreviewCanvas::clearPage(const QString& emptyText) {
  hasPage_ = false;
  opt_.emptyText = emptyText;
  update();
}
bool PreviewCanvas::setBackgroundImage(const QString& path) {
  if (path.isEmpty()) {
    bg_ = QPixmap();
    bgPath_.clear();
    update();
    return true;
  }
  QPixmap pm(path);
  if (pm.isNull()) return false;
  bg_ = pm;
  bgPath_ = path;
  update();
  return true;
}

void PreviewCanvas::setBackgroundFrame(const QPixmap& frame) {
  bgFrame_ = frame;
  update();
}
void PreviewCanvas::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing, true);
  p.setRenderHint(QPainter::TextAntialiasing, true);
  // 主题文字色决定底色明暗：浅字深底、深字浅底（无背景图时渐变底，
  // 对照 Electron 预览 slide 底；有背景图时 cover 铺满）。
  QColor textColor = qcolor(opt_.textColorHex.toStdString(), Qt::white);
  QString family = opt_.fontFamily;
  bool bold = opt_.bold, italic = opt_.italic;
  int align = opt_.align;
  double strokeW = 0;
  QColor strokeColor = Qt::white;
  bool hasShadow = false;
  QColor shadowColor(0, 0, 0, 160);
  double shadowOff = 4;
  if (theme_) {
    textColor = qcolor(theme_->colorHex, textColor);
    if (!theme_->fontFamily.empty())
      family = QString::fromUtf8(theme_->fontFamily);
    bold = theme_->bold;
    italic = theme_->italic;
    align = theme_->align == lyriccore::TextAlign::Left
                ? 0
                : theme_->align == lyriccore::TextAlign::Right ? 1 : 2;
    if (theme_->size > 0) strokeW = 100.0 * theme_->strokeWidth / theme_->size;
    strokeColor = qcolor(theme_->strokeColorHex, Qt::white);
    hasShadow = theme_->hasShadow;
    shadowColor = qcolor(theme_->shadow.colorHex, Qt::black);
    shadowColor.setAlphaF(std::clamp(theme_->shadow.opacity, 0.0, 1.0));
    shadowOff = theme_->shadow.offset;
  }
  const bool lightText = luminance(textColor) > 0.55;
  const QRectF full = rect();
  const QPixmap& bgPix = !bgFrame_.isNull() ? bgFrame_ : bg_;
  if (!bgPix.isNull()) {
    const QSizeF scaled = bgPix.size().scaled(full.size().toSize(),
                                            Qt::KeepAspectRatioByExpanding);
    QRectF target(QPointF((full.width() - scaled.width()) / 2,
                          (full.height() - scaled.height()) / 2), scaled);
    p.drawPixmap(target, bgPix, QRectF(bgPix.rect()));
    // 轻压暗/提亮保证文字可读（背景图不抢歌词）
    p.fillRect(full, lightText ? QColor(0, 0, 0, 70)
                               : QColor(255, 255, 255, 70));
  } else {
    QLinearGradient g(full.topLeft(), full.bottomRight());
    if (lightText) {
      g.setColorAt(0, QColor(0x1b, 0x2a, 0x4a));
      g.setColorAt(1, QColor(0x0d, 0x14, 0x26));
    } else {
      g.setColorAt(0, QColor(0xf7, 0xf3, 0xe8));
      g.setColorAt(1, QColor(0xe8, 0xe2, 0xd2));
    }
    p.fillRect(full, g);
  }
  if (!hasPage_ || page_.lines.empty()) {
    p.setPen(lightText ? QColor(255, 255, 255, 170) : QColor(60, 60, 60, 170));
    QFont f = font();
    f.setPointSize(15);
    p.setFont(f);
    p.drawText(full, Qt::AlignCenter, opt_.emptyText);
    return;
  }
  // 画布坐标 -> 控件坐标：等比铺满留边距，缩放（zoom）只放大绘制比例，
  // 几何仍按画布算，溢出部分由控件裁剪（与放大查看一致）。
  const double cw = std::max(1, canvas_.width);
  const double ch = std::max(1, canvas_.height);
  const double margin = 10.0;
  const double scale = std::min((full.width() - 2 * margin) / cw,
                                (full.height() - 2 * margin) / ch) *
                       std::clamp(opt_.zoom, 0.4, 2.5);
  const double ox = (full.width() - cw * scale) / 2;
  const double oy = (full.height() - ch * scale) / 2;
  auto X = [&](double v) { return ox + v * scale; };
  auto Y = [&](double v) { return oy + v * scale; };
  auto S = [&](double v) { return v * scale; };

  const bool withPin = opt_.withPinyin && !page_.isTitlePage;
  const bool withEn = opt_.withEnglish;
  const int nLines = static_cast<int>(page_.lines.size());
  const double s = lyriccore::canvasScaleH(ch);
  const double baseZh = page_.isTitlePage
      ? (nLines <= 1 ? 110.0 : 92.0) * s * opt_.zhBaseSizeAt720 / 84.0
      : opt_.zhBaseSizeAt720 * s;
  auto m = lyriccore::fitBlock(ch, nLines, baseZh, withPin, withEn, 26.0,
                               page_.isTitlePage ? 36.0 * s : 0.0,
                               page_.isTitlePage ? 48.0 * s : 0.0,
                               lyriccore::maxCharSizeScale(page_));
  // 文本实际宽（逐字倍率计入），装饰按整块包住（与预览校验同一口径）
  double textW = 0;
  for (size_t i = 0; i < page_.lines.size(); ++i) {
    double w = 0;
    const auto& fmts = i < page_.charFormats.size()
        ? page_.charFormats[i]
        : std::vector<std::optional<lyriccore::CharFormat>>{};
    const QString q = QString::fromUtf8(page_.lines[i]);
    for (int c = 0; c < q.size(); ++c) {
      double sc = 1.0;
      if (c < static_cast<int>(fmts.size()) && fmts[c] &&
          fmts[c]->sizeScale && *fmts[c]->sizeScale > 0)
        sc = *fmts[c]->sizeScale;
      w += 1.02 * sc;
    }
    textW = std::max(textW, w * m.zhSize);
  }
  const double blockTop = (ch - m.totalHeight) / 2;
  // 主题形状 + 通用形状（底层，几何同导出 themeShapes/shapeRectFor）
  auto drawShape = [&](const QString& kind, double x, double y, double w,
                       double h, const QColor& fill, bool strokeOn,
                       double strokeW, const QColor& strokeColor) {
    QRectF r(X(x), Y(y), S(w), S(h));
    p.setBrush(fill);
    p.setPen(strokeOn ? QPen(strokeColor, std::max(1.0, S(strokeW)))
                      : QPen(Qt::NoPen));
    if (kind == "ellipse" || kind == "circle") p.drawEllipse(r);
    else if (kind == "round") p.drawRoundedRect(r, S(24 * s), S(24 * s));
    else if (kind == "triangle" || kind == "rtriangle" || kind == "diamond" ||
             kind == "star" || kind == "polygon" || kind == "arrow") {
      QPolygonF poly;
      if (kind == "triangle")
        poly << QPointF(r.center().x(), r.top()) << r.bottomLeft() << r.bottomRight();
      else if (kind == "rtriangle")
        poly << r.topLeft() << r.bottomLeft() << r.bottomRight();
      else if (kind == "diamond")
        poly << QPointF(r.center().x(), r.top()) << QPointF(r.right(), r.center().y())
             << QPointF(r.center().x(), r.bottom()) << QPointF(r.left(), r.center().y());
      else if (kind == "arrow")
        poly << QPointF(r.left(), r.top() + r.height() * 0.3)
             << QPointF(r.left() + r.width() * 0.7, r.top() + r.height() * 0.3)
             << QPointF(r.left() + r.width() * 0.7, r.top())
             << QPointF(r.right(), r.center().y())
             << QPointF(r.left() + r.width() * 0.7, r.bottom())
             << QPointF(r.left() + r.width() * 0.7, r.bottom() - r.height() * 0.3)
             << QPointF(r.left(), r.bottom() - r.height() * 0.3);
      else {
        const int sides = kind == "star" ? 10 : 6;
        for (int i = 0; i < sides; ++i) {
          const double ang = -3.14159265 / 2 + i * 2 * 3.14159265 / sides;
          const double rad = (kind == "star" && i % 2) ? 0.45 : 1.0;
          poly << QPointF(r.center().x() + std::cos(ang) * r.width() / 2 * rad,
                          r.center().y() + std::sin(ang) * r.height() / 2 * rad);
        }
      }
      p.drawPolygon(poly);
    } else p.drawRect(r);
  };
  for (const auto& sh : lyriccore::themeShapes(opt_.themeId.toStdString())) {
    QColor fill = qcolor(sh.fillHex, Qt::black);
    fill.setAlphaF(std::clamp(sh.fillAlpha, 0.0, 1.0));
    drawShape(QString::fromUtf8(sh.kind == "frame" || sh.kind == "vbar" ||
                                sh.kind == "line" ? "rect" : sh.kind),
              sh.x * cw / 1920.0, sh.y * ch / 1080.0, sh.w * cw / 1920.0,
              sh.h * ch / 1080.0, fill, sh.strokeOn, sh.strokeW * s,
              qcolor(sh.strokeHex, Qt::white));
  }
  if (opt_.shapeKind != "none" && !opt_.shapeKind.isEmpty()) {
    auto rect = lyriccore::shapeRectFor(opt_.shapePos.toStdString(), cw, ch,
                                        textW, m.totalHeight, 0, 0);
    QColor fill(opt_.shapeFill);
    if (!fill.isValid()) fill = Qt::black;
    fill.setAlphaF(std::clamp(opt_.shapeFillAlpha, 0.0, 1.0));
    double ry = opt_.shapePos == "text"
        ? blockTop + m.totalHeight / 2 - rect.h / 2 : rect.y;
    drawShape(opt_.shapeKind, rect.x, ry, rect.w, rect.h, fill,
              opt_.shapeStrokeOn, opt_.shapeStrokeW * s,
              QColor(opt_.shapeStrokeColor));
  }
  // 装饰图形（主题色，半透明以免压字）
  if (decoration_ != lyriccore::DecorationKind::None) {
    auto deco = lyriccore::fitDecorationCentered(
                    decoration_, cw, ch, blockTop, m.totalHeight,
                    m.totalHeight, m.zhSize, textW)
                    .geometry;
    QColor dc = textColor;
    dc.setAlpha(210);
    p.setPen(Qt::NoPen);
    p.setBrush(dc);
    for (const auto& r : deco.rects) {
      if (r.isFrame) {
        p.setBrush(Qt::NoBrush);
        QPen pen(dc, std::max(1.0, S(r.thickness)));
        p.setPen(pen);
        p.drawRect(QRectF(X(r.cx - r.length / 2), Y(r.cy - deco.frameH / 2),
                          S(r.length), S(deco.frameH)));
        p.setPen(Qt::NoPen);
        p.setBrush(dc);
      } else if (r.rotation == 90) {
        p.drawRect(QRectF(X(r.cx - r.length / 2), Y(r.cy - r.thickness / 2),
                          S(r.length), std::max(1.0, S(r.thickness))));
      } else {
        p.drawRect(QRectF(X(r.cx - r.thickness / 2), Y(r.cy - r.length / 2),
                          std::max(1.0, S(r.thickness)), S(r.length)));
      }
    }
  }
  // 段落名小标签（左上，不上屏口径仅预览提示）
  if (!page_.sectionName.empty() && !page_.isTitlePage) {
    QFont f(family);
    f.setPixelSize(std::max(9, int(S(26 * s))));
    p.setFont(f);
    QColor lc = textColor;
    lc.setAlpha(180);
    p.setPen(lc);
    p.drawText(QPointF(X(36 * s), Y(52 * s)),
               QString::fromUtf8(page_.sectionName));
  }
  const QColor pinColor(0xff, 0xd5, 0x4f);   // 拼音金（对照版口径）
  const QColor enColor(0x9f, 0xc7, 0xff);    // 英文浅蓝（对照版口径）
  double y = blockTop;
  lyriccore::PinyinOptions popt{opt_.pinyinTone};
  for (size_t i = 0; i < page_.lines.size(); ++i) {
    const QString line = QString::fromUtf8(page_.lines[i]);
    // 拼音层：逐字一一对应、居中于每字正上方，长音节自动缩字号
    if (withPin) {
      const auto perChar =
          lyriccore::pinyinPerChar(page_.lines[i], popt);
      const double pinBoxH = m.pinSize * 1.32;
      // 中文行宽与逐字槽宽（与下方中文同一槽位划分）
      QFont zhFont(family);
      zhFont.setPixelSize(std::max(8, int(std::round(S(m.zhSize)))));
      zhFont.setBold(bold);
      const QFontMetricsF zfm(zhFont);
      std::vector<double> slotW;
      double lineW = 0;
      for (const auto& cp : perChar) {
        const double w = std::max(
            zfm.horizontalAdvance(QString::fromUtf8(cp.ch)), S(m.zhSize));
        slotW.push_back(w);
        lineW += w;
      }
      double x = align == 0 ? X(70 * s)
                 : align == 1 ? X(cw - 70 * s) - lineW
                              : (full.width() - lineW) / 2;
      QFont pinFont(family);
      for (size_t c = 0; c < perChar.size(); ++c) {
        if (!perChar[c].py.empty()) {
          double ps = S(m.pinSize);
          pinFont.setPixelSize(std::max(7, int(std::round(ps))));
          pinFont.setBold(true);
          QFontMetricsF pfm(pinFont);
          const QString py = QString::fromUtf8(perChar[c].py);
          const double pw = pfm.horizontalAdvance(py);
          if (pw > slotW[c] && pw > 0) {  // 长音节缩到槽宽内
            ps *= slotW[c] / pw;
            pinFont.setPixelSize(std::max(6, int(std::round(ps))));
            pfm = QFontMetricsF(pinFont);
          }
          p.setFont(pinFont);
          if (hasShadow) {
            p.setPen(shadowColor);
            p.drawText(QPointF(x + (slotW[c] - pfm.horizontalAdvance(py)) / 2 + 1,
                               Y(y) + S(pinBoxH) - pfm.descent() + 1), py);
          }
          p.setPen(pinColor);
          p.drawText(QPointF(x + (slotW[c] - pfm.horizontalAdvance(py)) / 2,
                             Y(y) + S(pinBoxH) - pfm.descent()), py);
        }
        x += slotW[c];
      }
      y += pinBoxH + m.gapAfterPinyin;
    }
    // 中文层：逐 run 颜色/粗斜/字体/倍率，描边+阴影+渐变
    {
      static const std::vector<std::optional<lyriccore::CharFormat>> kEmpty;
      const auto& fmts =
          i < page_.charFormats.size() ? page_.charFormats[i] : kEmpty;
      const auto runs = lyriccore::resolvedRuns(page_.lines[i], fmts);
      struct RunDraw { QString text; QFont font; QColor color; double w; };
      std::vector<RunDraw> draws;
      double lineW = 0;
      for (const auto& r : runs) {
        QFont f(r.fontFamily ? QString::fromUtf8(*r.fontFamily) : family);
        f.setPixelSize(std::max(
            8, int(std::round(S(m.zhSize * r.sizeScale)))));
        f.setBold(r.bold ? *r.bold : bold);
        f.setItalic(r.italic ? *r.italic : italic);
        QColor c = textColor;
        if (r.color) {
          c = QColor::fromRgbF(r.color->r, r.color->g, r.color->b);
        }
        const QString t = QString::fromUtf8(r.text);
        const double w = QFontMetricsF(f).horizontalAdvance(t);
        draws.push_back({t, f, c, w});
        lineW += w;
      }
      double x = align == 0 ? X(70 * s)
                 : align == 1 ? X(cw - 70 * s) - lineW
                              : (full.width() - lineW) / 2;
      const double baseline = Y(y) + S(m.zhBoxHeight) * 0.82;
      for (const auto& d : draws) {
        QPainterPath path;
        path.addText(QPointF(x, baseline), d.font, d.text);
        if (hasShadow) {
          p.save();
          p.translate(std::max(1.0, S(shadowOff) / 2),
                      std::max(1.0, S(shadowOff) / 2));
          p.fillPath(path, shadowColor);
          p.restore();
        }
        if (theme_ && theme_->gradient) {
          QLinearGradient g(x, baseline - S(m.zhSize), x + d.w, baseline);
          const auto& gr = *theme_->gradient;
          g.setColorAt(0, QColor::fromRgbF(gr.start.r, gr.start.g, gr.start.b));
          g.setColorAt(1, QColor::fromRgbF(gr.end.r, gr.end.g, gr.end.b));
          p.fillPath(path, g);
        } else {
          p.fillPath(path, d.color);
        }
        if (strokeW > 0) {
          QPen pen(strokeColor,
                   std::max(0.6, S(strokeW * m.zhSize / 100.0)));
          pen.setJoinStyle(Qt::RoundJoin);
          p.strokePath(path, pen);
        }
        x += d.w;
      }
      y += m.zhBoxHeight;
    }
    // 译文层：紧贴中文下方，框高留足下行部
    const bool hasEn = withEn && i < page_.translations.size() &&
                       !page_.translations[i].empty();
    if (hasEn) {
      y += m.gapAfterLyrics;
      const double enBoxH = m.enSize * 1.38;
      QFont f(family);
      f.setPixelSize(std::max(8, int(std::round(S(m.enSize)))));
      f.setBold(true);
      p.setFont(f);
      const QString t = QString::fromUtf8(page_.translations[i]);
      const double w = QFontMetricsF(f).horizontalAdvance(t);
      double x = align == 0 ? X(70 * s)
                 : align == 1 ? X(cw - 70 * s) - w
                              : (full.width() - w) / 2;
      const double baseline = Y(y) + S(enBoxH) - QFontMetricsF(f).descent();
      if (hasShadow) {
        p.setPen(shadowColor);
        p.drawText(QPointF(x + 1, baseline + 1), t);
      }
      p.setPen(enColor);
      p.drawText(QPointF(x, baseline), t);
      y += enBoxH;
    }
    if (i + 1 < page_.lines.size()) y += m.lineGap;
  }
  if (!opt_.nextLine.isEmpty() && !page_.isTitlePage) {
    QFont f(family);
    f.setPixelSize(std::max(9, int(S(36 * s))));
    p.setFont(f);
    QColor nc = textColor;
    nc.setAlpha(190);
    p.setPen(nc);
    p.drawText(QRectF(X(70 * s), Y(ch - 84 * s), S(cw - 140 * s), S(50 * s)),
               align == 0 ? Qt::AlignLeft : align == 1 ? Qt::AlignRight
                                                       : Qt::AlignCenter,
               opt_.nextLine);
  }
}
