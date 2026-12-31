// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include <QLineEdit>
#include <QAction>
#include <QActionGroup>
#include <QButtonGroup>
#include <QFileDialog>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QProgressBar>
#include <QPointer>
#include <QTimer>
#include <QApplication>
#include <QResizeEvent>
#include <QKeySequence>
#include <QPlainTextEdit>
#include <QCheckBox>
#include <QDialog>
#include <QComboBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QScrollArea>
#include <QStyle>
#include <QStackedWidget>
#include <QStatusBar>
#include <QThread>
#include <QEventLoop>
#include <QVBoxLayout>
#include <memory>
#include <cstdio>
#include "lyriccore/i18n.hpp"
#include "lyriccore/library_ops.hpp"
#include <QShortcut>
#include "lyriccore/ui_theme.hpp"
#include "help_tip.hpp"
#include "ui_style.hpp"

// 外壳：顶栏/导航/页栈/底部导出栏/菜单/状态栏/整窗打磨 + 界面主题。
// 9 页构建与各模块方法在 mainwindow_<模块>.cpp，共享状态见
// mainwindow.hpp 分组注释。批2-A（2026-12-21）界面结构对齐网页版：
// 顶栏（标题+使用说明/反馈+语言/界面主题入口）、9 模块胶囊导航
// （小窗口横向滚动不截断）、各页滚动区（分页预览除外，画布铺满）、
// 底部导出栏常驻（页数/画布状态+复制分页+四格式导出，任何模块可达）。

// beta.6 启动进度钩子（main 装、构造各段回报启动屏）
namespace { MainWindow::StartupProgressFn g_startupHook; }
void MainWindow::setStartupProgressHook(StartupProgressFn fn) { g_startupHook = std::move(fn); }
bool MainWindow::startupDeferHeavyWork() { return static_cast<bool>(g_startupHook); }
MainWindow::MainWindow(QWidget* parent): QMainWindow(parent) {
// 批4集成性能：启动分段计时（TQ_STARTUP_TIMING=1 时 stderr 输出
// 各段 ms，默认关；定位构造热点用，不改行为）。
QElapsedTimer tqBoot;
const bool tqTiming =
    qEnvironmentVariableIntValue("TQ_STARTUP_TIMING") != 0;
if (tqTiming) tqBoot.start();
auto tqMark = [&](const char* seg) {
  if (tqTiming)
    std::fprintf(stderr, "[startup] %-18s %7.1f ms\n", seg,
                 tqBoot.nsecsElapsed() / 1e6);
  if (g_startupHook) {  // beta.6：阶段文案+进度给启动屏并泵一帧动画
    static const struct { const char* seg; const char* text; int pct; } kStages[] = {
      {"shell+nav","正在准备界面…",12},{"page0-import","正在加载导入…",22},
      {"page2-split","正在加载拆页…",34},{"page3-font","正在加载字体…",44},
      {"page5-style","正在加载样式…",54},{"page6-translate","正在加载翻译·拼音…",64},
      {"page7-preview","正在加载分页预览…",72},{"page8-library","正在加载歌库…",80},
      {"menus","正在准备菜单…",88},{"retranslate","正在应用语言…",94},
      {"shell-texts","即将完成…",97}};
    for (const auto& st : kStages)
      if (qstrcmp(seg, st.seg) == 0) { g_startupHook(QString::fromUtf8(st.text), st.pct); break; }
  }
};
setWindowTitle(QStringLiteral("Pro Pages tool"));
// 中央区底为液态玻璃模糊层（GlassBackdrop 真模糊 body 背景），
auto* central = new uistyle::GlassBackdrop(this);
auto* layout = new QVBoxLayout(central);
layout->setObjectName(QStringLiteral("shellLayout"));
setAcceptDrops(true);  // 拖放导入（txt/字幕/图片/PDF/歌库 json）
// 导出动作（文件菜单与底部导出栏共用同一入口，口径一致）
auto doExportTxt = [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportTxtBtn")),
      titleEdit_->text() + QStringLiteral(".txt"),
      uiTr(QStringLiteral("qt.filterText")));
  if (!path.isEmpty()) exportTxtTo(path);
};
auto doExportPro = [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportProBtn")),
      titleEdit_->text() + QStringLiteral(".pro"),
      QStringLiteral("ProPresenter (*.pro)"));
  if (!path.isEmpty()) exportProTo(path);
};
auto doExportPptx = [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportPptxBtn")),
      titleEdit_->text() + QStringLiteral(".pptx"),
      QStringLiteral("PowerPoint (*.pptx)"));
  if (!path.isEmpty()) exportPptxTo(path);
};
auto doExportProTheme = [this] {
  const QString dir = QFileDialog::getExistingDirectory(
      this, uiTr(QStringLiteral("qt.chooseExportDir")));
  if (!dir.isEmpty()) exportProThemeTo(dir);
};
// ---- 顶栏：标题 + 使用说明/反馈 + 界面主题/语言入口（对齐网页版）----
auto* topBar = new QHBoxLayout();
topBar->setObjectName(QStringLiteral("topBarLayout"));
auto* topTitle = new QLabel(central);
topTitle->setObjectName(QStringLiteral("topTitle"));
{ QFont f = topTitle->font(); f.setPointSize(15); f.setBold(true);
  topTitle->setFont(f); }
topBar->addWidget(topTitle);
topBar->addStretch();
auto* topUsage = new QPushButton(central);
topUsage->setObjectName(QStringLiteral("topUsage"));
connect(topUsage, &QPushButton::clicked, this,
        [this] { createUsageDialog()->exec(); });
topBar->addWidget(topUsage);
// 批3-E：网络测试入口（网页版顺序 说明/网络测试/反馈，审计 B17）
auto* topNetTest = new QPushButton(central);
topNetTest->setObjectName(QStringLiteral("topNetTest"));
connect(topNetTest, &QPushButton::clicked, this,
        [this] { createNetworkTestDialog()->exec(); });
topBar->addWidget(topNetTest);
auto* topFeedback = new QPushButton(central);
topFeedback->setObjectName(QStringLiteral("topFeedback"));
connect(topFeedback, &QPushButton::clicked, this,
        [this] { openFeedbackDialog(); });
topBar->addWidget(topFeedback);
auto* topThemeBtn = new QPushButton(central);
topThemeBtn->setObjectName(QStringLiteral("topThemeBtn"));
topBar->addWidget(topThemeBtn);
auto* topLangBtn = new QPushButton(central);
topLangBtn->setObjectName(QStringLiteral("topLangBtn"));
topBar->addWidget(topLangBtn);
layout->addLayout(topBar);
// ---- 9 模块导航胶囊（与 Electron 版对应；小窗口横向滚动）----
auto* navContent = new QWidget(central);
navContent->setObjectName(QStringLiteral("navContent"));
auto* nav = new QHBoxLayout(navContent);
nav->setObjectName(QStringLiteral("navLayout"));
nav->setContentsMargins(0, 0, 0, 0);
auto* navGroup = new QButtonGroup(central);
navGroup->setExclusive(true);
auto* stack = new QStackedWidget(central);
stackWidget_ = stack;
const char* modules[] = {"导入","校对","拆页","字体","段落","样式","翻译·拼音","分页预览","歌库"};
// 批3-E 导航图标（审计 B16：图标+文字、无序号；系统标准图标，
// Win/Mac 原生渲染，不依赖 emoji 字体）。顺序同 9 模块。
const QStyle::StandardPixmap kNavIcons[9] = {
    QStyle::SP_ArrowDown,          // 导入
    QStyle::SP_DialogApplyButton,  // 校对
    QStyle::SP_FileDialogListView, // 拆页
    QStyle::SP_FileDialogInfoView, // 字体
    QStyle::SP_FileDialogDetailedView,  // 段落
    QStyle::SP_DialogResetButton,  // 样式
    QStyle::SP_MessageBoxInformation,   // 翻译·拼音
    QStyle::SP_MediaPlay,          // 分页预览
    QStyle::SP_DirIcon};           // 歌库
