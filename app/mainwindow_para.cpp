// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

QWidget* MainWindow::buildParaPage(QWidget* stack) {
// 段落页：段落列表 + 改名/移动/删除/新增 + 逐段对齐行距
auto* page = new QWidget(stack); auto* pl = new QVBoxLayout(page);
sectionList_ = new QListWidget(page); sectionList_->setObjectName("sectionList");
pl->addWidget(sectionList_);
auto* nameEdit = new QLineEdit(page); nameEdit->setObjectName("sectionNameEdit");
nameEdit->setPlaceholderText(QStringLiteral("段落名"));
auto* alignCombo = new QComboBox(page); alignCombo->setObjectName("sectionAlign");
alignCombo->addItems({QStringLiteral("左对齐"), QStringLiteral("右对齐"), QStringLiteral("居中")});
alignCombo->setCurrentIndex(2);
auto* lhSpin = new QDoubleSpinBox(page); lhSpin->setObjectName("sectionLineHeight");
lhSpin->setRange(0.5, 3.0); lhSpin->setSingleStep(0.1); lhSpin->setValue(1.0);
lhSpin->setMaximumWidth(160);
auto* row = new QHBoxLayout();
auto mk = [&](const char* n, const QString& label, auto fn) {
  auto* b = new QPushButton(label, page); b->setObjectName(n);
  connect(b, &QPushButton::clicked, this, fn); row->addWidget(b); };
mk("sectionRename", QStringLiteral("改名"), [this, nameEdit]{
  renameSection(sectionList_->currentRow(), nameEdit->text()); });
mk("sectionUp", QStringLiteral("上移"), [this]{ moveSection(sectionList_->currentRow(), -1); });
mk("sectionDown", QStringLiteral("下移"), [this]{ moveSection(sectionList_->currentRow(), 1); });
mk("sectionRemove", QStringLiteral("删除段落"), [this]{ removeSection(sectionList_->currentRow()); });
mk("sectionAdd", QStringLiteral("新增段落"), [this, nameEdit]{ addSection(nameEdit->text()); });
mk("sectionFormatApply", QStringLiteral("应用对齐/行距"), [this, alignCombo, lhSpin]{
  setSectionFormat(sectionList_->currentRow(), alignCombo->currentIndex(), lhSpin->value()); });
pl->addWidget(nameEdit);
{
  auto* r1 = new QHBoxLayout();
  auto* al = new QLabel(QStringLiteral("对齐方式"), page);
  al->setObjectName("sectionAlignLabel");
  r1->addWidget(al); r1->addWidget(alignCombo);
  auto* ll = new QLabel(QStringLiteral("行距倍数"), page);
  ll->setObjectName("sectionLineHeightLabel");
  r1->addWidget(ll); r1->addWidget(lhSpin); r1->addStretch();
  pl->addLayout(r1);
}
pl->addLayout(row);
// 逐句/逐字格式入口：段号/行号/字区间/颜色/粗体
auto* cfRow = new QHBoxLayout();
auto* cfLine = new QSpinBox(page); cfLine->setObjectName("charFormatLine");
cfLine->setRange(0, 99); cfLine->setMaximumWidth(110);
auto* cfStart = new QSpinBox(page); cfStart->setObjectName("charFormatStart");
cfStart->setRange(0, 99); cfStart->setMaximumWidth(110);
auto* cfEnd = new QSpinBox(page); cfEnd->setObjectName("charFormatEnd");
cfEnd->setRange(0, 99); cfEnd->setValue(2); cfEnd->setMaximumWidth(110);
auto* cfColor = new QLineEdit(page); cfColor->setObjectName("charFormatColor");
cfColor->setText(QStringLiteral("#ffd54f"));
auto* cfBtn = new QPushButton(QStringLiteral("应用逐字格式"), page);
cfBtn->setObjectName("applyCharFormat");
connect(cfBtn, &QPushButton::clicked, this,
        [this, cfLine, cfStart, cfEnd, cfColor]{
  applyCharFormatUi(sectionList_->currentRow(), cfLine->value(),
                    cfStart->value(), cfEnd->value(), cfColor->text(), true); });
auto* lfBtn = new QPushButton(QStringLiteral("应用逐句格式"), page);
lfBtn->setObjectName("applyLineFormat");
connect(lfBtn, &QPushButton::clicked, this, [this, cfLine, cfColor]{
  applyLineFormatUi(sectionList_->currentRow(), cfLine->value(),
                    cfColor->text(), true); });
auto* tfBtn = new QPushButton(QStringLiteral("歌名逐字格式"), page);
tfBtn->setObjectName("applyTitleCharFormat");
connect(tfBtn, &QPushButton::clicked, this, [this, cfStart, cfEnd, cfColor]{
  applyTitleCharFormatUi(false, cfStart->value(), cfEnd->value(),
                         cfColor->text(), true); });
auto* afBtn = new QPushButton(QStringLiteral("歌手逐字格式"), page);
afBtn->setObjectName("applyArtistCharFormat");
connect(afBtn, &QPushButton::clicked, this, [this, cfStart, cfEnd, cfColor]{
  applyTitleCharFormatUi(true, cfStart->value(), cfEnd->value(),
                         cfColor->text(), true); });
{
  auto mkLab = [&](const char* n, const QString& t, QWidget* w) {
    auto* l = new QLabel(t, page); l->setObjectName(n);
    cfRow->addWidget(l); cfRow->addWidget(w);
  };
  mkLab("charFormatLineLabel", QStringLiteral("行号"), cfLine);
  mkLab("charFormatStartLabel", QStringLiteral("起字"), cfStart);
  mkLab("charFormatEndLabel", QStringLiteral("止字"), cfEnd);
}
cfRow->addWidget(cfColor); cfRow->addWidget(cfBtn); cfRow->addWidget(lfBtn);
cfRow->addWidget(tfBtn); cfRow->addWidget(afBtn);
pl->addLayout(cfRow);
// 逐字格式补全（0.4.0）：斜体/字号倍率/字体与颜色粗体同行生效
auto* cfRow2 = new QHBoxLayout();
auto* cfBold = new QCheckBox(QStringLiteral("粗体"), page);
cfBold->setObjectName("charFormatBold"); cfBold->setChecked(true);
auto* cfItalic = new QCheckBox(QStringLiteral("斜体"), page);
cfItalic->setObjectName("charFormatItalic");
auto* cfScale = new QDoubleSpinBox(page);
cfScale->setObjectName("charFormatScale");
cfScale->setRange(0.3, 3.0); cfScale->setSingleStep(0.1); cfScale->setValue(1.0);
cfScale->setMaximumWidth(140);
auto* cfFont = new QLineEdit(page);
cfFont->setObjectName("charFormatFont");
cfFont->setPlaceholderText(QStringLiteral("逐字字体（空=继承）"));
auto* cfFullBtn = new QPushButton(QStringLiteral("应用逐字全格式"), page);
cfFullBtn->setObjectName("applyCharFormatFull");
connect(cfFullBtn, &QPushButton::clicked, this,
        [this, cfLine, cfStart, cfEnd, cfColor, cfBold, cfItalic, cfScale,
         cfFont] {
          lyriccore::CharFormat cf;
          if (!cfColor->text().trimmed().isEmpty())
            cf.colorHex = cfColor->text().trimmed().toUtf8().toStdString();
          cf.bold = cfBold->isChecked();
          cf.italic = cfItalic->isChecked();
          if (cfScale->value() != 1.0) cf.sizeScale = cfScale->value();
          if (!cfFont->text().trimmed().isEmpty())
            cf.fontFamily = cfFont->text().trimmed().toUtf8().toStdString();
          if (lyriccore::applyCharFormat(song_, sectionList_->currentRow(),
                                         cfLine->value(), cfStart->value(),
                                         cfEnd->value(), cf)) {
            repaginate();
            showStatus(QStringLiteral("逐字格式已应用（颜色/粗斜/倍率/字体）。"));
          }
        });
cfRow2->addWidget(cfBold); cfRow2->addWidget(cfItalic);
{
  auto* l = new QLabel(QStringLiteral("字号倍率"), page);
  l->setObjectName("charFormatScaleLabel");
  cfRow2->addWidget(l);
}
cfRow2->addWidget(cfScale); cfRow2->addWidget(cfFont);
cfRow2->addWidget(cfFullBtn);
pl->addLayout(cfRow2);
return page;
}

