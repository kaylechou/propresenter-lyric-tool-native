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
#include "help_tip.hpp"
#include "ui_style.hpp"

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
      // 批3-E：去序号（审计 B16，网页版无序号），图标在外壳构建时加。
      b->setText(esc(uiTr(QString::fromUtf8(kNavKeys[i]))));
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
      {"searchResultsTitle", "qt.searchResultsTitle"},
      {"searchLoginFetch", "qt.searchLoginFetchBtn"}, {"prevPage", "prevPage"},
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
      {"italicCheck", "italicLabel"}, {"auxStrokeCheck", "qt.auxStroke"},
      {"previewEditFontComboLabel", "qt.fontComboLabel"},
      {"previewEditSizeComboLabel", "qt.sizeComboLabel"},
      {"sectionRename", "qt.rename"},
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
      {"sectionAlignLabel", "qt.fontAlignLabel"},
      {"sectionLineHeightLabel", "qt.fontLineHeightLabel"},
      {"charFormatLineLabel", "qt.lineNoPrefix"},
      {"charFormatStartLabel", "qt.startCharPrefix"},
      {"charFormatEndLabel", "qt.endCharPrefix"},
      {"charFormatScaleLabel", "qt.charScaleLabel"},
      {"previewZoomLabel", "qt.previewZoomPrefix"},
      {"labelLangLabel", "qt.labelLangLabel"},
      {"labelBgSwatchLabel", "qt.labelBgLabel"},
      {"labelTextSwatchLabel", "qt.labelTextLabel"},
      {"labelClassVerseSwatchLabel", "qt.labelClassVerse"},
      {"labelClassPrechorusSwatchLabel", "qt.labelClassPrechorus"},
      {"labelClassChorusSwatchLabel", "qt.labelClassChorus"},
      {"labelClassPostchorusSwatchLabel", "qt.labelClassPostchorus"},
      {"labelClassBridgeSwatchLabel", "qt.labelClassBridge"},
      {"labelClassIntroSwatchLabel", "qt.labelClassIntro"},
      {"labelClassInterludeSwatchLabel", "qt.labelClassInterlude"},
      {"labelClassOutroSwatchLabel", "qt.labelClassOutro"},
      {"labelClassRapSwatchLabel", "qt.labelClassRap"},
      {"labelClassSoloSwatchLabel", "qt.labelClassSolo"},
      {"labelHotKeysLabel", "qt.labelHotKeysLabel"},
      {"labelBgHotKeyLabel", "qt.labelClassOther"},
      {"labelClassVerseHotKeyLabel", "qt.labelClassVerse"},
      {"labelClassPrechorusHotKeyLabel", "qt.labelClassPrechorus"},
      {"labelClassChorusHotKeyLabel", "qt.labelClassChorus"},
      {"labelClassPostchorusHotKeyLabel", "qt.labelClassPostchorus"},
      {"labelClassBridgeHotKeyLabel", "qt.labelClassBridge"},
      {"labelClassIntroHotKeyLabel", "qt.labelClassIntro"},
      {"labelClassInterludeHotKeyLabel", "qt.labelClassInterlude"},
      {"labelClassOutroHotKeyLabel", "qt.labelClassOutro"},
      {"labelClassRapHotKeyLabel", "qt.labelClassRap"},
      {"labelClassSoloHotKeyLabel", "qt.labelClassSolo"},
      // 批2收口 B/C 新增标签（37）：导入/校对/字体/拆页/段落
      {"importTitleLabel", "qt.songTitle"},
      {"importArtistLabel", "qt.songArtist"},
      {"importSegPaste", "qt.importSegPaste"},
      {"importSegSheet", "qt.importSegSheet"},
      {"importSegSearch", "searchTab"},
      {"importPasteHint", "qt.importPasteHint"},
      {"importSheetHint", "qt.importSheetHint"},
      {"importSheetFile", "qt.importSheetFile"},
      {"importOcrLabel", "qt.ocrEngineLabel"},
      {"importSheetNote", "qt.importSheetNote"},
      {"importSheetDropZone", "qt.importSheetDropZone"},
      {"importSearchHint", "qt.importSearchHint"},
      {"importOptLabel", "qt.importOptLabel"},
      {"importExportLabel", "button.export"},
      {"proofTitleLabel", "qt.songTitle"},
      {"proofArtistLabel", "qt.songArtist"},
      {"proofLyricHint", "qt.proofLyricHint"},
      {"proofOptLabel", "qt.proofOptLabel"},
      {"proofEntryLabel", "qt.proofEntryLabel"},
      {"proofConvLabel", "qt.proofConvLabel"},
      {"fontSearchLabel", "qt.fontSearchLabel"},
      {"fontHintLabel", "qt.fontHintLabel"},
      {"textColorHexLabel", "qt.textColorHexLabel"},
      {"fontStyleRowLabel", "qt.boldItalicLabel"},
      {"splitTitleLabel", "tq17GroupTitle"},
      {"splitCapacityNote", "qt.splitCapacityNote"},
      {"splitLabelTagLabel", "qt.sectionLabelTagLabel"},
      {"splitLabelTagNote", "qt.splitLabelTagNote"},
      {"splitZhLabel", "lyricSize"},
      {"sectionListLabel", "qt.sectionListLabel"},
      {"sectionNameLabel", "qt.sectionNamePh"},
      {"charFormatStyleLabel", "qt.boldItalicLabel"},
      {"charFormatFontLabel", "qt.charFormatFontLabel"},
      {"labelPreviewLabel", "qt.labelPreviewLabel"},
      {"labelOnceNote", "qt.labelOnceNote"},
      {"nextLineColorLabel", "nxColor"},
      {"nextLinePosLabel", "livelyLbPos"},
      {"canvasSettingsBtn", "qt.canvasSettingsBtn"},
      {"previewZoomBtn", "qt.previewZoomBtn"},
      {"previewBgBtn", "qt.previewBgBtn"},
      {"previewBgClearBtn", "qt.previewBgClearBtn"},
      // 批4-B 页内残留绑定
      {"categorizeSong", "qt.libCategorizeBtn"},
      {"githubSyncBtn", "qt.libGithubSyncBtn"},
      {"centralLibraryBtn", "qt.libCentralBtn"},
      {"charFormatColorLabel", "qt.paraColorLabel"},
      {"applyCharFormatFull", "qt.applyCharFormatFullBtn"},
      {"charFormatBold", "qt.charFormatBold"},
      {"charFormatItalic", "qt.charFormatItalic"},
      {"nextLineCheck", "qt.nextLineCheck"},
      {"nextLineLabel", "qt.nextLineTextLabel"},
      {"nextLineModeLabel", "qt.nextLineModeLabel"},
      {"fontEffectsLabel", "qt.fontEffectsLabel"},
      {"strokeCheck", "qt.strokeCheck"},
      {"shadowCheck", "qt.shadowCheck"},
      {"gradientCheck", "qt.gradientCheck"},
      {"nextLineSizeLabel", "qt.nextLineSizeLabel2"},
      {"labelAsTagCheck", "qt.labelAsTagCheck"},
      {"semanticBtn", "qt.proofSemanticBtn"},
      {"splitHint", "qt.splitHint"},
      {"opCancelBtn", "button.cancel"},
      {"garbleBtn", "qt.proofGarbleBtn"},
      {"aiProviderLabel", "qt.aiProviderLabel"}};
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
      {"proofTitleEdit", "livelyLbTitle"},
      {"proofArtistEdit", "livelyLbArtist"},
      {"proofLyricInput", "qt.proofLyricPh"},
      {"textColorEdit", "qt.textColorPh"},
      {"charFormatFont", "qt.charFormatFontPh"},
      {"nextLineEdit", "qt.nextLineEditPh"}};
  for (auto it = kPhKeys.constBegin(); it != kPhKeys.constEnd(); ++it) {
    if (auto* e = findChild<QLineEdit*>(it.key()))
      e->setPlaceholderText(uiTr(it.value()));
    else if (auto* e = findChild<QPlainTextEdit*>(it.key()))
      e->setPlaceholderText(uiTr(it.value()));
  }
  // 数值框标签独立在左（1.1.1）：标签与数值不再挤同一输入框，
  // 所有 spin 前缀清空，标签走 kLabelKeys 独立 QLabel。
  for (auto* sp : findChildren<QSpinBox*>()) sp->setPrefix(QString());
  for (auto* sp : findChildren<QDoubleSpinBox*>())
    sp->setPrefix(QString());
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
  reCombo(QStringLiteral("pageByCombo"),
          {QStringLiteral("qt.pageByCharsLines"),
           QStringLiteral("qt.pageByLines"),
           QStringLiteral("qt.pageByChars")});
  reCombo(QStringLiteral("paginateModeCombo"),
          {QStringLiteral("qt.paginateBySection"),
           QStringLiteral("qt.paginateContinuous")});
  reCombo(QStringLiteral("nextLineModeCombo"),
          {QStringLiteral("qt.nextLineModeAuto"),
           QStringLiteral("qt.nextLineModeNone"),
           QStringLiteral("qt.nextLineModeCustom")});
  reCombo(QStringLiteral("nextLinePosCombo"),
          {QStringLiteral("qt.nextLinePosBottom"),
           QStringLiteral("qt.nextLinePosTop"),
           QStringLiteral("qt.nextLinePosBottomLeft"),
           QStringLiteral("qt.nextLinePosBottomRight"),
           QStringLiteral("qt.nextLinePosTopLeft"),
           QStringLiteral("qt.nextLinePosTopRight")});
  if (auto* cb = findChild<QComboBox*>(QStringLiteral("labelLangCombo")))
    if (cb->count() > 0)
      cb->setItemText(0, esc(uiTr(QStringLiteral("qt.labelLangFollow"))));
  reCombo(QStringLiteral("previewEditTransform"),
          {QStringLiteral("qt.previewEditTransformNone"),
           QStringLiteral("qt.previewEditTransformUpper"),
           QStringLiteral("qt.previewEditTransformLower"),
           QStringLiteral("qt.previewEditTransformTitle")});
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
      {"menuCentralLibrary", "qt.menuCentralLibrary"},
      {"menuNewClear", "qt.menuNewClear"}, {"menuToSimp", "qt.menuToSimp"},
      {"menuToTrad", "qt.menuToTrad"},
      {"menuPinyinToggle", "qt.menuPinyinToggle"},
      {"menuToneToggle", "qt.menuToneToggle"},
      {"menuEnglishToggle", "qt.menuEnglishToggle"},
      {"menuTranslatePage", "qt.menuTranslatePage"},
      {"menuPrevPage", "qt.menuPrevPage"},
      {"menuNextPage", "qt.menuNextPage"}};
  for (auto* a : findChildren<QAction*>()) {
    const QString name = a->objectName();
    if (kActionKeys.contains(name)) {
      QString t = esc(uiTr(kActionKeys[name]));
      if (name == QStringLiteral("menuImport") ||
          name.startsWith(QStringLiteral("menuExport")))
        if (!t.endsWith(QStringLiteral("…"))) t += QStringLiteral("…");
      a->setText(t);
      // 批4-A 菜单悬浮说明随语言刷新（statusTip/toolTip）。
      const QString tip = helptip::menuTipFor(name, uiLang_);
      if (!tip.isEmpty()) { a->setStatusTip(tip); a->setToolTip(tip); }
    } else if (name.startsWith(QStringLiteral("menuUiTheme_")) ||
               name.startsWith(QStringLiteral("topUiTheme_"))) {
      // 菜单与顶栏主题动作同口径重译（含 dark-glass，批2收口）。
      const QString id = name.mid(name.indexOf(QLatin1Char('_')) + 1);
      for (const auto& t : uistyle::allUiThemes())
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
        {"splitPreviewGroup", "qt.splitPreviewGroup"},
        // 批2收口 B/C 新增分组（9）
        {"importSongGroup", "qt.songInfoGroup"},
        {"importBottomGroup", "qt.importBottomGroup"},
        {"proofSongGroup", "qt.songInfoGroup"},
        {"proofLyricGroup", "qt.proofLyricGroup"},
        {"proofCleanGroup", "qt.proofCleanGroup"},
        {"paraManageGroup", "qt.paraManageGroup"},
        {"paraCharFormatGroup", "qt.paraCharFormatGroup"},
        {"paraLabelGroup", "qt.sectionLabelTagLabel"},
        {"paraNextLineGroup", "qt.nextLineGroup"},
        {"previewEditGroup", "qt.previewEditGroup"}};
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
  // 批2收口：B/C 动态标签切语言即时刷新（不残留上一语言）。
  if (auto* l = findChild<QLabel*>(QStringLiteral("importOcrStatus")))
    l->setText(ocrStatusText());
  if (auto* l = findChild<QLabel*>(QStringLiteral("proofLyricStats"))) {
    const QString t = input_ ? input_->toPlainText() : QString();
    const QString trimmed = t.trimmed();
    const int lines = trimmed.isEmpty()
                          ? 0
                          : (int)trimmed.split(QLatin1Char('\n')).size();
    l->setText(uiTr(QStringLiteral("qt.proofLyricStats"))
                   .arg(lines)
                   .arg((int)t.size()));
  }
  if (auto* l = findChild<QLabel*>(QStringLiteral("fontCountLabel"))) {
    const int total = l->property("fontTotal").toInt();
    if (total > 0) {
      l->setText(uiTr(QStringLiteral("qt.fontCount"))
                     .arg(total)
                     .arg(l->property("fontShown").toInt()));
      if (auto* e = findChild<QLineEdit*>(QStringLiteral("fontSearch")))
        e->setPlaceholderText(
            uiTr(QStringLiteral("qt.fontSearchPh")).arg(total));
    }
  }
  // 批4-B 色块与主题列表 tooltip 随语言刷新
  if (auto* b = findChild<QPushButton*>(QStringLiteral("textColorSwatch")))
    b->setToolTip(uiTr(QStringLiteral("qt.textColorSwatchTip")));
  if (auto* b = findChild<QPushButton*>(QStringLiteral("labelBgSwatch")))
    b->setToolTip(uiTr(QStringLiteral("qt.labelBgLabel")) +
                  uiTr(QStringLiteral("qt.swatchPickTip")));
  if (auto* b = findChild<QPushButton*>(QStringLiteral("labelTextSwatch")))
    b->setToolTip(uiTr(QStringLiteral("qt.labelTextLabel")) +
                  uiTr(QStringLiteral("qt.swatchPickTip")));
  if (auto* b = findChild<QPushButton*>(QStringLiteral("nextLineColorSwatch")))
    b->setToolTip(uiTr(QStringLiteral("qt.nextLineColorTip")));
  if (themeList_) themeList_->setToolTip(uiTr(QStringLiteral("qt.themeCardTip")));
  // 字体下拉占位项/计数随语言重填（构造期中文不残留）
  if (auto* fs = findChild<QLineEdit*>(QStringLiteral("fontSearch"))) {
    if (auto* fc = findChild<QLabel*>(QStringLiteral("fontCountLabel")))
      fs->setPlaceholderText(uiTr(QStringLiteral("qt.fontSearchPh"))
                                 .arg(fc->property("fontTotal").toInt()));
    emit fs->textChanged(fs->text());
  }
  refreshFontPreview();   // fontPreviewCaption
  refreshThemePreview();  // themeStateLabel
  fitNavText();
  // 下拉项文本随语言变长短：重算弹出层最小宽（防英文长项被省略）
  uistyle::repairControlSizing(this);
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
  // B路真机审计：顶栏/菜单语言勾选即时同步（此前靠外壳 600ms
  // 定时器，设置载入/程序切换后勾选短暂指向旧语言）。
  for (auto* a : findChildren<QAction*>()) {
    const QString name = a->objectName();
    if (name.startsWith(QStringLiteral("menuLang_")) ||
        name.startsWith(QStringLiteral("topLang_")))
      a->setChecked(name.endsWith(uiLang_));
  }
  scheduleAutoSave();
}

