// 0.2.0 界面批外壳模块：自动落盘（防抖+关窗）、最近文件、拖放导入、
// 查找替换、菜单补齐动作（复制分页/示例/缩放/全屏）、使用说明/运行
// 日志/关于对话框、页列表放大弹层。只经 MainWindow 接口调各模块，
// 不改 core 几何与导出。
#include "mainwindow_internal.hpp"
#include <QAction>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include "lyriccore/theme.hpp"
#include "preview_canvas.hpp"

void MainWindow::scheduleAutoSave() {
  if (!autoSaveEnabled_) return;
  if (!autoSaveTimer_) {
    autoSaveTimer_ = new QTimer(this);
    autoSaveTimer_->setSingleShot(true);
    autoSaveTimer_->setInterval(800);
    connect(autoSaveTimer_, &QTimer::timeout, this,
            [this] { saveSettingsNow(); });
  }
  autoSaveTimer_->start();  // 防抖：连续变更只落盘一次
}

void MainWindow::closeEvent(QCloseEvent* event) {
  // 关窗保存：设置/歌库/模板/最近文件/窗口状态一并落盘（自动落盘
  // 启用后才写，避免测试/未载入设置时污染真实数据目录）。
  if (autoSaveEnabled_) {
    if (autoSaveTimer_) autoSaveTimer_->stop();
    saveSettingsNow();
  }
  QMainWindow::closeEvent(event);
}

void MainWindow::recordRecentFile(const QString& path) {
  if (path.isEmpty()) return;
  const QString abs = QFileInfo(path).absoluteFilePath();
  recentFiles_.removeAll(abs);
  recentFiles_.prepend(abs);
  while (recentFiles_.size() > 10) recentFiles_.removeLast();
  rebuildRecentMenu();
  scheduleAutoSave();
}

void MainWindow::rebuildRecentMenu() {
  if (!recentMenu_) return;
  recentMenu_->clear();
  if (recentFiles_.isEmpty()) {
    auto* a = recentMenu_->addAction(uiTr(QStringLiteral("qt.recentEmpty")));
    a->setEnabled(false);
    return;
  }
  for (const QString& path : recentFiles_) {
    auto* a = recentMenu_->addAction(QFileInfo(path).fileName());
    a->setToolTip(path);
    connect(a, &QAction::triggered, this, [this, path] {
      if (path.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive))
        importLibraryFrom(path);
      else
        importFile(path);
    });
  }
  recentMenu_->addSeparator();
  auto* clear = recentMenu_->addAction(
      uiTr(QStringLiteral("qt.recentClear")));
  connect(clear, &QAction::triggered, this, [this] {
    recentFiles_.clear();
    rebuildRecentMenu();
    scheduleAutoSave();
  });
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
  if (event->mimeData()->hasUrls()) event->acceptProposedAction();
}
void MainWindow::dropEvent(QDropEvent* event) {
  QStringList paths;
  for (const QUrl& u : event->mimeData()->urls())
    if (u.isLocalFile()) paths << u.toLocalFile();
  if (handleDroppedFiles(paths)) event->acceptProposedAction();
}
bool MainWindow::handleDroppedFiles(const QStringList& paths) {
  // 拖放导入：文本/字幕/图片/PDF 走 importFile 同一入口；歌库 json
  // 走歌库导入；多文件逐个导入，最后一个留在输入框。
  bool any = false;
  for (const QString& path : paths) {
    if (path.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive))
      any = importLibraryFrom(path) || any;
    else
      any = importFile(path) || any;
  }
  if (any) gotoModule(0);
  return any;
}

bool MainWindow::findNextInInput(const QString& find) {
  if (!input_ || find.isEmpty()) return false;
  const QString text = input_->toPlainText();
  int from = input_->textCursor().selectionEnd();
  int idx = text.indexOf(find, from);
  if (idx < 0) idx = text.indexOf(find, 0);  // 回绕到开头
  if (idx < 0) return false;
  QTextCursor cur = input_->textCursor();
  cur.setPosition(idx);
  cur.setPosition(idx + find.size(), QTextCursor::KeepAnchor);
  input_->setTextCursor(cur);
  input_->setFocus();
  return true;
}