for (int i = 0; i < 9; ++i) {
auto* btn = new QPushButton(QString::fromUtf8(modules[i]), navContent);
btn->setIcon(style()->standardIcon(kNavIcons[i]));
btn->setIconSize(QSize(16, 16));
btn->setObjectName(QStringLiteral("nav%1").arg(i));
btn->setProperty("class", "modtab");
btn->setCheckable(true);
btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
if (i == 0) btn->setChecked(true);
navGroup->addButton(btn, i);
nav->addWidget(btn);
connect(btn, &QPushButton::clicked, stack, [stack, i] { stack->setCurrentIndex(i);});
}
auto* navScroll = new QScrollArea(central);
navScroll->setObjectName(QStringLiteral("navScroll"));
navScroll->setWidgetResizable(true);
navScroll->setFrameShape(QFrame::NoFrame);
navScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
navScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
navScroll->setStyleSheet(QStringLiteral(
    "QScrollArea{background:transparent;border:none}"));
navScroll->viewport()->setAutoFillBackground(false);
navContent->setAutoFillBackground(false);
navContent->setStyleSheet(
    QStringLiteral("QWidget#navContent{background:transparent}"));
navScroll->setWidget(navContent);
layout->addWidget(navScroll);
// ---- 9 页：除分页预览外套滚动区，小窗口滚动不截断（审计 B34）----
QWidget* pages[9];
tqMark("shell+nav");
pages[0] = buildImportPage(stack);
tqMark("page0-import");
// preview_ 创建时机与拆分前一致（导入页之后、其余页之前），
// 只是构建函数在分页预览模块文件里；objectName/父子关系不变。
preview_ = new QListWidget(stack); preview_->setObjectName("pagePreview");
pages[1] = buildProofPage(stack);
tqMark("page1-proof");
pages[2] = buildSplitPage(stack);
tqMark("page2-split");
pages[3] = buildFontPage(stack);
tqMark("page3-font");
pages[4] = buildParaPage(stack);
tqMark("page4-para");
pages[5] = buildStylePage(stack);
tqMark("page5-style");
pages[6] = buildTranslatePage(stack);
tqMark("page6-translate");
pages[7] = buildPreviewPage(stack);
tqMark("page7-preview");
pages[8] = buildLibraryPage(stack);
tqMark("page8-library");
for (int i = 0; i < 9; ++i) {
  if (i == 7) {  // 分页预览：画布铺满，不套滚动区（工具行自适应）
    stack->addWidget(pages[i]);
    continue;
  }
  auto* scroll = new QScrollArea(stack);
  scroll->setObjectName(QStringLiteral("pageScroll%1").arg(i));
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  scroll->setStyleSheet(QStringLiteral(
      "QScrollArea{background:transparent;border:none}"));
  scroll->viewport()->setAutoFillBackground(false);
  pages[i]->setAutoFillBackground(false);
  scroll->setWidget(pages[i]);
  stack->addWidget(scroll);
  if (tqTiming)
    std::fprintf(stderr, "[startup] wrap-page%d %7.1f ms\n", i,
                 tqBoot.nsecsElapsed() / 1e6);
}
tqMark("wrap-loop");
layout->addWidget(stack, 1);
tqMark("stack-wrap");
// ---- 底部导出栏常驻：状态（页数/画布）+ 复制分页 + 四格式导出 ----
auto* exportBar = new QHBoxLayout();
exportBar->setObjectName(QStringLiteral("exportBarLayout"));
auto* exportStatus = new QLabel(central);
exportStatus->setObjectName(QStringLiteral("exportBarStatus"));
exportStatus->setWordWrap(false);
exportStatus->setMinimumWidth(0);
exportStatus->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
exportBar->addWidget(exportStatus, 1);
auto mkExportBtn = [&](const char* name, bool primary, auto fn) {
  auto* b = new QPushButton(central);
  b->setObjectName(QLatin1String(name));
  if (primary) b->setProperty("class", "primary");
  connect(b, &QPushButton::clicked, this, fn);
  exportBar->addWidget(b);
  return b;
};
auto* exportCopyBtn = mkExportBtn("exportBarCopy", false,
                                  [this] { copyPagedText(); });
auto* exportTxtBtn = mkExportBtn("exportBarTxt", false, doExportTxt);
auto* exportProBtn = mkExportBtn("exportBarPro", true, doExportPro);
auto* exportPptxBtn = mkExportBtn("exportBarPptx", false, doExportPptx);
auto* exportThemeBtn = mkExportBtn("exportBarProTheme", false,
                                   doExportProTheme);
layout->addLayout(exportBar);
setCentralWidget(central);
tqMark("export-bar");
// ---- 界面外壳五语刷新（顶栏/导出栏文案不在 retranslateUi 表内，
// 由语言入口与下方定时器在语言变化后调用；含按钮最小宽回补防截断）----
auto fixButtonWidths = [this] {
  for (auto* b : findChildren<QPushButton*>()) {
    const QString name = b->objectName();
    if (name.startsWith(QStringLiteral("nav")) ||
        b->text() == QStringLiteral("?") ||
        name.contains(QStringLiteral("Swatch")))
      continue;
    b->setMinimumWidth(qMax(b->minimumWidth(), b->sizeHint().width()));
  }
  for (auto* c : findChildren<QCheckBox*>())
    if (c->property("class").toString() == QStringLiteral("pill"))
      c->setMinimumWidth(qMax(c->minimumWidth(), c->sizeHint().width()));
};
auto refreshExportStatus = [this, exportStatus] {
  const int n = pageCount();
  QString text = n > 0
      ? uiTr(QStringLiteral("qt.paginateDone")).arg(n)
      : uiTr(QStringLiteral("qt.previewEmpty"));
  text += QStringLiteral(" · ") +
          uiTr(QStringLiteral("qt.canvasCurrent"))
              .arg(canvasWidth()).arg(canvasHeight());
  exportStatus->setToolTip(text);
  const int avail = qMax(60, exportStatus->width());
  exportStatus->setText(QFontMetrics(exportStatus->font())
                            .elidedText(text, Qt::ElideRight, avail));
};
auto refreshShellTexts = [this, topTitle, topUsage, topNetTest,
                          topFeedback,
                          topThemeBtn, topLangBtn, exportCopyBtn,
                          exportTxtBtn, exportProBtn, exportPptxBtn,
                          exportThemeBtn, fixButtonWidths,
                          refreshExportStatus] {
  topTitle->setText(QStringLiteral("Pro Pages tool（") +
                    uiTr(QStringLiteral("tq17GroupLyric")) +
                    QStringLiteral("）"));
  topUsage->setText(uiTr(QStringLiteral("qt.usageTitle")));
  topNetTest->setText(uiTr(QStringLiteral("qt.netTestBtn")));
  topFeedback->setText(uiTr(QStringLiteral("qt.feedback")));
  topThemeBtn->setText(uiTr(QStringLiteral("qt.menuThemeSub")) +
                       QStringLiteral(" ▾"));
  static const QHash<QString, QString> kLangNative = {
      {QStringLiteral("zh-CN"), QStringLiteral("简体中文")},
      {QStringLiteral("zh-TW"), QStringLiteral("繁體中文")},
      {QStringLiteral("en"), QStringLiteral("English")},
      {QStringLiteral("ja"), QStringLiteral("日本語")},
      {QStringLiteral("ko"), QStringLiteral("한국어")}};
  topLangBtn->setText(kLangNative.value(uiLang_, uiLang_) +
                      QStringLiteral(" ▾"));
  exportCopyBtn->setText(uiTr(QStringLiteral("qt.menuCopyPaged")));
  exportTxtBtn->setText(uiTr(QStringLiteral("qt.exportTxtBtn")));
  exportProBtn->setText(uiTr(QStringLiteral("qt.exportProBtn")));
  exportPptxBtn->setText(uiTr(QStringLiteral("qt.exportPptxBtn")));
  exportThemeBtn->setText(uiTr(QStringLiteral("qt.exportProThemeEach")));
  for (auto* a : findChildren<QAction*>()) {
    const QString name = a->objectName();
    if (name.startsWith(QStringLiteral("menuLang_")) ||
        name.startsWith(QStringLiteral("topLang_")))
      a->setChecked(name.endsWith(uiLang_));
  }
  fixButtonWidths();
  fitNavText();
  refreshExportStatus();
};
// 顶栏语言/主题下拉（与菜单栏同一动作口径，勾选态同步）
{
  auto* themeMenu = new QMenu(topThemeBtn);
  themeMenu->setObjectName(QStringLiteral("topThemeMenu"));
  auto* group = new QActionGroup(themeMenu);
  group->setExclusive(true);
  for (const auto& t : uistyle::allUiThemes()) {
    const QString id = QString::fromUtf8(t.id);
    auto* a = themeMenu->addAction(QString::fromUtf8(t.nameZh), this,
                                   [this, id] { setUiThemeId(id); });
    a->setObjectName(QStringLiteral("topUiTheme_") + id);
    a->setCheckable(true);
    a->setChecked(id == uiTheme_);
    group->addAction(a);
  }
  topThemeBtn->setMenu(themeMenu);
  auto* langMenu = new QMenu(topLangBtn);
  langMenu->setObjectName(QStringLiteral("topLangMenu"));
  auto* langGroup = new QActionGroup(langMenu);
  langGroup->setExclusive(true);
  static const char* kNative[5] = {"简体中文", "繁體中文", "English",
                                   "日本語", "한국어"};
  int li = 0;
  for (auto lang : lyriccore::allUiLangs()) {
    const QString code = QString::fromUtf8(lyriccore::uiLangCode(lang));
    auto* a = langMenu->addAction(
        QString::fromUtf8(kNative[li++]), this,
        [this, code, refreshShellTexts] {
          setUiLangCode(code);
          refreshShellTexts();
        });
    a->setObjectName(QStringLiteral("topLang_") + code);
    a->setCheckable(true);
    a->setChecked(code == uiLang_);
    langGroup->addAction(a);
  }
  topLangBtn->setMenu(langMenu);
}
tqMark("top-menus");
// 导出栏状态定时刷新：分页/画布变化与设置载入改语言后自动跟随
{
  auto* timer = new QTimer(central);
  timer->setInterval(600);
  auto lastLang = std::make_shared<QString>(uiLang_);
  connect(timer, &QTimer::timeout, this,
          [this, lastLang, refreshShellTexts, refreshExportStatus] {
            if (*lastLang != uiLang_) {
              *lastLang = uiLang_;
              refreshShellTexts();
            } else {
              refreshExportStatus();
              refreshControlStates();  // 批4-A 禁用/空状态跟随数据变化
            }
          });
  timer->start();
  connect(this, &MainWindow::pipelineFinished, this,
          [refreshExportStatus](int) { refreshExportStatus(); });
  connect(stack, &QStackedWidget::currentChanged, this,
          [this, refreshExportStatus](int idx) {
            refreshExportStatus();
            // 歌词改动实时生效：切到拆页/字体/段落/样式/翻译/
            // 预览/歌库前，脏输入先保鲜重跑，不看旧分页。
            if (idx > 0 && property("tqInputDirty040").toBool() &&
                !searchRunning_ &&
                !property("tqShellOpRunning").toBool())
              QTimer::singleShot(0, this, [this] {
                if (property("tqInputDirty040").toBool()) runPipeline();
              });
          });
}
tqMark("timer");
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
// 批3-A 统一取消按钮：可取消长操作进行中才出现；模态对话框期间
// 状态栏点不到，对话框内另设同入口按钮（requestOpCancel）。
opCancelBtn_ = new QPushButton(this);
opCancelBtn_->setObjectName(QStringLiteral("opCancelBtn"));
opCancelBtn_->setText(QStringLiteral("取消"));
opCancelBtn_->setVisible(false);
statusBar()->addPermanentWidget(opCancelBtn_);
// 网络切换实时适应：开/关网络工具后状态栏明示已刷新选线。
connect(&NetworkWatch::instance(), &NetworkWatch::networkChanged, this,
        [this](quint64) {
          if (!searchRunning_ && !property("tqShellOpRunning").toBool())
            showStatusKey(QStringLiteral("qt.netChanged"));
        });
