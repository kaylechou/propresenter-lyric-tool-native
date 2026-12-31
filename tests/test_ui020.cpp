// 0.2.0 界面批测试：菜单空项补齐、预览所见即所得画布、自动落盘
// （变更防抖+关窗）、拖放导入、最近文件、窗口状态记忆、查找替换、
// 复制分页/示例、背景图、放大弹层、使用说明/运行日志/关于。
// LYRICTOOL_SHOT_DIR 设置时逐模块 offscreen 截图留档（对照 Electron 口径）。
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QMenu>
#include <QMenuBar>
#include <QPixmap>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>
#include "../app/mainwindow.hpp"
#include "../app/preview_canvas.hpp"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QTemporaryDir tmp;
  CHECK(tmp.isValid());
  MainWindow win;
  win.setSettingsDir(tmp.path());
  win.resize(1320, 800);
  win.show();
  CHECK(win.loadSettingsNow());  // 载入即启用自动落盘
  CHECK(win.autoSaveEnabled());
  CHECK(win.appVersion() == QStringLiteral("1.2.0-beta.9"));

  // 菜单六项且歌词/编辑非空、帮助含说明/日志/关于、视图含缩放/全屏
  const QList<QAction*> top = win.menuBar()->actions();
  CHECK(top.size() >= 6);
  CHECK(top[1]->menu()->actions().size() >= 6);
  CHECK(top[2]->menu()->actions().size() >= 8);
  for (const char* n : {"menuUsage", "menuRunLog", "menuAbout",
                        "menuZoomIn", "menuZoomOut", "menuFullScreen",
                        "menuUndo", "menuFind", "menuReplace",
                        "menuCopyPaged", "menuDemo", "menuExportProTheme"})
    CHECK(win.findChild<QAction*>(QLatin1String(n)) != nullptr);
  CHECK(win.findChild<QMenu*>(QStringLiteral("recentMenu")) != nullptr);

  // 示例 + 所见即所得画布 + 复制分页
  CHECK(win.loadDemoSong());
  CHECK(win.pageCount() >= 2);
  auto* canvas = win.findChild<PreviewCanvas*>(
      QStringLiteral("previewCanvas"));
  CHECK(canvas != nullptr);
  win.gotoModule(7);
  QTest::qWait(50);
  if (canvas) {
    CHECK(canvas->hasPage());
    const QPixmap shot = canvas->grab();
    CHECK(!shot.isNull() && shot.width() > 200);
  }
  CHECK(win.copyPagedText());
  CHECK(QGuiApplication::clipboard()->text().contains(
      QStringLiteral("如鹿")));
  // 放大弹层
  QDialog* zoom = win.createPreviewZoomDialog(0);
  CHECK(zoom != nullptr);
  if (zoom) {
    CHECK(zoom->findChild<PreviewCanvas*>(
              QStringLiteral("previewZoomCanvas")) != nullptr);
    delete zoom;
  }
  // 背景图：生成一张 png 设入再清除
  const QString bgPath = tmp.path() + QStringLiteral("/bg.png");
  QPixmap bg(64, 36);
  bg.fill(QColor(30, 60, 120));
  CHECK(bg.save(bgPath));
  CHECK(win.setPreviewBackground(bgPath));
  CHECK(win.previewBackground() == bgPath);
  CHECK(!win.setPreviewBackground(tmp.path() + QStringLiteral("/no.png")));
  CHECK(win.setPreviewBackground(QString()));

  // 查找替换
  win.setInputText(QStringLiteral("祢是我的力量\n祢是我的盾牌\n祢是我的力量"));
  CHECK(win.findNextInInput(QStringLiteral("力量")));
  CHECK(win.findReplaceInInput(QStringLiteral("力量"),
                               QStringLiteral("能力"), true) == 2);
  CHECK(win.findReplaceInInput(QStringLiteral("不存在"),
                               QStringLiteral("x"), true) == 0);

  // 拖放导入（走 handleDroppedFiles 同一入口）+ 最近文件
  const QString lyricPath = tmp.path() + QStringLiteral("/song.txt");
  {
    QFile f(lyricPath);
    CHECK(f.open(QIODevice::WriteOnly));
    f.write("主歌\n圣灵请祢来\n充满我心\n");
  }
  CHECK(win.handleDroppedFiles({lyricPath}));
  CHECK(win.recentFiles().contains(lyricPath));
  const QString txtOut = tmp.path() + QStringLiteral("/out.txt");
  CHECK(win.exportTxtTo(txtOut));
  CHECK(!win.recentFiles().isEmpty() &&
        win.recentFiles().first() == txtOut);

  // 自动落盘：改主题/装饰后防抖保存（不等关窗）
  win.setThemeId(QStringLiteral("npcc"));
  win.setDecorationKind(4);
  QTest::qWait(1100);
  {
    QSettings st(tmp.path() + QStringLiteral("/settings.ini"),
                 QSettings::IniFormat);
    CHECK(st.value(QStringLiteral("tqQtThemeId")).toString() ==
          QStringLiteral("npcc"));
    CHECK(st.value(QStringLiteral("tqQtDecoration")).toInt() == 4);
    CHECK(st.value(QStringLiteral("tqQtRecentFiles"))
              .toStringList()
              .contains(txtOut));
  }
  // 歌库/模板变更自动落盘
  win.setTitleArtist(QStringLiteral("圣灵请祢来"), QStringLiteral(""));
  CHECK(win.saveCurrentToLibrary());
  CHECK(win.saveStyleTemplate(QStringLiteral("测试模板")));
  QTest::qWait(1100);
  CHECK(QFile::exists(tmp.path() + QStringLiteral("/library.json")));
  CHECK(QFile::exists(tmp.path() + QStringLiteral("/templates.json")));

  // 窗口状态记忆 + 关窗保存：改尺寸后 close，新窗 load 恢复
  win.resize(1111, 777);
  win.close();
  {
    QSettings st(tmp.path() + QStringLiteral("/settings.ini"),
                 QSettings::IniFormat);
    CHECK(!st.value(QStringLiteral("tqQtWinGeometry"))
               .toString()
               .isEmpty());
  }
  MainWindow win2;
  win2.setSettingsDir(tmp.path());
  CHECK(win2.loadSettingsNow());
  CHECK(win2.themeId() == QStringLiteral("npcc"));
  CHECK(win2.decorationKind() == 4);
  CHECK(win2.librarySongCount() >= 1);
  CHECK(win2.styleTemplateNames().contains(QStringLiteral("测试模板")));
  CHECK(win2.recentFiles().contains(txtOut));
  win2.show(); QTest::qWait(50);
  CHECK(qAbs(win2.width() - 1111) <= 2);

  // 使用说明/运行日志/关于/查找替换对话框可构造
  for (QDialog* d : {win2.createUsageDialog(), win2.createRunLogDialog(),
                     win2.createAboutDialog(),
                     win2.createFindReplaceDialog()}) {
    CHECK(d != nullptr);
    delete d;
  }
  // 日志随状态事件累积（恒真断言改真）：首窗 loadDemo/导入/导出
  // 等状态事件已进运行日志，格式 [INFO] status ...
  CHECK(win.runLogText().contains(QStringLiteral("[INFO] status")));

  // offscreen 逐模块截图留档（可选）
  const QString shotDir = qEnvironmentVariable("LYRICTOOL_SHOT_DIR");
  if (!shotDir.isEmpty()) {
    QDir().mkpath(shotDir);
    win2.setThemeId(QString());
    win2.setDecorationKind(3);  // 四角「」
    win2.loadDemoSong();
    win2.selectPreviewPage(1);  // 歌词页：拼音逐字可见
    win2.resize(1320, 800);
    win2.show();
    const char* names[9] = {"01-import", "02-proof", "03-split",
                            "04-font",   "05-para",  "06-style",
                            "07-translate", "08-preview", "09-library"};
    for (int i = 0; i < 9; ++i) {
      win2.gotoModule(i);
      QTest::qWait(60);
      const QPixmap shot = win2.grab();
      CHECK(shot.save(shotDir + QLatin1Char('/') +
                      QLatin1String(names[i]) + QStringLiteral(".png")));
    }
  }
  if (failures == 0) std::printf("UI020 TESTS PASSED\n");
  return failures ? 1 : 0;
}
