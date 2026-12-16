// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include <QLabel>
#include <QCheckBox>
#include <QClipboard>
#include <QCoreApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include "lyriccore/import.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/pptx_export.hpp"
#include "lyriccore/theme.hpp"
#include "lyriccore/txt_export.hpp"

QWidget* MainWindow::buildImportPage(QWidget* stack) {
// 导入页：输入 + 歌名/歌手 + 拼音开关 + 运行（前后端连接主链路）
auto* importPage = new QWidget(stack);
auto* il = new QVBoxLayout(importPage);
titleEdit_ = new QLineEdit(importPage); titleEdit_->setObjectName("titleEdit");
titleEdit_->setPlaceholderText(QStringLiteral("歌名"));
artistEdit_ = new QLineEdit(importPage); artistEdit_->setObjectName("artistEdit");
artistEdit_->setPlaceholderText(QStringLiteral("歌手"));
input_ = new QPlainTextEdit(importPage); input_->setObjectName("lyricInput");
input_->setPlaceholderText(QStringLiteral("粘贴歌词…"));
pinyinCheck_ = new QCheckBox(QStringLiteral("逐字拼音"), importPage);
pinyinCheck_->setObjectName("pinyinCheck"); pinyinCheck_->setProperty("class", "pill"); pinyinCheck_->setChecked(true);
toneCheck_ = new QCheckBox(QStringLiteral("拼音带音调"), importPage);
toneCheck_->setObjectName("toneCheck"); toneCheck_->setProperty("class", "pill"); toneCheck_->setChecked(true); // 带调可选，默认带调
auto* runBtn = new QPushButton(QStringLiteral("清理并分页预览"), importPage);
runBtn->setObjectName("runPipeline");
runBtn->setProperty("class", "primary");
connect(runBtn, &QPushButton::clicked, this, [this] { runPipeline();});
auto* importBtn = new QPushButton(QStringLiteral("导入文件"), importPage);
importBtn->setObjectName("importFile");
connect(importBtn, &QPushButton::clicked, this, [this] {
  const QString path = QFileDialog::getOpenFileName(
      this, uiTr(QStringLiteral("qt.importLyricsFile")), QString(),
      uiTr(QStringLiteral("qt.filterLyrics")));
  if (!path.isEmpty()) importFile(path);
});
auto* exportTxtBtn = new QPushButton(QStringLiteral("导出.txt"), importPage);
exportTxtBtn->setObjectName("exportTxt");
exportTxtBtn->setProperty("class", "primary");
connect(exportTxtBtn, &QPushButton::clicked, this, [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportTxtBtn")), titleEdit_->text() + QStringLiteral(".txt"),
      uiTr(QStringLiteral("qt.filterText")));
  if (!path.isEmpty()) exportTxtTo(path);
});
auto* exportProBtn = new QPushButton(QStringLiteral("导出.pro"), importPage);
exportProBtn->setObjectName("exportPro");
exportProBtn->setProperty("class", "primary");
connect(exportProBtn, &QPushButton::clicked, this, [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportProBtn")), titleEdit_->text() + QStringLiteral(".pro"),
      QStringLiteral("ProPresenter (*.pro)"));
  if (!path.isEmpty()) exportProTo(path);
});
il->addWidget(titleEdit_); il->addWidget(artistEdit_); il->addWidget(input_);
auto* optRow = new QHBoxLayout();
optRow->addWidget(pinyinCheck_); optRow->addWidget(toneCheck_); optRow->addWidget(importBtn);
titleFollowCheck_ = new QCheckBox(QStringLiteral("歌名页跟随整首最长行规则"), importPage);
titleFollowCheck_->setObjectName("titleFollowCheck"); titleFollowCheck_->setProperty("class", "pill"); titleFollowCheck_->setChecked(true);
connect(titleFollowCheck_, &QCheckBox::toggled, this, [this](bool on){ titleFollows_ = on; });
optRow->addWidget(titleFollowCheck_);
auto* exportPptxBtn = new QPushButton(QStringLiteral("导出.pptx"), importPage);
exportPptxBtn->setObjectName("exportPptx");
exportPptxBtn->setProperty("class", "primary");
connect(exportPptxBtn, &QPushButton::clicked, this, [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportPptxBtn")), titleEdit_->text() + QStringLiteral(".pptx"),
      QStringLiteral("PowerPoint (*.pptx)"));
  if (!path.isEmpty()) exportPptxTo(path);
});
optRow->addWidget(runBtn); optRow->addWidget(exportTxtBtn); optRow->addWidget(exportProBtn);
optRow->addWidget(exportPptxBtn);
il->addLayout(optRow);
auto* impRow2 = new QHBoxLayout();
auto* clipBtn = new QPushButton(QStringLiteral("从剪贴板粘贴"), importPage);
clipBtn->setObjectName("fromClipboard");
connect(clipBtn, &QPushButton::clicked, this, [this]{
  input_->setPlainText(QGuiApplication::clipboard()->text()); });