connect(opCancelBtn_, &QPushButton::clicked, this,
        [this] { requestOpCancel(); });
opTimer_ = new QTimer(this);
opTimer_->setInterval(500);
connect(opTimer_, &QTimer::timeout, this,
        [this] { refreshOpProgressLabel(); });
// 菜单：文件/歌词/编辑/视图/语言/帮助（顶层顺序与 i18n 按序号重译
// 及既有测试锁定一致，不在本批改动；批2-A 重整归属：OCR 移入文件
// 导入组、歌库同步移入歌词组、帮助只留说明/日志/反馈/更新/关于，
// 分隔线只留语义组边界。文案过审叫法：备用线路/网络工具。动作
// objectName 供 i18n 按名重译，五语映射不变。）
auto mkAction = [this](QMenu* menu, const char* name, const QString& text,
                       const QKeySequence& shortcut, auto fn) {
  auto* a = menu->addAction(text, this, fn);
  a->setObjectName(QLatin1String(name));
  if (!shortcut.isEmpty()) a->setShortcut(shortcut);
  // 批4-A/E09 菜单悬浮说明：statusTip（状态栏）+ toolTip 同文，
  // 取 ❓ 注册表对应正文；切语言时 retranslateUi 刷新。
  const QString tip = helptip::menuTipFor(QLatin1String(name), uiLang_);
  if (!tip.isEmpty()) { a->setStatusTip(tip); a->setToolTip(tip); }
  return a;
};
// 文件：导入 | OCR | 导出 | 打印/退出
tqMark("statusbar");
auto* fileMenu = menuBar()->addMenu(QStringLiteral("文件"));
mkAction(fileMenu, "menuNewClear", QStringLiteral("新建清空"),
         QKeySequence::New, [this] {
  const bool nonempty = (input_ && !input_->toPlainText().trimmed().isEmpty()) ||
                        (titleEdit_ && !titleEdit_->text().trimmed().isEmpty());
  if (nonempty && !confirmDestructive(uiTr(QStringLiteral("qt.confirmClearInput"))))
    return;
  if (titleEdit_) titleEdit_->clear();
  if (artistEdit_) artistEdit_->clear();
  if (input_) input_->clear();
  pages_.clear();
  refreshPreview();
  refreshControlStates();
  gotoModule(0);
});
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
      this, uiTr(QStringLiteral("qt.dlgImportProTitle")), QString(),
      QStringLiteral("ProPresenter (*.pro)"));
  if (!path.isEmpty()) importProFile(path);
});
mkAction(fileMenu, "menuImportProTheme", QStringLiteral("导入主题样式…"),
         QKeySequence(), [this] {
  const QString path = QFileDialog::getOpenFileName(
      this, uiTr(QStringLiteral("qt.dlgImportThemeTitle")), QString(),
      QStringLiteral("ProPresenter Theme (*.proTheme *.protheme)"));
  if (!path.isEmpty()) importProThemeFile(path);
});
fileMenu->addSeparator();
auto* ocrSub = fileMenu->addMenu(QStringLiteral("OCR"));
ocrSub->setObjectName(QStringLiteral("menuOcrSub"));
mkAction(ocrSub, "menuOcrPacks", QStringLiteral("OCR 语言包"),
         QKeySequence(), [this] { createOcrPacksDialog()->exec(); });
mkAction(ocrSub, "menuOcrEngine", QStringLiteral("OCR 引擎设置"),
         QKeySequence(), [this] { createOcrEngineDialog()->exec(); });
fileMenu->addSeparator();
mkAction(fileMenu, "menuExportTxt", QStringLiteral("导出.txt…"),
         QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T), doExportTxt);
mkAction(fileMenu, "menuExportPro", QStringLiteral("导出.pro…"),
         QKeySequence(Qt::CTRL | Qt::Key_E), doExportPro);
mkAction(fileMenu, "menuExportPptx", QStringLiteral("导出.pptx…"),
         QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_E), doExportPptx);
mkAction(fileMenu, "menuExportProTheme",
         QStringLiteral("导出.proTheme（各页分别文件）…"), QKeySequence(),
         doExportProTheme);
mkAction(fileMenu, "menuExportProBundle", QStringLiteral("导出.probundle…"),
         QKeySequence(), [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.dlgExportProbundleTitle")),
      titleEdit_->text() + QStringLiteral(".probundle"),
      QStringLiteral("ProPresenter Bundle (*.probundle)"));
  if (!path.isEmpty()) exportProBundleTo(path);
});
fileMenu->addSeparator();
mkAction(fileMenu, "menuPrint", QStringLiteral("打印歌词…"),
         QKeySequence::Print, [this] { printLyrics(); });
mkAction(fileMenu, "menuQuit", QStringLiteral("退出"), QKeySequence::Quit,
         [this] { close(); });
