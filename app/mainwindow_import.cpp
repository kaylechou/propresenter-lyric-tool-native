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
#include <QListWidget>
#include <QImage>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QDir>
#include <QTextEdit>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QUrl>
#include "search_client.hpp"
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
auto* titleRow = new QHBoxLayout();
titleRow->addWidget(titleEdit_, 2); titleRow->addWidget(artistEdit_, 1);
il->addLayout(titleRow); il->addWidget(input_, 1);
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
impRow2->addWidget(searchBtn);
// 停止/暂停/继续接 core 状态机（阶段边界生效，不打断在途请求）
searchPauseBtn_ = new QPushButton(QStringLiteral("暂停"), importPage);
searchPauseBtn_->setObjectName("searchPause");
connect(searchPauseBtn_, &QPushButton::clicked, this, [this] {
  if (searchClient_.state() == lyriccore::SearchState::Paused) resumeSearch();
  else requestSearchPause();
});
searchStopBtn_ = new QPushButton(QStringLiteral("停止"), importPage);
searchStopBtn_->setObjectName("searchStop");
connect(searchStopBtn_, &QPushButton::clicked, this,
        [this] { requestSearchStop(); });
impRow2->addWidget(searchPauseBtn_); impRow2->addWidget(searchStopBtn_);
impRow2->addStretch();
il->addLayout(impRow2);
// 搜索结果列表（来源/标题/片段）+ 共识高亮推荐（只推荐，点选才填入）
auto* searchResultsTitle = new QLabel(
    QStringLiteral("搜索结果（来源 · 标题 · 片段；双击有正文的候选填入）"),
    importPage);
searchResultsTitle->setObjectName("searchResultsTitle");
il->addWidget(searchResultsTitle);
searchResults_ = new QListWidget(importPage);
searchResults_->setObjectName("searchResults");
searchResults_->setMaximumHeight(150);
connect(searchResults_, &QListWidget::itemDoubleClicked, this,
        [this](QListWidgetItem* item) {
          if (item) applySearchCandidate(searchResults_->row(item));
        });
il->addWidget(searchResults_);
searchRecommendTitle_ = new QLabel(importPage);
searchRecommendTitle_->setObjectName("searchRecommendTitle");
searchRecommendTitle_->setWordWrap(true);
il->addWidget(searchRecommendTitle_);
searchRecommend_ = new QTextEdit(importPage);
searchRecommend_->setObjectName("searchRecommend");
searchRecommend_->setReadOnly(true);
searchRecommend_->setMaximumHeight(150);
il->addWidget(searchRecommend_);
auto* searchApplyRow = new QHBoxLayout();
searchApplyBtn_ = new QPushButton(QStringLiteral("填入所选候选"), importPage);
searchApplyBtn_->setObjectName("searchApplyCandidate");
connect(searchApplyBtn_, &QPushButton::clicked, this, [this] {
  applySearchCandidate(searchResults_ ? searchResults_->currentRow() : -1);
});
searchApplyRecBtn_ = new QPushButton(QStringLiteral("填入推荐文本"), importPage);
searchApplyRecBtn_->setObjectName("searchApplyRecommend");
connect(searchApplyRecBtn_, &QPushButton::clicked, this,
        [this] { applySearchRecommendation(); });
searchApplyRow->addWidget(searchApplyBtn_);
searchApplyRow->addWidget(searchApplyRecBtn_);
searchLoginBtn_ = new QPushButton(QStringLiteral("登录后抓取"), importPage);
searchLoginBtn_->setObjectName("searchLoginFetch");
searchLoginBtn_->setEnabled(false);  // 穷尽技术手段后才启用
connect(searchLoginBtn_, &QPushButton::clicked, this, [this] {
  if (pendingLoginIdx_ >= 0) createLoginFetchDialog(pendingLoginIdx_)->exec();
});
searchApplyRow->addWidget(searchLoginBtn_);
searchApplyRow->addStretch();
il->addLayout(searchApplyRow);
// 真实 transport 默认接线：直连四引擎优先，备用线路默认 Enzonic
// 搜索网页应用 jksearch-hono、中央库默认现有 Worker，均可经
// 环境变量/QSettings 改（填 off 关闭）。
searchNet_ = new SearchNetClient(this);
{
  SearchNetClient::Config cfg;
  cfg.fallbackBaseUrl =
      SearchNetClient::fallbackBaseFromEnvOrSettings(settingsDir_);
  cfg.centralBaseUrl =
      SearchNetClient::centralBaseFromEnvOrSettings(settingsDir_);
  cfg.musixmatchKey =
      SearchNetClient::musixmatchKeyFromEnvOrSettings(settingsDir_);
  searchNet_->setConfig(cfg);
}
searchClient_.setConfig(SearchNetClient::defaultSearchConfig(
    searchNet_->config().fallbackBaseUrl));
