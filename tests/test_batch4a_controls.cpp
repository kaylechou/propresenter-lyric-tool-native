// 批4-A：326 控件 ❓扩围（对话框/高级设置）、菜单 statusTip/缺项/
// 快捷键、删除覆盖确认（抑制口径）、禁用态、空状态、拖放过滤、
// 右键菜单接线。offscreen；Win/Mac 真机未验。
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
#include <cstdio>
#include "../app/help_tip.hpp"
#include "../app/mainwindow.hpp"

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { \
  std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  MainWindow win;
  win.setProperty("tqSuppressConfirm", true);
  win.resize(1280, 800);
  win.show();
  app.processEvents();

  // ❓ 注册表扩围：148 -> 275，五语标题/正文全非空、无重复。
  const QStringList keys = helptip::registeredKeys();
  std::printf("help registered=%d installed=%d\n", (int)keys.size(),
              helptip::installedCount(&win));
  CHECK(keys.size() >= 270);
  CHECK(keys.size() == QSet<QString>(keys.begin(), keys.end()).size());
  for (const QString& k : keys)
    for (const char* lang : {"zh-CN", "zh-TW", "en", "ja", "ko"}) {
      CHECK(!helptip::titleFor(k, QString::fromUtf8(lang)).isEmpty());
      CHECK(!helptip::bodyFor(k, QString::fromUtf8(lang)).isEmpty());
    }
  // 页内 21 缺口 + 对话框/高级设置代表项已注册。
  for (const char* k : {"searchRecommend", "searchViewSource",
                        "splitZhJumpBtn", "fontSearch", "textColorSwatch",
                        "charFormatLine", "labelLangCombo", "nextLineCheck",
                        "findEdit", "centralResults", "feedbackBody",
                        "canvasCustomW", "semanticAcceptAll", "presetDelete",
                        "advStrokeOn", "advCcliNumber", "topUsage",
                        "exportBarPro", "zoomPrev"})
    CHECK(keys.contains(QString::fromUtf8(k)));
  for (const QString& v : helptip::wrappedWidthViolations(&win))
    std::printf("wrap violation: %s\n", v.toUtf8().constData());
  CHECK(helptip::wrappedWidthViolations(&win).isEmpty());

  // 对话框 ❓ 自动接入：高级设置/查找替换打开后 installed 增长。
  {
    QDialog* adv = win.createAdvancedSettingsDialog();
    adv->show();
    app.processEvents();
    const int n = helptip::installedCount(adv);
    std::printf("adv dialog help installed=%d\n", n);
    CHECK(n >= 40);
    CHECK(helptip::wrappedWidthViolations(adv).isEmpty());
    delete adv;
  }
  {
    QDialog* fr = win.createFindReplaceDialog();
    fr->show();
    app.processEvents();
    CHECK(helptip::installedCount(fr) >= 5);
    auto* status = fr->findChild<QLabel*>("findReplaceStatus");
    CHECK(status != nullptr);
    auto* findEdit = fr->findChild<QLineEdit*>("findEdit");
    auto* findBtn = fr->findChild<QPushButton*>("findNextBtn");
    CHECK(findEdit && findBtn);
    if (findEdit && findBtn) {
      findEdit->setText(QStringLiteral("不存在的词xyz"));
      findBtn->click();
      CHECK(status && !status->text().isEmpty());  // 未找到有反馈
    }
    delete fr;
  }

  // 菜单：缺项补齐 + statusTip 五语 + 快捷键。
  for (const char* name : {"menuNewClear", "menuToSimp", "menuToTrad",
                           "menuPinyinToggle", "menuToneToggle",
                           "menuEnglishToggle", "menuTranslatePage",
                           "menuPrevPage", "menuNextPage", "menuExportPro"}) {
    auto* a = win.findChild<QAction*>(QString::fromUtf8(name));
    CHECK(a != nullptr);
    if (a) CHECK(!a->statusTip().isEmpty());
  }
  {
    auto* a = win.findChild<QAction*>("menuExportPro");
    CHECK(a && a->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_E));
    auto* p = win.findChild<QAction*>("menuPinyinToggle");
    auto* box = win.findChild<QCheckBox*>("pinyinCheck");
    CHECK(p && box && p->isCheckable());
    if (p && box) {
      const bool before = box->isChecked();
      p->trigger();
      CHECK(box->isChecked() != before);
      p->trigger();
      CHECK(box->isChecked() == before);
    }
  }
  CHECK(win.findChild<QShortcut*>("moduleShortcut0") != nullptr);
  CHECK(win.findChild<QShortcut*>("moduleShortcut8") != nullptr);
  CHECK(win.findChild<QShortcut*>("searchShortcut") != nullptr);
  // 切语言后菜单 statusTip 跟随（en 非中文）。
  win.setUiLangCode(QStringLiteral("en"));
  app.processEvents();
  {
    auto* a = win.findChild<QAction*>("menuExportPro");
    CHECK(a && a->statusTip().contains(QStringLiteral("ProPresenter")));
    auto* n = win.findChild<QAction*>("menuNewClear");
    CHECK(n && n->text().contains(QStringLiteral("New")));
  }
  win.setUiLangCode(QStringLiteral("zh-CN"));
  app.processEvents();

  // 禁用态 + 空状态：无分页时翻页/放大禁用，预览空覆盖层可见。
  win.refreshControlStates();
  auto btn = [&](const char* n) {
    return win.findChild<QPushButton*>(QString::fromUtf8(n));
  };
  CHECK(btn("prevPage") && !btn("prevPage")->isEnabled());
  CHECK(btn("nextPage") && !btn("nextPage")->isEnabled());
  CHECK(btn("previewZoomBtn") && !btn("previewZoomBtn")->isEnabled());
  CHECK(btn("deleteLibrarySong") && !btn("deleteLibrarySong")->isEnabled());
  CHECK(btn("sectionRemove") && !btn("sectionRemove")->isEnabled());
  CHECK(btn("searchViewSource") && !btn("searchViewSource")->isEnabled());
  {
    auto* preview = win.findChild<QListWidget*>("pagePreview");
    CHECK(preview != nullptr);
    if (preview) {
      auto* label = preview->viewport()->findChild<QLabel*>(
          "pagePreviewEmptyLabel");
      CHECK(label != nullptr);
      if (label && preview->count() == 0) CHECK(!label->isHidden());
    }
    auto* lib = win.findChild<QListWidget*>("libraryList");
    CHECK(lib && lib->viewport()->findChild<QLabel*>(
                     "libraryListEmptyLabel") != nullptr);
  }

  // 确认抑制口径 + 删除按钮路径（抑制时直接删，不挂模态）。
  CHECK(win.confirmDestructive(QStringLiteral("test")));
  win.setTitleArtist(QStringLiteral("批4A测试歌"), QString());
  win.setInputText(QStringLiteral("主歌\n如鹿切慕溪水\n我心切慕祢"));
  CHECK(win.runPipeline());
  app.processEvents();
  win.refreshControlStates();
  CHECK(btn("nextPage") && btn("nextPage")->isEnabled());
  CHECK(btn("prevPage") && !btn("prevPage")->isEnabled());

  // 拖放过滤：不支持类型拒绝且不改输入。
  const QString before =
      win.findChild<QPlainTextEdit*>("lyricInput")->toPlainText();
  CHECK(!win.handleDroppedFiles({QStringLiteral("/tmp/x.exe"),
                                 QStringLiteral("/tmp/y.zip")}));
  CHECK(win.findChild<QPlainTextEdit*>("lyricInput")->toPlainText() ==
        before);

  // 右键菜单接线：七处 CustomContextMenu。
  for (const char* n : {"pagePreview", "libraryList", "sectionList",
                        "themeList", "templateList", "searchResults"}) {
    auto* w = win.findChild<QListWidget*>(QString::fromUtf8(n));
    CHECK(w && w->contextMenuPolicy() == Qt::CustomContextMenu);
  }

  std::printf("batch4a checks=%d failures=%d\n", checks, failures);
  return failures ? 1 : 0;
}