// 歌词：清理分页 | 复制/保存/检查 | 歌库同步 | 设置 | 示例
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
auto* syncSub = lyricsMenu->addMenu(QStringLiteral("歌库同步"));
syncSub->setObjectName(QStringLiteral("menuSyncSub"));
mkAction(syncSub, "menuGithubSync", QStringLiteral("GitHub 歌库同步"),
         QKeySequence(), [this] { createGithubSyncDialog()->exec(); });
mkAction(syncSub, "menuCentralLibrary", QStringLiteral("中央共享歌库"),
         QKeySequence(), [this] { createCentralLibraryDialogFixed()->exec(); });
lyricsMenu->addSeparator();
mkAction(lyricsMenu, "menuAdvanced", QStringLiteral("高级设置…"),
         QKeySequence(), [this] { createAdvancedSettingsDialog()->exec(); });
mkAction(lyricsMenu, "menuPresets", QStringLiteral("设置预设…"),
         QKeySequence(), [this] { createPresetsDialog()->exec(); });
lyricsMenu->addSeparator();
// 批4-A/B04 补齐 Electron 菜单高频项：转简繁、拼音/带调/译文开关
// （勾选态与页内控件双向同步）、翻译·拼音页入口。
mkAction(lyricsMenu, "menuToSimp", QStringLiteral("转简体"),
         QKeySequence(), [this] {
  if (!input_ || input_->toPlainText().trimmed().isEmpty()) return;
  input_->setPlainText(QString::fromUtf8(
      lyriccore::toSimplified(input_->toPlainText().toUtf8().toStdString())));
});
mkAction(lyricsMenu, "menuToTrad", QStringLiteral("转繁体"),
         QKeySequence(), [this] {
  if (!input_ || input_->toPlainText().trimmed().isEmpty()) return;
  input_->setPlainText(QString::fromUtf8(
      lyriccore::toTraditional(input_->toPlainText().toUtf8().toStdString())));
});
auto mkToggle = [this, mkAction](QMenu* menu, const char* name,
                                 const QString& text, QCheckBox* box) {
  auto* a = mkAction(menu, name, text, QKeySequence(), [box](bool on) {
    if (box) box->setChecked(on);
  });
  a->setCheckable(true);
  if (box) {
    a->setChecked(box->isChecked());
    connect(box, &QCheckBox::toggled, a, &QAction::setChecked);
  }
  return a;
};
mkToggle(lyricsMenu, "menuPinyinToggle", QStringLiteral("拼音行"), pinyinCheck_);
mkToggle(lyricsMenu, "menuToneToggle", QStringLiteral("拼音带音调"), toneCheck_);
mkToggle(lyricsMenu, "menuEnglishToggle", QStringLiteral("译文行"), englishCheck_);
mkAction(lyricsMenu, "menuTranslatePage", QStringLiteral("翻译·拼音页"),
         QKeySequence(), [this] { gotoModule(6); });
lyricsMenu->addSeparator();
mkAction(lyricsMenu, "menuDemo", QStringLiteral("载入示例"),
         QKeySequence(), [this] { loadDemoSong(); });
// 编辑：撤销/重做 | 剪切/复制/粘贴/全选 | 查找/替换（作用于当前
// 焦点文本框，无焦点时作用于歌词输入框）
tqMark("menu-file-lyric");
auto* editMenu = menuBar()->addMenu(QStringLiteral("编辑"));
// 批4-A/E09 编辑动作作用于当前焦点文本控件（多行/单行都认），
// 无文本焦点才回退歌词输入框——此前焦点在歌名等单行框时会改错对象。
auto editOp = [this](auto plainFn, auto lineFn) {
  if (auto* e = qobject_cast<QPlainTextEdit*>(focusWidget())) plainFn(e);
  else if (auto* e = qobject_cast<QLineEdit*>(focusWidget())) lineFn(e);
  else if (input_) plainFn(input_);
};
mkAction(editMenu, "menuUndo", QStringLiteral("撤销"), QKeySequence::Undo,
         [editOp] { editOp([](QPlainTextEdit* e){ e->undo(); },
                           [](QLineEdit* e){ e->undo(); }); });
mkAction(editMenu, "menuRedo", QStringLiteral("重做"), QKeySequence::Redo,
         [editOp] { editOp([](QPlainTextEdit* e){ e->redo(); },
                           [](QLineEdit* e){ e->redo(); }); });
editMenu->addSeparator();
mkAction(editMenu, "menuCut", QStringLiteral("剪切"), QKeySequence::Cut,
         [editOp] { editOp([](QPlainTextEdit* e){ e->cut(); },
                           [](QLineEdit* e){ e->cut(); }); });
mkAction(editMenu, "menuCopy", QStringLiteral("复制"), QKeySequence::Copy,
         [editOp] { editOp([](QPlainTextEdit* e){ e->copy(); },
                           [](QLineEdit* e){ e->copy(); }); });
mkAction(editMenu, "menuPaste", QStringLiteral("粘贴"), QKeySequence::Paste,
         [editOp] { editOp([](QPlainTextEdit* e){ e->paste(); },
                           [](QLineEdit* e){ e->paste(); }); });
mkAction(editMenu, "menuSelectAll", QStringLiteral("全选"),
         QKeySequence::SelectAll,
         [editOp] { editOp([](QPlainTextEdit* e){ e->selectAll(); },
                           [](QLineEdit* e){ e->selectAll(); }); });
editMenu->addSeparator();
mkAction(editMenu, "menuFind", QStringLiteral("查找…"), QKeySequence::Find,
         [this] { createFindReplaceDialog()->exec(); });
mkAction(editMenu, "menuReplace", QStringLiteral("查找替换…"),
         QKeySequence(Qt::CTRL | Qt::Key_H),
         [this] { createFindReplaceDialog()->exec(); });