searchClient_.setTransport(searchNet_->transport());
refreshSearchUi();
return importPage;
}

void MainWindow::setInputText(const QString& text) { input_->setPlainText(text);}
void MainWindow::setTitleArtist(const QString& title, const QString& artist) {
titleEdit_->setText(title); artistEdit_->setText(artist);
}

bool MainWindow::runPipeline() {
lastError_.clear();
const std::string raw = input_->toPlainText().toUtf8().toStdString();
// 清理并分页经校对六开关（智能清理入口），乱码清单留明细
std::vector<lyriccore::GarbleHit> garble;
const std::string cleaned = lyriccore::cleanLyrics(raw, cleanOptions(), &garble);
garbleLines_.clear();
for (const auto& g : garble)
  garbleLines_ << QStringLiteral("原行：%1｜删掉：%2｜结果：%3")
      .arg(QString::fromUtf8(g.orig), QString::fromUtf8(g.removed),
           QString::fromUtf8(g.result));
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
po.pageBy = adv_.pageBy; po.mode = adv_.mode; po.labelAsTag = adv_.labelAsTag;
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
recordRecentFile(path);
recordRecentFile(path);
showStatusKey(QStringLiteral("qt.exported"), {path});
return true;
}

bool MainWindow::exportProTo(const QString& path) {
if (pages_.empty() &&!runPipeline()) return false;
lyriccore::ProOptions opt;
opt.setCanvas(canvas_);  // 画布随所选输出屏幕，字号按高缩放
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
if (auto* t = resolveTheme(themeId_))
  lyriccore::applyTheme(*t, opt);
if (fontPageTouched_) {  // 字体页改动优先于主题（选主题不再覆盖）
  opt.fontName = fontFamily_.toUtf8().toStdString();
  opt.fontFamily = opt.fontName;
  opt.color = lyriccore::hexToRgb(textColorHex_.toUtf8().toStdString());
  opt.bold = bold_; opt.italic = italic_;
  opt.align = static_cast<lyriccore::TextAlign>(align_);
  opt.lineHeight = lineHeight_;
}
applyAdvToProOptions(opt);
opt.withPinyin = pinyinCheck_->isChecked();
opt.pinyinWithTone = toneCheck_->isChecked();
const auto bytes = lyriccore::exportPro(song_, pages_, opt);
if (bytes.empty()) { setErrorKey(QStringLiteral("qt.proGenFailed")); return false;}
const int wr = mwdetail::writeFileBytes(
    path, bytes.data(), static_cast<qint64>(bytes.size()));
if (wr == 1) { setErrorKey(QStringLiteral("qt.cannotWrite"), {path}); return false; }
if (wr == 2) { setErrorKey(QStringLiteral("qt.writeFailed"), {path}); return false; }
recordRecentFile(path);
showStatusKey(QStringLiteral("qt.exported"), {path});
return true;
}

