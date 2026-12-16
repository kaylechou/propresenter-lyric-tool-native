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
#include <QResizeEvent>
#include <QStackedWidget>
#include <QStatusBar>
#include <QVBoxLayout>
#include "lyriccore/i18n.hpp"
#include "lyriccore/services.hpp"
#include "lyriccore/ui_theme.hpp"
#include "ui_style.hpp"

// 外壳：导航/页栈/菜单/状态栏/整窗打磨 + 界面主题。9 页构建与各模块
// 方法在 mainwindow_<模块>.cpp，共享状态见 mainwindow.hpp 分组注释。
MainWindow::MainWindow(QWidget* parent): QMainWindow(parent) {
setWindowTitle(QStringLiteral("Pro Pages tool"));
auto* central = new QWidget(this);
auto* layout = new QVBoxLayout(central);
// 9 模块导航（与 Electron 版对应）
auto* nav = new QHBoxLayout();
auto* navGroup = new QButtonGroup(central);
navGroup->setExclusive(true);
auto* stack = new QStackedWidget(central);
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
statusBar()->addWidget(status_);
// 菜单：文件/歌词/编辑/视图/语言/帮助（文案过审叫法：备用线路/网络工具）
auto* fileMenu = menuBar()->addMenu(QStringLiteral("文件"));
fileMenu->addAction(QStringLiteral("导入文件…"), this, [this] {
  const QString path = QFileDialog::getOpenFileName(
      this, uiTr(QStringLiteral("qt.importLyricsFile")), QString(),
      uiTr(QStringLiteral("qt.filterLyrics")));
  if (!path.isEmpty()) importFile(path);
});
fileMenu->addAction(QStringLiteral("导出.txt…"), this, [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportTxtBtn")), titleEdit_->text() + QStringLiteral(".txt"),
      uiTr(QStringLiteral("qt.filterText")));
  if (!path.isEmpty()) exportTxtTo(path);
});
fileMenu->addAction(QStringLiteral("导出.pro…"), this, [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportProBtn")), titleEdit_->text() + QStringLiteral(".pro"),
      QStringLiteral("ProPresenter (*.pro)"));
  if (!path.isEmpty()) exportProTo(path);
});
fileMenu->addAction(QStringLiteral("导出.pptx…"), this, [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("qt.exportPptxBtn")), titleEdit_->text() + QStringLiteral(".pptx"),
      QStringLiteral("PowerPoint (*.pptx)"));
  if (!path.isEmpty()) exportPptxTo(path);
});
fileMenu->addAction(QStringLiteral("退出"), this, &QWidget::close);
menuBar()->addMenu(QStringLiteral("歌词"));
menuBar()->addMenu(QStringLiteral("编辑"));
auto* viewMenu = menuBar()->addMenu(QStringLiteral("视图"));
for (const auto& t : lyriccore::builtinUiThemes()) {
  const QString id = QString::fromUtf8(t.id);
  viewMenu->addAction(QString::fromUtf8(t.nameZh), this, [this, id]{ setUiThemeId(id); });
}
auto* langMenu = menuBar()->addMenu(QStringLiteral("语言"));
for (auto lang : lyriccore::allUiLangs()) {
  const QString code = QString::fromUtf8(lyriccore::uiLangCode(lang));
  langMenu->addAction(code, this, [this, code]{ setUiLangCode(code); });
}
auto* helpMenu = menuBar()->addMenu(QStringLiteral("帮助"));
helpMenu->addAction(QStringLiteral("检查更新"), this, [this]{
  // 更新检查骨架：未配置线路时优雅提示，不真发请求
  lyriccore::UpdateConfig cfg;
  auto r = lyriccore::checkForUpdate(cfg, nullptr);
  const QString detail = r.error.empty()
      ? uiTr(QStringLiteral("qt.updateLatest"))
      : dynTr(QString::fromUtf8(r.error));
  showStatusKey(QStringLiteral("qt.updateCheck"), {detail});
});
helpMenu->addAction(QStringLiteral("意见反馈"), this, [this]{
  showStatusKey(QStringLiteral("qt.feedbackReady"));
});
setUiThemeId(uiTheme_);
// 视觉打磨：整窗边距/间距、导航胶囊间距、内容区最小高度（对照 Electron
// 卡片布局；offscreen 截图核对见 tests theme_shots/lang_shots）。
layout->setContentsMargins(12, 10, 12, 10);
layout->setSpacing(10);
nav->setSpacing(8);
for (auto* l : findChildren<QLayout*>()) {
  if (l == layout || l == nav) continue;
  l->setContentsMargins(12, 10, 12, 10);
  l->setSpacing(8);
}
for (int i = 0; i < 9; ++i)
  if (auto* b = findChild<QPushButton*>(QStringLiteral("nav%1").arg(i)))
    b->setMinimumHeight(38);
for (auto* b : findChildren<QPushButton*>()) b->setMinimumHeight(34);
input_->setMinimumHeight(240);
preview_->setMinimumHeight(180);
if (previewDetail_) previewDetail_->setMinimumHeight(130);
resize(1320, 800);  // 9 胶囊在 Windows 字体度量下不溢出（CI 实证）
retranslateUi();
}

void MainWindow::fitNavText() {
  // 胶囊导航不溢出：长语言（en/ja/ko 模块名）按可用宽缩字号，下限 7pt（Windows 度量更宽），
  // 全文保留在 tooltip。可用宽按窗口宽均分 9 格估算（边距+间距扣除）。
  const int avail = qMax(60, (width() - 24 - 8 * 8) / 9 - 20);
  int pt = 13;
  for (; pt > 7; --pt) {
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
void MainWindow::resizeEvent(QResizeEvent* event) {
  QMainWindow::resizeEvent(event);
  fitNavText();
}

void MainWindow::setUiThemeId(const QString& id) {
  const auto& t = lyriccore::uiThemeOrDefault(id.toUtf8().toStdString());
  uiTheme_ = QString::fromUtf8(t.id);
  // 对齐后的 5 主题色值/渐变/液态玻璃 chrome/胶囊按钮配套（ui_style）
  setStyleSheet(uistyle::styleSheetForTheme(t));
}