// 视图：界面主题（单选勾选）| 预览缩放/演示/背景 | 全屏（勾选）
tqMark("menu-edit");
auto* viewMenu = menuBar()->addMenu(QStringLiteral("视图"));
auto* themeSub = viewMenu->addMenu(QStringLiteral("界面主题"));
themeSub->setObjectName(QStringLiteral("menuThemeSub"));
auto* themeGroup = new QActionGroup(themeSub);
themeGroup->setExclusive(true);
for (const auto& t : uistyle::allUiThemes()) {
  const QString id = QString::fromUtf8(t.id);
  auto* a = themeSub->addAction(QString::fromUtf8(t.nameZh), this,
                                [this, id]{ setUiThemeId(id); });
  a->setObjectName(QStringLiteral("menuUiTheme_") + id);
  a->setCheckable(true);
  a->setChecked(id == uiTheme_);
  themeGroup->addAction(a);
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
mkAction(viewMenu, "menuPresent", QStringLiteral("演示（输出屏幕）…"),
         QKeySequence(Qt::Key_F5),
         [this] { createPresentDialog()->exec(); });
auto* bgSub = viewMenu->addMenu(QStringLiteral("预览背景"));
bgSub->setObjectName(QStringLiteral("menuBgSub"));
mkAction(bgSub, "menuBgVideo", QStringLiteral("预览背景视频…"),
         QKeySequence(), [this] {
  const QString path = QFileDialog::getOpenFileName(
      this, uiTr(QStringLiteral("qt.dlgChooseBgVideo")), QString(),
      QStringLiteral("Video (*.mp4 *.mov)"));
  if (!path.isEmpty()) setPreviewBackgroundVideo(path);
});
mkAction(bgSub, "menuBgVideoToggle", QStringLiteral("背景视频播放/暂停"),
         QKeySequence(), [this] { toggleBackgroundVideo(); });
mkAction(bgSub, "menuBgVideoClear", QStringLiteral("清除背景视频"),
         QKeySequence(), [this] { setPreviewBackgroundVideo(QString()); });
mkAction(viewMenu, "menuPrevPage", QStringLiteral("上一页"),
         QKeySequence(Qt::Key_PageUp),
         [this] { selectPreviewPage(currentPreviewPage_ - 1); });
mkAction(viewMenu, "menuNextPage", QStringLiteral("下一页"),
         QKeySequence(Qt::Key_PageDown),
         [this] { selectPreviewPage(currentPreviewPage_ + 1); });
viewMenu->addSeparator();
auto* fullScreenAction = mkAction(
    viewMenu, "menuFullScreen", QStringLiteral("全屏"),
    QKeySequence(Qt::Key_F11), [this] { toggleFullScreen(); });
fullScreenAction->setCheckable(true);
// 语言：原生名 + 单选勾选（对齐 Electron，审计 B04）
auto* langMenu = menuBar()->addMenu(QStringLiteral("语言"));
auto* langGroup = new QActionGroup(langMenu);
langGroup->setExclusive(true);
{
  static const char* kNative[5] = {"简体中文", "繁體中文", "English",
                                   "日本語", "한국어"};
  int li = 0;
  for (auto lang : lyriccore::allUiLangs()) {
    const QString code = QString::fromUtf8(lyriccore::uiLangCode(lang));
    auto* a = langMenu->addAction(
        QString::fromUtf8(kNative[li++]), this,
        [this, code, refreshShellTexts] {
          setUiLangCode(code);
          refreshShellTexts();
        });
    a->setObjectName(QStringLiteral("menuLang_") + code);
    a->setCheckable(true);
    a->setChecked(code == uiLang_);
    langGroup->addAction(a);
  }
}
// 帮助：使用说明/运行日志 | 反馈/更新 | 关于（功能入口已移出）
auto* helpMenu = menuBar()->addMenu(QStringLiteral("帮助"));
mkAction(helpMenu, "menuUsage", QStringLiteral("使用说明"),
         QKeySequence(Qt::Key_F1),
         [this] { createUsageDialog()->exec(); });
mkAction(helpMenu, "menuRunLog", QStringLiteral("运行日志"),
         QKeySequence(), [this] { createRunLogDialog()->exec(); });
helpMenu->addSeparator();
auto* feedbackSub = helpMenu->addMenu(QStringLiteral("反馈"));
feedbackSub->setObjectName(QStringLiteral("menuFeedbackSub"));
mkAction(feedbackSub, "feedbackAction", QStringLiteral("意见反馈"),
         QKeySequence(), [this] { openFeedbackDialog(); });
mkAction(feedbackSub, "menuFeedbackList", QStringLiteral("我的反馈 / 回执"),
         QKeySequence(), [this] { createFeedbackListDialog()->exec(); });
auto* updateSub = helpMenu->addMenu(QStringLiteral("更新"));
updateSub->setObjectName(QStringLiteral("menuUpdateSub"));
mkAction(updateSub, "checkUpdateAction", QStringLiteral("检查更新"),
         QKeySequence(), [this] { checkForUpdates(); });
mkAction(updateSub, "menuDownloadUpdate", QStringLiteral("下载更新"),
         QKeySequence(), [this] {
           const QString dir = QFileDialog::getExistingDirectory(
               this, uiTr(QStringLiteral("qt.dlgChooseUpdateFolder")));
           if (!dir.isEmpty()) downloadUpdateTo(dir);
         });
mkAction(updateSub, "menuEnzonicUsage", QStringLiteral("备用线路流量"),
         QKeySequence(), [this] { createEnzonicUsageDialog()->exec(); });
helpMenu->addSeparator();
mkAction(helpMenu, "menuAbout", QStringLiteral("关于"),
         QKeySequence(), [this] { createAboutDialog()->exec(); });
tqMark("menus");
// ---- 菜单功能分化到各模块（beta.7）----
// 顶部菜单保留不变；每个模块页顶部加一排就近入口按钮，触发同一
// QAction（文案/勾选态随菜单同步，五语与 ❓ 随动作），功能不丢、
// 不必回顶部菜单找。objectName=modEntry<模块>_<动作名>。
{
  static const char* kModuleEntries[9][16] = {
    {"menuNewClear", "menuImport", "menuImportPro", "menuOcrPacks", "menuOcrEngine", "menuDemo", "menuUsage"},
    {"menuClean", "menuSheet", "menuOrganize", "menuSemantic", "menuToSimp", "menuToTrad", "menuFind", "menuReplace"},
    {"menuRunPipeline", "menuCopyPaged", "menuPrint"},
    {"menuAdvanced", "menuPresets", "menuImportProTheme"},
    {"menuAdvanced", "menuPresets"},
    {"menuImportProTheme", "menuExportProTheme", "menuAdvanced", "menuPresets"},
    {"menuPinyinToggle", "menuToneToggle", "menuEnglishToggle", "menuTranslatePage"},
    {"menuZoomIn", "menuZoomOut", "menuZoomReset", "menuPresent", "menuBgVideo", "menuBgVideoToggle", "menuBgVideoClear", "menuPrevPage", "menuNextPage", "menuFullScreen", "menuExportTxt", "menuExportPro", "menuExportPptx", "menuExportProBundle"},
    {"menuSaveLibrary", "menuGithubSync", "menuCentralLibrary"}};
  for (int m = 0; m < 9; ++m) {
    QWidget* host = pages[m];
    if (auto* sc = qobject_cast<QScrollArea*>(host))
      if (sc->widget()) host = sc->widget();
    auto* box = qobject_cast<QBoxLayout*>(host->layout());
    if (!box) continue;
    const bool verticalHost = box->direction() == QBoxLayout::TopToBottom;
    auto* bar = new QWidget(host);
    bar->setObjectName(QStringLiteral("moduleEntryBar%1").arg(m));
    // 入口换行（beta.8 P0）：预览页 14 入口单行溢出，改网格
    // 每行最多 7 个（预览 2 行），其余模块同样防长文案溢出。
    auto* barLayout = new QGridLayout(bar);
    barLayout->setContentsMargins(0, 0, 0, 0);
    barLayout->setSpacing(6);
    int entryIdx = 0;
    for (int j = 0; j < 16 && kModuleEntries[m][j]; ++j) {
      const QString actionName = QLatin1String(kModuleEntries[m][j]);
      QAction* act = nullptr;
      for (auto* a : findChildren<QAction*>())
        if (a->objectName() == actionName) { act = a; break; }
      if (!act) continue;
      auto* btn = new QPushButton(bar);
      btn->setObjectName(QStringLiteral("modEntry%1_").arg(m) + actionName);
      btn->setText(act->text());
      btn->setToolTip(act->toolTip());
      btn->setEnabled(act->isEnabled());  // 就近按钮 enabled 同步
      if (act->isCheckable()) {
        btn->setCheckable(true);
        btn->setChecked(act->isChecked());
        connect(act, &QAction::toggled, btn, [btn](bool on) {
          QSignalBlocker block(btn);
          btn->setChecked(on);
        });
      }
      connect(btn, &QPushButton::clicked, act, &QAction::trigger);
      connect(act, &QAction::changed, btn, [btn, act] {
        btn->setText(act->text());
        btn->setToolTip(act->toolTip());
        btn->setEnabled(act->isEnabled());
        if (act->isCheckable()) {
          QSignalBlocker block(btn);
          btn->setChecked(act->isChecked());
        }
      });
      const int cols = verticalHost ? 7 : 1;
      barLayout->addWidget(btn, entryIdx / cols, entryIdx % cols);
      ++entryIdx;
    }
    barLayout->setColumnStretch(verticalHost ? 7 : 1, 1);
    box->insertWidget(0, bar);
  }
}

setUiThemeId(uiTheme_);
tqMark("ui-theme");
// 批4-A/E09 模块切换快捷键 Ctrl+1..9 + 全网搜索 Ctrl+Shift+F。
for (int i = 0; i < 9; ++i) {
  auto* sc = new QShortcut(QKeySequence(Qt::CTRL | (Qt::Key_1 + i)), this);
  sc->setObjectName(QStringLiteral("moduleShortcut%1").arg(i));
  connect(sc, &QShortcut::activated, this, [this, i] { gotoModule(i); });
}
{
  auto* sc = new QShortcut(
      QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F), this);
  sc->setObjectName(QStringLiteral("searchShortcut"));
  connect(sc, &QShortcut::activated, this, [this] { gotoModule(0); });
}
// 视觉打磨：整窗边距/间距、导航胶囊间距、内容区最小高度（对照 Electron
// 卡片布局；offscreen 截图核对见 tests theme_shots/lang_shots）。
layout->setContentsMargins(12, 10, 12, 10);
layout->setSpacing(8);
nav->setSpacing(6);
topBar->setSpacing(8);
exportBar->setSpacing(8);
for (auto* l : findChildren<QLayout*>()) {
  const QString name = l->objectName();
  // Qt 内部布局绝不打磨（2026-12-29 真机：字体下拉无拖动条）。
  // QComboBox 弹出容器与 QAbstractScrollArea 的
  // qt_scrollarea_v/hcontainer 布局被设上 12/10 边距后，20px 宽
  // 的滚动条容器被左右边距吃光，滚动条宽度变 0、常显也看不见。
  if (auto* pw = qobject_cast<QWidget*>(l->parent())) {
    const QString pn = pw->objectName();
    const QString pc = QString::fromLatin1(pw->metaObject()->className());
    if (pn.startsWith(QStringLiteral("qt_scrollarea_")) ||
        pc == QStringLiteral("QComboBoxPrivateContainer"))
      continue;
  }
  if (name == QStringLiteral("shellLayout") ||
      name == QStringLiteral("topBarLayout") ||
      name == QStringLiteral("navLayout") ||
      name == QStringLiteral("exportBarLayout") ||
      name.startsWith(QStringLiteral("helpTipWrap")))
    continue;
  l->setContentsMargins(12, 10, 12, 10);
  l->setSpacing(8);
}
// 按钮统一最小高 34；色块保持自身设计尺寸（审计 B08），导航胶囊 44。
for (auto* b : findChildren<QPushButton*>())
  if (!b->objectName().contains(QStringLiteral("Swatch")))
    b->setMinimumHeight(34);
