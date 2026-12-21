// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include "lyriccore/paginate.hpp"
#include <QStringList>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QColor>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include "lyriccore/pinyin.hpp"
#include "lyriccore/theme.hpp"
#include <algorithm>
#include <QFileDialog>
#include "preview_canvas.hpp"

QWidget* MainWindow::buildPreviewPage(QWidget* stack) {
// 分页预览页（0.2.0 所见即所得）：左页列表（双击放大弹层），右主预览
// 画布铺满整宽留边距（画主题/装饰/背景/拼音译文），下整块入画布校验
// 与翻页/缩放/背景图/画布屏幕控件。previewDetail 保留为逐字格式文本
// 详情（小字），画布为视觉主预览。
auto* page = new QWidget(stack); auto* pl = new QVBoxLayout(page);
auto* mainRow = new QHBoxLayout();
preview_->setMinimumWidth(240);
preview_->setMaximumWidth(360);
mainRow->addWidget(preview_, 1);
auto* rightCol = new QVBoxLayout();
previewCanvas_ = new PreviewCanvas(page);
rightCol->addWidget(previewCanvas_, 1);
previewDetail_ = new QLabel(page); previewDetail_->setObjectName("previewDetail");
previewDetail_->setWordWrap(true);
previewDetail_->setAlignment(Qt::AlignCenter);
previewDetail_->setMaximumHeight(42);
{ QFont df = previewDetail_->font(); df.setPointSize(12);
  previewDetail_->setFont(df); }
rightCol->addWidget(previewDetail_);
previewFit_ = new QLabel(page); previewFit_->setObjectName("previewFit");
previewFit_->setWordWrap(true);
rightCol->addWidget(previewFit_);
mainRow->addLayout(rightCol, 3);
pl->addLayout(mainRow, 1);
auto* pvRow = new QHBoxLayout();
auto* prevBtn = new QPushButton(QStringLiteral("上一页"), page);
prevBtn->setObjectName("prevPage");
connect(prevBtn, &QPushButton::clicked, this,
        [this]{ selectPreviewPage(preview_->currentRow() - 1); });
auto* nextBtn = new QPushButton(QStringLiteral("下一页"), page);
nextBtn->setObjectName("nextPage");
connect(nextBtn, &QPushButton::clicked, this,
        [this]{ selectPreviewPage(preview_->currentRow() + 1); });
auto* zoomBtn = new QPushButton(QStringLiteral("放大查看"), page);
zoomBtn->setObjectName("previewZoomBtn");
connect(zoomBtn, &QPushButton::clicked, this, [this]{
  if (currentPreviewPage_ >= 0)
    createPreviewZoomDialog(currentPreviewPage_)->exec(); });
auto* zoomSpin = new QSpinBox(page); zoomSpin->setObjectName("previewZoom");
zoomSpin->setRange(40, 250); zoomSpin->setValue(100);
zoomSpin->setSuffix(QStringLiteral("%"));
zoomSpin->setMaximumWidth(130);
connect(zoomSpin, &QSpinBox::valueChanged, this,
        [this](int v){ setPreviewZoom(v / 100.0); });
auto* bgBtn = new QPushButton(QStringLiteral("预览背景图…"), page);
bgBtn->setObjectName("previewBgBtn");
connect(bgBtn, &QPushButton::clicked, this, [this]{
  const QString path = QFileDialog::getOpenFileName(
      this, uiTr(QStringLiteral("qt.previewBgTitle")), QString(),
      QStringLiteral("Images (*.png *.jpg *.jpeg *.bmp *.webp)"));
  if (!path.isEmpty()) setPreviewBackground(path); });
auto* bgClearBtn = new QPushButton(QStringLiteral("清除背景"), page);
bgClearBtn->setObjectName("previewBgClearBtn");
connect(bgClearBtn, &QPushButton::clicked, this,
        [this]{ setPreviewBackground(QString()); });
pvRow->addWidget(prevBtn); pvRow->addWidget(nextBtn);
pvRow->addWidget(zoomBtn);
{ auto* zl = new QLabel(QStringLiteral("预览缩放"), page);
  zl->setObjectName("previewZoomLabel"); pvRow->addWidget(zl); }
pvRow->addWidget(zoomSpin);
pvRow->addWidget(bgBtn); pvRow->addWidget(bgClearBtn);
pvRow->addStretch();
pl->addLayout(pvRow);
// 画布屏幕设置入口（首次向导之后在此改；改后预览/导出按新画布重算）
auto* canvasRow = new QHBoxLayout();
canvasLabel_ = new QLabel(page);
canvasLabel_->setObjectName("canvasSizeLabel");
auto* canvasBtn = new QPushButton(QStringLiteral("画布屏幕设置…"), page);
canvasBtn->setObjectName("canvasSettingsBtn");
connect(canvasBtn, &QPushButton::clicked, this,
        [this]{ openCanvasSettings(); });
canvasRow->addWidget(canvasLabel_);
canvasRow->addWidget(canvasBtn);
canvasRow->addStretch();
pl->addLayout(canvasRow);
refreshCanvasUi();
connect(preview_, &QListWidget::currentRowChanged, this, [this](int row){ selectPreviewPage(row); });
connect(preview_, &QListWidget::itemDoubleClicked, this,
        [this](QListWidgetItem* item){
          if (item) createPreviewZoomDialog(preview_->row(item))->exec(); });
refreshPreviewCanvas();
return page;
}