int MainWindow::findReplaceInInput(const QString& find, const QString& repl,
                                   bool replaceAll) {
  if (!input_ || find.isEmpty()) return 0;
  if (!replaceAll) {
    // 替换当前选中（须正好等于查找串）后跳到下一处
    QTextCursor cur = input_->textCursor();
    if (cur.selectedText() != find && !findNextInInput(find)) return 0;
    cur = input_->textCursor();
    if (cur.selectedText() != find) return 0;
    cur.insertText(repl);
    input_->setTextCursor(cur);
    findNextInInput(find);
    return 1;
  }
  const QString text = input_->toPlainText();
  const int count = text.count(find);
  if (count == 0) return 0;
  QString out = text;
  out.replace(find, repl);
  const int pos = input_->textCursor().position();
  input_->setPlainText(out);
  QTextCursor cur = input_->textCursor();
  cur.setPosition(qMin(pos, out.size()));
  input_->setTextCursor(cur);
  showStatusKey(QStringLiteral("qt.replacedCount"),
                {QString::number(count)});
  return count;
}

QDialog* MainWindow::createFindReplaceDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("findReplaceDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.findReplaceTitle")));
  auto* layout = new QVBoxLayout(dialog);
  auto* findEdit = new QLineEdit(dialog);
  findEdit->setObjectName(QStringLiteral("findEdit"));
  findEdit->setPlaceholderText(uiTr(QStringLiteral("qt.findPh")));
  auto* replEdit = new QLineEdit(dialog);
  replEdit->setObjectName(QStringLiteral("replaceEdit"));
  replEdit->setPlaceholderText(uiTr(QStringLiteral("qt.replacePh")));
  layout->addWidget(findEdit);
  layout->addWidget(replEdit);
  auto* row = new QHBoxLayout();
  auto mk = [&](const char* name, const QString& key, auto fn) {
    auto* b = new QPushButton(uiTr(key), dialog);
    b->setObjectName(QLatin1String(name));
    connect(b, &QPushButton::clicked, this, fn);
    row->addWidget(b);
    return b;
  };
  mk("findNextBtn", QStringLiteral("qt.findNext"),
     [this, findEdit] { findNextInInput(findEdit->text()); });
  mk("replaceOneBtn", QStringLiteral("qt.replaceOne"),
     [this, findEdit, replEdit] {
       findReplaceInInput(findEdit->text(), replEdit->text(), false);
     });
  mk("replaceAllBtn", QStringLiteral("qt.replaceAll"),
     [this, findEdit, replEdit] {
       findReplaceInInput(findEdit->text(), replEdit->text(), true);
     });
  layout->addLayout(row);
  return dialog;
}

bool MainWindow::copyPagedText() {
  if (pages_.empty() && !runPipeline()) return false;
  QGuiApplication::clipboard()->setText(previewText());
  showStatusKey(QStringLiteral("qt.copiedPaged"),
                {QString::number(static_cast<int>(pages_.size()))});
  return true;
}

bool MainWindow::loadDemoSong() {
  setTitleArtist(QStringLiteral("如鹿切慕溪水"),
                 QStringLiteral("赞美之泉"));
  setInputText(QStringLiteral(
      "主歌一\n如鹿切慕溪水\n我心切慕祢\n唯有祢是我心所爱\n我渴慕来敬拜祢\n\n"
      "副歌\n祢是我的力量盾牌\n我灵单单降服于祢\n唯有祢是我心所爱\n我渴慕来敬拜祢"));
  gotoModule(0);
  return runPipeline();
}

bool MainWindow::setPreviewBackground(const QString& path) {
  if (!previewCanvas_) return false;
  if (!previewCanvas_->setBackgroundImage(path)) {
    setErrorKey(QStringLiteral("qt.bgLoadFailed"), {path});
    return false;
  }
  previewBgPath_ = path;
  scheduleAutoSave();
  return true;
}

void MainWindow::setPreviewZoom(double zoom) {
  previewZoom_ = qBound(0.4, zoom, 2.5);
  refreshPreviewCanvas();
}
void MainWindow::toggleFullScreen() {
  if (isFullScreen()) showNormal();
  else showFullScreen();
}
void MainWindow::gotoModule(int idx) {
  if (auto* stack = qobject_cast<QStackedWidget*>(stackWidget_))
    if (idx >= 0 && idx < stack->count()) stack->setCurrentIndex(idx);
  if (auto* b = findChild<QPushButton*>(QStringLiteral("nav%1").arg(idx)))
    b->setChecked(true);
}