void MainWindow::refreshSectionList() {
if (!sectionList_) return;
sectionList_->clear();
for (const auto& sec : song_.sections) {
const QString secName = sec.name.empty()
    ? uiTr(QStringLiteral("qt.noSectionName"))
    : QString::fromUtf8(sec.name);
sectionList_->addItem(secName + uiTr(QStringLiteral("qt.sectionLines"))
    .replace(QStringLiteral("%1"),
             QString::number(static_cast<int>(sec.lines.size()))));
}
}

bool MainWindow::renameSection(int idx, const QString& name) {
if (idx < 0 || idx >= sectionCount()) { setErrorKey(QStringLiteral("qt.selectSection")); return false; }
song_.sections[idx].name = name.trimmed().toUtf8().toStdString();
return repaginate();
}
bool MainWindow::moveSection(int idx, int delta) {
const int to = idx + delta;
if (idx < 0 || idx >= sectionCount() || to < 0 || to >= sectionCount()) return false;
std::swap(song_.sections[idx], song_.sections[to]);
const bool ok = repaginate();
if (sectionList_) sectionList_->setCurrentRow(to);
return ok;
}
bool MainWindow::removeSection(int idx) {
if (idx < 0 || idx >= sectionCount()) { setErrorKey(QStringLiteral("qt.selectSection")); return false; }
song_.sections.erase(song_.sections.begin() + idx);
return repaginate();
}
bool MainWindow::addSection(const QString& name) {
lyriccore::Section sec;
sec.name = name.trimmed().isEmpty() ? std::string("主歌")
                                   : name.trimmed().toUtf8().toStdString();
song_.sections.push_back(sec);
return repaginate();
}
bool MainWindow::setSectionFormat(int idx, int alignment, double lineHeight) {
if (idx < 0 || idx >= sectionCount()) { setErrorKey(QStringLiteral("qt.selectSection")); return false; }
song_.sections[idx].format.customized = true;
song_.sections[idx].format.alignment = alignment;
song_.sections[idx].format.lineHeightMultiple = lineHeight;
return repaginate();
}