for (int i = 0; i < 9; ++i)
  if (auto* b = findChild<QPushButton*>(QStringLiteral("nav%1").arg(i)))
    b->setMinimumHeight(44);
// 各页布局排查（1.1.1）：数字框/下拉不再全宽拉满，问号紧跟控件。
for (auto* sp : findChildren<QSpinBox*>()) sp->setMaximumWidth(220);
for (auto* sp : findChildren<QDoubleSpinBox*>()) sp->setMaximumWidth(240);
for (auto* cb : findChildren<QComboBox*>()) cb->setMaximumWidth(480);
input_->setMinimumHeight(240);
preview_->setMinimumHeight(180);
if (previewDetail_) previewDetail_->setMinimumHeight(0);  // 0.2.0 画布为主预览，详情小字
setMinimumSize(1024, 640);  // 小窗口下限，内容靠各页滚动区（审计 B34）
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
tqMark("polish");
setupContextMenusAndAccessibility();
retranslateUi();
tqMark("retranslate");
// ❓ 悬浮教程（1.1.0）：九模块+各页主要功能按钮后加问号，悬浮/点击
// 显示五语说明；全局监听让之后打开的对话框（OCR 设置/高级设置等）
// 自动接入。语言提供者读 uiLang_，切语言后下一次悬浮即新语言。
helptip::installGlobal([this] { return uiLang_; });
helptip::installAll(this, [this] { return uiLang_; });
tqMark("help-install");
// ❓ 包装后回补界面外壳文案与按钮最小宽（防截断），导航按文案定
// 最小宽、小窗口靠 navScroll 横向滚动，不再压字号到不可读。
refreshShellTexts();
tqMark("shell-texts");
}