QString MainWindow::runLogText() const {
  QStringList lines;
  for (const auto& e : logger_.entries()) {
    const char* lvl = e.level == lyriccore::LogLevel::Error  ? "ERROR"
                      : e.level == lyriccore::LogLevel::Warn ? "WARN"
                                                             : "INFO";
    lines << QStringLiteral("[%1] %2 %3")
                 .arg(QLatin1String(lvl), QString::fromUtf8(e.event),
                      QString::fromUtf8(e.detail));
  }
  return lines.join(QLatin1Char('\n'));
}

namespace {
QDialog* textDialog(MainWindow* parent, const QString& name,
                    const QString& title, const QString& body,
                    const QString& closeText) {
  auto* dialog = new QDialog(parent);
  dialog->setObjectName(name);
  dialog->setWindowTitle(title);
  dialog->resize(720, 560);
  auto* layout = new QVBoxLayout(dialog);
  auto* browser = new QTextBrowser(dialog);
  browser->setObjectName(name + QStringLiteral("Body"));
  browser->setPlainText(body);
  layout->addWidget(browser);
  auto* closeBtn = new QPushButton(closeText, dialog);
  closeBtn->setObjectName(QStringLiteral("dialogClose"));
  QObject::connect(closeBtn, &QPushButton::clicked, dialog,
                   &QDialog::accept);
  layout->addWidget(closeBtn);
  return dialog;
}
}  // namespace

QDialog* MainWindow::createUsageDialog() {
  // app 内使用说明（简版，完整五语见仓库 USER_GUIDE*.md）
  return textDialog(
      this, QStringLiteral("usageDialog"),
      uiTr(QStringLiteral("qt.usageTitle")),
      uiTr(QStringLiteral("qt.usageBody")),
      uiTr(QStringLiteral("qt.closeBtn")));
}
QDialog* MainWindow::createRunLogDialog() {
  const QString body = runLogText().isEmpty()
      ? uiTr(QStringLiteral("qt.runLogEmpty"))
      : runLogText();
  return textDialog(this, QStringLiteral("runLogDialog"),
                    uiTr(QStringLiteral("qt.runLogTitle")), body,
                    uiTr(QStringLiteral("qt.closeBtn")));
}
QDialog* MainWindow::createAboutDialog() {
  return textDialog(
      this, QStringLiteral("aboutDialog"),
      uiTr(QStringLiteral("qt.aboutTitle")),
      uiTr(QStringLiteral("qt.aboutBody")).arg(appVersion()) +
          QStringLiteral("\n") + enzonicUsageSummaryText(false),
      uiTr(QStringLiteral("qt.closeBtn")));
}

QDialog* MainWindow::createPreviewZoomDialog(int pageIdx) {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("previewZoomDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.previewZoomTitle"))
                             .arg(pageIdx + 1));
  dialog->resize(1100, 640);
  auto* layout = new QVBoxLayout(dialog);
  auto* canvas = new PreviewCanvas(dialog);
  canvas->setObjectName(QStringLiteral("previewZoomCanvas"));
  if (!previewBgPath_.isEmpty()) canvas->setBackgroundImage(previewBgPath_);
  if (pageIdx >= 0 && pageIdx < static_cast<int>(pages_.size())) {
    PreviewCanvas::Options opt;
    opt.withPinyin = pinyinCheck_ && pinyinCheck_->isChecked();
    opt.pinyinTone = toneCheck_ && toneCheck_->isChecked();
    opt.withEnglish = !englishCheck_ || englishCheck_->isChecked();
    opt.zhBaseSizeAt720 = zhBaseSize_;
    opt.fontFamily = fontFamily_;
    opt.textColorHex = textColorHex_;
    opt.bold = bold_;
    opt.italic = italic_;
    opt.align = align_;
    canvas->setPage(&pages_[pageIdx],
                    lyriccore::themeById(themeId_.toUtf8().toStdString()),
                    decoration_, canvas_, opt);
  }
  layout->addWidget(canvas, 1);
  auto* row = new QHBoxLayout();
  auto* prev = new QPushButton(uiTr(QStringLiteral("prevPage")), dialog);
  prev->setObjectName(QStringLiteral("zoomPrev"));
  auto* next = new QPushButton(uiTr(QStringLiteral("nextPage")), dialog);
  next->setObjectName(QStringLiteral("zoomNext"));
  connect(prev, &QPushButton::clicked, this, [this, dialog, pageIdx] {
    dialog->accept();
    if (pageIdx > 0) {
      selectPreviewPage(pageIdx - 1);
      createPreviewZoomDialog(pageIdx - 1)->exec();
    }
  });
  connect(next, &QPushButton::clicked, this, [this, dialog, pageIdx] {
    dialog->accept();
    if (pageIdx + 1 < static_cast<int>(pages_.size())) {
      selectPreviewPage(pageIdx + 1);
      createPreviewZoomDialog(pageIdx + 1)->exec();
    }
  });
  row->addWidget(prev);
  row->addWidget(next);
  row->addStretch();
  layout->addLayout(row);
  return dialog;
}

