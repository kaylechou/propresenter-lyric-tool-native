// ❓残留补测（2026-12-21）：逐控件审计 helptip 注册表与界面覆盖。
// 口径：主窗 + 19 个可构造对话框内全部可交互控件（按钮/勾选/单选/
// 下拉/步进/单行多行编辑/列表树表/滑杆/页签栏，复合控件内部子件与
// ❓按钮本身不重复计）必须满足其一：
//   ① objectName 在注册表且已实际安装 ❓（helpTipInstalled）；
//   ② 在下方显式豁免清单（逐条注明理由）。
// 另锁：注册表无重复/五语标题正文全非空/无死键（每条至少在一处
// 界面实际安装）、菜单 menuTipFor 57 动作五语非空、主窗全部命名
// QAction 有 statusTip/toolTip（Qt 内部动作除外）、包装宽度无违例。
// 不声称 326/326：326 为审计控件口径（含标签/分组/状态等非交互
// 控件与菜单项），本测试只对可交互控件实例计数并打印。
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSlider>
#include <QTabBar>
#include <QTextEdit>
#include <cstdio>
#include <functional>
#include <vector>
#include "../app/help_tip.hpp"
#include "../app/mainwindow.hpp"

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { \
  std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)

// 显式豁免清单（objectName -> 理由）。新增未覆盖控件必须补 ❓ 或
// 在此登记理由，否则本测试失败；豁免项若已不存在也失败（防清单腐烂，
// updateDownloadCancelBtn 为下载时才建的状态栏钮、静态豁免不查存在）。
static const QHash<QString, const char*> kExempt = {
    // 瞬时取消钮：操作进行时才显示，包装后隐藏期会留浮空 ❓
    // （批4-A opCancelBtn 包装违例撤除先例）；文案「取消」自明。
    {"opCancelBtn", "status-bar transient cancel, hidden when idle"},
    {"feedbackOpCancelBtn", "dialog transient cancel, hidden when idle"},
    {"ghOpCancelBtn", "dialog transient cancel, hidden when idle"},
    {"centralOpCancelBtn", "dialog transient cancel, hidden when idle"},
    {"enzonicUsageCancelBtn", "dialog transient cancel, hidden when idle"},
    {"feedbackListCancelBtn", "dialog transient cancel, hidden when idle"},
    {"ocrCloudTestCancelBtn", "dialog transient cancel, hidden when idle"},
    {"ocrPackCancelBtn", "dialog transient cancel, hidden when idle"},
    {"updateDownloadCancelBtn", "status-bar transient cancel (static)"},
    // 只读展示区：内容本身即说明/结果，无可操作项需另加 ❓。
    {"usageDialogBody", "read-only help text itself"},
    {"runLogDialogBody", "read-only log text"},
    {"aboutDialogBody", "read-only about text"},
    {"netTestResults", "read-only result output"},
    // Qt 框架内部控件，非本应用界面。
    {"qt_menubar_ext_button", "Qt internal menubar overflow button"},
};

static bool interactive(QWidget* w) {
  return qobject_cast<QAbstractButton*>(w) || qobject_cast<QComboBox*>(w) ||
         qobject_cast<QAbstractSpinBox*>(w) || qobject_cast<QLineEdit*>(w) ||
         qobject_cast<QPlainTextEdit*>(w) || qobject_cast<QTextEdit*>(w) ||
         qobject_cast<QAbstractItemView*>(w) || qobject_cast<QSlider*>(w) ||
         qobject_cast<QTabBar*>(w);
}

static QSet<QString> g_installedKeys;  // 全界面实际安装过的注册表 key
static QSet<QString> g_exemptSeen;
static int g_total = 0, g_covered = 0, g_exemptCount = 0;

