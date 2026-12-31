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
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QDropEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QTreeWidget>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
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
#include "search_client.hpp"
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
  // 批1b P0-E 长操作防关窗重入：同步长操作（导出/管线/导入/搜索）
  // 泵事件期间关窗会让操作在已关闭窗口上继续跑/回填。运行中忽略
  // 本次关窗并提示，等操作结束再关（tqShellOpRunning 由 import
  // 守卫置位；搜索另有 searchRunning_）。
  if (property("tqShellOpRunning").toBool() || searchRunning_ ||
      opRunning()) {
    showStatus(QStringLiteral(
        "已有操作正在进行，请等它完成后再关闭窗口。"));
    event->ignore();
    return;
  }
  // 关窗保存：设置/歌库/模板/最近文件/窗口状态一并落盘（自动落盘
  // 启用后才写，避免测试/未载入设置时污染真实数据目录）。
  if (autoSaveEnabled_) {
    if (autoSaveTimer_) autoSaveTimer_->stop();
    if (draftTimer_) draftTimer_->stop();
    saveSettingsNow();
    // G8 后半：正常关窗清除草稿——草稿只为崩溃/断电恢复，正常退出
    // 后下次启动不该无条件 resurrect 旧歌。崩溃时 closeEvent 不跑，
    // 草稿保留，重启经 restoreDraft 询问后恢复。
    clearDraft();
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

bool MainWindow::confirmDestructive(const QString& body) {
  if (property("tqSuppressConfirm").toBool()) return true;
  const auto answer = QMessageBox::question(
      this, uiTr(QStringLiteral("qt.confirmTitle")), body,
      QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
  return answer == QMessageBox::Yes;
}

void MainWindow::refreshControlStates() {
  // 批4-A/E07 禁用态：到头/未选不再常亮静默。只动可用性，不改数据。
  auto setBtn = [this](const char* name, bool on) {
    if (auto* b = findChild<QPushButton*>(QLatin1String(name)))
      b->setEnabled(on);
  };
  const int npages = static_cast<int>(pages_.size());
  setBtn("prevPage", currentPreviewPage_ > 0);
  setBtn("nextPage", currentPreviewPage_ >= 0 &&
                          currentPreviewPage_ + 1 < npages);
  setBtn("previewZoomBtn", currentPreviewPage_ >= 0 && npages > 0);
  const int secRow = sectionList_ ? sectionList_->currentRow() : -1;
  const int secCount = sectionList_ ? sectionList_->count() : 0;
  setBtn("sectionUp", secRow > 0);
  setBtn("sectionDown", secRow >= 0 && secRow + 1 < secCount);
  setBtn("sectionRemove", secRow >= 0);
  setBtn("sectionRename", secRow >= 0);
  setBtn("sectionFormatApply", secRow >= 0);
  const int libRow = libraryList_ ? libraryList_->currentRow() : -1;
  setBtn("loadLibrarySong", libRow >= 0);
  setBtn("deleteLibrarySong", libRow >= 0);
  const bool hasCat = categoryTree_ && categoryTree_->currentItem();
  // B路真机审计：归类须同时选歌+选分类，只选歌时点归类此前静默无反应。
  setBtn("categorizeSong", libRow >= 0 && hasCat);
  setBtn("renameCategory", hasCat);
  setBtn("deleteCategory", hasCat);
  const int tplRow = templateList_ ? templateList_->currentRow() : -1;
  setBtn("applyTemplate", tplRow >= 0);
  setBtn("deleteTemplate", tplRow >= 0);
  if (auto* tl = findChild<QListWidget*>(QStringLiteral("themeList")))
    setBtn("themeApply", tl->currentRow() >= 0);
  if (searchResults_)
    setBtn("searchViewSource", searchResults_->currentRow() >= 0);
  // 批4-A/E08 空状态：覆盖层标签（不加占位行，避免污染行号=索引
  // 的歌库/段落/预览映射）。鼠标穿透，不挡列表操作。
  auto emptyOverlay = [](QListWidget* list, const QString& text) {
    if (!list) return;
    const QString name = list->objectName() + QStringLiteral("EmptyLabel");
    auto* label = list->viewport()->findChild<QLabel*>(name);
    if (!label) {
      label = new QLabel(list->viewport());
      label->setObjectName(name);
      label->setAlignment(Qt::AlignCenter);
      label->setWordWrap(true);
      label->setAttribute(Qt::WA_TransparentForMouseEvents);
      label->setStyleSheet(QStringLiteral(
          "QLabel{background:transparent;color:palette(mid);}"));
    }
    label->setText(text);
    label->setGeometry(list->viewport()->rect().adjusted(12, 12, -12, -12));
    label->setVisible(list->count() == 0);
    if (label->isVisible()) label->raise();
  };
  const bool libSearching =
      libraryList_ && findChild<QLineEdit*>(QStringLiteral("librarySearch")) &&
      !findChild<QLineEdit*>(QStringLiteral("librarySearch"))
           ->text().trimmed().isEmpty();
  emptyOverlay(libraryList_,
               uiTr(libSearching ? QStringLiteral("qt.emptyLibrarySearch")
                                 : QStringLiteral("qt.emptyLibrary")));
  emptyOverlay(searchResults_, uiTr(QStringLiteral("qt.emptySearchResults")));
  emptyOverlay(sectionList_, uiTr(QStringLiteral("qt.emptySections")));
  emptyOverlay(templateList_, uiTr(QStringLiteral("qt.emptyTemplates")));
  emptyOverlay(preview_, uiTr(QStringLiteral("qt.emptyPreview")));
}

namespace {
// 批4-A/E11 拖放扩展名过滤：与 importFile 支持面一致。
bool dropSupported(const QString& path) {
  // A路审计：补 .docx/.vtt/.ass/.gif/.tif，与 importFile 支持面一致
  static const char* kExt[] = {".txt", ".lrc", ".srt", ".vtt", ".ass",
                               ".md", ".docx", ".pro", ".json", ".png",
                               ".jpg", ".jpeg", ".bmp", ".webp", ".gif",
                               ".tif", ".tiff", ".pdf"};
  for (const char* e : kExt)
    if (path.endsWith(QLatin1String(e), Qt::CaseInsensitive)) return true;
  return false;
}
}  // namespace

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
  // 只对支持的文件显示可放下；文件夹/不支持类型直接拒绝。
  for (const QUrl& u : event->mimeData()->urls())
    if (u.isLocalFile() && dropSupported(u.toLocalFile())) {
      event->acceptProposedAction();
      showStatus(uiTr(QStringLiteral("qt.dropHint")));
      return;
    }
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
  // 批4-A/E11：先过滤不支持类型；多文件或覆盖非空输入先确认。
  QStringList supported;
  for (const QString& p : paths)
    if (dropSupported(p)) supported << p;
  if (supported.isEmpty()) {
    if (!paths.isEmpty())
      showStatus(uiTr(QStringLiteral("qt.dropUnsupported")));
    return false;
  }
  const bool nonempty =
      input_ && !input_->toPlainText().trimmed().isEmpty();
  if (supported.size() > 1 && nonempty &&
      !confirmDestructive(uiTr(QStringLiteral("qt.dropManyConfirm"))
                              .arg(supported.size())))
    return false;
  bool any = false;
  for (const QString& path : supported) {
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
  // 批4-A/E07 查找/替换未命中明确反馈（此前返回值被丢弃、静默）。
  auto* findStatus = new QLabel(dialog);
  findStatus->setObjectName(QStringLiteral("findReplaceStatus"));
  findStatus->setWordWrap(true);
  mk("findNextBtn", QStringLiteral("qt.findNext"),
     [this, findEdit, findStatus] {
       findStatus->setText(
           findNextInInput(findEdit->text())
               ? QString()
               : uiTr(QStringLiteral("qt.findNotFound"))
                     .arg(findEdit->text()));
     });
  mk("replaceOneBtn", QStringLiteral("qt.replaceOne"),
     [this, findEdit, replEdit, findStatus] {
       const int n =
           findReplaceInInput(findEdit->text(), replEdit->text(), false);
       findStatus->setText(n > 0 ? QString()
                                 : uiTr(QStringLiteral("qt.findNotFound"))
                                       .arg(findEdit->text()));
     });
  mk("replaceAllBtn", QStringLiteral("qt.replaceAll"),
     [this, findEdit, replEdit, findStatus] {
       const int n =
           findReplaceInInput(findEdit->text(), replEdit->text(), true);
       findStatus->setText(n > 0 ? QString()
                                 : uiTr(QStringLiteral("qt.findNotFound"))
                                       .arg(findEdit->text()));
     });
  layout->addWidget(findStatus);
  layout->addLayout(row);
  return dialog;
}

bool MainWindow::copyPagedText() {
  if (property("tqShellOpRunning").toBool() || searchRunning_) {
    showStatus(QStringLiteral("已有操作正在进行，请等它完成后再试。"));
    return false;
  }
  // 输入改过未重跑管线时先重跑，不复制旧分页（同导出保鲜方向）。
  if ((pages_.empty() || property("tqInputDirty040").toBool()) &&
      !runPipeline())
    return false;
  if (!lyriccore::hasExportableLyricPages(pages_)) {
    setErrorKey(QStringLiteral("qt.emptyLyrics"));
    return false;
  }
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
  // 菜单全屏项勾选态与实际状态同步（批2-A，审计 B04）
  if (auto* a = findChild<QAction*>(QStringLiteral("menuFullScreen")))
    a->setChecked(isFullScreen());
}
void MainWindow::gotoModule(int idx) {
  if (auto* stack = qobject_cast<QStackedWidget*>(stackWidget_))
    if (idx >= 0 && idx < stack->count()) stack->setCurrentIndex(idx);
  // 审计15：进字体页(3)/样式页(5)时重枚举字体，新装字体不重启
  // 可认（主题「已安装」判定与字体下拉同步刷新）。
  if (idx == 3 || idx == 5) {
    refreshSystemFontFamilies();
    if (idx == 5) refreshThemePreview();
  }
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

// ---- 批3-E 顶栏网络测试（审计 B17/A 长操作状态）----
// 分阶段真实请求：直连四引擎（百度→Bing→DuckDuckGo→Google，
// 同搜索直连模板/判定）→ 备用线路（同搜索备用基址/形状）。
// 真异步 QNetworkAccessManager（对话框自有，不共用搜索的同步
// transport、不阻塞界面）；每阶段结果/用时/失败原因逐行落结果
// 区，阶段行实时跳用时；可取消（abort 当前请求、剩余不测）；
// 单阶段超时 netTestTimeoutMs_（默认 10 秒）。固定测试词，
// 不发送用户歌词、不记查询内容。判定复用 SearchNetClient::
// mapResponse（直连 core 四态/备用 JSON 与 Enzonic 形状自动
// 识别），不自创口径；Enzonic 只回元数据（alive-no-links）
// 如实报「线路可达」不冒充有结果。
namespace {
struct NetTestLeg {
  QString label;
  QString url;
  lyriccore::SearchEngineKind kind = lyriccore::SearchEngineKind::Bing;
  bool backup = false;
  bool skipped = false;  // 备用未配置：只报一行跳过，不发请求
};
struct NetTestState {
  QVector<NetTestLeg> legs;
  int idx = 0;
  int ok = 0;
  int counted = 0;  // 已判定阶段数（跳过不计入分母）
  bool running = false;
  bool cancelled = false;
  bool timedOut = false;
  QElapsedTimer total;
  QElapsedTimer legTimer;
  QPointer<QNetworkReply> reply;
};
QString netTestSecs(qint64 ms) {
  return QString::number(ms / 1000.0, 'f', ms < 10000 ? 1 : 0);
}
}  // namespace

QDialog* MainWindow::createNetworkTestDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("networkTestDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.netTestTitle")));
  dialog->resize(640, 460);
  auto* layout = new QVBoxLayout(dialog);
  auto* intro = new QLabel(uiTr(QStringLiteral("qt.netTestIntro")), dialog);
  intro->setObjectName(QStringLiteral("netTestIntro"));
  intro->setWordWrap(true);
  layout->addWidget(intro);
  auto* stage = new QLabel(uiTr(QStringLiteral("qt.netTestIdle")), dialog);
  stage->setObjectName(QStringLiteral("netTestStage"));
  stage->setWordWrap(true);
  layout->addWidget(stage);
  auto* results = new QPlainTextEdit(dialog);
  results->setObjectName(QStringLiteral("netTestResults"));
  results->setReadOnly(true);
  results->setPlaceholderText(uiTr(QStringLiteral("qt.netTestIdle")));
  layout->addWidget(results, 1);
  auto* row = new QHBoxLayout();
  auto* startBtn = new QPushButton(uiTr(QStringLiteral("qt.netTestStart")),
                                   dialog);
  startBtn->setObjectName(QStringLiteral("netTestStart"));
  auto* cancelBtn = new QPushButton(uiTr(QStringLiteral("qt.netTestCancel")),
                                    dialog);
  cancelBtn->setObjectName(QStringLiteral("netTestCancel"));
  cancelBtn->setEnabled(false);
  auto* closeBtn = new QPushButton(uiTr(QStringLiteral("qt.closeBtn")),
                                   dialog);
  closeBtn->setObjectName(QStringLiteral("dialogClose"));
  row->addWidget(startBtn);
  row->addWidget(cancelBtn);
  row->addStretch();
  row->addWidget(closeBtn);
  layout->addLayout(row);

  auto* nam = new QNetworkAccessManager(dialog);
  NetworkWatch::instance().registerManager(nam);
  auto* watchdog = new QTimer(dialog);
  watchdog->setSingleShot(true);
  auto* tick = new QTimer(dialog);
  tick->setInterval(100);
  auto state = std::make_shared<NetTestState>();
  QPointer<QLabel> stagePtr(stage);
  QPointer<QPlainTextEdit> resultsPtr(results);
  QPointer<QPushButton> startPtr(startBtn);
  QPointer<QPushButton> cancelPtr(cancelBtn);
  QPointer<QPushButton> closePtr(closeBtn);

  auto appendLine = [resultsPtr](const QString& line) {
    if (!resultsPtr) return;
    resultsPtr->appendPlainText(line);
    QTextCursor cur = resultsPtr->textCursor();
    cur.movePosition(QTextCursor::End);
    resultsPtr->setTextCursor(cur);
  };
  auto finishAll = [this, state, stagePtr, startPtr, cancelPtr, closePtr,
                    tick, appendLine] {
    state->running = false;
    tick->stop();
    if (state->cancelled) {
      appendLine(uiTr(QStringLiteral("qt.netTestCancelled")));
      if (stagePtr)
        stagePtr->setText(uiTr(QStringLiteral("qt.netTestCancelled")));
    } else {
      const QString summary =
          uiTr(QStringLiteral("qt.netTestSummary"))
              .arg(state->ok)
              .arg(state->counted)
              .arg(netTestSecs(state->total.elapsed()));
      appendLine(summary);
      if (stagePtr) stagePtr->setText(summary);
    }
    if (startPtr) startPtr->setEnabled(true);
    if (cancelPtr) cancelPtr->setEnabled(false);
    if (closePtr) closePtr->setEnabled(true);
  };
  // 阶段推进（递归经 std::function；对话框关闭后 QPointer 失效，
  // 回调只动 state 不碰已毁控件）。
  auto runNext = std::make_shared<std::function<void()>>();
  *runNext = [this, state, nam, watchdog, tick, stagePtr, appendLine,
              finishAll, runNext] {
    if (state->cancelled || state->idx >= state->legs.size()) {
      finishAll();
      return;
    }
    const NetTestLeg leg = state->legs[state->idx];
    if (leg.skipped) {
      appendLine(uiTr(QStringLiteral("qt.netTestBackupOff")));
      ++state->idx;
      (*runNext)();
      return;
    }
    state->timedOut = false;
    state->legTimer.restart();
    if (stagePtr)
      stagePtr->setText(uiTr(QStringLiteral("qt.netTestStageRunning"))
                            .arg(leg.label)
                            .arg(state->idx + 1)
                            .arg(state->legs.size())
                            .arg(netTestSecs(0)));
    QNetworkRequest req{QUrl(leg.url)};
    // 浏览器头同搜索直连口径（百度/Bing 反爬只认完整头，只发 UA
    // 会回验证码/空壳，见 search_client.hpp 文件头实测记录）。
    req.setRawHeader("User-Agent",
                     "Mozilla/5.0 (Windows NT 10.0; Win64; x64) "
                     "AppleWebKit/537.36 (KHTML, like Gecko) "
                     "Chrome/124.0.0.0 Safari/537.36");
    req.setRawHeader("Accept-Language", "zh-CN,zh;q=0.9,en;q=0.8");
    req.setRawHeader("Accept",
                     "text/html,application/xhtml+xml,application/json");
    const int legTimeoutMs = leg.backup ? qMax(netTestTimeoutMs_, 30000) : netTestTimeoutMs_;
    req.setTransferTimeout(legTimeoutMs);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setMaximumRedirectsAllowed(5);
    QNetworkReply* reply = nam->get(req);
    state->reply = reply;
    watchdog->start(legTimeoutMs);
    connect(reply, &QNetworkReply::finished, reply,
            [this, state, leg, reply, watchdog, appendLine, finishAll, runNext] {
              watchdog->stop();
              const qint64 ms = state->legTimer.elapsed();
              const int status =
                  reply->attribute(QNetworkRequest::HttpStatusCodeAttribute)
                      .toInt();
              const QNetworkReply::NetworkError netError = reply->error();
              const QString netErrorText = reply->errorString();
              const QByteArray body =
                  (state->timedOut || state->cancelled)
                      ? QByteArray()
                      : reply->readAll();
              reply->deleteLater();
              state->reply = nullptr;
              if (state->cancelled) {
                finishAll();
                return;
              }
              ++state->idx;
              ++state->counted;
              const QString secs = netTestSecs(ms);
              if (state->timedOut) {
                appendLine(uiTr(QStringLiteral("qt.netTestTimeout"))
                               .arg(leg.label)
                               .arg(netTestSecs(leg.backup ? qMax(netTestTimeoutMs_, 30000) : netTestTimeoutMs_))
                               .arg(secs));
              } else if (netError != QNetworkReply::NoError &&
                         status < 400) {
                // 有 HTTP 状态时以状态码为准（同 search_client 口径）。
                appendLine(uiTr(QStringLiteral("qt.netTestNetworkFail"))
                               .arg(leg.label, netErrorText, secs));
              } else {
                const auto mapped = SearchNetClient::mapResponse(
                    leg.kind,
                    leg.backup ? lyriccore::SearchRoute::Fallback
                               : lyriccore::SearchRoute::Direct,
                    status, body, false, false);
                const QString err = QString::fromUtf8(mapped.error);
                if (!mapped.candidates.empty()) {
                  ++state->ok;
                  appendLine(uiTr(QStringLiteral("qt.netTestOk"))
                                 .arg(leg.label)
                                 .arg(mapped.statusCode)
                                 .arg((int)mapped.candidates.size())
                                 .arg(secs));
                } else if (err == QStringLiteral("enzonic-alive-no-links")) {
                  ++state->ok;
                  appendLine(uiTr(QStringLiteral("qt.netTestReachable"))
                                 .arg(leg.label)
                                 .arg(status)
                                 .arg(secs));
                } else if (mapped.restricted) {
                  appendLine(uiTr(QStringLiteral("qt.netTestRestricted"))
                                 .arg(leg.label)
                                 .arg(mapped.statusCode)
                                 .arg(secs));
                } else if (mapped.statusCode >= 200 &&
                           mapped.statusCode < 300 && err.isEmpty()) {
                  appendLine(uiTr(QStringLiteral("qt.netTestEmpty"))
                                 .arg(leg.label)
                                 .arg(mapped.statusCode)
                                 .arg(secs));
                } else if (mapped.statusCode >= 400 &&
                           mapped.statusCode != 502) {
                  appendLine(uiTr(QStringLiteral("qt.netTestHttpFail"))
                                 .arg(leg.label)
                                 .arg(mapped.statusCode)
                                 .arg(secs));
                } else {
                  QString reason = err;
                  if (err.contains(QStringLiteral("响应无法解析")))
                    reason = uiTr(QStringLiteral("qt.netTestBackupBadResp"));
                  else if (err.contains(QStringLiteral("未确认")))
                    reason =
                        uiTr(QStringLiteral("qt.netTestBackupNotConfirmed"));
                  else if (reason.isEmpty())
                    reason = QStringLiteral("HTTP %1").arg(mapped.statusCode);
                  appendLine(uiTr(QStringLiteral("qt.netTestFailReason"))
                                 .arg(leg.label, reason, secs));
                }
              }
              (*runNext)();
            });
  };
  connect(watchdog, &QTimer::timeout, dialog, [state] {
    state->timedOut = true;
    if (state->reply) state->reply->abort();
  });
  connect(tick, &QTimer::timeout, dialog, [this, state, stagePtr] {
    if (!state->running || !stagePtr ||
        state->idx >= state->legs.size())
      return;
    stagePtr->setText(uiTr(QStringLiteral("qt.netTestStageRunning"))
                          .arg(state->legs[state->idx].label)
                          .arg(state->idx + 1)
                          .arg(state->legs.size())
                          .arg(netTestSecs(state->legTimer.elapsed())));
  });
  // B4：取消 lambda 传 QPointer 并判空。
  QPointer<QTimer> watchdogPtr(watchdog);
  connect(cancelBtn, &QPushButton::clicked, dialog,
          [state, watchdogPtr, finishAll] {
            if (!state->running) return;
            state->cancelled = true;
            if (watchdogPtr) watchdogPtr->stop();
            if (state->reply)
              state->reply->abort();  // finished 回调走取消收尾
            else
              finishAll();
          });
  connect(closeBtn, &QPushButton::clicked, dialog, &QDialog::accept);
  connect(startBtn, &QPushButton::clicked, dialog,
          [this, state, stagePtr, resultsPtr, startPtr, cancelPtr, closePtr,
           tick, runNext] {
            if (state->running) return;
            NetworkWatch::instance().checkBeforeRequest();
            if (property("tqShellOpRunning").toBool() || searchRunning_) {
              if (stagePtr)
                stagePtr->setText(uiTr(QStringLiteral("qt.netTestBusy")));
              return;
            }
            state->legs.clear();
            state->idx = 0;
            state->ok = 0;
            state->counted = 0;
            state->cancelled = false;
            lyriccore::SearchQuery query;
            query.title = "网络测试";  // 固定测试词，不用用户歌词
            if (!netTestDirectUrl_.isEmpty()) {
              NetTestLeg leg;
              leg.label = uiTr(QStringLiteral("qt.netTestDirectStage"))
                              .arg(QUrl(netTestDirectUrl_).host());
              leg.url = netTestDirectUrl_;
              state->legs << leg;
            } else {
              const lyriccore::SearchEngineKind order[] = {
                  lyriccore::SearchEngineKind::Baidu,
                  lyriccore::SearchEngineKind::Bing,
                  lyriccore::SearchEngineKind::DuckDuckGo,
                  lyriccore::SearchEngineKind::Google};
              for (const auto kind : order) {
                NetTestLeg leg;
                leg.kind = kind;
                leg.label = uiTr(QStringLiteral("qt.netTestDirectStage"))
                                .arg(SearchNetClient::engineLabel(kind));
                leg.url = SearchNetClient::buildUrl(
                    SearchNetClient::directUrlTemplate(kind), query, kind);
                state->legs << leg;
              }
            }
            NetTestLeg backup;
            backup.backup = true;
            backup.label = uiTr(QStringLiteral("qt.netTestBackupStage"));
            if (!netTestBackupUrl_.isEmpty()) {
              backup.url = netTestBackupUrl_;
            } else {
              QString base = searchNet_ ? searchNet_->config().fallbackBaseUrl
                                        : QString();
              base = base.trimmed();
              while (base.endsWith(QLatin1Char('/'))) base.chop(1);
              if (base.isEmpty()) {
                backup.skipped = true;
              } else if (SearchNetClient::isEnzonicSearchBase(base)) {
                backup.url = SearchNetClient::buildUrl(
                    base + QStringLiteral("/search-check?q=%1"), query,
                    backup.kind);
              } else {
                backup.url = SearchNetClient::buildUrl(
                    base + QStringLiteral("/web?q=%1&engine=%2"), query,
                    backup.kind);
              }
            }
            state->legs << backup;
            if (resultsPtr) resultsPtr->clear();
            state->running = true;
            state->total.restart();
            if (startPtr) startPtr->setEnabled(false);
            if (cancelPtr) cancelPtr->setEnabled(true);
            if (closePtr) closePtr->setEnabled(false);
            tick->start();
            (*runNext)();
          });
  return dialog;
}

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
    fillSongBasisPreviewOpt(opt);  // 全歌基准（批4集成 C⑥）
    fillNextLinePreviewOpt(pageIdx, opt);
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
  // 批4-A/E07 放大查看到头禁用翻页（此前点了关窗无反馈）。
  prev->setEnabled(pageIdx > 0);
  next->setEnabled(pageIdx + 1 < static_cast<int>(pages_.size()));
  auto* closeBtn = new QPushButton(uiTr(QStringLiteral("qt.closeBtn")), dialog);
  closeBtn->setObjectName(QStringLiteral("dialogClose"));
  connect(closeBtn, &QPushButton::clicked, dialog, &QDialog::accept);
  row->addWidget(prev);
  row->addWidget(next);
  row->addStretch();
  row->addWidget(closeBtn);
  layout->addLayout(row);
  return dialog;
}