bool MainWindow::applyCharFormatUi(int s, int l, int start, int end,
                                   const QString& colorHex, bool bold) {
  lyriccore::CharFormat cf;
  if (!colorHex.trimmed().isEmpty())
    cf.colorHex = colorHex.trimmed().toUtf8().toStdString();
  cf.bold = bold;
  if (!lyriccore::applyCharFormat(song_, s, l, start, end, cf)) {
    setErrorKey(QStringLiteral("qt.charFormatFailed"));
    return false;
  }
  refreshPreview();
  showStatusKey(QStringLiteral("qt.charFormatApplied"));
  return true;
}
bool MainWindow::applyLineFormatUi(int s, int l, const QString& colorHex,
                                   bool bold) {
  lyriccore::CharFormat cf;
  if (!colorHex.trimmed().isEmpty())
    cf.colorHex = colorHex.trimmed().toUtf8().toStdString();
  cf.bold = bold;
  if (!lyriccore::applyLineFormat(song_, s, l, cf)) {
    setErrorKey(QStringLiteral("qt.lineFormatFailed"));
    return false;
  }
  refreshPreview();
  showStatusKey(QStringLiteral("qt.lineFormatApplied"));
  return true;
}
bool MainWindow::applyTitleCharFormatUi(bool artist, int start, int end,
                                        const QString& colorHex, bool bold) {
  // 入口在段落页逐字行；歌名/歌手以输入框当前值为准同步进 song_
  song_.title = titleEdit_->text().toUtf8().toStdString();
  song_.artist = artistEdit_->text().toUtf8().toStdString();
  lyriccore::CharFormat cf;
  if (!colorHex.trimmed().isEmpty())
    cf.colorHex = colorHex.trimmed().toUtf8().toStdString();
  cf.bold = bold;
  if (!lyriccore::applyTitleCharFormat(song_, artist, start, end, cf)) {
    setErrorKey(QStringLiteral("qt.charFormatFailed"));
    return false;
  }
  if (!song_.sections.empty()) repaginate(); else refreshPreview();
  showStatusKey(QStringLiteral("qt.charFormatApplied"));
  return true;
}
QString MainWindow::charFormatSummary() const {
  QStringList parts;
  for (const auto& [text, fmts] :
       {std::pair{song_.title, song_.titleCharFormats},
        std::pair{song_.artist, song_.artistCharFormats}}) {
    lyriccore::Line ln; ln.text = text; ln.charFormats = fmts;
    for (auto& run : lyriccore::formatRuns(ln))
      if (run.format && run.format->colorHex)
        parts << QStringLiteral("%1:%2").arg(QString::fromUtf8(run.text),
            QString::fromUtf8(*run.format->colorHex));
  }
  for (size_t s = 0; s < song_.sections.size(); ++s)
    for (size_t l = 0; l < song_.sections[s].lines.size(); ++l)
      for (auto& run : lyriccore::formatRuns(song_.sections[s].lines[l]))
        if (run.format && run.format->colorHex)
          parts << QStringLiteral("%1:%2").arg(QString::fromUtf8(run.text),
              QString::fromUtf8(*run.format->colorHex));
  return parts.join(QStringLiteral(";"));
}

