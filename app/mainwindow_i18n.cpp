// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFontMetrics>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTreeWidget>
#include "lyriccore/i18n.hpp"
#include "lyriccore/i18n_dynamic.hpp"
#include "lyriccore/ui_theme.hpp"
#include "i18n_bind.hpp"

// ---- i18n 全量绑定（2026-12-16）：控件按 objectName 绑文案 key，
// 菜单按顺序绑，状态/提示按来源（key 模板或 zh 动态文案）重译。----
QString MainWindow::uiTr(const QString& key) const {
  return qti18n::text(key, lyriccore::parseUiLang(uiLang_.toStdString()));
}
QString MainWindow::dynTr(const QString& zh) const {
  return qti18n::dynamic(zh, lyriccore::parseUiLang(uiLang_.toStdString()));
}
QString MainWindow::renderSource(const StatusSource& src) const {
  if (!src.key.isEmpty()) {
    QString out = uiTr(src.key);
    for (int i = 0; i < src.args.size(); ++i)
      out.replace(QStringLiteral("%") + QString::number(i + 1), src.args[i]);
    return out;
  }
  return dynTr(src.zh);
}
void MainWindow::showStatus(const QString& zh) {
  lastStatusSrc_ = StatusSource{QString(), {}, zh};
  const QString msg = renderSource(lastStatusSrc_);
  if (status_) setStatusLabel(msg);
  logger_.log(lyriccore::LogLevel::Info, "status",
              msg.toUtf8().toStdString());
  emit statusMessage(msg);
}
void MainWindow::showStatusKey(const QString& key, const QStringList& args) {
  lastStatusSrc_ = StatusSource{key, args, QString()};
  const QString msg = renderSource(lastStatusSrc_);
  if (status_) setStatusLabel(msg);
  logger_.log(lyriccore::LogLevel::Info, "status",
              msg.toUtf8().toStdString());
  emit statusMessage(msg);
}
void MainWindow::setErrorKey(const QString& key, const QStringList& args) {
  lastErrorSrc_ = StatusSource{key, args, QString()};
  lastError_ = renderSource(lastErrorSrc_);
  lastStatusSrc_ = lastErrorSrc_;
  if (status_) setStatusLabel(lastError_);
  logger_.log(lyriccore::LogLevel::Error, "error",
              lastError_.toUtf8().toStdString());
  emit statusMessage(lastError_);
}
QString MainWindow::statusText() const {
  return !statusFullText_.isEmpty() ? statusFullText_
                                     : (status_ ? status_->text() : QString());
}

