// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include <QLineEdit>
#include <QAction>
#include <QButtonGroup>
#include <QFileDialog>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QProgressBar>
#include <QTimer>
#include <QApplication>
#include <QResizeEvent>
#include <QKeySequence>
#include <QPlainTextEdit>
#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QStackedWidget>
#include <QStatusBar>
#include <QVBoxLayout>
#include "lyriccore/i18n.hpp"
#include "lyriccore/ui_theme.hpp"
#include "help_tip.hpp"
#include "ui_style.hpp"

// 外壳：导航/页栈/菜单/状态栏/整窗打磨 + 界面主题。9 页构建与各模块
// 方法在 mainwindow_<模块>.cpp，共享状态见 mainwindow.hpp 分组注释。
MainWindow::MainWindow(QWidget* parent): QMainWindow(parent) {
setWindowTitle(QStringLiteral("Pro Pages tool"));
// 中央区底为液态玻璃模糊层（GlassBackdrop 真模糊 body 背景），
auto* central = new uistyle::GlassBackdrop(this);
auto* layout = new QVBoxLayout(central);
// 9 模块导航（与 Electron 版对应）
auto* nav = new QHBoxLayout();
auto* navGroup = new QButtonGroup(central);
navGroup->setExclusive(true);
auto* stack = new QStackedWidget(central);
stackWidget_ = stack;
setAcceptDrops(true);  // 拖放导入（txt/字幕/图片/PDF/歌库 json）
const char* modules[] = {"导入","校对","拆页","字体","段落","样式","翻译·拼音","分页预览","歌库"};
for (int i = 0; i < 9; ++i) {
auto* btn = new QPushButton(QString::fromUtf8(modules[i]), central);
btn->setObjectName(QStringLiteral("nav%1").arg(i));
btn->setProperty("class", "modtab");
btn->setCheckable(true);
btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
if (i == 0) btn->setChecked(true);
navGroup->addButton(btn, i);
nav->addWidget(btn);
connect(btn, &QPushButton::clicked, stack, [stack, i] { stack->setCurrentIndex(i);});
}
layout->addLayout(nav);
stack->addWidget(buildImportPage(stack));
// preview_ 创建时机与拆分前一致（导入页之后、其余页之前），
// 只是构建函数在分页预览模块文件里；objectName/父子关系不变。
preview_ = new QListWidget(stack); preview_->setObjectName("pagePreview");
stack->addWidget(buildProofPage(stack));
stack->addWidget(buildSplitPage(stack));
stack->addWidget(buildFontPage(stack));
stack->addWidget(buildParaPage(stack));
stack->addWidget(buildStylePage(stack));
stack->addWidget(buildTranslatePage(stack));
stack->addWidget(buildPreviewPage(stack));
stack->addWidget(buildLibraryPage(stack));
layout->addWidget(stack);
setCentralWidget(central);
status_ = new QLabel(this);
status_->setObjectName("statusLabel");
status_->setWordWrap(false);
status_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
status_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
status_->setMinimumHeight(QFontMetrics(font()).height() + 10);
statusBar()->setMinimumHeight(QFontMetrics(font()).height() + 14);
statusBar()->addWidget(status_, 1);
// 长操作进度条（1.1.1）：忙碌动画或百分比，空闲隐藏。
opProgress_ = new QProgressBar(this);
opProgress_->setObjectName("opProgress");
opProgress_->setFixedWidth(180);
opProgress_->setTextVisible(true);
opProgress_->setVisible(false);
statusBar()->addPermanentWidget(opProgress_);
opTimer_ = new QTimer(this);
opTimer_->setInterval(500);
connect(opTimer_, &QTimer::timeout, this,
        [this] { refreshOpProgressLabel(); });
// 菜单：文件/歌词/编辑/视图/语言/帮助（0.2.0 补齐空项；文案过审
// 叫法：备用线路/网络工具）。动作 objectName 供 i18n 按名重译。
auto mkAction = [this](QMenu* menu, const char* name, const QString& text,
                       const QKeySequence& shortcut, auto fn) {
  auto* a = menu->addAction(text, this, fn);
  a->setObjectName(QLatin1String(name));
  if (!shortcut.isEmpty()) a->setShortcut(shortcut);
  return a;
};
auto* fileMenu = menuBar()->addMenu(QStringLiteral("文件"));
mkAction(fileMenu, "menuImport", QStringLiteral("导入文件…"),
         QKeySequence::Open, [this] {
  const QString path = QFileDialog::getOpenFileName(
      this, uiTr(QStringLiteral("qt.importLyricsFile")), QString(),
      uiTr(QStringLiteral("qt.filterLyrics")));
  if (!path.isEmpty()) importFile(path);
});
recentMenu_ = fileMenu->addMenu(QStringLiteral("最近文件"));
recentMenu_->setObjectName(QStringLiteral("recentMenu"));
rebuildRecentMenu();
mkAction(fileMenu, "menuImportPro", QStringLiteral("导入.pro…"),
         QKeySequence(), [this] {
  const QString path = QFileDialog::getOpenFileName(
      this, QStringLiteral("导入 ProPresenter 文件"), QString(),
      QStringLiteral("ProPresenter (*.pro)"));
  if (!path.isEmpty()) importProFile(path);
});
mkAction(fileMenu, "menuImportProTheme", QStringLiteral("导入主题样式…"),
         QKeySequence(), [this] {
  const QString path = QFileDialog::getOpenFileName(
      this, QStringLiteral("导入主题样式"), QString(),
      QStringLiteral("ProPresenter Theme (*.proTheme *.protheme)"));
  if (!path.isEmpty()) importProThemeFile(path);
});
fileMenu->addSeparator();
mkAction(fileMenu, "menuExportTxt", QStringLiteral("导出.txt…"),
         QKeySequence(), [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportTxtBtn")), titleEdit_->text() + QStringLiteral(".txt"),
      uiTr(QStringLiteral("qt.filterText")));
  if (!path.isEmpty()) exportTxtTo(path);
});
mkAction(fileMenu, "menuExportPro", QStringLiteral("导出.pro…"),
         QKeySequence(), [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportProBtn")), titleEdit_->text() + QStringLiteral(".pro"),
      QStringLiteral("ProPresenter (*.pro)"));
  if (!path.isEmpty()) exportProTo(path);
});
mkAction(fileMenu, "menuExportPptx", QStringLiteral("导出.pptx…"),
         QKeySequence(), [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportPptxBtn")), titleEdit_->text() + QStringLiteral(".pptx"),
      QStringLiteral("PowerPoint (*.pptx)"));
  if (!path.isEmpty()) exportPptxTo(path);
});
mkAction(fileMenu, "menuExportProTheme",
         QStringLiteral("导出.proTheme（各页分别文件）…"), QKeySequence(),
         [this] {
  const QString dir = QFileDialog::getExistingDirectory(
      this, uiTr(QStringLiteral("qt.chooseExportDir")));
  if (!dir.isEmpty()) exportProThemeTo(dir);
});
mkAction(fileMenu, "menuExportProBundle", QStringLiteral("导出.probundle…"),
         QKeySequence(), [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, QStringLiteral("导出 .probundle"),
      titleEdit_->text() + QStringLiteral(".probundle"),
      QStringLiteral("ProPresenter Bundle (*.probundle)"));
  if (!path.isEmpty()) exportProBundleTo(path);
});
fileMenu->addSeparator();
mkAction(fileMenu, "menuPrint", QStringLiteral("打印歌词…"),
         QKeySequence::Print, [this] { printLyrics(); });
