// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include <QLineEdit>
#include <QCheckBox>
#include <QDialog>
#include <QHBoxLayout>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QGridLayout>
#include "lyriccore/library_ops.hpp"

QWidget* MainWindow::buildProofPage(QWidget* stack) {
// 校对页：六开关 + 三入口，接 core clean
auto* page = new QWidget(stack); auto* pl = new QVBoxLayout(page);
auto* optGrid = new QGridLayout();
int optIdx = 0;
auto mkOpt = [&](const char* name, const QString& label, bool on) {
  auto* cb = new QCheckBox(label, page); cb->setObjectName(name); cb->setChecked(on);
  cb->setProperty("class", "pill");
  optGrid->addWidget(cb, optIdx / 2, optIdx % 2); ++optIdx; return cb;
};
optNotation_ = mkOpt("optNotation", QStringLiteral("删简谱数字行"), true);
optChords_ = mkOpt("optChords", QStringLiteral("删和弦行与谱头信息"), true);
optEdges_ = mkOpt("optEdges", QStringLiteral("去行首尾数字符号"), false);
optSpaces_ = mkOpt("optSpaces", QStringLiteral("只去汉字间空格"), true);
optPunct_ = mkOpt("optPunct", QStringLiteral("去除标点符号"), true);
optStripPinyin_ = mkOpt("optStripPinyin", QStringLiteral("去括号拼音"), true);
pl->addLayout(optGrid);
auto* row = new QHBoxLayout();
auto mkBtn = [&](const char* name, const QString& label, const QString& which) {
  auto* b = new QPushButton(label, page); b->setObjectName(name);
  connect(b, &QPushButton::clicked, this, [this, which] { applyCleanEntry(which); });
  row->addWidget(b);
};
mkBtn("sheetBtn", QStringLiteral("谱面过滤＋分组"), QStringLiteral("sheet"));
mkBtn("organizeBtn", QStringLiteral("智能整理结构"), QStringLiteral("organize"));
mkBtn("cleanBtn", QStringLiteral("智能清理"), QStringLiteral("clean"));
pl->addLayout(row);
auto* convRow = new QHBoxLayout();
auto* simpBtn = new QPushButton(QStringLiteral("转简体"), page);
simpBtn->setObjectName("toSimp");
connect(simpBtn, &QPushButton::clicked, this, [this]{
  input_->setPlainText(QString::fromUtf8(lyriccore::toSimplified(
      input_->toPlainText().toUtf8().toStdString()))); });
auto* tradBtn = new QPushButton(QStringLiteral("转繁体"), page);
tradBtn->setObjectName("toTrad");
connect(tradBtn, &QPushButton::clicked, this, [this]{
  input_->setPlainText(QString::fromUtf8(lyriccore::toTraditional(
      input_->toPlainText().toUtf8().toStdString()))); });
auto* semBtn = new QPushButton(QStringLiteral("疑似错字检查"), page);
semBtn->setObjectName("semanticBtn");
connect(semBtn, &QPushButton::clicked, this, [this] {
  runSemanticCheck();
  createSemanticDialog()->exec();
});
auto* garbleBtn = new QPushButton(QStringLiteral("乱码清单明细"), page);
garbleBtn->setObjectName("garbleBtn");
connect(garbleBtn, &QPushButton::clicked, this, [this] {
  showStatus(garbleLines_.isEmpty()
      ? QStringLiteral("最近一次清理没有乱码记录。")
      : garbleLines_.join(QStringLiteral("；")));
});
convRow->addWidget(simpBtn); convRow->addWidget(tradBtn);
convRow->addWidget(semBtn); convRow->addWidget(garbleBtn);
convRow->addStretch(); pl->addLayout(convRow); pl->addStretch();
return page;
}

lyriccore::CleanOptions MainWindow::cleanOptions() const {
lyriccore::CleanOptions o;
if (optNotation_) o.optNotation = optNotation_->isChecked();
if (optChords_) o.optChords = optChords_->isChecked();
if (optEdges_) o.optEdges = optEdges_->isChecked();
if (optSpaces_) o.optSpaces = optSpaces_->isChecked();
if (optPunct_) o.optPunct = optPunct_->isChecked();
if (optStripPinyin_) o.optStripPinyin = optStripPinyin_->isChecked();
return o;
}
bool MainWindow::applyCleanEntry(const QString& which) {
const std::string raw = input_->toPlainText().toUtf8().toStdString();
if (raw.empty()) { setErrorKey(QStringLiteral("qt.emptyLyrics")); return false; }
const auto opt = cleanOptions();
std::string out; QString note;
if (which == QStringLiteral("clean")) {
std::vector<lyriccore::GarbleHit> garble;
out = lyriccore::cleanLyrics(raw, opt, &garble);
garbleLines_.clear();
for (const auto& g : garble)
  garbleLines_ << QStringLiteral("原行：%1｜删掉：%2｜结果：%3")
      .arg(QString::fromUtf8(g.orig), QString::fromUtf8(g.removed),
           QString::fromUtf8(g.result));
note = QString();  // 状态走 key 模板（见下方）
input_->setPlainText(QString::fromUtf8(out));
pages_.clear();
showStatusKey(QStringLiteral("qt.cleanDoneGarble"),
              {QString::number((int)garble.size())});
return true;
} else if (which == QStringLiteral("sheet")) {
auto r = lyriccore::organizeSheetLyrics(raw, opt);
out = r.text;
if (!r.title.empty() && titleEdit_->text().trimmed().isEmpty())
titleEdit_->setText(QString::fromUtf8(r.title));
note = QString::fromUtf8(r.msg.empty() ? "谱面过滤＋分组完成" : r.msg);
} else {
auto r = lyriccore::organizeLyrics(raw, opt);
out = r.text;
note = QString::fromUtf8(r.msg.empty() ? "智能整理结构完成" : r.msg);
}
input_->setPlainText(QString::fromUtf8(out));
pages_.clear();
showStatus(note);  // core 中文动态文案经 translateDynamic 翻译
return true;
}