void MainWindow::renderPreviewFit() {
  if (!previewFit_ || previewFitKey_.isEmpty()) return;
  QString out = uiTr(previewFitKey_);
  for (int i = 0; i < previewFitArgs_.size(); ++i)
    out.replace(QStringLiteral("%") + QString::number(i + 1),
                previewFitArgs_[i]);
  if (!decoArgs_.isEmpty()) {
    QString deco = uiTr(QStringLiteral("qt.decoInfo"));
    for (int i = 0; i < decoArgs_.size(); ++i)
      deco.replace(QStringLiteral("%") + QString::number(i + 1), decoArgs_[i]);
    out += deco;
  }
  previewFit_->setText(out);
}

void MainWindow::refreshPreview() {
preview_->clear();
lyriccore::PinyinOptions popt{toneCheck_->isChecked()};
QString prevSection;
for (const auto& page: pages_) {
QStringList lines;
// 段落名标签只标一次：同一段落首个分组标，后续页不重复（1.1.1）。
const bool sectionHead = !page.sectionName.empty() && !page.isTitlePage &&
    QString::fromUtf8(page.sectionName) != prevSection;
if (sectionHead)
lines << QStringLiteral("\u3010%1\u3011").arg(QString::fromUtf8(
    lyriccore::localizedSectionLabel(page.sectionName,
                                     effectiveLabelLang().toStdString())));
if (!page.isTitlePage) prevSection = QString::fromUtf8(page.sectionName);
for (size_t i = 0; i < page.lines.size(); ++i) {
// 歌名页同样列拼音（审计 C②.4：画布/导出歌名页有拼音层）。
if (pinyinCheck_->isChecked())
lines << QString::fromUtf8(lyriccore::pinyinLine(page.lines[i], popt));
lines << QString::fromUtf8(page.lines[i]);
if (englishCheck_ && englishCheck_->isChecked() && i < page.translations.size() &&
    !page.translations[i].empty())
lines << QString::fromUtf8(page.translations[i]);
}
{
auto* item = new QListWidgetItem(lines.join('\n'), preview_);
// 标签背景只刷段落首标页（审计 C③缺陷3，批2-D）：此前同段每页
// 整项刷标签底色，整列深底与「只标一次」视觉矛盾、歌词可读性差；
// 后续页保持幻灯纯色（QSS pagePreview），标签色只出现在首标页。
if (sectionHead) {
  item->setBackground(QColor(labelBgHex_));
  item->setForeground(QColor(labelTextHex_));
}
}
}
if (!pages_.empty()) { preview_->setCurrentRow(0); selectPreviewPage(0); }
else { currentPreviewPage_ = -1; refreshPreviewCanvas(); }
refreshControlStates();
}