bool MainWindow::importFile(const QString& path) {
  const QString lowerExt = QFileInfo(path).suffix().toLower();
  if (lowerExt == QStringLiteral("pro")) return importProFile(path);
  if (lowerExt == QStringLiteral("protheme"))
    return importProThemeFile(path);
  // OCR 多引擎：默认快速 tesseract；帮助→OCR 引擎设置可选
  // Paddle/云端，找不到/未配置时 core 自动降级快速识别并在
  // notice 说明（makeOcrEngine 的 FallbackOcrEngine）。
  auto ocrEngine = lyriccore::makeOcrEngine(
      QCoreApplication::applicationDirPath().toUtf8().toStdString(),
      loadOcrEngineConfig());
  lyriccore::OcrEngine& ocr = *ocrEngine;
  QString effectivePath = path;
  QTemporaryDir tmpDir;
  const QString ext = QFileInfo(path).suffix().toLower();
  // Mac 随包 tesseract 未编 giflib：gif 先经 QImage 转码 png 再 OCR
  // （全平台统一，Win 亦无害）。
  if (ext == QStringLiteral("gif")) {
    QImage img(path);
    if (!img.isNull() && tmpDir.isValid()) {
      const QString png = tmpDir.path() + QStringLiteral("/page.png");
      if (img.save(png, "PNG")) effectivePath = png;
    }
  }
  lyriccore::ImportOptions importOpt;
  importOpt.clean = cleanOptions();  // 文件导入读校对六开关
  auto r = lyriccore::importFile(effectivePath.toUtf8().toStdString(),
                                 importOpt, &ocr);
  // 扫描型 PDF 自动转 OCR：无文本层时用随包优先的 pdftoppm 渲染
  // 页图逐页识别；加密 PDF 不转。渲染工具/OCR 引擎/渲染失败三类
  // 原因分别报错，不假装已识别。
  if (!r.ok && ext == QStringLiteral("pdf")) {
    QFile pf(path);
    if (pf.open(QIODevice::ReadOnly)) {
      const QByteArray bytes = pf.readAll();
      auto pdf = lyriccore::extractPdfText(
          std::vector<uint8_t>(bytes.begin(), bytes.end()));
      if (lyriccore::pdfShouldFallbackToOcr(pdf)) {
        const auto renderer = lyriccore::resolvePdfRenderer(
            QCoreApplication::applicationDirPath()
                .toUtf8()
                .toStdString());
        if (!renderer.usable) {
          r.error = renderer.notice;
        } else if (!ocr.available()) {
          r.error = "这是扫描型 PDF（无文本层），渲染工具可用但 OCR "
                    "引擎不可用：" +
                    ocr.unavailableReason();
        } else if (!tmpDir.isValid()) {
          r.error = "扫描型 PDF 渲染临时目录创建失败，请重试或把页面"
                    "导出为图片后导入。";
        } else {
          QStringList args;
          for (const std::string& a : lyriccore::pdfRendererArgs(
                   path.toUtf8().toStdString(),
                   (tmpDir.path() + QStringLiteral("/page"))
                       .toUtf8()
                       .toStdString(),
                   200))
            args << QString::fromUtf8(a);
          QProcess proc;
          proc.start(QString::fromUtf8(renderer.exePath), args);
          if (!proc.waitForFinished(120000) || proc.exitCode() != 0) {
            r.error = "扫描型 PDF 渲染失败（pdftoppm 退出码 " +
                      std::to_string(proc.exitCode()) +
                      "），请把页面导出为图片后导入。";
          } else {
            QStringList pages = QDir(tmpDir.path())
                                    .entryList({QStringLiteral("page*.png")},
                                               QDir::Files, QDir::Name);
            QStringList texts;
            QString pageNotice;
            for (const QString& pg : pages) {
              auto page = lyriccore::importImageFile(
                  (tmpDir.path() + QLatin1Char('/') + pg)
                      .toUtf8()
                      .toStdString(),
                  &ocr, importOpt);
              if (page.ok) {
                texts << QString::fromUtf8(page.text);
                if (pageNotice.isEmpty() && !page.notice.empty())
                  pageNotice = QString::fromUtf8(page.notice);
              }
            }
            if (!texts.isEmpty()) {
              r.ok = true;
              r.source = lyriccore::ImportSource::Pdf;
              r.text = texts.join(QStringLiteral("\n\n"))
                           .toUtf8()
                           .toStdString();
              r.notice = "扫描型 PDF 已自动转 OCR 识别，请人工校对。";
              if (!pageNotice.isEmpty())
                r.notice += " " + pageNotice.toUtf8().toStdString();
              r.error.clear();
            } else {
              r.error = "扫描型 PDF 已渲染但没识别出文字。换更清晰的"
                        "谱面，或在第 2 步粘贴歌词。";
            }
          }
        }
      }
    }
  }
  if (!r.ok) { setError(QString::fromUtf8(r.error)); return false; }
  input_->setPlainText(QString::fromUtf8(r.text));
  if (!r.title.empty()) titleEdit_->setText(QString::fromUtf8(r.title));
  else if (titleEdit_->text().trimmed().isEmpty())
    titleEdit_->setText(QFileInfo(path).completeBaseName());
  pages_.clear();
  recordRecentFile(path);
  if (r.notice.empty()) {
    showStatusKey(QStringLiteral("qt.imported"), {QFileInfo(path).fileName()});
  } else {
    showStatusKey(QStringLiteral("qt.importedNotice"),
                  {QFileInfo(path).fileName(),
                   dynTr(QString::fromUtf8(r.notice))});
  }
  return true;
}