void MainWindow::refreshPreviewCanvas() {
  if (!previewCanvas_) return;
  if (currentPreviewPage_ < 0 ||
      currentPreviewPage_ >= static_cast<int>(pages_.size())) {
    previewCanvas_->clearPage(uiTr(QStringLiteral("qt.previewEmpty")));
    return;
  }
  PreviewCanvas::Options opt;
  opt.withPinyin = pinyinCheck_ && pinyinCheck_->isChecked();
  opt.pinyinTone = toneCheck_ && toneCheck_->isChecked();
  opt.withEnglish = !englishCheck_ || englishCheck_->isChecked();
  opt.zhBaseSizeAt720 = zhBaseSize_;
  opt.fontFamily = fontFamily_;
  opt.textColorHex = textColorHex_;
  opt.bold = bold_;
  opt.italic = italic_;
  opt.align = align_;
  opt.zoom = previewZoom_;
  const QString ptid = pageThemeId(currentPreviewPage_);
  opt.themeId = ptid.isEmpty() ? themeId_ : ptid;
  opt.shapeKind = QString::fromUtf8(adv_.shapeKind);
  opt.shapeFill = QString::fromUtf8(adv_.shapeFill);
  opt.shapeFillAlpha = adv_.shapeFillAlpha;
  opt.shapeStrokeOn = adv_.shapeStrokeOn;
  opt.shapeStrokeW = adv_.shapeStrokeW;
  opt.shapeStrokeColor = QString::fromUtf8(adv_.shapeStrokeColor);
  opt.shapePos = QString::fromUtf8(adv_.shapePos);
  if (adv_.extra.find("tqQtNextLine") &&
      adv_.extra.find("tqQtNextLine")->isBool() &&
      adv_.extra.find("tqQtNextLine")->boolValue &&
      !pages_[currentPreviewPage_].isTitlePage) {
    for (size_t ni = (size_t)currentPreviewPage_ + 1; ni < pages_.size(); ++ni)
      if (!pages_[ni].blank() && !pages_[ni].isTitlePage) {
        opt.nextLine = QString::fromUtf8(pages_[ni].lines[0]);
        break;
      }
  }
  previewCanvas_->setPage(&pages_[currentPreviewPage_],
                          resolveTheme(opt.themeId), decoration_, canvas_,
                          opt);
}

// ---- 0.3.0：崩溃恢复/草稿、打印、文件关联打开 ----
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPrintDialog>
#include <QPrinter>
#include <QStandardPaths>
#include <QTextDocument>