void MainWindow::selectPreviewPage(int idx) {
if (idx < 0 || idx >= static_cast<int>(pages_.size())) return;
currentPreviewPage_ = idx;
refreshControlStates();
if (preview_->currentRow() != idx) preview_->setCurrentRow(idx);
const auto& page = pages_[idx];
if (previewDetail_) {
  // 逐字格式预览（补丁 B 含歌名页）：有有效格式时富文本逐 run 显示
  // 颜色/粗斜/字体/字号倍率（相对预览字号）；无格式保持纯文本。
  bool anyFmt = false;
  for (size_t i = 0; i < page.lines.size() && !anyFmt; ++i) {
    static const std::vector<std::optional<lyriccore::CharFormat>> kEmpty;
    const auto& fmts = i < page.charFormats.size() ? page.charFormats[i] : kEmpty;
    for (const auto& r : lyriccore::resolvedRuns(page.lines[i], fmts))
      if (!r.plain()) { anyFmt = true; break; }
  }
  if (!anyFmt) {
    previewDetail_->setTextFormat(Qt::PlainText);
    previewDetail_->setText(preview_->item(idx)->text());
  } else {
    const double basePt = std::max(1, previewDetail_->font().pointSize());
    QStringList html;
    if (!page.sectionName.empty() && !page.isTitlePage &&
        (idx == 0 || pages_[idx - 1].isTitlePage ||
         pages_[idx - 1].sectionName != page.sectionName))
      html << QStringLiteral(
                  "<span style=\"background:%1;color:%2\">【%3】</span>")
                  .arg(labelBgHex_, labelTextHex_,
                       QString::fromUtf8(lyriccore::localizedSectionLabel(
                                             page.sectionName,
                                             effectiveLabelLang()
                                                 .toStdString()))
                           .toHtmlEscaped());
    lyriccore::PinyinOptions popt{toneCheck_->isChecked()};
    for (size_t i = 0; i < page.lines.size(); ++i) {
      if (pinyinCheck_->isChecked())  // 歌名页同列拼音（审计 C②.4）
        html << QString::fromUtf8(
                    lyriccore::pinyinLine(page.lines[i], popt))
                    .toHtmlEscaped();
      static const std::vector<std::optional<lyriccore::CharFormat>> kEmpty;
      const auto& fmts = i < page.charFormats.size() ? page.charFormats[i] : kEmpty;
      QString lineHtml;
      for (const auto& r : lyriccore::resolvedRuns(page.lines[i], fmts)) {
        QStringList style;
        if (r.color)
          style << QStringLiteral("color:%1").arg(QString::fromUtf8(
              lyriccore::rgbToHex(*r.color)).prepend('#'));
        if (r.bold) style << (*r.bold ? QStringLiteral("font-weight:bold")
                                      : QStringLiteral("font-weight:normal"));
        if (r.italic) style << (*r.italic ? QStringLiteral("font-style:italic")
                                          : QStringLiteral("font-style:normal"));
        if (r.fontFamily)
          style << QStringLiteral("font-family:'%1'").arg(
              QString::fromUtf8(*r.fontFamily).toHtmlEscaped());
        if (r.sizeScale != 1.0)
          style << QStringLiteral("font-size:%1pt").arg(basePt * r.sizeScale, 0, 'f', 1);
        const QString text = QString::fromUtf8(r.text).toHtmlEscaped();
        lineHtml += style.isEmpty()
            ? text
            : QStringLiteral("<span style=\"%1\">%2</span>")
                  .arg(style.join(';'), text);
      }
      html << lineHtml;
      if (englishCheck_ && englishCheck_->isChecked() &&
          i < page.translations.size() && !page.translations[i].empty())
        html << QString::fromUtf8(page.translations[i]).toHtmlEscaped();
    }
    previewDetail_->setTextFormat(Qt::RichText);
    previewDetail_->setText(html.join(QStringLiteral("<br/>")));
  }
}
if (previewFit_) {
// 英文层只在本页有译文时预留（任务A，同预览画布/.pro pageHasEn
// 口径）：此前无译文页也预留，校验块高虚增、误报自动缩字号。
bool en = englishCheck_ && englishCheck_->isChecked();
if (en) {
  bool anyEn = false;
  for (const auto& tr : page.translations)
    if (!tr.empty()) anyEn = true;
  en = anyEn;
}
// 与 .pro 同一几何（补丁 B）：歌名页基准 110/92 随 zhBaseSize、
// 拼音/英文显式基准、逐字最大倍率进 fitBlock 自动缩整页字号。
const int nLines = static_cast<int>(page.lines.size());
// 画布随输出屏幕：字号/间隙按 s=canvasH/720 缩放，与 .pro 同一几何。
const double canvasH = canvas_.height;
const double s = lyriccore::canvasScaleH(canvasH);
auto m = page.isTitlePage
    ? lyriccore::fitBlock(canvasH, nLines,
          (nLines <= 1 ? 110.0 : 92.0) * s * zhBaseSize_ / 84.0,
          pinyinCheck_->isChecked(), en, 26.0,
          lyriccore::kTitlePinSizeAt720 * s * zhBaseSize_ / 84.0,
          lyriccore::kTitleEnSizeAt720 * s * zhBaseSize_ / 84.0,
          lyriccore::maxCharSizeScale(page))
    : lyriccore::fitBlock(canvasH, nLines, zhBaseSize_ * s,
          pinyinCheck_->isChecked(), en, 26.0, 0.0, 0.0,
          lyriccore::maxCharSizeScale(page));
double textW = 0;
for (size_t i = 0; i < page.lines.size(); ++i) {
  double w = 0;
  const auto& fmts = i < page.charFormats.size()
      ? page.charFormats[i]
      : std::vector<std::optional<lyriccore::CharFormat>>{};
  const QString q = QString::fromUtf8(page.lines[i]);
  for (int c = 0; c < q.size(); ++c) {
    double scale = 1.0;
    if (c < static_cast<int>(fmts.size()) && fmts[c] && fmts[c]->sizeScale &&
        *fmts[c]->sizeScale > 0)
      scale = *fmts[c]->sizeScale;
    w += 1.02 * scale;
  }
  textW = std::max(textW, w * m.zhSize);
}
// 与画布同一缩小口径（批2-D）：长行超可用宽整块等比缩、装饰 fit
// shrink 同步字号，校验行报告的块高/字号才是画布实际所画，
// 不再报未缩的乐观数值。
bool widthShrunk = false;
{
  const double availW = canvas_.width - 140.0 * s;
  if (textW > availW && textW > 0 && availW > 0) {
    const double f = availW / textW;
    m.zhSize *= f; m.pinSize *= f; m.enSize *= f;
    m.zhBoxHeight *= f; m.blockHeight *= f; m.totalHeight *= f;
    textW = availW;
    widthShrunk = true;
  }
}
auto decoFit = lyriccore::fitDecorationCentered(decoration_, canvas_.width,
  canvasH, (canvasH - m.totalHeight) / 2, m.totalHeight, m.totalHeight,
  m.zhSize, textW);
const auto& deco = decoFit.geometry;
if (decoFit.shrunk && m.zhSize > 0) {
  const double f = decoFit.zhSize / m.zhSize;
  m.zhSize *= f; m.pinSize *= f; m.enSize *= f;
  m.zhBoxHeight *= f; m.blockHeight *= f; m.totalHeight = decoFit.totalHeight;
}
decoArgs_ = decoration_ == lyriccore::DecorationKind::None
    ? QStringList()
    : QStringList{QString::number(deco.arm, 'f', 0),
                  QString::number(deco.thickness, 'f', 1),
                  QString::number(deco.gapV, 'f', 0)};
if (m.fitsCanvas && !widthShrunk && !decoFit.shrunk) {
  previewFitKey_ = QStringLiteral("qt.previewFitOk");
  previewFitArgs_ = {QString::number(m.totalHeight, 'f', 0),
                     QString::number(canvasH * 0.92, 'f', 0)};
} else {
  previewFitKey_ = QStringLiteral("qt.previewFitShrink");
  previewFitArgs_ = {QString::number(m.zhSize, 'f', 0)};
}
renderPreviewFit();
}
refreshPreviewCanvas();
}
void MainWindow::fillSongBasisPreviewOpt(
    PreviewCanvas::Options& opt) const {
  // 与 core exportPro 装饰基准同一口径：逐页 fitBlock（歌名页
  // 110/92 基准、拼音/英文按开关上限）取最大 totalHeight；行宽
  // 1.02em/字×逐字倍率×该页 zhSize 取最大。空白页跳过。
  const double s = lyriccore::canvasScaleH(canvas_.height);
  const bool withPin = pinyinCheck_ && pinyinCheck_->isChecked();
  const bool withEn = !englishCheck_ || englishCheck_->isChecked();
  double songTextW = 0, songBlockH = 0;
  for (const auto& pg : pages_) {
    if (pg.blank()) continue;
    const int nn = static_cast<int>(pg.lines.size());
    const auto mm = pg.isTitlePage
        ? lyriccore::fitBlock(canvas_.height, nn,
              (nn <= 1 ? 110.0 : 92.0) * s * zhBaseSize_ / 84.0,
              withPin, withEn, 26.0,
              lyriccore::kTitlePinSizeAt720 * s * zhBaseSize_ / 84.0,
              lyriccore::kTitleEnSizeAt720 * s * zhBaseSize_ / 84.0,
              lyriccore::maxCharSizeScale(pg))
        : lyriccore::fitBlock(canvas_.height, nn, zhBaseSize_ * s,
              withPin, withEn, 26.0, 0.0, 0.0,
              lyriccore::maxCharSizeScale(pg));
    songBlockH = std::max(songBlockH, mm.totalHeight);
    for (size_t i = 0; i < pg.lines.size(); ++i) {
      double w = 0;
      const auto& fmts = i < pg.charFormats.size()
          ? pg.charFormats[i]
          : std::vector<std::optional<lyriccore::CharFormat>>{};
      const QString q = QString::fromUtf8(pg.lines[i]);
      for (int c = 0; c < q.size(); ++c) {
        double scale = 1.0;
        if (c < static_cast<int>(fmts.size()) && fmts[c] &&
            fmts[c]->sizeScale && *fmts[c]->sizeScale > 0)
          scale = *fmts[c]->sizeScale;
        w += 1.02 * scale;
      }
      songTextW = std::max(songTextW, w * mm.zhSize);
    }
  }
  opt.songTextW = songTextW;
  opt.songBlockH = songBlockH;
  opt.titleFollowsSongRule = titleFollows_;
  opt.charSpacing = adv_.charSpacing;
}
QString MainWindow::previewDetailText() const {
return previewDetail_ ? previewDetail_->text() : QString();
}
QString MainWindow::previewFitText() const {
return previewFit_ ? previewFit_->text() : QString();
}

QString MainWindow::previewText() const {
QStringList all;
for (int i = 0; i < preview_->count(); ++i) all << preview_->item(i)->text();
return all.join(QStringLiteral("\n---\n"));
}