bool MainWindow::exportPptxTo(const QString& path) {
if (pages_.empty() &&!runPipeline()) return false;
lyriccore::PptxOptions opt;
opt.setCanvas(canvas_);  // 幻灯片比例随所选画布
opt.fontName = fontFamily_.toUtf8().toStdString();
opt.baseZhSizeAt720 = zhBaseSize_;
opt.decoration = decoration_;
opt.titleFollowsSongRule = titleFollows_;
if (auto* t = resolveTheme(themeId_))
  lyriccore::applyTheme(*t, opt);
if (fontPageTouched_) {
  opt.fontName = fontFamily_.toUtf8().toStdString();
  opt.color = lyriccore::hexToRgb(textColorHex_.toUtf8().toStdString());
  opt.bold = bold_; opt.italic = italic_;
  opt.align = static_cast<lyriccore::TextAlign>(align_);
  opt.lineHeight = lineHeight_;
}
applyAdvToPptxOptions(opt);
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
recordRecentFile(path);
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
  if (searchRunning_) return false;  // 嵌套事件循环防重入
  lyriccore::SearchQuery q;
  q.title = title.toUtf8().toStdString();
  q.artist = artist.toUtf8().toStdString();
  searchRunning_ = true;
  refreshSearchUi();
  auto outcome = searchClient_.search(q);
  // 0.3.0 多来源：LRCLIB/Musixmatch/中央库有正文候选入共识池，
  // 与网页候选一起比对（只推荐不覆盖）。测试默认关，注入假基址后开。
  // 共识增量：网页候选先入会话，多来源候选增量入池（去重后重算）。
  consensusSession_.reset();
  consensusSession_.addCandidates(outcome.candidates);
  if (extraSourcesEnabled_ && searchNet_ &&
      outcome.state != lyriccore::SearchState::Paused &&
      outcome.state != lyriccore::SearchState::Stopped) {
    auto extra = searchNet_->fetchExtraSources(q);
    if (!extra.empty()) {
      auto delta = consensusSession_.addCandidates(extra);
      outcome.candidates = consensusSession_.candidates();
      outcome.comparison = delta.comparison;
      outcome.restrictedHint = lyriccore::shouldShowSearchRestrictedHint(
          outcome.candidates.size(), outcome.anyEngineRestricted);
    }
  }
  searchRunning_ = false;
  applySearchOutcome(outcome);
  return outcome.state == lyriccore::SearchState::Completed ||
         !outcome.candidates.empty();
}
bool MainWindow::requestSearchPause() {
  const bool ok = searchClient_.requestPause();
  refreshSearchUi();
  return ok;
}
bool MainWindow::requestSearchStop() {
  const bool ok = searchClient_.requestStop();
  refreshSearchUi();
  return ok;
}
bool MainWindow::resumeSearch() {
  if (searchRunning_) return false;
  if (searchClient_.state() != lyriccore::SearchState::Paused) return false;
  searchRunning_ = true;
  refreshSearchUi();
  auto outcome = searchClient_.resume();
  searchRunning_ = false;
  applySearchOutcome(outcome);
  return outcome.state == lyriccore::SearchState::Completed ||
         !outcome.candidates.empty();
}
QString MainWindow::searchRecommendText() const {
  if (lastSearchOutcome_.comparison)
    return QString::fromUtf8(lastSearchOutcome_.comparison->recommendedText);
  return QString();
}
void MainWindow::setSearchNetConfig(const QString& fallbackBase,
                                    const QString& lrclibBase,
                                    const QString& centralBase,
                                    const QString& musixmatchKey,
                                    const QString& musixmatchBase) {
  if (!searchNet_) return;
  auto cfg = searchNet_->config();
  cfg.fallbackBaseUrl = fallbackBase;
  if (!lrclibBase.isEmpty()) cfg.lrclibBaseUrl = lrclibBase;
  cfg.centralBaseUrl = centralBase;
  cfg.musixmatchKey = musixmatchKey;
  if (!musixmatchBase.isEmpty()) cfg.musixmatchBaseUrl = musixmatchBase;
  searchNet_->setConfig(cfg);
  searchClient_.setConfig(
      SearchNetClient::defaultSearchConfig(fallbackBase));
  searchClient_.setTransport(searchNet_->transport());
}
bool MainWindow::fetchSearchCandidateBody(int idx) {
  if (idx < 0 || idx >= (int)lastSearchOutcome_.candidates.size() ||
      !searchNet_)
    return false;
  auto& c = lastSearchOutcome_.candidates[(size_t)idx];
  if (!c.text.empty()) return true;
  showStatus(QStringLiteral("正在抓取这个网页的歌词正文…"));
  auto r = searchNet_->fetchCandidateBody(c);
  if (!r.ok) {
    searchBodyError_ = r.error;
    if (r.needsLogin) {
      pendingLoginIdx_ = idx;
      pendingLoginUrl_ = r.loginUrl;
      pendingLoginName_ = r.loginName;
    }
    showStatus(r.error);
    refreshSearchUi();
    return false;
  }
  c.text = r.text.toUtf8().toStdString();
  c.needsFetch = false;
  searchBodyError_.clear();
  if (pendingLoginIdx_ == idx) pendingLoginIdx_ = -1;
  // 正文到达增量重算共识（抓取->入池->推荐更新）
  if (consensusSession_.candidates().size() ==
      lastSearchOutcome_.candidates.size()) {
    auto delta = consensusSession_.replaceText(
        (size_t)idx, c.text);
    lastSearchOutcome_.comparison = delta.comparison;
  } else {
    consensusSession_.reset();
    lastSearchOutcome_.comparison =
        consensusSession_.addCandidates(lastSearchOutcome_.candidates)
            .comparison;
  }
  refreshSearchUi();
  return true;
}
bool MainWindow::applySearchCandidate(int idx) {
  // 只推荐不覆盖：用户点选才填入；无正文候选先抓正文，抓不到
  // 如实提示（受限/需登录/全部线路失败），不拿片段冒充歌词。
  if (idx < 0 || idx >= (int)lastSearchOutcome_.candidates.size())
    return false;
  if (lastSearchOutcome_.candidates[(size_t)idx].text.empty() &&
      !fetchSearchCandidateBody(idx))
    return false;
  const auto& c = lastSearchOutcome_.candidates[(size_t)idx];
  input_->setPlainText(QString::fromUtf8(c.text));
  showStatusKey(QStringLiteral("qt.searchApplied"));
  return true;
}
bool MainWindow::applySearchRecommendation() {
  const QString text = searchRecommendText();
  if (text.trimmed().isEmpty()) {
    showStatusKey(QStringLiteral("qt.searchRecommendNone"));
    return false;
  }
  input_->setPlainText(text);
  showStatusKey(QStringLiteral("qt.searchApplied"));
  return true;
}
void MainWindow::refreshSearchUi() {
  if (!searchResults_) return;  // 构建期/retranslate 早期控件未齐
  const auto state = searchClient_.state();
  const bool paused = state == lyriccore::SearchState::Paused;
  if (searchPauseBtn_) {
    searchPauseBtn_->setText(uiTr(paused ? QStringLiteral("wmSearchResume")
                                         : QStringLiteral("wmSearchPause")));
    searchPauseBtn_->setEnabled(searchRunning_ || paused);
  }
  if (searchStopBtn_)
    searchStopBtn_->setEnabled(searchRunning_ || paused);
  // 结果列表：来源 · 标题 / 片段（推荐候选加 ★ 标记）
  searchResults_->clear();
  const int recIdx = lastSearchOutcome_.comparison
                         ? lastSearchOutcome_.comparison->recommendedIndex
                         : -1;
  for (int i = 0; i < (int)lastSearchOutcome_.candidates.size(); ++i) {
    const auto& c = lastSearchOutcome_.candidates[(size_t)i];
    QString line = (i == recIdx ? QStringLiteral("★ ") : QString()) +
                   QString::fromUtf8(c.source) + QStringLiteral(" · ") +
                   QString::fromUtf8(c.title);
    if (!c.snippet.empty())
      line += QStringLiteral("\n") + QString::fromUtf8(c.snippet);
    auto* item = new QListWidgetItem(line, searchResults_);
    item->setToolTip(QString::fromUtf8(c.url));
  }
  // 共识高亮推荐：标题走 core csRec* 文案；逐行高亮待核对行
  // （lineMarks consensus=false），只呈现不填入。
  if (searchRecommendTitle_ && searchRecommend_) {
    const auto& cmp = lastSearchOutcome_.comparison;
    if (cmp && !cmp->recommendedText.empty()) {
      QString title;
      if (cmp->singleSource) {
        title = uiTr(QStringLiteral("csRecSingle"));
      } else {
        title = uiTr(QStringLiteral("csRecTitle"));
        title.replace(QStringLiteral("{n}"),
                      QString::number(cmp->independentSources));
        title.replace(QStringLiteral("{m}"),
                      QString::number((int)cmp->totalCandidates));
      }
      if (!cmp->crossLanguagePairs.empty())
        title += QStringLiteral(" · 跨语言疑似同一首 %1 对（只关联不合并）")
                     .arg((int)cmp->crossLanguagePairs.size());
      searchRecommendTitle_->setText(title);
      QString html;
      if (!cmp->lineMarks.empty()) {
        for (const auto& mark : cmp->lineMarks) {
          const QString esc =
              QString::fromUtf8(mark.text).toHtmlEscaped();
          html += mark.consensus
                      ? esc + QStringLiteral("<br>")
                      : QStringLiteral(
                            "<span style=\"background:#ffe58a;color:#333\">") +
                            esc + QStringLiteral("</span><br>");
        }
      } else {
        html = QString::fromUtf8(cmp->recommendedText)
                   .toHtmlEscaped()
                   .replace(QLatin1Char('\n'), QStringLiteral("<br>"));
      }
      searchRecommend_->setHtml(html);
    } else {
      searchRecommendTitle_->setText(
          uiTr(QStringLiteral("qt.searchRecommendNone")));
      searchRecommend_->clear();
    }
  }
  if (searchApplyBtn_)
    searchApplyBtn_->setEnabled(!lastSearchOutcome_.candidates.empty());
  if (searchApplyRecBtn_)
    searchApplyRecBtn_->setEnabled(!searchRecommendText().trimmed().isEmpty());
  if (searchLoginBtn_)
    searchLoginBtn_->setEnabled(pendingLoginIdx_ >= 0);
}
void MainWindow::applySearchOutcome(const lyriccore::SearchOutcome& outcome) {
  lastSearchOutcome_ = outcome;
  // 受限提示接线：候选<3 且确有引擎受限才提示（core 判定 restrictedHint）
  if (outcome.state == lyriccore::SearchState::Paused) {
    searchHintSrc_ = StatusSource{QStringLiteral("wmSearchPaused"), {}, QString()};
  } else if (outcome.state == lyriccore::SearchState::Stopped) {
    searchHintSrc_ = StatusSource{QStringLiteral("wmSearchStopped"), {}, QString()};
  } else if (outcome.restrictedHint) {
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
  if (status_) status_->setText(searchHint_);
  emit statusMessage(searchHint_);
  refreshSearchUi();
}

QString MainWindow::ocrStatusText() const {
  auto ocr = lyriccore::makeTesseractEngine(
      QCoreApplication::applicationDirPath().toUtf8().toStdString());
  const QString base = ocr.available()
                           ? uiTr(QStringLiteral("qt.ocrAvailable"))
                           : dynTr(QString::fromUtf8(
                                 lyriccore::ocrUnavailableNotice()));
  const QString kind = ocrEngineKind();
  if (kind == QStringLiteral("tesseract")) return base;
  return (kind == QStringLiteral("paddle")
              ? QStringLiteral("增强识别（PaddleOCR）已选；")
              : QStringLiteral("云端识别已选；")) +
         base;
}
QString MainWindow::searchStatusText() const {
  if (!searchHint_.isEmpty()) return searchHint_;
  return uiTr(QStringLiteral("qt.searchIdle"));
}


QDialog* MainWindow::createLoginFetchDialog(int idx) {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("loginFetchDialog"));
  dialog->setWindowTitle(QStringLiteral("登录后抓取歌词"));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  const QString name = pendingLoginName_.isEmpty()
                           ? QStringLiteral("这个来源")
                           : pendingLoginName_;
  auto* note = new QLabel(
      QStringLiteral(
          "直连与备用线路都已试过，%1 仍需要登录才给正文。\n"
          "1）点「打开系统浏览器登录」，在浏览器里登录（密码只进浏览器，"
          "本工具不碰、不存）。\n"
          "2）登录后把该站的 Cookie 头粘贴到下面（浏览器开发者工具 "
          "Network 里任一请求的 Cookie 行），点「粘贴会话并重试抓取」。\n"
          "Cookie 只存内存、关程序即失效，不落盘、不进日志。没有该站"
          "账号就不用登，登了也抓不到。")
          .arg(name),
      dialog);
  note->setWordWrap(true);
  note->setObjectName(QStringLiteral("loginFetchNote"));
  layout->addWidget(note);
  auto* openBtn = new QPushButton(QStringLiteral("打开系统浏览器登录"), dialog);
  openBtn->setObjectName(QStringLiteral("loginOpenBrowserBtn"));
  const QString loginUrl = pendingLoginUrl_;
  connect(openBtn, &QPushButton::clicked, dialog, [loginUrl] {
    if (!loginUrl.isEmpty()) QDesktopServices::openUrl(QUrl(loginUrl));
  });
  layout->addWidget(openBtn);
  auto* cookieEdit = new QLineEdit(dialog);
  cookieEdit->setObjectName(QStringLiteral("loginCookieEdit"));
  cookieEdit->setEchoMode(QLineEdit::Password);
  cookieEdit->setPlaceholderText(
      QStringLiteral("粘贴 Cookie 头（name=value; ...）"));
  layout->addWidget(cookieEdit);
  auto* error = new QLabel(dialog);
  error->setObjectName(QStringLiteral("loginFetchError"));
  error->setWordWrap(true);
  layout->addWidget(error);
  auto* buttons = new QDialogButtonBox(dialog);
  auto* retryBtn = buttons->addButton(
      QStringLiteral("粘贴会话并重试抓取"), QDialogButtonBox::AcceptRole);
  retryBtn->setObjectName(QStringLiteral("loginRetryBtn"));
  auto* skipBtn = buttons->addButton(QStringLiteral("跳过这一步"),
                                     QDialogButtonBox::RejectRole);
  skipBtn->setObjectName(QStringLiteral("loginSkipBtn"));
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::rejected, dialog, [this, dialog] {
    pendingLoginIdx_ = -1;  // 跳过：隐藏登录入口，不卡搜索流水线
    refreshSearchUi();
    dialog->reject();
  });
  connect(retryBtn, &QPushButton::clicked, dialog,
          [this, dialog, idx, cookieEdit, error] {
            if (!submitLoginCookieAndFetch(idx, cookieEdit->text())) {
              error->setText(searchBodyError_.isEmpty()
                                 ? QStringLiteral("仍抓不到正文，已如实保留原状态。")
                                 : searchBodyError_);
              return;
            }
            dialog->accept();
          });
  dialog->resize(540, 360);
  return dialog;
}
bool MainWindow::submitLoginCookieAndFetch(int idx,
                                           const QString& cookieHeader) {
  if (idx < 0 || idx >= (int)lastSearchOutcome_.candidates.size() ||
      !searchNet_)
    return false;
  const QString url =
      QString::fromUtf8(lastSearchOutcome_.candidates[(size_t)idx].url);
  if (!searchNet_->setSessionCookie(url, cookieHeader)) {
    searchBodyError_ = QStringLiteral(
        "Cookie 格式不对（应为 name=value; ...），未保存。");
    return false;
  }
  return fetchSearchCandidateBody(idx);
}