fileMenu->addSeparator();
mkAction(fileMenu, "menuQuit", QStringLiteral("退出"), QKeySequence::Quit,
         [this] { close(); });
// 歌词菜单（原空项补齐）
auto* lyricsMenu = menuBar()->addMenu(QStringLiteral("歌词"));
mkAction(lyricsMenu, "menuRunPipeline", QStringLiteral("清理并分页预览"),
         QKeySequence(Qt::CTRL | Qt::Key_Return),
         [this] { runPipeline(); });
mkAction(lyricsMenu, "menuClean", QStringLiteral("智能清理"),
         QKeySequence(), [this] { applyCleanEntry(QStringLiteral("clean")); });
mkAction(lyricsMenu, "menuSheet", QStringLiteral("谱面过滤＋分组"),
         QKeySequence(), [this] { applyCleanEntry(QStringLiteral("sheet")); });
mkAction(lyricsMenu, "menuOrganize", QStringLiteral("智能整理结构"),
         QKeySequence(),
         [this] { applyCleanEntry(QStringLiteral("organize")); });
lyricsMenu->addSeparator();
mkAction(lyricsMenu, "menuCopyPaged", QStringLiteral("复制分页文本"),
         QKeySequence(), [this] { copyPagedText(); });
mkAction(lyricsMenu, "menuSaveLibrary", QStringLiteral("保存当前歌到歌库"),
         QKeySequence(Qt::CTRL | Qt::Key_S),
         [this] { saveCurrentToLibrary(); });