void MainWindow::retranslateUi() {
  static const char* kNavKeys[9] = {
      "module.import", "module.proof", "module.split", "module.font",
      "module.para",   "module.style", "module.extra", "module.preview",
      "module.library"};
  auto esc = [](QString t) {  // & 是助记符标记，文案里的 & 须双写
    return t.replace(QLatin1Char('&'), QStringLiteral("&&"));
  };
  for (int i = 0; i < 9; ++i)
    if (auto* b = findChild<QPushButton*>(QStringLiteral("nav%1").arg(i)))
      b->setText(QStringLiteral("%1. ").arg(i + 1) +
                 esc(uiTr(QString::fromUtf8(kNavKeys[i]))));
  // 按钮/开关/标签：objectName -> 文案 key（core 表优先，qt.* 补充表兜底）
  static const QHash<QString, QString> kTextKeys = {
      {"pinyinCheck", "qt.pinyinPerChar"}, {"toneCheck", "qt.pinyinTone"},
      {"runPipeline", "qt.runPipeline"}, {"importFile", "qt.importFileBtn"},
      {"exportTxt", "qt.exportTxtBtn"}, {"exportPro", "qt.exportProBtn"},
      {"exportPptx", "qt.exportPptxBtn"},
      {"titleFollowCheck", "qt.titleFollow"},
      {"fromClipboard", "fromClipboard"}, {"clearInput", "clearBtn"},
      {"webSearch", "qt.webSearch"}, {"searchStop", "wmSearchStop"},
      {"searchApplyCandidate", "qt.searchApplyCandidate"},
      {"searchApplyRecommend", "qt.searchApplyRecommend"},
      {"searchViewSource", "qt.viewSource"},
      {"searchResultsTitle", "qt.searchResultsTitle"}, {"prevPage", "prevPage"},
      {"nextPage", "nextPage"}, {"optNotation", "delNumLines"},
      {"optChords", "delChordLines"}, {"optEdges", "trimNumSym"},
      {"optSpaces", "trimHanSpace"}, {"optPunct", "delPunct"},
      {"optStripPinyin", "delParenPinyin"}, {"sheetBtn", "filterGroup"},
      {"organizeBtn", "smartStructure"}, {"cleanBtn", "smartClean"},
      {"toSimp", "toSimp"}, {"toTrad", "toTrad"},
      {"saveToLibrary", "saveCurrent"}, {"loadLibrarySong", "qt.loadSelected"},
      {"deleteLibrarySong", "qt.deleteSelectedSong"},
      {"addCategory", "newCat"}, {"renameCategory", "dlgRenameTitle"},
      {"deleteCategory", "qt.deleteCategory"},
      {"exportLibrary", "qt.exportLibraryJson"},
      {"importLibrary", "qt.importLibraryJson"},
      {"exportLibraryFolder", "libExportFolder"},
      {"titlePageCheck", "genTitlePage"}, {"boldCheck", "boldLabel"},
      {"italicCheck", "italicLabel"}, {"sectionRename", "qt.rename"},
      {"sectionUp", "qt.moveUp"}, {"sectionDown", "qt.moveDown"},
      {"sectionRemove", "qt.removeSection"},
      {"sectionAdd", "qt.addSection"},
      {"sectionFormatApply", "qt.applyAlignLh"},
      {"applyCharFormat", "qt.applyCharFormat"},
      {"applyLineFormat", "qt.applyLineFormat"},
      {"applyTitleCharFormat", "qt.applyTitleCharFormat"},
      {"applyArtistCharFormat", "qt.applyArtistCharFormat"},
      {"themeApply", "qt.applyThemeBtn"}, {"splitZhJumpBtn", "qt.splitZhJump"},
      {"exportProTheme", "qt.exportProThemeEach"},
      {"saveTemplate", "qt.saveTemplate"}, {"applyTemplate", "applyTpl"},
      {"deleteTemplate", "qt.deleteTemplate"},
      {"englishCheck", "qt.englishLine"},
      {"translateBtn", "qt.translateCurrentBtn"},
      {"targetLangLabel", "qt.targetLangLabel"},
      {"translateResultLabel", "qt.translateResultLabel"},
      {"applyTranslationBtn", "qt.applyTranslationBtn"},
      {"translateKeyLabel", "qt.translateKeyLabel"},
      {"saveTranslateKeyBtn", "qt.saveTranslateKeyBtn"},
      {"clearTranslateKeyBtn", "qt.clearTranslateKeyBtn"},
      {"fontLabel", "qt.fontSystem"}, {"translateNote", "qt.translateNote"},
      {"textColorLabel", "qt.fontColorLabel"},
      {"alignLabel", "qt.fontAlignLabel"},
      {"zhSizeLabel", "qt.fontSizeLabel"},
      {"lineHeightLabel", "qt.fontLineHeightLabel"},
      {"themeListLabel", "qt.themeListLabel"},
      {"themePreviewLabel", "qt.themePreviewLabel"},
      {"decorationLabel", "qt.decorationLabel"},
      {"decorationNote", "qt.decorationNote"},
      {"templateListLabel", "qt.templateListLabel"},
      {"maxCharsLabel", "qt.maxCharsLabel"},
      {"maxLinesLabel", "qt.maxLinesLabel"},
      {"pageByLabel", "qt.pageByLabel"},
      {"paginateModeLabel", "qt.paginateModeLabel"},
      {"splitModeNote", "qt.splitModeNote"},
      {"canvasSettingsBtn", "qt.canvasSettingsBtn"},
      {"previewZoomBtn", "qt.previewZoomBtn"},
      {"previewBgBtn", "qt.previewBgBtn"},
      {"previewBgClearBtn", "qt.previewBgClearBtn"}};
  for (auto it = kTextKeys.constBegin(); it != kTextKeys.constEnd(); ++it) {
    if (auto* b = findChild<QPushButton*>(it.key())) b->setText(esc(uiTr(it.value())));
    else if (auto* c = findChild<QCheckBox*>(it.key())) c->setText(esc(uiTr(it.value())));
    else if (auto* l = findChild<QLabel*>(it.key())) l->setText(uiTr(it.value()));
  }
  // 长文案 checkbox 按当前语言文本宽度保底，防截断（1.1.1）。
  if (titleFollowCheck_) {
    const QString plain =
        QString(titleFollowCheck_->text()).replace(QStringLiteral("&&"),
                                                   QStringLiteral("&"));
    titleFollowCheck_->setToolTip(plain);
    QFont boldFont = titleFollowCheck_->font();
    boldFont.setBold(true);
    titleFollowCheck_->setMinimumWidth(
        QFontMetrics(boldFont).horizontalAdvance(plain) + 56);
  }
  // 占位文
  static const QHash<QString, QString> kPhKeys = {
      {"titleEdit", "livelyLbTitle"}, {"artistEdit", "livelyLbArtist"},
      {"lyricInput", "qt.pasteLyricsPh"},
      {"librarySearch", "placeholder.libSearch"},
      {"categoryNameEdit", "dlgCatName"},
      {"sectionNameEdit", "qt.sectionNamePh"},
      {"templateNameEdit", "tplNameLabel"},
      {"translateApiKeyEdit", "qt.translateKeyPh"},
      {"textColorEdit", "qt.textColorPh"}};
  for (auto it = kPhKeys.constBegin(); it != kPhKeys.constEnd(); ++it) {
    if (auto* e = findChild<QLineEdit*>(it.key()))
      e->setPlaceholderText(uiTr(it.value()));
    else if (auto* e = findChild<QPlainTextEdit*>(it.key()))
      e->setPlaceholderText(uiTr(it.value()));
  }
  // 数值框前缀
  static const QHash<QString, QString> kPrefixKeys = {
      {"maxCharsSpin", "qt.maxCharsPrefix"},
      {"maxLinesSpin", "qt.maxLinesPrefix"},
      {"zhSizeSpin", "qt.zhSizePrefix"},
      {"lineHeightSpin", "qt.lineHeightPrefix"},
      {"sectionLineHeight", "qt.lineHeightPrefix"},
      {"charFormatLine", "qt.lineNoPrefix"},
      {"charFormatStart", "qt.startCharPrefix"},
      {"charFormatEnd", "qt.endCharPrefix"}};
  for (auto it = kPrefixKeys.constBegin(); it != kPrefixKeys.constEnd(); ++it) {
    if (auto* sp = findChild<QSpinBox*>(it.key())) sp->setPrefix(uiTr(it.value()));
    else if (auto* sp = findChild<QDoubleSpinBox*>(it.key()))
      sp->setPrefix(uiTr(it.value()));
  }
  if (auto* sp = findChild<QSpinBox*>(QStringLiteral("previewZoom")))
    sp->setPrefix(uiTr(QStringLiteral("qt.previewZoomPrefix")));
  // 下拉项（对齐/装饰），保留选中序号
  auto reCombo = [this, esc](const QString& name, const QStringList& keys) {
    auto* cb = findChild<QComboBox*>(name);
    if (!cb) return;
    const int cur = cb->currentIndex();
    cb->blockSignals(true);
    for (int i = 0; i < keys.size() && i < cb->count(); ++i)
      cb->setItemText(i, esc(uiTr(keys[i])));
    cb->setCurrentIndex(cur);
    cb->blockSignals(false);
  };
  const QStringList alignKeys = {QStringLiteral("alignLeft"),
                                 QStringLiteral("alignRight"),
                                 QStringLiteral("alignCenter")};
  reCombo(QStringLiteral("alignCombo"), alignKeys);
  reCombo(QStringLiteral("sectionAlign"), alignKeys);
  reCombo(QStringLiteral("decorationCombo"),
          {QStringLiteral("qt.decoNone"), QStringLiteral("qt.decoH"),
           QStringLiteral("qt.decoV"), QStringLiteral("qt.decoCorners"),
           QStringLiteral("qt.decoFrame")});
  if (categoryTree_)
    categoryTree_->setHeaderLabel(uiTr(QStringLiteral("livelyLbCat")));
  // 样式主题列表名（34 主题 key 映射，gen-* 用 tq17ThemeGen*）
  if (themeList_) {
    static const QHash<QString, QString> kThemeKeys = {
        {"topograph", "tqThemeTopograph"},
        {"digitalgrid", "tqThemeDigitalGrid"}, {"family", "tqThemeFamily"},
        {"thecove", "tqThemeTheCove"}, {"search", "tqThemeSearch"},
        {"christmaslights", "tqThemeChristmasLights"},
        {"claritychaos", "tqThemeClarityChaos"},
        {"darkdistortion", "tqThemeDarkDistortion"},
        {"goandtell", "tqThemeGoAndTell"},
        {"gradientmoves", "tqThemeGradientMoves"},
        {"gradientwaves", "tqThemeGradientWaves"},
        {"grainyentslight", "tqThemeGrainyentsLight"},
        {"faithirl", "tqThemeFaithIrl"},
        {"watercolorseasons", "tqThemeWatercolorSeasons"},
        {"wearethechurch", "tqThemeWeAreTheChurch"},
        {"npcc", "tqThemeNpcc"}, {"cmgw1medium", "tqThemeCmgW1Medium"},
        {"cmgw1bold", "tqThemeCmgW1Bold"},
        {"cmgw1heavy", "tqThemeCmgW1Heavy"},
        {"cmgstreambold", "tqThemeCmgStreamBold"},
        {"cmgstreamcaps", "tqThemeCmgStreamCaps"},
        {"cmgw2bar", "tqThemeCmgW2Bar"}, {"cmgw2frame", "tqThemeCmgW2Frame"},
        {"cmgw2top", "tqThemeCmgW2Top"},
        {"gen-bottom-bar", "tq17ThemeGenBottomBar"},
        {"gen-frame-line", "tq17ThemeGenFrameLine"},
        {"gen-side-bars", "tq17ThemeGenSideBars"},
        {"gen-circle-center", "tq17ThemeGenCircle"},
        {"gen-diamond-center", "tq17ThemeGenDiamond"},
        {"gen-double-bars", "tq17ThemeGenDoubleBars"},
        {"gen-translucent-box", "tq17ThemeGenTransBox"},
        {"gen-top-bar", "tq17ThemeGenTopBar"},
        {"gen-title-frame", "tq17ThemeGenTitleFrame"},
        {"gen-title-lines", "tq17ThemeGenTitleLines"}};
    for (int i = 0; i < themeList_->count(); ++i) {
      auto* item = themeList_->item(i);
      const QString id = item->data(Qt::UserRole).toString();
      if (kThemeKeys.contains(id)) item->setText(uiTr(kThemeKeys[id]));
    }
  }
  // 菜单：文件/歌词/编辑/视图/语言/帮助 + 文件/视图/帮助动作
  const QList<QAction*> top = menuBar()->actions();
  static const char* kMenuKeys[6] = {"menu.file", "menu.lyrics", "menu.edit",
                                     "menu.view", "menu.language", "menu.help"};
  for (int i = 0; i < top.size() && i < 6; ++i)
    top[i]->setText(esc(uiTr(QString::fromUtf8(kMenuKeys[i]))));
  // 菜单动作按 objectName 重译（0.2.0 菜单补齐后不再按序号猜）
  static const QHash<QString, QString> kActionKeys = {
      {"menuImport", "qt.importFileBtn"}, {"menuExportTxt", "qt.exportTxtBtn"},
      {"menuExportPro", "qt.exportProBtn"},
      {"menuExportPptx", "qt.exportPptxBtn"},
      {"menuExportProTheme", "qt.menuExportProTheme"},
      {"menuQuit", "menu.quit"}, {"menuRunPipeline", "qt.runPipeline"},
      {"menuClean", "smartClean"}, {"menuSheet", "filterGroup"},
      {"menuOrganize", "smartStructure"},
      {"menuCopyPaged", "qt.menuCopyPaged"},
      {"menuSaveLibrary", "saveCurrent"}, {"menuDemo", "qt.menuDemo"},
      {"menuUndo", "qt.menuUndo"}, {"menuRedo", "qt.menuRedo"},
      {"menuCut", "qt.menuCut"}, {"menuCopy", "qt.menuCopy"},
      {"menuPaste", "qt.menuPaste"}, {"menuSelectAll", "qt.menuSelectAll"},
      {"menuFind", "qt.menuFind"}, {"menuReplace", "qt.menuReplace"},
      {"menuZoomIn", "qt.menuZoomIn"}, {"menuZoomOut", "qt.menuZoomOut"},
      {"menuZoomReset", "qt.menuZoomReset"},
      {"menuFullScreen", "qt.menuFullScreen"},
      {"menuUsage", "qt.usageTitle"}, {"menuRunLog", "qt.runLogTitle"},
      {"checkUpdateAction", "button.checkUpdate"},
      {"feedbackAction", "qt.feedback"}, {"menuAbout", "qt.aboutTitle"},
      {"menuEnzonicUsage", "qt.enzonicUsageTitle"},
      {"menuImportPro", "qt.menuImportPro"},
      {"menuImportProTheme", "qt.menuImportProTheme"},
      {"menuExportProBundle", "qt.menuExportProBundle"},
      {"menuPrint", "qt.menuPrint"},
      {"menuSemantic", "qt.menuSemantic"},
      {"menuAdvanced", "qt.menuAdvanced"},
      {"menuPresets", "qt.menuPresets"},
      {"menuPresent", "qt.menuPresent"},
      {"menuBgVideo", "qt.menuBgVideo"},
      {"menuBgVideoToggle", "qt.menuBgVideoToggle"},
      {"menuBgVideoClear", "qt.menuBgVideoClear"},
      {"menuDownloadUpdate", "qt.menuDownloadUpdate"},
      {"menuFeedbackList", "qt.menuFeedbackList"},
      {"menuOcrPacks", "qt.menuOcrPacks"},
      {"menuOcrEngine", "qt.menuOcrEngine"},
      {"menuGithubSync", "qt.menuGithubSync"},
      {"menuCentralLibrary", "qt.menuCentralLibrary"}};
  for (auto* a : findChildren<QAction*>()) {
    const QString name = a->objectName();
    if (kActionKeys.contains(name)) {
      QString t = esc(uiTr(kActionKeys[name]));
      if (name == QStringLiteral("menuImport") ||
          name.startsWith(QStringLiteral("menuExport")))
        if (!t.endsWith(QStringLiteral("…"))) t += QStringLiteral("…");
      a->setText(t);
    } else if (name.startsWith(QStringLiteral("menuUiTheme_"))) {
      const QString id = name.mid(12);
      for (const auto& t : lyriccore::builtinUiThemes())
        if (id == QString::fromUtf8(t.id))
          a->setText(esc(uiTr(QStringLiteral("uiTheme.") +
                              QString::fromUtf8(t.electronKey))));
    }
  }
  {
    static const QHash<QString, QString> kGroupKeys = {
        {"fontGroupFamily", "qt.fontGroupFamily"},
        {"fontGroupStyle", "qt.fontGroupStyle"},
        {"fontPreviewGroup", "qt.fontPreviewLabel"},
        {"menuThemeSub", "qt.menuThemeSub"},
        {"menuZoomSub", "qt.menuZoomSub"},
        {"menuBgSub", "qt.menuBgSub"},
        {"menuUpdateSub", "qt.menuUpdateSub"},
        {"menuFeedbackSub", "qt.menuFeedbackSub"},
        {"menuOcrSub", "qt.menuOcrSub"},
        {"menuSyncSub", "qt.menuSyncSub"},
        {"splitCapacityGroup", "qt.splitCapacityGroup"},
        {"splitModeGroup", "qt.splitModeGroup"},
        {"splitPreviewGroup", "qt.splitPreviewGroup"}};
    for (auto* g : findChildren<QGroupBox*>())
      if (kGroupKeys.contains(g->objectName()))
        g->setTitle(esc(uiTr(kGroupKeys[g->objectName()])));
    for (auto* m : findChildren<QMenu*>())
      if (kGroupKeys.contains(m->objectName()))
        m->setTitle(esc(uiTr(kGroupKeys[m->objectName()])));
    refreshSplitPreview();
    refreshThemeCards();
    if (fontPreview_)
      fontPreview_->setText(uiTr(QStringLiteral("qt.fontPreviewSample")));
  }
  if (recentMenu_) {
    recentMenu_->setTitle(esc(uiTr(QStringLiteral("qt.recentFiles"))));
    rebuildRecentMenu();
  }
  // 动态区：字体提示/段落列表/歌库分类过滤/预览校验/状态与各提示
  setFontFamily(fontFamily_);
  refreshSectionList();
  refreshLibraryUi();
  renderPreviewFit();
  refreshCanvasUi();
  if (!lastErrorSrc_.isEmpty()) lastError_ = renderSource(lastErrorSrc_);
  if (!searchHintSrc_.isEmpty()) searchHint_ = renderSource(searchHintSrc_);
  refreshSearchUi();
  if (auto* e = findChild<QPlainTextEdit*>(QStringLiteral("translateResult")))
    e->setPlaceholderText(uiTr(QStringLiteral("qt.translateResultPh")));
  refreshTranslateKeyState();
  if (!translateStatusSrc_.isEmpty())
    translateStatus_ = renderSource(translateStatusSrc_);
  if (status_ && !lastStatusSrc_.isEmpty())
    setStatusLabel(renderSource(lastStatusSrc_));
  fitNavText();
}


void MainWindow::setError(const QString& msg) {
lastErrorSrc_ = StatusSource{QString(), {}, msg};
lastError_ = renderSource(lastErrorSrc_);
lastStatusSrc_ = lastErrorSrc_;
setStatusLabel(lastError_);
emit statusMessage(lastError_);
}

void MainWindow::setUiLangCode(const QString& code) {
  uiLang_ = QString::fromUtf8(
      lyriccore::uiLangCode(lyriccore::parseUiLang(code.toUtf8().toStdString())));
  retranslateUi();  // 9 模块+菜单+控件+状态文案实时刷新
  scheduleAutoSave();
}