auto* clearBtn = new QPushButton(QStringLiteral("清空"), importPage);
clearBtn->setObjectName("clearInput");
connect(clearBtn, &QPushButton::clicked, this, [this]{
  input_->clear(); pages_.clear(); refreshPreview(); });
auto* searchBtn = new QPushButton(QStringLiteral("全网搜索歌词"), importPage);
searchBtn->setObjectName("webSearch");
connect(searchBtn, &QPushButton::clicked, this, [this]{
  runSearch(titleEdit_->text(), artistEdit_->text()); });
impRow2->addWidget(clipBtn); impRow2->addWidget(clearBtn);
impRow2->addWidget(searchBtn); impRow2->addStretch();
il->addLayout(impRow2);
return importPage;
}

void MainWindow::setInputText(const QString& text) { input_->setPlainText(text);}
void MainWindow::setTitleArtist(const QString& title, const QString& artist) {
titleEdit_->setText(title); artistEdit_->setText(artist);
}

bool MainWindow::runPipeline() {
lastError_.clear();
const std::string raw = input_->toPlainText().toUtf8().toStdString();
const std::string cleaned = lyriccore::cleanText(raw);
if (cleaned.empty()) { setErrorKey(QStringLiteral("qt.emptyLyrics")); return false;}
auto prevTitleFmts = song_.titleCharFormats;
auto prevArtistFmts = song_.artistCharFormats;
const std::string prevTitle = song_.title, prevArtist = song_.artist;
song_ = lyriccore::parsePlainText(cleaned);
song_.title = titleEdit_->text().toUtf8().toStdString();
song_.artist = artistEdit_->text().toUtf8().toStdString();
// 歌名/歌手未改时保留已设逐字格式（改名则格式失效，不错位套用）
if (song_.title == prevTitle) song_.titleCharFormats = prevTitleFmts;
if (song_.artist == prevArtist) song_.artistCharFormats = prevArtistFmts;
if (song_.sections.empty()) { setErrorKey(QStringLiteral("qt.noLyricLines")); return false;}
lyriccore::PaginateOptions po; po.maxCharsPerPage = maxChars_;
po.maxLinesPerPage = maxLines_; po.titlePage = titlePage_;
pages_ = lyriccore::paginate(song_, po);
refreshPreview();
refreshSectionList();
showStatusKey(QStringLiteral("qt.paginateDone"),
              {QString::number(static_cast<int>(pages_.size()))});
emit pipelineFinished(static_cast<int>(pages_.size()));
return true;
}


bool MainWindow::exportTxtTo(const QString& path) {
if (pages_.empty() &&!runPipeline()) return false;
const std::string txt = lyriccore::exportTxt(pages_);
const int wr = mwdetail::writeFileBytes(
    path, txt.data(), static_cast<qint64>(txt.size()));
if (wr == 1) { setErrorKey(QStringLiteral("qt.cannotWrite"), {path}); return false; }
if (wr == 2) { setErrorKey(QStringLiteral("qt.writeFailed"), {path}); return false; }
showStatusKey(QStringLiteral("qt.exported"), {path});
return true;
}

bool MainWindow::exportProTo(const QString& path) {
if (pages_.empty() &&!runPipeline()) return false;
lyriccore::ProOptions opt;
opt.fontName = fontFamily_.toUtf8().toStdString();
opt.fontFamily = opt.fontName;
opt.baseZhSizeAt720 = zhBaseSize_;
opt.decoration = decoration_;
opt.titleFollowsSongRule = titleFollows_;
opt.withEnglish = !englishCheck_ || englishCheck_->isChecked();
opt.color = lyriccore::hexToRgb(textColorHex_.toUtf8().toStdString());
opt.bold = bold_; opt.italic = italic_;
opt.align = static_cast<lyriccore::TextAlign>(align_);
opt.lineHeight = lineHeight_;
if (auto* t = lyriccore::themeById(themeId_.toUtf8().toStdString()))
  lyriccore::applyTheme(*t, opt);
opt.withPinyin = pinyinCheck_->isChecked();
opt.pinyinWithTone = toneCheck_->isChecked();
const auto bytes = lyriccore::exportPro(song_, pages_, opt);
if (bytes.empty()) { setErrorKey(QStringLiteral("qt.proGenFailed")); return false;}
const int wr = mwdetail::writeFileBytes(
    path, bytes.data(), static_cast<qint64>(bytes.size()));
if (wr == 1) { setErrorKey(QStringLiteral("qt.cannotWrite"), {path}); return false; }
if (wr == 2) { setErrorKey(QStringLiteral("qt.writeFailed"), {path}); return false; }
showStatusKey(QStringLiteral("qt.exported"), {path});
return true;
}

