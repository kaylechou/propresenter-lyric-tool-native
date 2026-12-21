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
#include <QFrame>
#include <QGroupBox>
#include <QLabel>
#include <QScrollArea>
#include "lyriccore/library_ops.hpp"

QWidget* MainWindow::buildProofPage(QWidget* stack) {
// 校对页（批2-B 对齐网页版）：歌曲信息 + 歌词编辑区（与导入页同一
// 文本双向同步，校对时看得见歌词）+ 清理结构分组（清理开关/整理
// 入口/简繁与检查三组带标签）。既有控件 objectName/连接不变；
// 新增镜像编辑框/分组/标签 objectName 见汇报待注册清单。整页套
// 滚动区，小窗口不压缩截断，歌词区吸收剩余高度（无大片空白）。
auto* scroll = new QScrollArea(stack);
scroll->setObjectName("proofScroll");
scroll->setWidgetResizable(true);
scroll->setFrameShape(QFrame::NoFrame);
auto* page = new QWidget(scroll);
page->setObjectName("proofPage");
auto* pl = new QVBoxLayout(page);
pl->setContentsMargins(10, 8, 10, 8);
pl->setSpacing(8);

// ---- 歌曲信息（与导入页歌名/歌手双向同步）----
auto* songGroup = new QGroupBox(QStringLiteral("歌曲信息"), page);
songGroup->setObjectName("proofSongGroup");
auto* songRow = new QHBoxLayout(songGroup);
songRow->setSpacing(8);
auto* proofTitle = new QLineEdit(page);
proofTitle->setObjectName("proofTitleEdit");
proofTitle->setPlaceholderText(QStringLiteral("歌名"));
auto* proofArtist = new QLineEdit(page);
proofArtist->setObjectName("proofArtistEdit");
proofArtist->setPlaceholderText(QStringLiteral("歌手"));
auto* titleLabel = new QLabel(QStringLiteral("歌名"), page);
titleLabel->setObjectName("proofTitleLabel");
titleLabel->setBuddy(proofTitle);
auto* artistLabel = new QLabel(QStringLiteral("歌手"), page);
artistLabel->setObjectName("proofArtistLabel");
artistLabel->setBuddy(proofArtist);
songRow->addWidget(titleLabel); songRow->addWidget(proofTitle, 2);
songRow->addWidget(artistLabel); songRow->addWidget(proofArtist, 1);
pl->addWidget(songGroup);
// 镜像同步：任一侧改动写回另一侧；同步中标记防回环。导入页控件
// 在本页构建前已建（ctor 顺序），此处直接接线。
auto mirrorLine = [this](QLineEdit* mine, QLineEdit* other) {
  if (!mine || !other) return;
  mine->setText(other->text());
  connect(mine, &QLineEdit::textChanged, this,
          [mine, other](const QString& t) {
            if (mine->property("tqMirrorSync").toBool()) return;
            if (other->text() != t) {
              other->setProperty("tqMirrorSync", true);
              other->setText(t);
              other->setProperty("tqMirrorSync", false);
            }
          });
  connect(other, &QLineEdit::textChanged, this,
          [mine, other](const QString& t) {
            if (other->property("tqMirrorSync").toBool()) return;
            if (mine->text() != t) {
              mine->setProperty("tqMirrorSync", true);
              mine->setText(t);
              mine->setProperty("tqMirrorSync", false);
            }
          });
};
mirrorLine(proofTitle, titleEdit_);
mirrorLine(proofArtist, artistEdit_);

// ---- 歌词校对（与导入页 lyricInput 同一文本双向同步）----
auto* lyricGroup = new QGroupBox(QStringLiteral("歌词校对"), page);
lyricGroup->setObjectName("proofLyricGroup");
auto* lyricLayout = new QVBoxLayout(lyricGroup);
lyricLayout->setSpacing(8);
auto* lyricHint = new QLabel(
    QStringLiteral("对照原谱校对：一行一句，空行分段，段落名单独一行。"
                   "这里与导入页是同一份歌词，改哪边都同步；清理/整理"
                   "后结果直接显示在这里。"),
    page);
lyricHint->setObjectName("proofLyricHint");
lyricHint->setWordWrap(true);
lyricLayout->addWidget(lyricHint);
auto* proofInput = new QPlainTextEdit(page);
proofInput->setObjectName("proofLyricInput");
proofInput->setPlaceholderText(
    QStringLiteral("歌词会显示在这里，可直接修改…"));
proofInput->setMinimumHeight(180);
proofInput->setSizePolicy(QSizePolicy::Expanding,
                          QSizePolicy::Ignored);  // 高度走 stretch
lyricLayout->addWidget(proofInput, 1);
auto* stats = new QLabel(page);
stats->setObjectName("proofLyricStats");
lyricLayout->addWidget(stats);
pl->addWidget(lyricGroup, 1);
auto refreshStats = [this, stats](const QString& t) {
  const QString trimmed = t.trimmed();
  const int lines = trimmed.isEmpty()
                        ? 0
                        : (int)trimmed.split(QLatin1Char('\n')).size();
  stats->setText(uiTr(QStringLiteral("qt.proofLyricStats"))
                     .arg(lines)
                     .arg((int)t.size()));
};
if (input_) {
  proofInput->setPlainText(input_->toPlainText());
  refreshStats(proofInput->toPlainText());
  // 校对侧编辑写回导入页同一文本（脏标记/自动保存接线在 input_
  // 上，照常触发）；导入侧变化（粘贴/搜索填入/清理结果）同步过来。
  connect(proofInput, &QPlainTextEdit::textChanged, this,
          [this, proofInput, refreshStats] {
            const QString t = proofInput->toPlainText();
            refreshStats(t);
            if (proofInput->property("tqMirrorSync").toBool()) return;
            if (input_ && input_->toPlainText() != t) {
              input_->setProperty("tqMirrorSync", true);
              input_->setPlainText(t);
              input_->setProperty("tqMirrorSync", false);
            }
          });
  connect(input_, &QPlainTextEdit::textChanged, this,
          [this, proofInput, refreshStats] {
            if (input_->property("tqMirrorSync").toBool()) return;
            const QString t = input_->toPlainText();
            if (proofInput->toPlainText() != t) {
              // 保留校对侧光标位置（钳到新文本长度内）
              QTextCursor cur = proofInput->textCursor();
              const int pos = cur.position();
              proofInput->setProperty("tqMirrorSync", true);
              proofInput->setPlainText(t);
              proofInput->setProperty("tqMirrorSync", false);
              cur.setPosition(qMin(pos, (int)t.size()));
              proofInput->setTextCursor(cur);
              refreshStats(t);
            }
          });
}

// ---- 清理结构（开关/入口/简繁检查三组，组组有标签）----
auto* cleanGroup = new QGroupBox(QStringLiteral("清理结构"), page);
cleanGroup->setObjectName("proofCleanGroup");
auto* cleanLayout = new QVBoxLayout(cleanGroup);
cleanLayout->setSpacing(8);
auto* optLabel = new QLabel(QStringLiteral("清理开关"), page);
optLabel->setObjectName("proofOptLabel");
cleanLayout->addWidget(optLabel);
// 两行横排（不用网格：❓包装在网格单元格里会被居中，横排靠左收紧）
auto* optRow1 = new QHBoxLayout(); optRow1->setSpacing(8);
auto* optRow2 = new QHBoxLayout(); optRow2->setSpacing(8);
int optIdx = 0;
auto mkOpt = [&](const char* name, const QString& label, bool on) {
  auto* cb = new QCheckBox(label, page); cb->setObjectName(name); cb->setChecked(on);
  cb->setProperty("class", "pill");
  (optIdx < 3 ? optRow1 : optRow2)->addWidget(cb);
  ++optIdx; return cb;
};
optNotation_ = mkOpt("optNotation", QStringLiteral("删简谱数字行"), true);
optChords_ = mkOpt("optChords", QStringLiteral("删和弦行与谱头信息"), true);
optEdges_ = mkOpt("optEdges", QStringLiteral("去行首尾数字符号"), false);
optSpaces_ = mkOpt("optSpaces", QStringLiteral("只去汉字间空格"), true);
optPunct_ = mkOpt("optPunct", QStringLiteral("去除标点符号"), true);
optStripPinyin_ = mkOpt("optStripPinyin", QStringLiteral("去括号拼音"), true);
// 开关改动置脏：改开关后不点清理直接导出，保鲜重跑按新开关分页，
// 不导出旧开关的分页（A路审计 A53；脏标记与 040/import 同一口径）。
for (QCheckBox* cb : {optNotation_, optChords_, optEdges_, optSpaces_,
                      optPunct_, optStripPinyin_})
  connect(cb, &QCheckBox::toggled, this,
          [this](bool) { setProperty("tqInputDirty040", true); });
optRow1->addStretch(); optRow2->addStretch();
cleanLayout->addLayout(optRow1);
cleanLayout->addLayout(optRow2);
auto* entryLabel = new QLabel(QStringLiteral("整理入口"), page);
entryLabel->setObjectName("proofEntryLabel");
cleanLayout->addWidget(entryLabel);
auto* row = new QHBoxLayout();
row->setSpacing(8);
auto mkBtn = [&](const char* name, const QString& label, const QString& which) {
  auto* b = new QPushButton(label, page); b->setObjectName(name);
  connect(b, &QPushButton::clicked, this, [this, which] { applyCleanEntry(which); });
  row->addWidget(b);
  return b;
};
mkBtn("sheetBtn", QStringLiteral("谱面过滤＋分组"), QStringLiteral("sheet"));
mkBtn("organizeBtn", QStringLiteral("智能整理结构"), QStringLiteral("organize"));
auto* cleanBtn = mkBtn("cleanBtn", QStringLiteral("智能清理"), QStringLiteral("clean"));
cleanBtn->setProperty("class", "primary");
row->addStretch();
cleanLayout->addLayout(row);
auto* convLabel = new QLabel(QStringLiteral("简繁与检查"), page);
convLabel->setObjectName("proofConvLabel");
cleanLayout->addWidget(convLabel);
auto* convRow = new QHBoxLayout();
convRow->setSpacing(8);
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
convRow->addStretch();
cleanLayout->addLayout(convRow);
pl->addWidget(cleanGroup);
// 同导入页：按钮/胶囊水平 Fixed，防❓包装把整行拉散；切语言
// 文案变长按 sizeHint 自动重算，不截断。
for (auto* b : page->findChildren<QAbstractButton*>())
  b->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
scroll->setWidget(page);
return scroll;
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
// 粘贴字幕点智能清理：去时间轴并整理段落，同管线口径（A路审计）
out = lyriccore::looksLikeSubtitles(raw)
    ? lyriccore::organizeLyrics(raw, opt).text
    : lyriccore::cleanLyrics(raw, opt, &garble);
garbleLines_.clear();
for (const auto& g : garble)
  garbleLines_ << QStringLiteral("原行：%1｜删掉：%2｜结果：%3")
      .arg(QString::fromUtf8(g.orig), QString::fromUtf8(g.removed),
           QString::fromUtf8(g.result));
note = QString();  // 状态走 key 模板（见下方）
input_->setPlainText(QString::fromUtf8(out));
song_ = lyriccore::Song{}; pages_.clear();
refreshPreview(); refreshSectionList(); refreshSplitPreview();
refreshControlStates();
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
song_ = lyriccore::Song{}; pages_.clear();
refreshPreview(); refreshSectionList(); refreshSplitPreview();
refreshControlStates();
showStatus(note);  // core 中文动态文案经 translateDynamic 翻译
return true;
}