void MainWindow::fitNavText() {
  // 胶囊导航不截断：长语言（en/ja/ko 模块名）按可用宽缩字号，下限
  // 9pt；仍放不下时胶囊按文案定最小宽，navScroll 横向滚动（批2-A，
  // 不再缩到 5pt 硬撑）。全文保留在 tooltip。可用宽按窗口宽均分
  // 9 格估算（边距+间距扣除），每格另扣 ❓ 按钮宽（24+间距4）。
  const int avail = qMax(60, (width() - 24 - 8 * 8 - 9 * 28) / 9 - 20);
  int pt = 13;
  for (; pt > 9; --pt) {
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
    f.setBold(true);
    b->setFont(f);
    b->setToolTip(b->text());
    const int textW = QFontMetrics(f).horizontalAdvance(
        QString(b->text()).replace(QStringLiteral("&&"),
                                   QStringLiteral("&")));
    // 胶囊内边距+图标(16+间距4)，文案永不截断（批3-E 图标）
    b->setMinimumWidth(textW + 24 + (b->icon().isNull() ? 0 : 20));
  }
}
bool MainWindow::opProgressVisible() const {
  return opProgress_ && opProgress_->isVisible();
}
bool MainWindow::opCancellable() const {
  return !opStack_.empty() && opStack_.back().cancellable &&
         opStack_.back().token && !opStack_.back().token->isCancelled();
}
MainWindow::OpToken MainWindow::currentOpToken() const {
  if (tlsOpToken()) return tlsOpToken();  // 后台线程口径
  return opStack_.empty() ? OpToken() : opStack_.back().token;
}
bool MainWindow::currentOpCancelled() const {
  const OpToken t = currentOpToken();
  return t && t->isCancelled();
}
bool MainWindow::requestOpCancel() {
  if (opStack_.empty()) return false;
  OpFrame& frame = opStack_.back();
  if (!frame.cancellable || !frame.token || frame.token->isCancelled())
    return false;
  const OpToken token = frame.token;
  // 先上屏「正在取消」再触发 abort 钩子：钩子可能同步回调改阶段
  // （如搜索停止文案），最终阶段以钩子后本帧文案为准重新上屏。
  frame.stage = uiTr(QStringLiteral("qt.progressCancelling"));
  syncOpMirror();
  applyOpFrameToUi();
  token->cancel();
  if (!opStack_.empty() && opStack_.back().token == token) {
    opStack_.back().stage = uiTr(QStringLiteral("qt.progressCancelling"));
    syncOpMirror();
    applyOpFrameToUi();
  }
  return true;
}
QString MainWindow::opElapsedSuffix() const {
  if (opStack_.empty()) {
    if (!opElapsed_.isValid()) return QString();
    const double sec = opElapsed_.elapsed() / 1000.0;
    return QStringLiteral(" · ") +
           uiTr(QStringLiteral("qt.progressElapsed"))
               .arg(QString::number(sec, 'f', sec < 10 ? 1 : 0));
  }
  const double sec = opStack_.back().elapsed.elapsed() / 1000.0;
  return QStringLiteral(" · ") +
         uiTr(QStringLiteral("qt.progressElapsed"))
             .arg(QString::number(sec, 'f', sec < 10 ? 1 : 0));
}
MainWindow::OpProgressGuard::~OpProgressGuard() {
  if (!w) return;
  const OpOutcome outcome =
      (cancelled || (token && token->isCancelled()))
          ? OpOutcome::Cancelled
          : (ok ? OpOutcome::Ok : OpOutcome::Fail);
  const QString text = finalText.isEmpty() ? w->statusText() : finalText;
  if (token)
    w->endOpFrame(token, outcome, text);
  else
    w->endOpProgress(ok, text);
}
void MainWindow::syncOpMirror() {
  opActive_ = !opStack_.empty();
  if (opStack_.empty()) return;
  const OpFrame& f = opStack_.back();
  opStageText_ = f.stage;
  opSpeedText_ = f.speed;
  opDone_ = f.done;
  opTotal_ = f.total;
  opElapsed_ = f.elapsed;
}
void MainWindow::applyOpFrameToUi() {
  const bool active = !opStack_.empty();
  if (opProgress_) {
    opProgress_->setVisible(active);
    if (active) {
      const OpFrame& f = opStack_.back();
      if (f.done >= 0 && f.total > 0) {
        opProgress_->setRange(0, f.total);
        opProgress_->setValue(qMin(f.done, f.total));
        opProgress_->setFormat(QStringLiteral("%p%"));
      } else {
        opProgress_->setRange(0, 0);  // 忙碌动画：无真实分母不编百分比
        opProgress_->setFormat(QString());
      }
    }
  }
  if (opCancelBtn_) {
    opCancelBtn_->setText(uiTr(QStringLiteral("button.cancel")));
    opCancelBtn_->setVisible(active && opStack_.back().cancellable);
    opCancelBtn_->setEnabled(opCancellable());
  }
  if (active) refreshOpProgressLabel();
  syncOpFeedbackDialog();
}
void MainWindow::ensureOpFeedbackDialog() {
  if (opDialog_) return;
  opDialog_ = new QDialog(this);
  opDialog_->setObjectName(QStringLiteral("opFeedbackDialog"));
  opDialog_->setModal(false);
  // 弹窗不抢焦点（beta.8 P1）：显示不激活、按钮不抢键盘焦点
  opDialog_->setAttribute(Qt::WA_ShowWithoutActivating, true);
  opDialog_->setFocusPolicy(Qt::NoFocus);
  opDialog_->setMinimumWidth(420);
  auto* layout = new QVBoxLayout(opDialog_);
  opDialogStage_ = new QLabel(opDialog_);
  opDialogStage_->setObjectName(QStringLiteral("opFeedbackStage"));
  opDialogStage_->setWordWrap(true);
  layout->addWidget(opDialogStage_);
  opDialogBar_ = new QProgressBar(opDialog_);
  opDialogBar_->setObjectName(QStringLiteral("opFeedbackBar"));
  opDialogBar_->setTextVisible(true);
  layout->addWidget(opDialogBar_);
  auto* row = new QHBoxLayout();
  row->addStretch();
  opDialogCancel_ = new QPushButton(opDialog_);
  opDialogCancel_->setObjectName(QStringLiteral("opFeedbackCancel"));
  opDialogCancel_->setFocusPolicy(Qt::ClickFocus);
  // B4：取消 lambda 传 QPointer 并判空，防未来跨线程/销毁竞态。
  QPointer<MainWindow> selfPtr(this);
  connect(opDialogCancel_, &QPushButton::clicked, this,
          [selfPtr] { if (selfPtr) selfPtr->requestOpCancel(); });
  row->addWidget(opDialogCancel_);
  opDialogClose_ = new QPushButton(opDialog_);
  opDialogClose_->setObjectName(QStringLiteral("opFeedbackClose"));
  opDialogClose_->setFocusPolicy(Qt::ClickFocus);
  // 审计8：关闭钮运行中也可用；关后本轮进度转状态栏、不重弹。
  QPointer<MainWindow> selfPtr2(this);
  connect(opDialogClose_, &QPushButton::clicked, this, [selfPtr2] {
    if (!selfPtr2) return;
    selfPtr2->opDialogDismissed_ = true;
    selfPtr2->opFailureShowing_ = false;
    if (selfPtr2->opDialog_) selfPtr2->opDialog_->close();
  });
  connect(opDialog_, &QDialog::finished, this, [selfPtr2](int) {
    if (selfPtr2 && !selfPtr2->opStack_.empty())
      selfPtr2->opDialogDismissed_ = true;
  });
  row->addWidget(opDialogClose_);
  layout->addLayout(row);
  opDialogAutoClose_ = new QTimer(this);
  opDialogAutoClose_->setSingleShot(true);
  connect(opDialogAutoClose_, &QTimer::timeout, opDialog_,
          &QDialog::close);
}
void MainWindow::syncOpFeedbackDialog() {
  if (opStack_.empty()) return;
  // 审计8：用户已关弹窗或正显示嵌套失败时，进度更新不重弹、
  // 不覆盖失败文案（进度在状态栏继续显示）。
  if (opDialogDismissed_ || opFailureShowing_) return;
  ensureOpFeedbackDialog();
  if (opDialogAutoClose_) opDialogAutoClose_->stop();
  const OpFrame& f = opStack_.back();
  opDialog_->setWindowTitle(uiTr(QStringLiteral("qt.opFeedbackTitle")));
  opDialogStage_->setText(f.stage + opElapsedSuffix());
  if (f.done >= 0 && f.total > 0) {
    opDialogBar_->setRange(0, f.total);
    opDialogBar_->setValue(qMin(f.done, f.total));
    opDialogBar_->setFormat(QStringLiteral("%p%"));
  } else {
    opDialogBar_->setRange(0, 0);
    opDialogBar_->setFormat(QString());
  }
  opDialogCancel_->setText(uiTr(QStringLiteral("button.cancel")));
  opDialogCancel_->setVisible(f.cancellable);
  opDialogCancel_->setEnabled(opCancellable());
  opDialogClose_->setText(uiTr(QStringLiteral("button.close")));
  opDialogClose_->setEnabled(true);  // 运行中可关（审计8）
  if (!opDialog_->isVisible()) opDialog_->show();
  // 不 raise/activate：进度更新不抢焦点（beta.8）
}
void MainWindow::refreshOpProgressLabel() {
  if (opStack_.empty()) return;
  setStatusLabel(opStageText_ +
                 (opSpeedText_.isEmpty()
                      ? QString()
                      : QStringLiteral(" · ") + opSpeedText_) +
                 opElapsedSuffix());
  if (searchProgressLabel_ && !searchSourceStatuses_.isEmpty())
    searchProgressLabel_->setText(searchSourceStatusText());
  if (opDialog_ && opDialog_->isVisible() && !opStack_.empty())
    opDialogStage_->setText(opStageText_ + opElapsedSuffix());
}
MainWindow::OpToken MainWindow::beginOpProgress(const QString& stageText,
                                                int done, int total,
                                                bool cancellable) {
  OpFrame frame;
  frame.stage = stageText;
  frame.done = done;
  frame.total = total;
  frame.cancellable = cancellable;
  frame.elapsed.start();
  frame.token = std::make_shared<OpCancelToken>();
  const OpToken token = frame.token;
  if (opStack_.empty()) {
    opDialogDismissed_ = false;  // 新一轮长操作重新允许弹窗
    opFailureShowing_ = false;
    pendingOpFailures_.clear();
  }
  opStack_.push_back(std::move(frame));
  if (status_) status_->setStyleSheet(QString());
  syncOpMirror();
  applyOpFrameToUi();
  if (opTimer_) opTimer_->start();
  return token;
}
void MainWindow::updateOpProgress(const QString& stageText, int done,
                                  int total) {
  if (opStack_.empty()) {  // 未 begin 时自动开始（各长操作入口容错）
    beginOpProgress(stageText, done, total);
    return;
  }
  OpFrame& f = opStack_.back();
  if (f.stage != stageText) f.speed.clear();  // 换阶段不残留旧速度
  f.stage = stageText;
  f.done = done;
  f.total = total;
  syncOpMirror();
  applyOpFrameToUi();
  // 不再 processEvents 泵送：真后台/嵌套事件循环负责响应，
  // 泵送会让连点在阶段间重入同一状态（审计 L2）。
}
void MainWindow::updateOpFrame(const OpToken& token,
                               const QString& stageText, int done,
                               int total) {
  if (!token) { updateOpProgress(stageText, done, total); return; }
  for (auto& f : opStack_) {
    if (f.token != token) continue;
    if (f.stage != stageText) f.speed.clear();
    f.stage = stageText;
    f.done = done;
    f.total = total;
    if (&f == &opStack_.back()) {
      syncOpMirror();
      applyOpFrameToUi();
    }
    return;
  }
}
void MainWindow::endOpProgress(bool ok, const QString& finalText) {
  if (opStack_.empty()) return;
  endOpFrame(opStack_.back().token,
             ok ? OpOutcome::Ok : OpOutcome::Fail, finalText);
}
void MainWindow::endOpCancelled(const QString& finalText) {
  if (opStack_.empty()) return;
  endOpFrame(opStack_.back().token, OpOutcome::Cancelled, finalText);
}
void MainWindow::endOpFrame(const OpToken& token, OpOutcome outcome,
                            const QString& finalText) {
  // 按令牌摘帧：异步完成不误关栈顶；摘掉非栈顶帧时界面仍显栈顶。
  int idx = -1;
  for (int i = (int)opStack_.size() - 1; i >= 0; --i)
    if (opStack_[(size_t)i].token == token) { idx = i; break; }
  if (idx < 0) return;
  const bool wasTop = idx == (int)opStack_.size() - 1;
  const double sec = opStack_[(size_t)idx].elapsed.elapsed() / 1000.0;
  const QString elapsed =
      QStringLiteral(" · ") +
      uiTr(QStringLiteral("qt.progressElapsed"))
          .arg(QString::number(sec, 'f', sec < 10 ? 1 : 0));
  if (token && token->isCancelled() && outcome == OpOutcome::Ok)
    outcome = OpOutcome::Cancelled;  // 已取消不报成功
  opStack_.erase(opStack_.begin() + idx);
  lastOpCancelled_ = outcome == OpOutcome::Cancelled;
  lastOpOutcome_ = outcome == OpOutcome::Ok
                       ? QStringLiteral("ok")
                       : outcome == OpOutcome::Cancelled
                             ? QStringLiteral("cancelled")
                             : QStringLiteral("fail");
  if (!opStack_.empty()) {
    // 内层结束恢复外层阶段/进度/用时（嵌套不互相覆盖）。
    syncOpMirror();
    applyOpFrameToUi();
    if (outcome == OpOutcome::Fail) {
      // 审计8：嵌套失败必须弹窗/持久提示，不只剩状态栏被外层覆盖。
      const QString msg = finalText.isEmpty()
          ? uiTr(QStringLiteral("qt.opResultFail")) : finalText;
      pendingOpFailures_ << msg;
      opDialogDismissed_ = false;  // 新失败重新弹窗一次
      opFailureShowing_ = true;
      ensureOpFeedbackDialog();
      opDialog_->setWindowTitle(
          uiTr(QStringLiteral("qt.opResultFail")));
      opDialogStage_->setText(msg + elapsed);
      opDialogBar_->setRange(0, 1);
      opDialogBar_->setValue(0);
      opDialogBar_->setFormat(QString());
      opDialogCancel_->setVisible(false);
      opDialogClose_->setText(uiTr(QStringLiteral("button.close")));
      opDialogClose_->setEnabled(true);
      if (!opDialog_->isVisible()) opDialog_->show();
    }
    return;
  }
  opActive_ = false;
  if (opTimer_) opTimer_->stop();
  if (opProgress_) opProgress_->setVisible(false);
  if (opCancelBtn_) opCancelBtn_->setVisible(false);
  if (status_) {
    const auto& theme =
        uistyle::resolveUiTheme(uiTheme_.toUtf8().toStdString());
    // 取消/暂停用中性色，不把用户主动停止报成红色失败（审计 L13）。
    status_->setStyleSheet(
        outcome == OpOutcome::Cancelled
            ? QString()
            : QStringLiteral("color:") +
                  QString::fromUtf8(outcome == OpOutcome::Ok
                                        ? theme.statusOk.hex
                                        : theme.statusErr.hex));
  }
  if (wasTop && !finalText.isEmpty()) {
    opStageText_ = finalText;
    setStatusLabel(finalText + elapsed);
  }
  // 弹窗结果反馈（beta.7）：成功/失败/取消+原因+用时；成功 1.5s
  // 自动关，失败/取消保留等用户关，绝不静默失败。
  ensureOpFeedbackDialog();
  if (!pendingOpFailures_.empty() && outcome == OpOutcome::Ok)
    outcome = OpOutcome::Fail;  // 嵌套失败不被外层成功掩盖
  const QString head = uiTr(outcome == OpOutcome::Ok
                                ? QStringLiteral("qt.opResultOk")
                            : outcome == OpOutcome::Cancelled
                                ? QStringLiteral("qt.opResultCancelled")
                                : QStringLiteral("qt.opResultFail"));
  opDialog_->setWindowTitle(head);
  {
    QString body = (finalText.isEmpty() ? head : finalText) + elapsed;
    if (!pendingOpFailures_.empty())
      body += QStringLiteral("\n") + pendingOpFailures_.join(
                  QStringLiteral("\n"));
    opDialogStage_->setText(body);
    pendingOpFailures_.clear();
    opFailureShowing_ = false;
    opDialogDismissed_ = false;  // 最终结果弹窗（失败必达）
  }
  opDialogBar_->setRange(0, 1);
  opDialogBar_->setValue(outcome == OpOutcome::Ok ? 1 : 0);
  opDialogBar_->setFormat(QString());
  opDialogCancel_->setVisible(false);
  opDialogClose_->setText(uiTr(QStringLiteral("button.close")));
  opDialogClose_->setEnabled(true);
  if (!opDialog_->isVisible()) opDialog_->show();
  // 不 raise/activate：进度更新不抢焦点（beta.8）
  if (outcome == OpOutcome::Ok && opDialogAutoClose_)
    opDialogAutoClose_->start(1500);
}
void MainWindow::runOpInBackground(
    const std::function<void(const OpToken&)>& work,
    const OpReporterPtr& reporter) {
  const OpToken token = currentOpToken();
  auto done = std::make_shared<std::atomic<bool>>(false);
  QThread* thread = QThread::create([work, token, done] {
    tlsOpToken() = token;
    work(token);
    tlsOpToken().reset();
    done->store(true);
  });
  thread->start();
  // 主线程嵌套事件循环等待：界面/用时定时器/取消按钮全程响应，
  // CPU 段在后台线程不冻结 UI（审计 L2/L6 真后台）。
  QEventLoop loop;
  QTimer poll;
  poll.setInterval(30);
  connect(&poll, &QTimer::timeout, &loop, [this, done, reporter, &loop] {
    if (reporter) {
      QString stage;
      int d = -1, t = 0;
      bool dirty = false;
      {
        std::lock_guard<std::mutex> lock(reporter->mutex);
        dirty = reporter->dirty;
        if (dirty) {
          stage = reporter->stage;
          d = reporter->done;
          t = reporter->total;
          reporter->dirty = false;
        }
      }
      if (dirty && !currentOpCancelled())
        updateOpProgress(stage, d, t);
    }
    refreshOpProgressLabel();
    if (done->load()) loop.quit();
  });
  poll.start();
  if (!done->load()) loop.exec();
  poll.stop();
  thread->wait();
  delete thread;
}
void MainWindow::setStatusLabel(const QString& msg) {
  statusFullText_ = msg;
  if (!status_) return;
  status_->setToolTip(msg);
  const int progressW =
      ((opProgress_ && opProgress_->isVisible()) ? 180 + 12 : 0) +
      ((opCancelBtn_ && opCancelBtn_->isVisible()) ? 72 : 0);
  const int avail = qMax(80, width() - 32 - progressW);
  status_->setText(QFontMetrics(status_->font())
                       .elidedText(msg, Qt::ElideRight, avail));
}
void MainWindow::resizeEvent(QResizeEvent* event) {
  QMainWindow::resizeEvent(event);
  fitNavText();
  if (auto* a = findChild<QAction*>(QStringLiteral("menuFullScreen")))
    a->setChecked(isFullScreen());
  if (!statusFullText_.isEmpty()) setStatusLabel(statusFullText_);
}

