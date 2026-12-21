// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
// 批2-C（2026-12-21）：分组说明补齐、无歌时改容量也实时刷新预览
// （审计 B14）、预览段落名只标同段首现页、字号标签与数值分离
// （B15）。原地精修，objectName 不变。
#include "mainwindow_internal.hpp"
#include <QCheckBox>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QPushButton>
#include <QStackedWidget>
#include "lyriccore/paginate.hpp"

QWidget* MainWindow::buildSplitPage(QWidget* stack) {
// 拆页页：分组标签说明、改动实时分页预览、
// 歌词字号单一来源（只引用字体页，不在此双写）。
auto* page = new QWidget(stack); auto* pl = new QVBoxLayout(page);
auto* capGroup = new QGroupBox(QStringLiteral("每页容量"), page);
capGroup->setObjectName("splitCapacityGroup");
auto* capForm = new QFormLayout(capGroup);
capForm->setVerticalSpacing(6);
auto* charsSpin = new QSpinBox(page); charsSpin->setObjectName("maxCharsSpin");
charsSpin->setRange(4, 200); charsSpin->setValue(maxChars_);
charsSpin->setMaximumWidth(180);
auto* linesSpin = new QSpinBox(page); linesSpin->setObjectName("maxLinesSpin");
linesSpin->setRange(1, 8); linesSpin->setValue(maxLines_);
linesSpin->setMaximumWidth(180);
auto* titleCheck = new QCheckBox(QStringLiteral("生成歌名页"), page);
titleCheck->setObjectName("titlePageCheck"); titleCheck->setChecked(titlePage_);
auto apply = [this, charsSpin, linesSpin, titleCheck] {
  setPaginateOptions(charsSpin->value(), linesSpin->value(), titleCheck->isChecked()); };
connect(charsSpin, &QSpinBox::valueChanged, this, apply);
connect(linesSpin, &QSpinBox::valueChanged, this, apply);
connect(titleCheck, &QCheckBox::toggled, this, apply);
auto* charsLabel = new QLabel(QStringLiteral("每页最多字数"), page);
charsLabel->setObjectName("maxCharsLabel");
capForm->addRow(charsLabel, charsSpin);
auto* linesLabel = new QLabel(QStringLiteral("每页最多行数"), page);
linesLabel->setObjectName("maxLinesLabel");
capForm->addRow(linesLabel, linesSpin);
auto* titleLabel = new QLabel(QStringLiteral("歌名页"), page);
titleLabel->setObjectName("splitTitleLabel");
capForm->addRow(titleLabel, titleCheck);
auto* capNote = new QLabel(QStringLiteral(
    "整行装页不拆行：一行放不下就整行移到下一页。字数与行数上限"
    "默认同时生效，可在下方「分页方式」改为只按其一。"), page);
capNote->setObjectName("splitCapacityNote");
capNote->setWordWrap(true);
capForm->addRow(capNote);
pl->addWidget(capGroup);

auto* modeGroup = new QGroupBox(QStringLiteral("分页方式"), page);
modeGroup->setObjectName("splitModeGroup");
auto* modeForm = new QFormLayout(modeGroup);
modeForm->setVerticalSpacing(6);
auto* pageByCombo = new QComboBox(page);
pageByCombo->setObjectName("pageByCombo");
pageByCombo->addItems({QStringLiteral("按字数+行数"), QStringLiteral("只按行数"),
                       QStringLiteral("只按字数")});
pageByCombo->setCurrentIndex(adv_.pageBy == "lines" ? 1
                             : adv_.pageBy == "chars" ? 2 : 0);
pageByCombo->setMaximumWidth(240);
auto* modeCombo = new QComboBox(page);
modeCombo->setObjectName("paginateModeCombo");
modeCombo->addItems({QStringLiteral("按段落分页"), QStringLiteral("连续排满")});
modeCombo->setCurrentIndex(adv_.mode == "flow" ? 1 : 0);
modeCombo->setMaximumWidth(240);
auto* labelTagCheck = new QCheckBox(QStringLiteral("段落名作分组标签（不上屏）"), page);
labelTagCheck->setObjectName("labelAsTagCheck");
labelTagCheck->setChecked(adv_.labelAsTag);
connect(pageByCombo, &QComboBox::currentIndexChanged, this, [this](int i) {
  adv_.pageBy = i == 1 ? "lines" : i == 2 ? "chars" : "both";
  if (!song_.sections.empty()) repaginate(); else refreshSplitPreview();
  scheduleAutoSave();
});
connect(modeCombo, &QComboBox::currentIndexChanged, this, [this](int i) {
  adv_.mode = i == 1 ? "flow" : "section";
  if (!song_.sections.empty()) repaginate(); else refreshSplitPreview();
  scheduleAutoSave();
});
connect(labelTagCheck, &QCheckBox::toggled, this, [this](bool on) {
  adv_.labelAsTag = on;
  if (!song_.sections.empty()) repaginate(); else refreshSplitPreview();
  scheduleAutoSave();
});
auto* pageByLabel = new QLabel(QStringLiteral("按什么拆页"), page);
pageByLabel->setObjectName("pageByLabel");
modeForm->addRow(pageByLabel, pageByCombo);
auto* modeLabel = new QLabel(QStringLiteral("段落衔接"), page);
modeLabel->setObjectName("paginateModeLabel");
modeForm->addRow(modeLabel, modeCombo);
auto* labelTagLabel = new QLabel(QStringLiteral("段落标签"), page);
labelTagLabel->setObjectName("splitLabelTagLabel");
modeForm->addRow(labelTagLabel, labelTagCheck);
auto* labelTagNote = new QLabel(QStringLiteral(
    "段落名只在同段落首现页标一次（非连续复现会再标），作分组标签"
    "不上屏；输出标签语言与背景/文字色在「段落」页设置。"), page);
labelTagNote->setObjectName("splitLabelTagNote");
labelTagNote->setWordWrap(true);
modeForm->addRow(labelTagNote);
auto* modeNote = new QLabel(QStringLiteral(
    "按段落分页：每段从新页开始；连续排满：段落接续填满页面。"
    "只按行数时忽略字数上限，只按字数时忽略行数上限。"), page);
modeNote->setObjectName("splitModeNote");
modeNote->setWordWrap(true);
modeForm->addRow(modeNote);
pl->addWidget(modeGroup);

// B15：字号标签与数值分离——独立标签 + 独立数值标签，不挤同一框，
// 数值只引用字体页（单一来源），此处不双写。
auto* zhRow = new QHBoxLayout();
auto* zhLabel = new QLabel(QStringLiteral("歌词字号"), page);
zhLabel->setObjectName("splitZhLabel");
zhRow->addWidget(zhLabel);
splitZhRef_ = new QLabel(page);
splitZhRef_->setObjectName("splitZhSizeRef");
zhRow->addWidget(splitZhRef_);
auto* zhJump = new QPushButton(QStringLiteral("去字体页调整字号"), page);
zhJump->setObjectName("splitZhJumpBtn");
connect(zhJump, &QPushButton::clicked, this, [this] {
  if (auto* sw = qobject_cast<QStackedWidget*>(stackWidget_)) sw->setCurrentIndex(3);  // 字体页
  if (auto* nav = findChild<QPushButton*>(QStringLiteral("nav3")))
    nav->setChecked(true);
});
zhRow->addWidget(zhJump);
zhRow->addStretch();
pl->addLayout(zhRow);

auto* prevGroup = new QGroupBox(QStringLiteral("实时分页预览"), page);
prevGroup->setObjectName("splitPreviewGroup");
auto* prevLayout = new QVBoxLayout(prevGroup);
splitPreview_ = new QLabel(page);
splitPreview_->setObjectName("splitPreview");
splitPreview_->setWordWrap(true);
splitPreview_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
splitPreview_->setMinimumHeight(120);
prevLayout->addWidget(splitPreview_);
pl->addWidget(prevGroup, 1);
auto* hint = new QLabel(QStringLiteral(
    "整行装页不拆行；原文+拼音+译文整块入画布，放不下自动缩字号。"
    "分页结果在「分页预览」页所见即所得查看。"), page);
hint->setObjectName("splitHint"); hint->setWordWrap(true);
pl->addWidget(hint);
refreshSplitPreview();
return page;
}