void MainWindow::fillNextLinePreviewOpt(int pageIdx,
                                        PreviewCanvas::Options& opt) const {
  auto* on = adv_.extra.find("tqQtNextLine");
  if (!on || !on->isBool() || !on->boolValue || pageIdx < 0 ||
      pageIdx >= (int)pages_.size() || pages_[(size_t)pageIdx].isTitlePage)
    return;
  if (auto* v = adv_.extra.find("tqQtNextLineSize"); v && v->isNumber())
    opt.nextLineSize = v->numberValue;
  if (auto* v = adv_.extra.find("tqQtNextLineColor"); v && v->isString())
    opt.nextLineColor = QString::fromUtf8(v->stringValue);
  if (auto* v = adv_.extra.find("tqQtNextLinePos"); v && v->isString())
    opt.nextLinePos = QString::fromUtf8(v->stringValue);
  if (auto* v = adv_.extra.find("tqQtNextLineStrokeFollow");
      v && v->isBool())
    opt.nextLineStrokeFollow = v->boolValue;
  // 段末三档与导出共用 core 解析（beta.7）：auto/none/custom。
  std::map<std::string, std::string> custom, mode;
  if (auto* v = adv_.extra.find("tqQtNextLineCustom");
      v && v->isObject())
    for (const auto& [k, val] : v->objectValue)
      if (val.isString()) custom[k] = val.stringValue;
  if (auto* v = adv_.extra.find("tqQtNextLineMode"); v && v->isObject())
    for (const auto& [k, val] : v->objectValue)
      if (val.isString()) mode[k] = val.stringValue;
  opt.nextLine = QString::fromUtf8(lyriccore::resolveNextLineText(
      pages_, (size_t)pageIdx, custom, mode));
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
  fillSongBasisPreviewOpt(opt);  // 全歌基准（批4集成 C⑥）
  fillNextLinePreviewOpt(currentPreviewPage_, opt);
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
#include <QSaveFile>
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
  // 原子写（G8）：崩溃在写一半时旧草稿不被截断成损坏 JSON。
  QSaveFile f(draftFilePath());
  if (!f.open(QIODevice::WriteOnly)) return false;
  const QByteArray data = QJsonDocument(obj).toJson();
  if (f.write(data) != data.size()) return false;
  return f.commit();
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
  f.close();  // 必须先关文件再弹窗/清草稿：Windows 下文件打开时
              // QFile::remove 失败，选「否」删不掉草稿（Win CI 实证）
  const QString lyrics = obj.value(QStringLiteral("lyrics")).toString();
  const QString title = obj.value(QStringLiteral("title")).toString();
  if (lyrics.trimmed().isEmpty() && title.trimmed().isEmpty())
    return false;
  // G8 后半：重启询问恢复，不无条件 resurrect。仅真实运行（窗口
  // 已显示且自动落盘启用，main 启动路径）才弹窗；测试/未显示时
  // 直接恢复，保持既有调用口径。拒绝则清除草稿，不再反复询问。
  // 注：文案暂中文硬编码（与原恢复状态文案同口径，五语 key 需
  // i18n 文件配合，不在本批文件范围内，如实标注）。
  if (isVisible() && autoSaveEnabled_) {
    const QString savedAt =
        obj.value(QStringLiteral("savedAt")).toString();
    const auto answer = QMessageBox::question(
        this, QStringLiteral("恢复未保存草稿"),
        QStringLiteral("发现上次未正常关闭时留下的草稿%1%2，"
                       "要恢复吗？选「否」将删除这份草稿。")
            .arg(title.trimmed().isEmpty()
                     ? QString()
                     : QStringLiteral("《%1》").arg(title.trimmed()),
                 savedAt.isEmpty()
                     ? QString()
                     : QStringLiteral("（保存于 %1）").arg(savedAt)),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    if (answer != QMessageBox::Yes) {
      clearDraft();
      showStatus(QStringLiteral("已删除未保存草稿。"));
      return false;
    }
  }
  if (titleEdit_) titleEdit_->setText(title);
  if (artistEdit_)
    artistEdit_->setText(obj.value(QStringLiteral("artist")).toString());
  if (input_) input_->setPlainText(lyrics);
  pages_.clear();
  // 恢复后重分页（G8：此前只填输入框、预览为空）；歌词无法分页时
  // 保留原文供用户修改，恢复本身仍算成功。
  const bool paged = lyrics.trimmed().isEmpty() || runPipeline();
  showStatus(QStringLiteral("已恢复未保存草稿（%1）%2。")
                 .arg(obj.value(QStringLiteral("savedAt")).toString(),
                      paged ? QString()
                            : QStringLiteral("，请检查歌词后重新分页")));
  return true;
}
void MainWindow::clearDraft() {
  // 清草稿必须连带停掉防抖定时器：否则已排队的 800ms 保存会在清除
  // 后把草稿写回（正常关窗/恢复选「否」后 resurrect，Win CI 实证
  // services030 FAIL hasDraft）。关窗路径 saveSettingsNow 若再触发
  // 输入变更重排定时器，也由此一并停掉。
  if (draftTimer_) draftTimer_->stop();
  QFile::remove(draftFilePath());
}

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
  if (property("tqShellOpRunning").toBool() || searchRunning_) {
    showStatus(QStringLiteral("已有操作正在进行，请等它完成后再试。"));
    return false;
  }
  if ((pages_.empty() || property("tqInputDirty040").toBool()) &&
      !runPipeline())
    return false;
  // P1 空歌词拦截：不打印只有歌名的空 PDF 覆盖原文件。
  if (!lyriccore::hasExportableLyricPages(pages_)) {
    setErrorKey(QStringLiteral("qt.emptyLyrics"));
    return false;
  }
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
  // 打印无取消接口：忙碌帧如实标不可取消，结束报成败原因。
  const OpToken token = beginOpProgress(
      QStringLiteral("正在打印到 PDF…"), -1, 0, false);
  doc.print(&printer);
  const bool ok = QFileInfo(path).size() > 0;
  showStatus(ok ? QStringLiteral("已打印到 PDF：%1").arg(path)
                : QStringLiteral("打印到 PDF 失败：%1").arg(path));
  endOpFrame(token, ok ? OpOutcome::Ok : OpOutcome::Fail, statusText());
  return ok;
}
bool MainWindow::printLyrics() {
  if (property("tqShellOpRunning").toBool() || searchRunning_) {
    showStatus(QStringLiteral("已有操作正在进行，请等它完成后再试。"));
    return false;
  }
  if ((pages_.empty() || property("tqInputDirty040").toBool()) &&
      !runPipeline())
    return false;
  if (!lyriccore::hasExportableLyricPages(pages_)) {
    setErrorKey(QStringLiteral("qt.emptyLyrics"));
    return false;
  }
  QPrinter printer(QPrinter::HighResolution);
  QPrintDialog dialog(&printer, this);
  dialog.setWindowTitle(uiTr(QStringLiteral("qt.printLyricsTitle")));
  if (dialog.exec() != QDialog::Accepted) return false;
  QTextDocument doc;
  doc.setPlainText((titleEdit_ ? titleEdit_->text() : QString()) +
                   QStringLiteral("\n\n") + previewText());
  doc.print(&printer);
  showStatus(QStringLiteral("已发送到打印机。"));
  return true;
}