mkAction(lyricsMenu, "menuSemantic", QStringLiteral("疑似错字检查"),
         QKeySequence(), [this] {
           runSemanticCheck();
           createSemanticDialog()->exec();
         });
lyricsMenu->addSeparator();
mkAction(lyricsMenu, "menuAdvanced", QStringLiteral("高级设置…"),
         QKeySequence(), [this] { createAdvancedSettingsDialog()->exec(); });
mkAction(lyricsMenu, "menuPresets", QStringLiteral("设置预设…"),
         QKeySequence(), [this] { createPresetsDialog()->exec(); });
lyricsMenu->addSeparator();
mkAction(lyricsMenu, "menuDemo", QStringLiteral("载入示例"),
         QKeySequence(), [this] { loadDemoSong(); });
// 编辑菜单（原空项补齐）：撤销/重做/剪切/复制/粘贴/全选作用于
// 当前焦点文本框，无焦点时作用于歌词输入框；查找/替换打开对话框。
auto* editMenu = menuBar()->addMenu(QStringLiteral("编辑"));
auto focusedEdit = [this]() -> QPlainTextEdit* {
  if (auto* e = qobject_cast<QPlainTextEdit*>(focusWidget())) return e;
  return input_;
};
mkAction(editMenu, "menuUndo", QStringLiteral("撤销"), QKeySequence::Undo,
         [focusedEdit] { if (auto* e = focusedEdit()) e->undo(); });
mkAction(editMenu, "menuRedo", QStringLiteral("重做"), QKeySequence::Redo,
         [focusedEdit] { if (auto* e = focusedEdit()) e->redo(); });
editMenu->addSeparator();
mkAction(editMenu, "menuCut", QStringLiteral("剪切"), QKeySequence::Cut,
         [focusedEdit] { if (auto* e = focusedEdit()) e->cut(); });
mkAction(editMenu, "menuCopy", QStringLiteral("复制"), QKeySequence::Copy,
         [focusedEdit] { if (auto* e = focusedEdit()) e->copy(); });
mkAction(editMenu, "menuPaste", QStringLiteral("粘贴"), QKeySequence::Paste,
         [focusedEdit] { if (auto* e = focusedEdit()) e->paste(); });
mkAction(editMenu, "menuSelectAll", QStringLiteral("全选"),
         QKeySequence::SelectAll,
         [focusedEdit] { if (auto* e = focusedEdit()) e->selectAll(); });
editMenu->addSeparator();
mkAction(editMenu, "menuFind", QStringLiteral("查找…"), QKeySequence::Find,
         [this] { createFindReplaceDialog()->exec(); });