void MainWindow::refreshSplitPreview() {
  if (splitZhRef_)
    // 数值与标签分离：本标签只放数值+口径注，标签在 splitZhLabel。
    splitZhRef_->setText(uiTr(QStringLiteral("qt.splitZhRef"))
                             .arg(QString::number(zhBaseSize_, 'f', 0)));
  if (!splitPreview_) return;
  if (song_.sections.empty() || pages_.empty()) {
    splitPreview_->setText(uiTr(QStringLiteral("qt.splitPreviewEmpty"))
                               .arg(maxChars_)
                               .arg(maxLines_));
    return;
  }
  QStringList blocks;
  const int shown = qMin<int>((int)pages_.size(), 6);
  // 段落名只标一次：同段落连续页只在首现页标（与预览页列表/txt/
  // pptx 同口径）；歌名页标「歌名页」，空白页标「空白页」。
  QString prevSection;
  bool prevWasTitleOrBlank = true;
  for (int i = 0; i < shown; ++i) {
    const auto& pg = pages_[(size_t)i];
    QStringList lines;
    for (const auto& l : pg.lines) lines << QString::fromUtf8(l);
    QString tag;
    if (pg.isTitlePage) {
      tag = uiTr(QStringLiteral("qt.splitTitleTag"));
      prevWasTitleOrBlank = true;
    } else if (pg.blank()) {
      tag = uiTr(QStringLiteral("qt.splitBlankTag"));
      prevWasTitleOrBlank = true;
    } else {
      const QString sec = QString::fromUtf8(pg.sectionName);
      if (!sec.isEmpty() && (prevWasTitleOrBlank || sec != prevSection)) {
        const QString localized = QString::fromUtf8(
            lyriccore::localizedSectionLabel(pg.sectionName,
                                             effectiveLabelLang()
                                                 .toStdString()));
        tag = QStringLiteral(" · %1").arg(
            localized.isEmpty() ? sec : localized);
      }
      prevSection = sec;
      prevWasTitleOrBlank = false;
    }
    blocks << QStringLiteral("— %1 %2%3 —\n%4")
                  .arg(uiTr(QStringLiteral("qt.splitPreviewPage")))
                  .arg(i + 1)
                  .arg(tag, lines.join(QLatin1Char('\n')));
  }
  QString text = uiTr(QStringLiteral("qt.splitPreviewCount"))
                     .arg((int)pages_.size())
                     .arg(maxChars_)
                     .arg(maxLines_) +
                 QStringLiteral("\n\n") + blocks.join(QStringLiteral("\n\n"));
  if ((int)pages_.size() > shown)
    text += QStringLiteral("\n\n…");
  splitPreview_->setText(text);
}

bool MainWindow::repaginate() {
if (song_.sections.empty()) return false;
lyriccore::PaginateOptions po; po.maxCharsPerPage = maxChars_;
po.maxLinesPerPage = maxLines_; po.titlePage = titlePage_;
po.pageBy = adv_.pageBy; po.mode = adv_.mode; po.labelAsTag = adv_.labelAsTag;
pages_ = lyriccore::paginate(song_, po);
refreshPreview(); refreshSectionList(); refreshSplitPreview();
emit pipelineFinished(static_cast<int>(pages_.size()));
return true;
}

void MainWindow::setPaginateOptions(int maxChars, int maxLines, bool titlePage) {
maxChars_ = maxChars; maxLines_ = maxLines; titlePage_ = titlePage;
// B14：无歌时改字数/行数/歌名页也刷新预览（空状态文案里的数值
// 跟随当前设置，不停留在旧值）；有歌时 repaginate 内已刷新。
if (!song_.sections.empty()) repaginate();
else refreshSplitPreview();
scheduleAutoSave();
}