void MainWindow::setUiThemeId(const QString& id) {
  // 走 allUiThemes 口径（含 dark-glass）：设置恢复（loadSettingsNow
  // 调本函数）存 dark-glass 时不回退默认主题（批2收口接线）。
  const auto& t = uistyle::resolveUiTheme(id.toUtf8().toStdString());
  const QString resolved = QString::fromUtf8(t.id);
  // 批4集成性能：同主题早退（此前重复选当前主题也全树 repolish，
  // 实测 ~260ms/次）。applied 标记区分构造首调（uiTheme_ 默认值
  // 与入参相同但样式尚未应用，不能早退）。
  if (resolved == uiTheme_ &&
      property("tqAppliedUiTheme").toString() == resolved) {
    // B路真机审计：同主题早退也要同步顶栏/菜单勾选（两组独立
    // QActionGroup，一组选当前主题时另一组可能仍指向旧主题）。
    for (auto* a : findChildren<QAction*>()) {
      const QString name = a->objectName();
      if (name.startsWith(QStringLiteral("menuUiTheme_")) ||
          name.startsWith(QStringLiteral("topUiTheme_")))
        a->setChecked(name == QStringLiteral("menuUiTheme_") + uiTheme_ ||
                    name == QStringLiteral("topUiTheme_") + uiTheme_);
    }
    return;
  }
  uiTheme_ = resolved;
  // 对齐后的 5 主题 + 深色液态玻璃档色值/渐变/界面外壳配套（ui_style）
  // 停更新期间批量 repolish，避免中间态逐控件重绘。
  const bool wasEnabled = updatesEnabled();
  setUpdatesEnabled(false);
  setStyleSheet(uistyle::styleSheetForTheme(t));
  setProperty("tqAppliedUiTheme", resolved);
  if (auto* glass = findChild<uistyle::GlassBackdrop*>(
          QStringLiteral("glassBackdrop")))
    glass->setGlassTheme(t);
  helptip::setDarkTheme(uistyle::isDarkTheme(t));  // ❓ 字色 AA
  for (auto* a : findChildren<QAction*>()) {
    const QString name = a->objectName();
    if (name.startsWith(QStringLiteral("menuUiTheme_")) ||
        name.startsWith(QStringLiteral("topUiTheme_")))
      a->setChecked(name == QStringLiteral("menuUiTheme_") + uiTheme_ ||
                    name == QStringLiteral("topUiTheme_") + uiTheme_);
  }
  setUpdatesEnabled(wasEnabled);
  scheduleAutoSave();
}