bool MainWindow::importFile(const QString& path) {
// OCR 随包优先：makeTesseractEngine(程序目录) 解析 ocr/ 随包引擎，
// 缺失/缺语言包走降级文案（OCR_PACKAGING.md），绝不假装可用。
auto ocr = lyriccore::makeTesseractEngine(
    QCoreApplication::applicationDirPath().toUtf8().toStdString());
auto r = lyriccore::importFile(path.toUtf8().toStdString(), {}, &ocr);
if (!r.ok) { setError(QString::fromUtf8(r.error)); return false; }
input_->setPlainText(QString::fromUtf8(r.text));
if (!r.title.empty()) titleEdit_->setText(QString::fromUtf8(r.title));
else if (titleEdit_->text().trimmed().isEmpty())
  titleEdit_->setText(QFileInfo(path).completeBaseName());
pages_.clear();
if (r.notice.empty()) {
  showStatusKey(QStringLiteral("qt.imported"), {QFileInfo(path).fileName()});
} else {
  // core 提示为中文动态文案，经 translateDynamic 翻译后显示
  showStatusKey(QStringLiteral("qt.importedNotice"),
                {QFileInfo(path).fileName(),
                 dynTr(QString::fromUtf8(r.notice))});
}
return true;
}

bool MainWindow::exportPptxTo(const QString& path) {
if (pages_.empty() &&!runPipeline()) return false;
lyriccore::PptxOptions opt;
opt.fontName = fontFamily_.toUtf8().toStdString();
opt.baseZhSizeAt720 = zhBaseSize_;
opt.decoration = decoration_;
opt.titleFollowsSongRule = titleFollows_;
if (auto* t = lyriccore::themeById(themeId_.toUtf8().toStdString()))
  lyriccore::applyTheme(*t, opt);
opt.withPinyin = pinyinCheck_->isChecked();
opt.pinyinWithTone = toneCheck_->isChecked();
opt.withEnglish = !englishCheck_ || englishCheck_->isChecked();
for (const auto& page : pages_) opt.translations.push_back(page.translations);
const auto bytes = lyriccore::exportPptx(song_, pages_, opt);
if (bytes.empty()) { setErrorKey(QStringLiteral("qt.pptxGenFailed")); return false;}
const int wr = mwdetail::writeFileBytes(
    path, bytes.data(), static_cast<qint64>(bytes.size()));
if (wr == 1) { setErrorKey(QStringLiteral("qt.cannotWrite"), {path}); return false; }
if (wr == 2) { setErrorKey(QStringLiteral("qt.writeFailed"), {path}); return false; }
showStatusKey(QStringLiteral("qt.exported"), {path});
return true;
}

void MainWindow::setTitleFollowsSongRule(bool on) {
  titleFollows_ = on;
  if (titleFollowCheck_) titleFollowCheck_->setChecked(on);
}

void MainWindow::setSearchConfig(lyriccore::SearchClient::Config cfg) {
  searchClient_.setConfig(std::move(cfg));
}
void MainWindow::setSearchTransport(lyriccore::SearchTransport transport) {
  searchClient_.setTransport(std::move(transport));
}
bool MainWindow::runSearch(const QString& title, const QString& artist) {
  lyriccore::SearchQuery q;
  q.title = title.toUtf8().toStdString();
  q.artist = artist.toUtf8().toStdString();
  auto outcome = searchClient_.search(q);
  applySearchOutcome(outcome);
  return outcome.state == lyriccore::SearchState::Completed ||
         !outcome.candidates.empty();
}
void MainWindow::applySearchOutcome(const lyriccore::SearchOutcome& outcome) {
  // 受限提示接线：候选<3 且确有引擎受限才提示（core 判定 restrictedHint）
  if (outcome.restrictedHint) {
    searchHintSrc_ = StatusSource{QStringLiteral("qt.searchRestricted"), {}, QString()};
  } else if (!outcome.candidates.empty()) {
    searchHintSrc_ = StatusSource{QStringLiteral("qt.searchDone"),
        {QString::number((int)outcome.candidates.size())}, QString()};
  } else if (!outcome.error.empty()) {
    // core 错误为中文动态文案：先 translateDynamic，再套模板
    searchHintSrc_ = StatusSource{QStringLiteral("qt.searchError"),
        {dynTr(QString::fromUtf8(outcome.error))}, QString()};
  } else {
    searchHintSrc_ = StatusSource{QStringLiteral("qt.searchNone"), {}, QString()};
  }
  searchHint_ = renderSource(searchHintSrc_);
  lastStatusSrc_ = searchHintSrc_;
  status_->setText(searchHint_);
  emit statusMessage(searchHint_);
}

QString MainWindow::ocrStatusText() const {
  auto ocr = lyriccore::makeTesseractEngine(
      QCoreApplication::applicationDirPath().toUtf8().toStdString());
  return ocr.available() ? uiTr(QStringLiteral("qt.ocrAvailable"))
      : dynTr(QString::fromUtf8(lyriccore::ocrUnavailableNotice()));
}
QString MainWindow::searchStatusText() const {
  if (!searchHint_.isEmpty()) return searchHint_;
  return uiTr(QStringLiteral("qt.searchIdle"));
}