mkAction(editMenu, "menuReplace", QStringLiteral("查找替换…"),
         QKeySequence(Qt::CTRL | Qt::Key_H),
         [this] { createFindReplaceDialog()->exec(); });
// 视图菜单：5 界面主题 + 预览缩放/全屏
auto* viewMenu = menuBar()->addMenu(QStringLiteral("视图"));
auto* themeSub = viewMenu->addMenu(QStringLiteral("界面主题"));
themeSub->setObjectName(QStringLiteral("menuThemeSub"));
for (const auto& t : lyriccore::builtinUiThemes()) {
  const QString id = QString::fromUtf8(t.id);
  auto* a = themeSub->addAction(QString::fromUtf8(t.nameZh), this,
                                [this, id]{ setUiThemeId(id); });
  a->setObjectName(QStringLiteral("menuUiTheme_") + id);
}
viewMenu->addSeparator();
auto* zoomSub = viewMenu->addMenu(QStringLiteral("预览缩放"));
zoomSub->setObjectName(QStringLiteral("menuZoomSub"));
mkAction(zoomSub, "menuZoomIn", QStringLiteral("预览放大"),
         QKeySequence::ZoomIn,
         [this] { setPreviewZoom(previewZoom_ * 1.2); });
mkAction(zoomSub, "menuZoomOut", QStringLiteral("预览缩小"),
         QKeySequence::ZoomOut,
         [this] { setPreviewZoom(previewZoom_ / 1.2); });
mkAction(zoomSub, "menuZoomReset", QStringLiteral("预览缩放重置"),
         QKeySequence(Qt::CTRL | Qt::Key_0),
         [this] { setPreviewZoom(1.0); });
viewMenu->addSeparator();
mkAction(viewMenu, "menuPresent", QStringLiteral("演示（输出屏幕）…"),
         QKeySequence(Qt::Key_F5),
         [this] { createPresentDialog()->exec(); });
auto* bgSub = viewMenu->addMenu(QStringLiteral("预览背景"));
bgSub->setObjectName(QStringLiteral("menuBgSub"));
mkAction(bgSub, "menuBgVideo", QStringLiteral("预览背景视频…"),
         QKeySequence(), [this] {
  const QString path = QFileDialog::getOpenFileName(
      this, QStringLiteral("选择背景视频"), QString(),
      QStringLiteral("Video (*.mp4 *.mov)"));
  if (!path.isEmpty()) setPreviewBackgroundVideo(path);
});
mkAction(bgSub, "menuBgVideoToggle", QStringLiteral("背景视频播放/暂停"),
         QKeySequence(), [this] { toggleBackgroundVideo(); });
mkAction(bgSub, "menuBgVideoClear", QStringLiteral("清除背景视频"),
         QKeySequence(), [this] { setPreviewBackgroundVideo(QString()); });
viewMenu->addSeparator();
mkAction(viewMenu, "menuFullScreen", QStringLiteral("全屏"),
         QKeySequence(Qt::Key_F11), [this] { toggleFullScreen(); });
auto* langMenu = menuBar()->addMenu(QStringLiteral("语言"));
for (auto lang : lyriccore::allUiLangs()) {
  const QString code = QString::fromUtf8(lyriccore::uiLangCode(lang));
  langMenu->addAction(code, this, [this, code]{ setUiLangCode(code); });
}
auto* helpMenu = menuBar()->addMenu(QStringLiteral("帮助"));
mkAction(helpMenu, "menuUsage", QStringLiteral("使用说明"),
         QKeySequence(Qt::Key_F1),
         [this] { createUsageDialog()->exec(); });
mkAction(helpMenu, "menuRunLog", QStringLiteral("运行日志"),
         QKeySequence(), [this] { createRunLogDialog()->exec(); });
