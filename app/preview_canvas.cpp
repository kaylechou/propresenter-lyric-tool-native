// 所见即所得预览画布实现（0.2.0）。几何单一来源：core fitBlock +
// fitDecorationCentered，与 .pro/.pptx 导出同一公式；此处只做画布坐标
// 到控件坐标的等比映射与 QPainter 绘制，不另算排版。
#include "preview_canvas.hpp"
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include "lyriccore/char_format.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pinyin.hpp"
#include "lyriccore/extras040.hpp"
#include "lyriccore/utf8.hpp"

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
  setCursor(Qt::PointingHandCursor);
  setToolTip(QStringLiteral("点选歌词逐字编辑；Shift+点选整句"));
}
void PreviewCanvas::mousePressEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton) {
    for (const auto& hit : hits_) {
      if (hit.rect.contains(event->position())) {
        emit textClicked(hit.line, hit.ch,
                         event->modifiers().testFlag(Qt::ShiftModifier));
        return;
      }
    }
  }
  QWidget::mousePressEvent(event);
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
  hits_.clear();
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
    ++bgVersion_;
    update();
    return true;
  }
  QPixmap pm(path);
  if (pm.isNull()) return false;
  bg_ = pm;
  bgPath_ = path;
  ++bgVersion_;
  update();
  return true;
}

