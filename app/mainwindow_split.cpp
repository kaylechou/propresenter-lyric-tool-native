// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include <QCheckBox>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QComboBox>
#include "lyriccore/paginate.hpp"

QWidget* MainWindow::buildSplitPage(QWidget* stack) {
// 拆页页：每页字数/行数/歌名页开关，接 core paginate
auto* page = new QWidget(stack); auto* pl = new QVBoxLayout(page);
auto* charsSpin = new QSpinBox(page); charsSpin->setObjectName("maxCharsSpin");
charsSpin->setRange(4, 200); charsSpin->setValue(maxChars_);
charsSpin->setPrefix(QStringLiteral("每页最多字数 "));
auto* linesSpin = new QSpinBox(page); linesSpin->setObjectName("maxLinesSpin");
linesSpin->setRange(1, 8); linesSpin->setValue(maxLines_);
linesSpin->setPrefix(QStringLiteral("每页最多行数 "));
auto* titleCheck = new QCheckBox(QStringLiteral("生成歌名页"), page);
titleCheck->setObjectName("titlePageCheck"); titleCheck->setChecked(titlePage_);
auto apply = [this, charsSpin, linesSpin, titleCheck] {
  setPaginateOptions(charsSpin->value(), linesSpin->value(), titleCheck->isChecked()); };
connect(charsSpin, &QSpinBox::valueChanged, this, apply);
connect(linesSpin, &QSpinBox::valueChanged, this, apply);
connect(titleCheck, &QCheckBox::toggled, this, apply);
auto* row = new QHBoxLayout();
row->addWidget(charsSpin); row->addWidget(linesSpin);
row->addWidget(titleCheck); row->addStretch();
pl->addLayout(row);
auto* modeRow = new QHBoxLayout();
auto* pageByCombo = new QComboBox(page);
pageByCombo->setObjectName("pageByCombo");
pageByCombo->addItems({QStringLiteral("按字数+行数"), QStringLiteral("只按行数"),
                       QStringLiteral("只按字数")});
pageByCombo->setCurrentIndex(adv_.pageBy == "lines" ? 1
                             : adv_.pageBy == "chars" ? 2 : 0);
auto* modeCombo = new QComboBox(page);
modeCombo->setObjectName("paginateModeCombo");
modeCombo->addItems({QStringLiteral("按段落分页"), QStringLiteral("连续排满")});
modeCombo->setCurrentIndex(adv_.mode == "flow" ? 1 : 0);
auto* labelTagCheck = new QCheckBox(QStringLiteral("段落名作分组标签（不上屏）"), page);
labelTagCheck->setObjectName("labelAsTagCheck");
labelTagCheck->setChecked(adv_.labelAsTag);
connect(pageByCombo, &QComboBox::currentIndexChanged, this, [this](int i) {
  adv_.pageBy = i == 1 ? "lines" : i == 2 ? "chars" : "both";
  if (!song_.sections.empty()) repaginate();
  scheduleAutoSave();
});
connect(modeCombo, &QComboBox::currentIndexChanged, this, [this](int i) {
  adv_.mode = i == 1 ? "flow" : "section";
  if (!song_.sections.empty()) repaginate();
  scheduleAutoSave();
});
connect(labelTagCheck, &QCheckBox::toggled, this, [this](bool on) {
  adv_.labelAsTag = on;
  if (!song_.sections.empty()) repaginate();
  scheduleAutoSave();
});
modeRow->addWidget(pageByCombo); modeRow->addWidget(modeCombo);
modeRow->addWidget(labelTagCheck); modeRow->addStretch();
pl->addLayout(modeRow);
auto* hint = new QLabel(QStringLiteral(
    "整行装页不拆行；原文+拼音+译文整块入画布，放不下自动缩字号。"
    "分页结果在「分页预览」页所见即所得查看。"), page);
hint->setObjectName("splitHint"); hint->setWordWrap(true);
pl->addWidget(hint);
pl->addStretch();
return page;
}

bool MainWindow::repaginate() {
if (song_.sections.empty()) return false;
lyriccore::PaginateOptions po; po.maxCharsPerPage = maxChars_;
po.maxLinesPerPage = maxLines_; po.titlePage = titlePage_;
po.pageBy = adv_.pageBy; po.mode = adv_.mode; po.labelAsTag = adv_.labelAsTag;
pages_ = lyriccore::paginate(song_, po);
refreshPreview(); refreshSectionList();
emit pipelineFinished(static_cast<int>(pages_.size()));
return true;
}

void MainWindow::setPaginateOptions(int maxChars, int maxLines, bool titlePage) {
maxChars_ = maxChars; maxLines_ = maxLines; titlePage_ = titlePage;
if (!song_.sections.empty()) repaginate();
}