helpMenu->addSeparator();
auto* updateSub = helpMenu->addMenu(QStringLiteral("更新"));
updateSub->setObjectName(QStringLiteral("menuUpdateSub"));
auto* checkUpdateAction = mkAction(
    updateSub, "checkUpdateAction", QStringLiteral("检查更新"),
    QKeySequence(), [this] { checkForUpdates(); });
(void)checkUpdateAction;
mkAction(updateSub, "menuDownloadUpdate", QStringLiteral("下载更新"),
         QKeySequence(), [this] {
           const QString dir = QFileDialog::getExistingDirectory(
               this, QStringLiteral("选择更新包保存文件夹"));
           if (!dir.isEmpty()) downloadUpdateTo(dir);
         });
helpMenu->addSeparator();
auto* feedbackSub = helpMenu->addMenu(QStringLiteral("反馈"));
feedbackSub->setObjectName(QStringLiteral("menuFeedbackSub"));
mkAction(feedbackSub, "feedbackAction", QStringLiteral("意见反馈"),
         QKeySequence(), [this] { openFeedbackDialog(); });
mkAction(feedbackSub, "menuFeedbackList", QStringLiteral("我的反馈 / 回执"),
         QKeySequence(), [this] { createFeedbackListDialog()->exec(); });
helpMenu->addSeparator();
auto* ocrSub = helpMenu->addMenu(QStringLiteral("OCR"));
ocrSub->setObjectName(QStringLiteral("menuOcrSub"));
mkAction(ocrSub, "menuOcrPacks", QStringLiteral("OCR 语言包"),
         QKeySequence(), [this] { createOcrPacksDialog()->exec(); });
mkAction(ocrSub, "menuOcrEngine", QStringLiteral("OCR 引擎设置"),
         QKeySequence(), [this] { createOcrEngineDialog()->exec(); });
helpMenu->addSeparator();
auto* syncSub = helpMenu->addMenu(QStringLiteral("歌库同步"));
syncSub->setObjectName(QStringLiteral("menuSyncSub"));
mkAction(syncSub, "menuGithubSync", QStringLiteral("GitHub 歌库同步"),
         QKeySequence(), [this] { createGithubSyncDialog()->exec(); });
mkAction(syncSub, "menuCentralLibrary", QStringLiteral("中央共享歌库"),
         QKeySequence(), [this] { createCentralLibraryDialog()->exec(); });
mkAction(updateSub, "menuEnzonicUsage", QStringLiteral("备用线路流量"),
         QKeySequence(), [this] { createEnzonicUsageDialog()->exec(); });
helpMenu->addSeparator();
mkAction(helpMenu, "menuAbout", QStringLiteral("关于"),
         QKeySequence(), [this] { createAboutDialog()->exec(); });
setUiThemeId(uiTheme_);
// 视觉打磨：整窗边距/间距、导航胶囊间距、内容区最小高度（对照 Electron
// 卡片布局；offscreen 截图核对见 tests theme_shots/lang_shots）。
layout->setContentsMargins(12, 10, 12, 10);
layout->setSpacing(10);
nav->setSpacing(6);
for (auto* l : findChildren<QLayout*>()) {
  if (l == layout || l == nav) continue;
  l->setContentsMargins(12, 10, 12, 10);
  l->setSpacing(8);
}
for (int i = 0; i < 9; ++i)
  if (auto* b = findChild<QPushButton*>(QStringLiteral("nav%1").arg(i)))
    b->setMinimumHeight(38);
for (auto* b : findChildren<QPushButton*>()) b->setMinimumHeight(34);
// 各页布局排查（1.1.1）：数字框/下拉不再全宽拉满，问号紧跟控件。
for (auto* sp : findChildren<QSpinBox*>()) sp->setMaximumWidth(220);
for (auto* sp : findChildren<QDoubleSpinBox*>()) sp->setMaximumWidth(240);
for (auto* cb : findChildren<QComboBox*>()) cb->setMaximumWidth(480);
input_->setMinimumHeight(240);
preview_->setMinimumHeight(180);
if (previewDetail_) previewDetail_->setMinimumHeight(0);  // 0.2.0 画布为主预览，详情小字
resize(1320, 800);  // 9 胶囊在 Windows 字体度量下不溢出（CI 实证）
// 自动落盘接线：设置类控件变更防抖保存（启用前 schedule 为无操作）
for (auto* c : findChildren<QCheckBox*>())
  connect(c, &QCheckBox::toggled, this,
          [this](bool) { scheduleAutoSave(); });