void PreviewCanvas::setBackgroundFrame(const QPixmap& frame) {
  bgFrame_ = frame;
  update();
}
void PreviewCanvas::paintEvent(QPaintEvent*) {
  // 渲染缓存：key 覆盖尺寸/页内容/主题/装饰/画布/全部 Options/
  // 背景图路径；背景视频帧（bgFrame_ 非空）逐帧变，不走缓存。
  if (bgFrame_.isNull() && width() > 0 && height() > 0) {
    QString key = QString::number(devicePixelRatioF(), 'f', 3) +
                  QLatin1Char('|') + QString::number(width()) + QLatin1Char('x') +
                  QString::number(height()) + QLatin1Char('|') +
                  QString::number(static_cast<int>(decoration_)) +
                  QLatin1Char('|') + QString::number(canvas_.width) +
                  QLatin1Char('x') + QString::number(canvas_.height) +
                  QLatin1Char('|') + bgPath_ + QString::number(bgVersion_) + QLatin1Char('|') +
                  (theme_ ? QString::fromUtf8(theme_->id) +
                                QString::fromUtf8(theme_->colorHex) +
                                QString::fromUtf8(theme_->fontFamily) +
                                QString::number(theme_->size, 'f', 3) +
                                QString::number(theme_->bold) +
                                QString::number(theme_->italic) +
                                QString::number(int(theme_->align)) +
                                QString::number(theme_->lineHeight, 'f', 3) +
                                QString::number(theme_->strokeWidth, 'f', 3) +
                                QString::fromUtf8(theme_->strokeColorHex) +
                                QString::number(theme_->hasShadow) +
                                QString::fromUtf8(theme_->shadow.colorHex) +
                                QString::number(theme_->shadow.angle, 'f', 2) +
                                QString::number(theme_->shadow.offset, 'f', 2) +
                                QString::number(theme_->shadow.radius, 'f', 2) +
                                QString::number(theme_->shadow.opacity, 'f', 3) +
                                (theme_->gradient
                                     ? QString::fromUtf8(lyriccore::rgbToHex(
                                           theme_->gradient->start)) +
                                           QString::fromUtf8(lyriccore::rgbToHex(
                                               theme_->gradient->end)) +
                                           QString::number(
                                               theme_->gradient->angle, 'f', 2)
                                     : QString())
                          : QString()) +
                  QLatin1Char('|') + opt_.fontFamily + opt_.textColorHex +
                  opt_.themeId + opt_.shapeKind + opt_.shapeFill +
                  opt_.shapeStrokeColor + opt_.shapePos + opt_.nextLine +
                  opt_.nextLineColor + opt_.nextLinePos + opt_.emptyText +
                  QString::number(opt_.withPinyin) +
                  QString::number(opt_.pinyinTone) +
                  QString::number(opt_.withEnglish) +
                  QString::number(opt_.zhBaseSizeAt720, 'f', 3) +
                  QString::number(opt_.bold) + QString::number(opt_.italic) +
                  QString::number(opt_.align) +
                  QString::number(opt_.zoom, 'f', 4) +
                  QString::number(opt_.shapeFillAlpha, 'f', 4) +
                  QString::number(opt_.shapeStrokeOn) +
                  QString::number(opt_.shapeStrokeW, 'f', 3) +
                  QString::number(opt_.nextLineSize, 'f', 3) +
                  QString::number(opt_.paraSpacing, 'f', 3) +
                  QString::number(opt_.nextLineStrokeFollow) +
                  QString::number(opt_.auxStrokeOn) +
                  QString::number(opt_.songTextW, 'f', 2) +
                  QString::number(opt_.songBlockH, 'f', 2) +
                  QString::number(opt_.titleFollowsSongRule) +
                  QString::number(opt_.charSpacing, 'f', 3) +
                  QString::number(opt_.manualFont) +
                  QString::number(opt_.manualColor) +
                  QString::number(opt_.manualBold) +
                  QString::number(opt_.manualItalic) +
                  QString::number(opt_.manualAlign) +
                  QString::number(opt_.lineHeight, 'f', 3) +
                  QString::number(opt_.marginL, 'f', 2) +
                  QString::number(opt_.marginT, 'f', 2) +
                  QString::number(opt_.marginR, 'f', 2) +
                  QString::number(opt_.marginB, 'f', 2) +
                  QString::number(opt_.gradientOn) + opt_.gradientFrom +
                  opt_.gradientTo +
                  QString::number(opt_.gradientAngle, 'f', 2) +
                  QString::number(opt_.textTransform) +
                  QString::number(opt_.strokeOn) +
                  QString::number(opt_.strokeWidth, 'f', 3) +
                  opt_.strokeColor + QString::number(opt_.shadowOn) +
                  opt_.shadowColor +
                  QString::number(opt_.shadowOffset, 'f', 2) +
                  QString::number(opt_.shadowAngle, 'f', 2) +
                  QString::number(opt_.shadowRadius, 'f', 2) +
                  QString::number(opt_.shadowOpacity, 'f', 3) +
                  QString::number(page_.format.alignment) +
                  QString::number(page_.format.lineHeightMultiple, 'f', 3) +
                  QString::number(page_.format.zhSizeScale, 'f', 3) +
                  QString::number(page_.format.customized) +
                  QString::number(opt_.selectedLine) +
                  QString::number(opt_.selectedChar) +
                  QString::number(opt_.selectedWholeLine) +
                  QString::number(hasPage_) +
                  QString::number(page_.isTitlePage) +
                  QString::fromUtf8(page_.sectionName);
    for (const auto& l : page_.lines) key += QLatin1Char('\n') + QString::fromUtf8(l);
    for (const auto& l : page_.translations)
      key += QLatin1Char('\t') + QString::fromUtf8(l);
    for (const auto& row : page_.charFormats)
      for (const auto& f : row)
        if (f) {
          key += QString::number(f->sizeScale.value_or(1.0), 'f', 3) +
                 QString::number(f->offsetX.value_or(0), 'f', 2) +
                 QString::number(f->offsetY.value_or(0), 'f', 2) +
                 QString::number(f->strokeWidth.value_or(0), 'f', 2) +
                 QString::number(f->textTransform.value_or(0)) +
                 QString::number(f->charSpacing.value_or(0), 'f', 2) +
                 QString::number(f->shadowAngle.value_or(0), 'f', 2) +
                 QString::number(f->shadowOffset.value_or(0), 'f', 2) +
                 QString::number(f->shadowRadius.value_or(0), 'f', 2) +
                 QString::number(f->shadowOpacity.value_or(0), 'f', 3) +
                 QString::number(f->gradientAngle.value_or(0), 'f', 2) +
                 QString::number(f->lineHeight.value_or(0), 'f', 3);
          for (const auto* v : {&f->colorHex, &f->fontFamily,
                                &f->strokeColorHex, &f->shadowColorHex,
                                &f->gradientFromHex, &f->gradientToHex})
            if (*v) key += QString::fromUtf8(**v);
          key += QString::number(f->bold.value_or(false)) +
                 QString::number(f->italic.value_or(false)) +
                 QString::number(f->shadowOn.value_or(false)) +
                 QString::number(f->gradientOn.value_or(false));
        } else key += QLatin1Char('-');
    if (auto it = cacheMap_.find(key); it != cacheMap_.end()) {
      cacheOrder_.removeAll(key);
      cacheOrder_.push_back(key);
      QPainter p(this);
      p.drawPixmap(0, 0, it.value());
      return;
    }
    QPixmap pm(size() * devicePixelRatioF());
    pm.setDevicePixelRatio(devicePixelRatioF());
    pm.fill(Qt::transparent);
    {
      QPainter p(&pm);
      paintContent(p);
    }
    cacheMap_.insert(key, pm);
    cacheOrder_.push_back(key);
    while (cacheOrder_.size() > 16) {
      cacheMap_.remove(cacheOrder_.front());
      cacheOrder_.pop_front();
    }
    QPainter p(this);
    p.drawPixmap(0, 0, pm);
    return;
  }
  QPainter p(this);
  paintContent(p);
}
void PreviewCanvas::paintContent(QPainter& p) {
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
  if (opt_.manualFont) family = opt_.fontFamily;
  if (opt_.manualColor)
    textColor = qcolor(opt_.textColorHex.toStdString(), textColor);
  if (opt_.manualBold) bold = opt_.bold;
  if (opt_.manualItalic) italic = opt_.italic;
  if (opt_.manualAlign) align = opt_.align;
  // 描边/阴影默认关（beta.7）：关时主题效果也不显示，与导出一致。
  if (opt_.strokeOn) {
    strokeW = opt_.strokeWidth;
    strokeColor = qcolor(opt_.strokeColor.toStdString(), strokeColor);
  } else {
    strokeW = 0;
  }
  if (!opt_.shadowOn) hasShadow = false;
  if (opt_.shadowOn) {
    hasShadow = true;
    shadowColor = qcolor(opt_.shadowColor.toStdString(), Qt::black);
    shadowColor.setAlphaF(std::clamp(opt_.shadowOpacity, 0.0, 1.0));
    shadowOff = opt_.shadowOffset;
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

  // 歌名页同样画拼音（审计 C②.4）：.pro/.pptx 歌名页有拼音层，
  // 预览此前排除歌名页、与导出不一致；fitBlock 校验侧本就按
  // 含拼音算歌名页整块高，此处对齐。
  const bool withPin = opt_.withPinyin;
  bool withEn = opt_.withEnglish;
  if (withEn) {  // 无译文不占英文框高，行距不虚增（1.1.1）
    bool anyEn = false;
    for (const auto& t : page_.translations)
      if (!t.empty()) anyEn = true;
    withEn = anyEn;
  }
  const int nLines = static_cast<int>(page_.lines.size());
  const double s = lyriccore::canvasScaleH(ch);
  // 歌名基准对齐 core（2026-12-31）：单行120/多行115 @720，
  // 随歌词基准 zhBase/100 等比；拼音/英文按对照版比例锚 84。
  const double baseZh = page_.isTitlePage
      ? (nLines <= 1 ? lyriccore::kTitleZhSingleAt720
                     : lyriccore::kTitleZhMultiAt720) *
            s * opt_.zhBaseSizeAt720 / lyriccore::kBaseZhSizeAt720
      : opt_.zhBaseSizeAt720 * s;
  // 歌名拼音/英文随用户字号等比（任务A，同 .pro 口径；默认不变）
  auto m = lyriccore::fitBlock(
      ch, nLines, baseZh, withPin, withEn, 26.0,
      page_.isTitlePage
          ? lyriccore::kTitlePinSizeAt720 * s * opt_.zhBaseSizeAt720 /
              lyriccore::kAuxRatioBaseZh
          : 0.0,
      page_.isTitlePage
          ? lyriccore::kTitleEnSizeAt720 * s * opt_.zhBaseSizeAt720 /
              lyriccore::kAuxRatioBaseZh
          : 0.0,
      lyriccore::maxCharSizeScale(page_), opt_.marginT, opt_.marginB,
      opt_.paraSpacing);
  // 文本实际宽（逐字倍率计入），装饰按整块包住（与预览校验同一口径）
  double textW = 0;
  for (size_t i = 0; i < page_.lines.size(); ++i) {
    double w = 0;
    const auto& fmts = i < page_.charFormats.size()
        ? page_.charFormats[i]
        : std::vector<std::optional<lyriccore::CharFormat>>{};
    const auto cps = QString::fromUtf8(page_.lines[i]).toUcs4();
    for (int c = 0; c < (int)cps.size(); ++c) {
      double sc = 1.0;
      if (c < static_cast<int>(fmts.size()) && fmts[c] &&
          fmts[c]->sizeScale && *fmts[c]->sizeScale > 0)
        sc = *fmts[c]->sizeScale;
      // 估宽与 core 共用 charCellEm（中英混排不按整字宽），1.02 安全系数
      w += 1.02 * lyriccore::charCellEm(cps[c]) * sc;
    }
    textW = std::max(textW, w * m.zhSize);
  }
  // 长行防溢出（审计 C②.3 预览侧，铁律：所有文本完整入画布）：
  // 此前只有装饰 fit 能缩字号，装饰关时长行直接溢出画布左右。
  // 文本宽超可用宽（左右各留 70s 边距，与左/右对齐锚点一致）时
  // 整块等比缩小（拼音/英文/框高/间隙同缩，紧贴关系不变），
  // 缩后重锚 blockTop；装饰 fit 在其后按缩小后几何包住。
  {
    const double availW = cw - 140.0 * s - (opt_.marginL + opt_.marginR) * s;
    if (textW > availW && textW > 0 && availW > 0) {
      const double f = availW / textW;
      m.zhSize *= f; m.pinSize *= f; m.enSize *= f;
      m.zhBoxHeight *= f; m.blockHeight *= f; m.totalHeight *= f;
      m.gapAfterPinyin *= f; m.gapAfterLyrics *= f; m.lineGap *= f;
      textW = availW;
    }
  }
  double blockTop = (ch - m.totalHeight) / 2 + (opt_.marginT - opt_.marginB) * s / 2; // 单行垂直居中，边距口径同 .pro
  // 装饰 fit 若缩小字号，文字块必须同步缩小（1.1.1）：此前只取
  // geometry 不取 shrunk 尺寸，装饰行落进原文字块压住拼音行。
  lyriccore::DecoGeometry decoGeo;
  if (decoration_ != lyriccore::DecorationKind::None) {
    // 全歌基准（审计 C⑥）：跟随档用整首最长行/最大块，歌名页
    // 不跟随档按自身；未传基准（0）回退本页（旧行为）。
    const bool ownBasis = page_.isTitlePage && !opt_.titleFollowsSongRule;
    const double basisH = !ownBasis && opt_.songBlockH > 0
                              ? opt_.songBlockH : m.totalHeight;
    const double basisW = !ownBasis && opt_.songTextW > 0
                              ? opt_.songTextW : textW;
    const double decoZh = ownBasis ? m.zhSize
                                   : opt_.zhBaseSizeAt720 * s;
    auto fit = lyriccore::fitDecorationCentered(
        decoration_, cw, ch, blockTop, m.totalHeight, basisH,
        decoZh, basisW);
    decoGeo = fit.geometry;
    if (fit.shrunk && decoZh > 0) {
      const double f = fit.zhSize / decoZh;
      m.zhSize *= f; m.pinSize *= f; m.enSize *= f;
      m.zhBoxHeight *= f; m.blockHeight *= f; m.totalHeight *= f;
      m.gapAfterPinyin *= f; m.gapAfterLyrics *= f; m.lineGap *= f;
      blockTop = (ch - m.totalHeight) / 2 + (opt_.marginT - opt_.marginB) * s / 2;
      textW *= f;
    }
  }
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
    // 形状 text 位置随全歌基准（批4集成：此前只装饰随基准、形状
    // 随本页，翻页形状跳动与导出不一致）；歌名不跟随档按自身。
    const bool ownBasisShape =
        page_.isTitlePage && !opt_.titleFollowsSongRule;
    const double shapeW = !ownBasisShape && opt_.songTextW > 0
                              ? opt_.songTextW : textW;
    const double shapeH = !ownBasisShape && opt_.songBlockH > 0
                              ? opt_.songBlockH : m.totalHeight;
    auto rect = lyriccore::shapeRectFor(opt_.shapePos.toStdString(), cw, ch,
                                        shapeW, shapeH, 0, 0);
    QColor fill(opt_.shapeFill);
    if (!fill.isValid()) fill = Qt::black;
    fill.setAlphaF(std::clamp(opt_.shapeFillAlpha, 0.0, 1.0));
    double ry = opt_.shapePos == "text"
        ? blockTop + m.totalHeight / 2 - rect.h / 2 : rect.y;
    drawShape(opt_.shapeKind, rect.x, ry, rect.w, rect.h, fill,
              opt_.shapeStrokeOn, opt_.shapeStrokeW * s,
              QColor(opt_.shapeStrokeColor));
  }
  // 装饰图形（主题色，半透明以免压字）。预览层安全网（批2-D）：
  // 横线/四角横臂的纵向范围若侵入文本整块（含拼音层），钳回块外
  // 最近一侧——core 几何本就保证块外（decoration.hpp 钳制），此网
  // 防 fit 缩小等路径回归时横线再压拼音（1.1.0 真机缺陷）。
  // Frame 贴画布边、不参与钳制。线端圆角软化粗黑条观感（审计
  // C①：大字号线厚达 12.5s 显粗），外包尺寸不变、不进文本块。
  if (decoration_ != lyriccore::DecorationKind::None) {
    const auto& deco = decoGeo;
    QColor dc = textColor;
    dc.setAlpha(185);
    p.setPen(Qt::NoPen);
    p.setBrush(dc);
    const double blockBottom = blockTop + m.totalHeight;
    for (const auto& r0 : deco.rects) {
      lyriccore::DecoRect r = r0;
      if (!r.isFrame && r.rotation == 90) {
        const double top = r.cy - r.thickness / 2;
        const double bottom = r.cy + r.thickness / 2;
        if (bottom > blockTop && top < blockBottom) {
          // 侵入整块：按中心所在半区钳到块上/块下外侧贴边。
          r.cy = (r.cy < (blockTop + blockBottom) / 2)
                     ? blockTop - r.thickness / 2
                     : blockBottom + r.thickness / 2;
        }
      }
      if (r.isFrame) {
        p.setBrush(Qt::NoBrush);
        QPen pen(dc, std::max(1.0, S(r.thickness)));
        pen.setJoinStyle(Qt::RoundJoin);
        p.setPen(pen);
        p.drawRoundedRect(
            QRectF(X(r.cx - r.length / 2), Y(r.cy - deco.frameH / 2),
                   S(r.length), S(deco.frameH)),
            S(r.thickness), S(r.thickness));
        p.setPen(Qt::NoPen);
        p.setBrush(dc);
      } else if (r.rotation == 90) {
        const double h = std::max(1.0, S(r.thickness));
        p.drawRoundedRect(
            QRectF(X(r.cx - r.length / 2), Y(r.cy - r.thickness / 2),
                   S(r.length), h),
            h / 2, h / 2);
      } else {
        const double w = std::max(1.0, S(r.thickness));
        p.drawRoundedRect(
            QRectF(X(r.cx - r.thickness / 2), Y(r.cy - r.length / 2), w,
                   S(r.length)),
            w / 2, w / 2);
      }
    }
  }
  // 段落名不上屏（铁律）：预览画布不画段落名，只在页列表标识。
  const QColor pinColor(0xff, 0xd5, 0x4f);   // 拼音金（对照版口径）
  const QColor enColor(0x9f, 0xc7, 0xff);    // 英文浅蓝（对照版口径）
  double y = blockTop;
  lyriccore::PinyinOptions popt{opt_.pinyinTone};
  for (size_t i = 0; i < page_.lines.size(); ++i) {
    const QString line = QString::fromUtf8(page_.lines[i]);
    // 逐字槽位（与导出同一口径）：每字槽宽=中文格宽（空格 0.32 格），
    // 拼音与中文共用同一槽位划分，逐字一一对应居中（1.1.1）。
    std::vector<lyriccore::CharPinyin> perChar;
    std::vector<double> slotW;
    double slotLineW = 0, slotStartX = 0;
    if (withPin) {
      perChar = lyriccore::pinyinPerChar(page_.lines[i], popt);
      static const std::vector<std::optional<lyriccore::CharFormat>> kEmpty2;
      const auto& fmts2 =
          i < page_.charFormats.size() ? page_.charFormats[i] : kEmpty2;
      for (size_t c = 0; c < perChar.size(); ++c) {
        double sc = 1.0;
        if (c < fmts2.size() && fmts2[c] && fmts2[c]->sizeScale &&
            *fmts2[c]->sizeScale > 0)
          sc = *fmts2[c]->sizeScale;
        // 拼音锚点与 core 共用 charCellEm：汉字1.0/ASCII0.54/空格0.32，
        // 中英混排拼音不再漂移（审计9 预览侧）。
        const auto cps = QString::fromUtf8(perChar[c].ch).toUcs4();
        double w = S(m.zhSize) * sc *
                   (cps.empty() ? 1.0 : lyriccore::charCellEm(cps[0]));
        if (perChar[c].ch != " ") {
          const double spacing = c < fmts2.size() && fmts2[c] &&
                                         fmts2[c]->charSpacing
                                     ? *fmts2[c]->charSpacing
                                     : opt_.charSpacing;
          w += S(spacing * s);  // 字距进槽（审计 C②）
        }
        slotW.push_back(w);
        slotLineW += w;
      }
      slotStartX = align == 0 ? X(70 * s + opt_.marginL * s)
                   : align == 1 ? X(cw - 70 * s - opt_.marginR * s) - slotLineW
                                : X(cw / 2 + (opt_.marginL - opt_.marginR) * s / 2) -
                                      slotLineW / 2;
      // 拼音层：全行统一字号（最长音节决定缩比，shuāng/shǒu 同号），
      // 逐字居中于汉字正上方，不挤不漂移。
      const double pinBoxH = m.pinSize * lyriccore::kPinBoxRatio;
      // 拼音字体回退链（1.1.1）：主题字体缺拉丁/声调字形时逐字形
      // 替换会把音节拆开、声调错位；整音节同字体绘制不拆字母。
      QFont pinFont;
      pinFont.setFamilies({family, QStringLiteral("Microsoft YaHei"),
                           QStringLiteral("PingFang SC"),
                           QStringLiteral("Arial")});
      pinFont.setBold(true);
      pinFont.setLetterSpacing(QFont::AbsoluteSpacing, 0);
      pinFont.setKerning(true);
      double ps = S(m.pinSize);
      pinFont.setPixelSize(std::max(7, int(std::round(ps))));
      {
        const QFontMetricsF pfm0(pinFont);
        double shrink = 1.0;
        for (size_t c = 0; c < perChar.size(); ++c) {
          if (perChar[c].py.empty()) continue;
          const double pw = pfm0.horizontalAdvance(
              QString::fromUtf8(perChar[c].py));
          if (pw > 0)
            // 内缩随 zh 等比（任务A，同 .pptx inset 口径）
            shrink = std::min(
                shrink, (slotW[c] - S(m.zhSize * 6.0 / 84.0)) / pw);
        }
        if (shrink < 1.0) ps *= std::max(0.35, shrink);
        pinFont.setPixelSize(std::max(6, int(std::round(ps))));
        // 声调防裁（批2-D）：带调音节字高（ascent+descent）超拼音
        // 框高 1.32 倍时等比缩字号，声调符号不被框顶/装饰线裁掉、
        // 基线位置不变（逐字槽位与中文对齐不受影响）。
        const QFontMetricsF pfm1(pinFont);
        const double boxPx = S(pinBoxH);
        if (pfm1.height() > boxPx && pfm1.height() > 0) {
          ps *= boxPx / pfm1.height();
          pinFont.setPixelSize(std::max(6, int(std::round(ps))));
        }
      }
      const QFontMetricsF pfm(pinFont);
      p.setFont(pinFont);
      double x = slotStartX;
      for (size_t c = 0; c < perChar.size(); ++c) {
        if (!perChar[c].py.empty()) {
          const QString py = QString::fromUtf8(perChar[c].py);
          const double offX = c < fmts2.size() && fmts2[c] &&
                                      fmts2[c]->offsetX
                                  ? S(*fmts2[c]->offsetX * s) : 0;
          const double offY = c < fmts2.size() && fmts2[c] &&
                                      fmts2[c]->offsetY
                                  ? S(*fmts2[c]->offsetY * s) : 0;
          const double px = x + offX +
                            (slotW[c] - pfm.horizontalAdvance(py)) / 2;
          const double pyBase = Y(y) + offY + S(pinBoxH) - pfm.descent();
          if (hasShadow) {
            p.setPen(shadowColor);
            p.drawText(QPointF(px + 1, pyBase + 1), py);
          }
          if (opt_.auxStrokeOn) {
            QPainterPath pp;
            pp.addText(QPointF(px, pyBase), pinFont, py);
            // 描边色/宽同 core 对照版（深棕，1.5@拼音34 等比）
            p.setPen(QPen(QColor(0x40, 0x29, 0x00),
                          std::max(0.6, S(1.5 * m.pinSize / 34.0))));
            p.setBrush(pinColor);
            p.drawPath(pp);
            p.setBrush(Qt::NoBrush);
          } else {
            p.setPen(pinColor);
            p.drawText(QPointF(px, pyBase), py);
          }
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
      struct RunDraw {
        QString text; QFont font; QColor color; double w; double adv;
        int charStart = 0, charCount = 1;
        double offX = 0, offY = 0;
        std::optional<lyriccore::CharFormat> fmt;
        std::optional<lyriccore::ResolvedRun> run;
      };
      auto transformed = [](QString t, int mode) {
        if (mode == 1) return t.toUpper();
        if (mode == 2) return t.toLower();
        if (mode == 3) {
          bool start = true;
          for (int k = 0; k < t.size(); ++k) {
            if (t[k].isLetter() && start) t[k] = t[k].toUpper();
            start = !t[k].isLetterOrNumber();
          }
        }
        return t;
      };
      std::vector<RunDraw> draws;
      double lineW = 0;
      if (withPin) {
        // 有拼音时中文逐字进同一槽位居中，与拼音一一对齐（1.1.1）；
        // 逐字格式按字取，run 划分不再决定横向位置。
        for (size_t c = 0; c < perChar.size(); ++c) {
          const auto fmt = c < fmts.size() ? fmts[c] : std::nullopt;
          QFont f(fmt && fmt->fontFamily
                      ? QString::fromUtf8(*fmt->fontFamily)
                      : family);
          const double sc = fmt && fmt->sizeScale && *fmt->sizeScale > 0
                                ? *fmt->sizeScale
                                : 1.0;
          f.setPixelSize(
              std::max(8, int(std::round(S(m.zhSize * sc)))));
          f.setBold(fmt && fmt->bold ? *fmt->bold : bold);
          f.setItalic(fmt && fmt->italic ? *fmt->italic : italic);
          QColor col = textColor;
          if (fmt && fmt->colorHex) {
            const QColor parsed(QString::fromUtf8(*fmt->colorHex));
            if (parsed.isValid()) col = parsed;
          }
          const int mode = fmt && fmt->textTransform
                               ? *fmt->textTransform : opt_.textTransform;
          const QString t = transformed(
              QString::fromUtf8(perChar[c].ch), mode);
          double adv = QFontMetricsF(f).horizontalAdvance(t);
          // 宽字形（粗体/全角标点）超槽宽时只缩该字字号进槽，
          // 槽位划分不变、拼音逐字对齐不漂移（批2-D）。
          if (adv > slotW[c] && adv > 0 && slotW[c] > 0) {
            const int px = std::max(
                8, int(std::floor(f.pixelSize() * slotW[c] / adv)));
            f.setPixelSize(px);
            adv = QFontMetricsF(f).horizontalAdvance(t);
          }
          RunDraw d; d.text = t; d.font = f; d.color = col;
          d.w = slotW[c]; d.adv = adv; d.charStart = (int)c;
          d.offX = fmt && fmt->offsetX ? S(*fmt->offsetX * s) : 0;
          d.offY = fmt && fmt->offsetY ? S(*fmt->offsetY * s) : 0;
          d.fmt = fmt;
          draws.push_back(d);
          lineW += slotW[c];
        }
      }
      int runCharPos = 0;
      for (const auto& r : runs) {
        if (withPin) break;
        QFont f(r.fontFamily ? QString::fromUtf8(*r.fontFamily) : family);
        f.setPixelSize(std::max(
            8, int(std::round(S(m.zhSize * r.sizeScale)))));
        f.setBold(r.bold ? *r.bold : bold);
        f.setItalic(r.italic ? *r.italic : italic);
        QColor c = textColor;
        if (r.color) {
          c = QColor::fromRgbF(r.color->r, r.color->g, r.color->b);
        }
        const int mode = r.textTransform ? *r.textTransform
                                         : opt_.textTransform;
        const QString t = transformed(QString::fromUtf8(r.text), mode);
        const int count = (int)lyriccore::charCount(r.text);
        const double spacing = r.charSpacing.value_or(opt_.charSpacing);
        f.setLetterSpacing(QFont::AbsoluteSpacing, S(spacing * s));
        const double w = QFontMetricsF(f).horizontalAdvance(t);
        RunDraw d; d.text = t; d.font = f; d.color = c; d.w = w; d.adv = w;
        d.charStart = runCharPos; d.charCount = std::max(1, count);
        d.offX = S(r.offsetX * s); d.offY = S(r.offsetY * s); d.run = r;
        draws.push_back(d);
        runCharPos += count;
        lineW += w;
      }
      double x = withPin ? slotStartX
                 : align == 0 ? X(70 * s + opt_.marginL * s)
                 : align == 1 ? X(cw - 70 * s - opt_.marginR * s) - lineW
                              : X(cw / 2 + (opt_.marginL - opt_.marginR) * s / 2) -
                                    lineW / 2;
      const double baseline = Y(y) + S(m.zhBoxHeight) * 0.82;
      for (const auto& d : draws) {
        const double dx = x + d.offX, dy = baseline + d.offY;
        QPainterPath path;
        path.addText(QPointF(dx + (d.w - d.adv) / 2, dy), d.font, d.text);
        bool runShadow = hasShadow;
        QColor runShadowColor = shadowColor;
        double runShadowOff = shadowOff;
        if (d.fmt && d.fmt->shadowOn) {
          runShadow = *d.fmt->shadowOn;
          if (d.fmt->shadowColorHex)
            runShadowColor = qcolor(*d.fmt->shadowColorHex, Qt::black);
          runShadowColor.setAlphaF(std::clamp(
              d.fmt->shadowOpacity.value_or(0.75), 0.0, 1.0));
          runShadowOff = d.fmt->shadowOffset.value_or(5);
        } else if (d.run && d.run->shadowOn) {
          runShadow = *d.run->shadowOn;
          if (d.run->shadowColor)
            runShadowColor = QColor::fromRgbF(d.run->shadowColor->r,
                                              d.run->shadowColor->g,
                                              d.run->shadowColor->b);
          runShadowColor.setAlphaF(std::clamp(
              d.run->shadowOpacity.value_or(0.75), 0.0, 1.0));
          runShadowOff = d.run->shadowOffset.value_or(5);
        }
        if (runShadow) {
          p.save();
          p.translate(std::max(1.0, S(runShadowOff * s) / 2),
                      std::max(1.0, S(runShadowOff * s) / 2));
          p.fillPath(path, runShadowColor);
          p.restore();
        }
        std::optional<std::pair<QColor, QColor>> grad;
        if (d.fmt && d.fmt->gradientOn && *d.fmt->gradientOn &&
            d.fmt->gradientFromHex && d.fmt->gradientToHex)
          grad = {qcolor(*d.fmt->gradientFromHex, d.color),
                  qcolor(*d.fmt->gradientToHex, d.color)};
        else if (d.run && d.run->gradientOn && *d.run->gradientOn &&
                 d.run->gradientFrom && d.run->gradientTo)
          grad = {QColor::fromRgbF(d.run->gradientFrom->r,
                                   d.run->gradientFrom->g,
                                   d.run->gradientFrom->b),
                  QColor::fromRgbF(d.run->gradientTo->r,
                                   d.run->gradientTo->g,
                                   d.run->gradientTo->b)};
        else if (!(d.fmt && d.fmt->gradientOn && !*d.fmt->gradientOn) &&
                 !(d.run && d.run->gradientOn && !*d.run->gradientOn)) {
          // 渐变默认关（beta.7）：关时主题渐变也不显示，与导出一致
          // （逐字/逐句显式渐变仍按其自身设置，见上方分支）。
          if (opt_.gradientOn)
            grad = {QColor(opt_.gradientFrom), QColor(opt_.gradientTo)};
          else if (false && !opt_.manualColor && theme_ && theme_->gradient)
            grad = {QColor::fromRgbF(theme_->gradient->start.r,
                                     theme_->gradient->start.g,
                                     theme_->gradient->start.b),
                    QColor::fromRgbF(theme_->gradient->end.r,
                                     theme_->gradient->end.g,
                                     theme_->gradient->end.b)};
        }
        if (grad && grad->first.isValid() && grad->second.isValid()) {
          QLinearGradient g(dx, dy - S(m.zhSize), dx + d.w, dy);
          g.setColorAt(0, grad->first); g.setColorAt(1, grad->second);
          p.fillPath(path, g);
        } else p.fillPath(path, d.color);
        double runStrokeW = strokeW;
        QColor runStrokeColor = strokeColor;
        if (d.fmt && d.fmt->strokeWidth) runStrokeW = *d.fmt->strokeWidth;
        if (d.fmt && d.fmt->strokeColorHex)
          runStrokeColor = qcolor(*d.fmt->strokeColorHex, runStrokeColor);
        if (d.run && d.run->strokeWidth) runStrokeW = *d.run->strokeWidth;
        if (d.run && d.run->strokeColor)
          runStrokeColor = QColor::fromRgbF(d.run->strokeColor->r,
                                            d.run->strokeColor->g,
                                            d.run->strokeColor->b);
        if (runStrokeW > 0) {
          QPen pen(runStrokeColor,
                   std::max(0.6, S(runStrokeW * m.zhSize / 100.0)));
          pen.setJoinStyle(Qt::RoundJoin);
          p.strokePath(path, pen);
        }
        const QRectF hitRect(dx, Y(y) + d.offY, std::max(8.0, d.w),
                             S(m.zhBoxHeight));
        for (int k = 0; k < d.charCount; ++k) {
          QRectF r = hitRect;
          if (d.charCount > 1) {
            r.setLeft(hitRect.left() + hitRect.width() * k / d.charCount);
            r.setWidth(hitRect.width() / d.charCount);
          }
          hits_.push_back({(int)i, d.charStart + k, r});
        }
        if ((int)i == opt_.selectedLine &&
            (opt_.selectedWholeLine ||
             (opt_.selectedChar >= d.charStart &&
              opt_.selectedChar < d.charStart + d.charCount))) {
          QRectF r = hitRect;
          if (!opt_.selectedWholeLine && d.charCount > 1) {
            const int k = opt_.selectedChar - d.charStart;
            r.setLeft(hitRect.left() + hitRect.width() * k / d.charCount);
            r.setWidth(hitRect.width() / d.charCount);
          }
          p.setBrush(Qt::NoBrush);
          p.setPen(QPen(QColor(0xff, 0xc8, 0x4d), 2));
          p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 4, 4);
        }
        x += d.w;
      }
      y += m.zhBoxHeight;
    }
    // 译文层：紧贴中文下方，框高留足下行部（>=1.38 倍）。
    // 本页任一行有译文时整页预留英文层高（任务A，同 .pro/.pptx）：
    // 空译文行不画字但推进层高，行间对齐、整块与 fitBlock 一致。
    const bool hasEn = withEn && i < page_.translations.size() &&
                       !page_.translations[i].empty();
    if (withEn) {
      y += m.gapAfterLyrics;
      const double enBoxH = m.enSize * lyriccore::kEnBoxRatio;
      if (!hasEn) { y += enBoxH; if (i + 1 < page_.lines.size()) y += m.lineGap + opt_.paraSpacing * s; continue; }
      QFont f(family);
      f.setPixelSize(std::max(8, int(std::round(S(m.enSize)))));
      f.setBold(true);
      const QString t = QString::fromUtf8(page_.translations[i]);
      // 英文长行防溢出（批2-D）：超可用宽时等比缩字号整行入画布，
      // 不截断、不出左右边距（框高推进不变，紧贴关系保持）。
      {
        const double availPx = S(cw - 140.0 * s - (opt_.marginL + opt_.marginR) * s);
        const double w0 = QFontMetricsF(f).horizontalAdvance(t);
        if (w0 > availPx && w0 > 0)
          f.setPixelSize(std::max(
              8, int(std::floor(f.pixelSize() * availPx / w0))));
      }
      p.setFont(f);
      const double w = QFontMetricsF(f).horizontalAdvance(t);
      double x = align == 0 ? X(70 * s + opt_.marginL * s)
                 : align == 1 ? X(cw - 70 * s - opt_.marginR * s) - w
                              : X(cw / 2 + (opt_.marginL - opt_.marginR) * s / 2) - w / 2;
      const double baseline = Y(y) + S(enBoxH) - QFontMetricsF(f).descent();
      if (hasShadow) {
        p.setPen(shadowColor);
        p.drawText(QPointF(x + 1, baseline + 1), t);
      }
      if (opt_.auxStrokeOn) {
        QPainterPath ep;
        ep.addText(QPointF(x, baseline), f, t);
        p.setPen(QPen(QColor(0x00, 0x1f, 0x40),
                      std::max(0.6, S(1.5 * m.enSize / 42.0))));
        p.setBrush(enColor);
        p.drawPath(ep);
        p.setBrush(Qt::NoBrush);
      } else {
        p.setPen(enColor);
        p.drawText(QPointF(x, baseline), t);
      }
      y += enBoxH;
    }
    if (i + 1 < page_.lines.size()) y += m.lineGap + opt_.paraSpacing * s;
  }
  if (!opt_.nextLine.isEmpty() && !page_.isTitlePage) {
    const auto nxPlace0 = lyriccore::nextLinePlacement(
        opt_.nextLinePos.toStdString(), cw, ch, opt_.marginL, opt_.marginT,
        opt_.marginR, opt_.marginB, opt_.nextLineSize);
    const auto nxFit = lyriccore::fitNextLine(
        lyriccore::nextLineDisplayText(opt_.nextLine.toStdString()), opt_.nextLineSize * s, nxPlace0.w);
    QFont f(family);
    f.setPixelSize(std::max(9, int(S(nxFit.fontSize))));
    p.setFont(f);
    QColor nc = opt_.nextLineColor.isEmpty() ? textColor
                                             : QColor(opt_.nextLineColor);
    if (opt_.nextLineColor.isEmpty()) nc.setAlpha(190);
    p.setPen(nc);
    const auto place = lyriccore::nextLinePlacement(
        opt_.nextLinePos.toStdString(), cw, ch, opt_.marginL, opt_.marginT,
        opt_.marginR, opt_.marginB, opt_.nextLineSize);
    const QRectF nxRect(X(place.x), Y(place.y), S(place.w), S(place.h));
    const auto nxAlign = (place.align == lyriccore::TextAlign::Left
                              ? Qt::AlignLeft
                              : place.align == lyriccore::TextAlign::Right
                                    ? Qt::AlignRight
                                    : Qt::AlignCenter) |
                         Qt::AlignVCenter;
    // 下一句描边跟随（beta.8）：跟随且主描边开才画描边；不跟随
    // 画旧固定细描边；跟随且关不画。与 .pro/.pptx 同口径。
    const double nxStrokeW = !opt_.nextLineStrokeFollow
        ? 1.5 * s
        : (opt_.strokeOn && opt_.strokeWidth > 0
               ? opt_.strokeWidth * nxFit.fontSize / 100.0
               : 0.0);
    if (nxStrokeW > 0) {
      QPainterPath path;
      const QFontMetricsF fm(f);
      const QString nxText = QString::fromStdString(nxFit.text);
      const double tw = fm.horizontalAdvance(nxText);
      const double tx = (nxAlign & Qt::AlignLeft)
          ? nxRect.left()
          : (nxAlign & Qt::AlignRight) ? nxRect.right() - tw
                                       : nxRect.center().x() - tw / 2;
      const double ty = nxRect.center().y() +
                        (fm.ascent() - fm.descent()) / 2;
      path.addText(tx, ty, f, nxText);
      QColor sc(opt_.strokeColor);
      if (!sc.isValid()) sc = Qt::black;
      p.setPen(QPen(sc, std::max(1.0, S(nxStrokeW))));
      p.setBrush(nc);
      p.drawPath(path);
    } else {
      p.drawText(nxRect, nxAlign, QString::fromStdString(nxFit.text));
    }
  }
}