QString MainWindow::draftFilePath() const {
  QString dir = settingsDir_;
  if (dir.isEmpty())
    dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  return dir + QStringLiteral("/draft.json");
}
void MainWindow::scheduleDraftSave() {
  if (!autoSaveEnabled_) return;
  if (!draftTimer_) {
    draftTimer_ = new QTimer(this);
    draftTimer_->setSingleShot(true);
    draftTimer_->setInterval(800);
    connect(draftTimer_, &QTimer::timeout, this, [this] { saveDraftNow(); });
  }
  draftTimer_->start();
}
bool MainWindow::saveDraftNow() {
  const QString text = input_ ? input_->toPlainText() : QString();
  if (text.trimmed().isEmpty() &&
      (!titleEdit_ || titleEdit_->text().trimmed().isEmpty())) {
    clearDraft();
    return true;
  }
  QDir().mkpath(QFileInfo(draftFilePath()).absolutePath());
  QJsonObject obj;
  obj[QStringLiteral("title")] = titleEdit_ ? titleEdit_->text() : QString();
  obj[QStringLiteral("artist")] =
      artistEdit_ ? artistEdit_->text() : QString();
  obj[QStringLiteral("lyrics")] = text;
  obj[QStringLiteral("savedAt")] =
      QDateTime::currentDateTime().toString(Qt::ISODate);
  QFile f(draftFilePath());
  if (!f.open(QIODevice::WriteOnly)) return false;
  const QByteArray data = QJsonDocument(obj).toJson();
  const bool ok = f.write(data) == data.size();
  f.close();
  return ok;
}
bool MainWindow::hasDraft() const {
  QFile f(draftFilePath());
  if (!f.open(QIODevice::ReadOnly)) return false;
  const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
  return !obj.value(QStringLiteral("lyrics")).toString().trimmed().isEmpty() ||
         !obj.value(QStringLiteral("title")).toString().trimmed().isEmpty();
}
bool MainWindow::restoreDraft() {
  QFile f(draftFilePath());
  if (!f.open(QIODevice::ReadOnly)) return false;
  const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
  const QString lyrics = obj.value(QStringLiteral("lyrics")).toString();
  if (lyrics.trimmed().isEmpty() &&
      obj.value(QStringLiteral("title")).toString().trimmed().isEmpty())
    return false;
  if (titleEdit_)
    titleEdit_->setText(obj.value(QStringLiteral("title")).toString());
  if (artistEdit_)
    artistEdit_->setText(obj.value(QStringLiteral("artist")).toString());
  if (input_) input_->setPlainText(lyrics);
  pages_.clear();
  showStatus(QStringLiteral("已恢复未保存草稿（%1）。")
                 .arg(obj.value(QStringLiteral("savedAt")).toString()));
  return true;
}
void MainWindow::clearDraft() { QFile::remove(draftFilePath()); }

bool MainWindow::openCommandLineFile(const QString& path) {
  if (path.trimmed().isEmpty() || !QFileInfo::exists(path)) return false;
  const bool ok = path.endsWith(QStringLiteral(".json"),
                                Qt::CaseInsensitive)
                      ? importLibraryFrom(path)
                      : importFile(path);
  if (ok) gotoModule(0);
  return ok;
}

bool MainWindow::printLyricsToPdf(const QString& path) {
  if (pages_.empty() && !runPipeline()) return false;
  QPrinter printer(QPrinter::HighResolution);
  printer.setOutputFormat(QPrinter::PdfFormat);
  printer.setOutputFileName(path);
  printer.setDocName(titleEdit_ ? titleEdit_->text() : QString());
  QTextDocument doc;
  QString html = QStringLiteral("<h1>%1</h1>")
                     .arg((titleEdit_ ? titleEdit_->text() : QString())
                              .toHtmlEscaped());
  if (artistEdit_ && !artistEdit_->text().trimmed().isEmpty())
    html += QStringLiteral("<p>%1</p>")
                .arg(artistEdit_->text().toHtmlEscaped());
  html += QStringLiteral("<pre>%1</pre>")
              .arg(previewText().toHtmlEscaped());
  doc.setHtml(html);
  doc.print(&printer);
  const bool ok = QFileInfo(path).size() > 0;
  if (ok) showStatus(QStringLiteral("已打印到 PDF：%1").arg(path));
  return ok;
}
bool MainWindow::printLyrics() {
  if (pages_.empty() && !runPipeline()) return false;
  QPrinter printer(QPrinter::HighResolution);
  QPrintDialog dialog(&printer, this);
  dialog.setWindowTitle(QStringLiteral("打印歌词"));
  if (dialog.exec() != QDialog::Accepted) return false;
  QTextDocument doc;
  doc.setPlainText((titleEdit_ ? titleEdit_->text() : QString()) +
                   QStringLiteral("\n\n") + previewText());
  doc.print(&printer);
  showStatus(QStringLiteral("已发送到打印机。"));
  return true;
}