for (const char* n : {"decorationCombo", "alignCombo", "fontCombo",
                      "targetLangCombo"})
  if (auto* cb = findChild<QComboBox*>(QLatin1String(n)))
    connect(cb, &QComboBox::currentIndexChanged, this,
            [this](int) { scheduleAutoSave(); });
for (const char* n : {"maxCharsSpin", "maxLinesSpin"})
  if (auto* sp = findChild<QSpinBox*>(QLatin1String(n)))
    connect(sp, &QSpinBox::valueChanged, this,
            [this](int) { scheduleAutoSave(); });
for (const char* n : {"zhSizeSpin", "lineHeightSpin"})
  if (auto* sp = findChild<QDoubleSpinBox*>(QLatin1String(n)))
    connect(sp, &QDoubleSpinBox::valueChanged, this,
            [this](double) { scheduleAutoSave(); });
setupContextMenusAndAccessibility();
retranslateUi();
// ❓ 悬浮教程（1.1.0）：九模块+各页主要功能按钮后加问号，悬浮/点击
// 显示五语说明；全局监听让之后打开的对话框（OCR 设置/高级设置等）
// 自动接入。语言提供者读 uiLang_，切语言后下一次悬浮即新语言。
helptip::installGlobal([this] { return uiLang_; });
helptip::installAll(this, [this] { return uiLang_; });
// ❓ 包装后导航胶囊可收缩，避免最小窗口宽被 9 个问号撑大（窗口记忆 1111 宽可恢复）
for (int i = 0; i < 9; ++i)
  if (auto* b = findChild<QPushButton*>(QStringLiteral("nav%1").arg(i))) {
    b->setMinimumWidth(0);
    b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    if (auto* w = b->parentWidget()) w->setMinimumWidth(0);
  }
}