static void scan(QWidget* root, const char* where,
                 const QSet<QString>& reg) {
  int total = 0, covered = 0, exempt = 0;
  for (QWidget* w : root->findChildren<QWidget*>()) {
    if (!interactive(w)) continue;
    const QString name = w->objectName();
    if (name.startsWith(QStringLiteral("helpTip_"))) continue;  // ❓本身
    bool inner = false;  // 复合控件内部子件（spin/combo 的编辑框等）
    for (QWidget* p = w->parentWidget(); p && p != root; p = p->parentWidget())
      if (interactive(p) && !p->objectName().isEmpty() &&
          !p->objectName().startsWith(QStringLiteral("helpTipWrap_"))) {
        inner = true;
        break;
      }
    if (inner) continue;
    ++total;
    const bool inst = w->property("helpTipInstalled").toBool();
    if (inst && reg.contains(name)) {
      ++covered;
      g_installedKeys.insert(name);
      continue;
    }
    if (kExempt.contains(name)) {
      ++exempt;
      g_exemptSeen.insert(name);
      // 豁免前提复核：瞬时取消钮初始必须隐藏（否则应补 ❓）。
      if (name.endsWith(QStringLiteral("CancelBtn")) ||
          name == QStringLiteral("opCancelBtn"))
        CHECK(!w->isVisible());
      continue;
    }
    std::printf("UNCOVERED %s %s %s installed=%d inRegistry=%d\n", where,
                name.isEmpty() ? "(unnamed)" : name.toUtf8().constData(),
                w->metaObject()->className(), (int)inst,
                (int)reg.contains(name));
    CHECK(false);  // 未覆盖且未豁免（含未命名控件）
  }
  std::printf("%s interactive=%d covered=%d exempt=%d installed=%d\n", where,
              total, covered, exempt, helptip::installedCount(root));
  g_total += total;
  g_covered += covered;
  g_exemptCount += exempt;
  CHECK(total == covered + exempt);
  CHECK(helptip::wrappedWidthViolations(root).isEmpty());
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  MainWindow win;
  win.setProperty("tqSuppressConfirm", true);
  win.resize(1280, 800);
  win.show();
  app.processEvents();

  // 注册表：计数/无重复/五语标题正文全非空。
  const QStringList keys = helptip::registeredKeys();
  const QSet<QString> reg(keys.begin(), keys.end());
  std::printf("help registered=%d\n", (int)keys.size());
  CHECK(keys.size() == 447);  // beta.7 416 + beta.8 色板/字号/滚动31
  CHECK(keys.size() == reg.size());
  for (const QString& k : keys)
    for (const char* lang : {"zh-CN", "zh-TW", "en", "ja", "ko"}) {
      CHECK(!helptip::titleFor(k, QString::fromUtf8(lang)).isEmpty());
      CHECK(!helptip::bodyFor(k, QString::fromUtf8(lang)).isEmpty());
    }
  // 本批补齐项在册。
  for (const char* k : {"labelBgSwatchHexEdit", "labelTextSwatchHexEdit",
                        "labelClassVerseSwatch", "labelClassChorusPalette",
                        "labelClassBridgeHotKey", "labelBgPalette",
                        "labelBgHotKey", "labelTextSwatchPalette",
                        "canvasPreset0", "canvasPreset1", "canvasPreset2",
                        "canvasPreset3", "canvasPreset4",
                        "enzonicUsageCloseBtn", "presentCancel"})
    CHECK(reg.contains(QString::fromUtf8(k)));

  // 逐控件扫描：主窗 + 20 对话框（全局监听 show 时自动安装 ❓）。
  scan(&win, "mainwindow", reg);
  struct Dlg { const char* name; std::function<QDialog*()> make; };
  const std::vector<Dlg> dlgs = {
      {"advanced", [&] { return win.createAdvancedSettingsDialog(); }},
      {"findReplace", [&] { return win.createFindReplaceDialog(); }},
      {"canvas", [&] { return win.createCanvasSetupDialog(); }},
      {"feedback", [&] { return win.createFeedbackDialog(); }},
      {"usage", [&] { return win.createUsageDialog(); }},
      {"networkTest", [&] { return win.createNetworkTestDialog(); }},
      {"runLog", [&] { return win.createRunLogDialog(); }},
      {"about", [&] { return win.createAboutDialog(); }},
      {"previewZoom", [&] { return win.createPreviewZoomDialog(0); }},
      {"loginFetch", [&] { return win.createLoginFetchDialog(-1); }},
      {"googleCaptcha",
       [&] { return win.createGoogleCaptchaDialog("t", "a"); }},
      {"githubSync", [&] { return win.createGithubSyncDialog(); }},
      {"central", [&] { return win.createCentralLibraryDialogFixed(); }},
      {"enzonicUsage", [&] { return win.createEnzonicUsageDialog(); }},
      {"feedbackList", [&] { return win.createFeedbackListDialog(); }},
      {"ocrEngine", [&] { return win.createOcrEngineDialog(); }},
      {"ocrPacks", [&] { return win.createOcrPacksDialog(); }},
      {"semantic", [&] { return win.createSemanticDialog(); }},
      {"presets", [&] { return win.createPresetsDialog(); }},
      {"present", [&] { return win.createPresentDialog(); }},
  };
  for (const auto& d : dlgs) {
    QDialog* dlg = d.make();
    CHECK(dlg != nullptr);
    if (!dlg) continue;
    dlg->show();
    app.processEvents();
    scan(dlg, d.name, reg);
    delete dlg;
    app.processEvents();
  }
  std::printf("TOTAL interactive=%d covered=%d exempt=%d coverage=%.1f%% "
              "(excl. exempt %.1f%%)\n",
              g_total, g_covered, g_exemptCount,
              g_total ? 100.0 * g_covered / g_total : 0.0,
              g_total - g_exemptCount
                  ? 100.0 * g_covered / (g_total - g_exemptCount)
                  : 0.0);
  CHECK(g_covered + g_exemptCount == g_total);

  // 无死键：每条注册至少在一处界面实际安装。
  for (const QString& k : keys) {
    if (!g_installedKeys.contains(k))
      std::printf("DEAD registry key never installed: %s\n",
                  k.toUtf8().constData());
    CHECK(g_installedKeys.contains(k));
  }
  // 豁免清单不腐烂：除静态项外每条都应实际出现。
  for (auto it = kExempt.begin(); it != kExempt.end(); ++it) {
    if (it.key() == QStringLiteral("updateDownloadCancelBtn")) continue;
    if (!g_exemptSeen.contains(it.key()))
      std::printf("STALE exemption not seen: %s\n", it.key().toUtf8().constData());
    CHECK(g_exemptSeen.contains(it.key()));
  }

  // 菜单：menuTipFor 57 动作五语非空（菜单内放不了 ❓ 的替代口径）。
  static const char* kMenuActions[] = {
      "menuImport", "menuImportPro", "menuImportProTheme", "menuOcrPacks",
      "menuOcrEngine", "menuExportTxt", "menuExportPro", "menuExportPptx",
      "menuExportProTheme", "menuExportProBundle", "menuPrint", "menuQuit",
      "menuNewClear", "menuRunPipeline", "menuClean", "menuSheet",
      "menuOrganize", "menuCopyPaged", "menuSaveLibrary", "menuSemantic",
      "menuGithubSync", "menuCentralLibrary", "menuAdvanced", "menuPresets",
      "menuDemo", "menuToSimp", "menuToTrad", "menuPinyinToggle",
      "menuToneToggle", "menuEnglishToggle", "menuTranslatePage", "menuUndo",
      "menuRedo", "menuCut", "menuCopy", "menuPaste", "menuSelectAll",
      "menuFind", "menuReplace", "menuZoomIn", "menuZoomOut", "menuZoomReset",
      "menuPresent", "menuBgVideo", "menuBgVideoToggle", "menuBgVideoClear",
      "menuPrevPage", "menuNextPage", "menuFullScreen", "menuUsage",
      "menuRunLog", "feedbackAction", "menuFeedbackList", "checkUpdateAction",
      "menuDownloadUpdate", "menuEnzonicUsage", "menuAbout"};
  int menuMapped = 0;
  for (const char* a : kMenuActions) {
    ++menuMapped;
    for (const char* lang : {"zh-CN", "zh-TW", "en", "ja", "ko"})
      CHECK(!helptip::menuTipFor(QString::fromUtf8(a),
                                 QString::fromUtf8(lang))
                 .isEmpty());
  }
  CHECK(menuMapped == 57);
  // 主窗全部命名 QAction 有悬浮说明（语言/主题等动态动作含在内；
  // Qt 内部清除动作除外）。
  int actTotal = 0, actTip = 0;
  QSet<QString> seenActions;
  for (QAction* a : win.findChildren<QAction*>()) {
    const QString n = a->objectName();
    if (n.isEmpty() || seenActions.contains(n) || a->isSeparator()) continue;
    seenActions.insert(n);
    ++actTotal;
    if (!a->statusTip().isEmpty() || !a->toolTip().isEmpty()) {
      ++actTip;
      continue;
    }
    std::printf("ACTION-NOTIP %s\n", n.toUtf8().constData());
    CHECK(n == QStringLiteral("_q_qlineeditclearaction"));
  }
  std::printf("menu actions named=%d withTip=%d menuTipForMapped=%d\n",
              actTotal, actTip, menuMapped);

  std::printf("help_coverage checks=%d failures=%d\n", checks, failures);
  return failures ? 1 : 0;
}