void MainWindow::fitNavText() {
  // 胶囊导航不溢出：长语言（en/ja/ko 模块名）按可用宽缩字号，下限 7pt（Windows 度量更宽），
  // 全文保留在 tooltip。可用宽按窗口宽均分 9 格估算（边距+间距扣除）。
  // 每格另扣 ❓ 按钮宽（24+间距4），避免长语言模块名溢出胶囊。
  const int avail = qMax(60, (width() - 24 - 8 * 8 - 9 * 28) / 9 - 20);
  int pt = 13;
  for (; pt > 4; --pt) {
    QFont f = font();
    f.setPointSize(pt);
    f.setBold(true);
    const QFontMetrics fm(f);
    bool fits = true;
    for (int i = 0; i < 9; ++i) {
      auto* b = findChild<QPushButton*>(QStringLiteral("nav%1").arg(i));
      if (b && fm.horizontalAdvance(QString(b->text()).replace(QStringLiteral("&&"), QStringLiteral("&"))) > avail) fits = false;
    }
    if (fits) break;
  }
  for (int i = 0; i < 9; ++i) {
    auto* b = findChild<QPushButton*>(QStringLiteral("nav%1").arg(i));
    if (!b) continue;
    QFont f = b->font();
    f.setPointSize(pt);
    b->setFont(f);
    b->setToolTip(b->text());
  }
}
bool MainWindow::opProgressVisible() const {
  return opProgress_ && opProgress_->isVisible();
}
QString MainWindow::opElapsedSuffix() const {
  if (!opElapsed_.isValid()) return QString();
  const double sec = opElapsed_.elapsed() / 1000.0;
  return QStringLiteral(" · ") +
         uiTr(QStringLiteral("qt.progressElapsed"))
             .arg(QString::number(sec, 'f', sec < 10 ? 1 : 0));
}
MainWindow::OpProgressGuard::~OpProgressGuard() {
  if (w)
    w->endOpProgress(ok, finalText.isEmpty() ? w->statusText() : finalText);
}
void MainWindow::refreshOpProgressLabel() {
  if (!opActive_) return;
  setStatusLabel(opStageText_ +
                 (opSpeedText_.isEmpty()
                      ? QString()
                      : QStringLiteral(" · ") + opSpeedText_) +
                 opElapsedSuffix());
  if (searchProgressLabel_ && !searchSourceStatuses_.isEmpty())
    searchProgressLabel_->setText(searchSourceStatusText());
}
void MainWindow::beginOpProgress(const QString& stageText, int done,
                                 int total) {
  opActive_ = true;
  opSpeedText_.clear();
  opElapsed_.restart();
  if (status_) status_->setStyleSheet(QString());
  updateOpProgress(stageText, done, total);
  if (opTimer_) opTimer_->start();
}
void MainWindow::updateOpProgress(const QString& stageText, int done,
                                  int total) {
  if (!opActive_) {  // 未 begin 时自动开始（各长操作入口容错）
    opActive_ = true;
    opElapsed_.restart();
    if (opTimer_) opTimer_->start();
  }
  opStageText_ = stageText;
  opDone_ = done;
  opTotal_ = total;
  if (opProgress_) {
    opProgress_->setVisible(true);
    if (done >= 0 && total > 0) {
      opProgress_->setRange(0, total);
      opProgress_->setValue(qMin(done, total));
      opProgress_->setFormat(QStringLiteral("%p%"));
    } else {
      opProgress_->setRange(0, 0);  // 忙碌动画
      opProgress_->setFormat(QString());
    }
  }
  refreshOpProgressLabel();
  // 事件循环泵送：同步长操作阶段间界面可响应（暂停/停止即时反馈）。
  QApplication::processEvents();
}
void MainWindow::endOpProgress(bool ok, const QString& finalText) {
  const QString elapsed = opElapsedSuffix();
  opActive_ = false;
  if (opTimer_) opTimer_->stop();
  if (opProgress_) {
    if (opTotal_ > 0) {
      opProgress_->setRange(0, opTotal_);
      opProgress_->setValue(opTotal_);
    }
    opProgress_->setVisible(false);
  }
  if (status_)
    status_->setStyleSheet(ok ? QStringLiteral("color:#1a7f37")
                              : QStringLiteral("color:#c0392b"));
  if (!finalText.isEmpty()) {
    opStageText_ = finalText;
    setStatusLabel(finalText + elapsed);
  }
}
void MainWindow::setStatusLabel(const QString& msg) {
  statusFullText_ = msg;
  if (!status_) return;
  status_->setToolTip(msg);
  const int avail = qMax(80, qMax(status_->width(), width() - 32));
  status_->setText(QFontMetrics(status_->font())
                       .elidedText(msg, Qt::ElideRight, avail));
}
void MainWindow::resizeEvent(QResizeEvent* event) {
  QMainWindow::resizeEvent(event);
  fitNavText();
  if (!statusFullText_.isEmpty()) setStatusLabel(statusFullText_);
}

void MainWindow::setUiThemeId(const QString& id) {
  const auto& t = lyriccore::uiThemeOrDefault(id.toUtf8().toStdString());
  uiTheme_ = QString::fromUtf8(t.id);
  // 对齐后的 5 主题色值/渐变/液态玻璃 chrome/胶囊按钮配套（ui_style）
  setStyleSheet(uistyle::styleSheetForTheme(t));
  if (auto* glass = findChild<uistyle::GlassBackdrop*>(
          QStringLiteral("glassBackdrop")))
    glass->setGlassTheme(t);
  scheduleAutoSave();
}

