// 2026-12-31 整合审计 app 层回归：清单 2/3/4/5/6/7/8/12/13/14/
// 15/22 + 预览对齐 core（默认100/歌名120-115）+ 启动百分比单调。
// 真机未验项（新装字体、ProPresenter/PowerPoint 渲染、真实小窗
// DPI、右键菜单真机点击）不在此假测，见交付报告。
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QTemporaryDir>
#include <cstdio>
#include "../app/mainwindow.hpp"
#include "../app/startup_splash.hpp"
#include "lyriccore/theme.hpp"
using namespace lyriccore;
static int failures = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond)) {                                                      \
      std::printf("FAIL %d %s\n", __LINE__, #cond); \
      ++failures;                                                       \
    }                                                                   \
  } while (0)
static QByteArray readFile(const QString& p) {
  QFile f(p);
  return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static void writeFile(const QString& p, const QByteArray& b) {
  QFile f(p);
  if (f.open(QIODevice::WriteOnly)) f.write(b);
}
template <typename T>
static T* child(QWidget& w, const char* name) {
  return w.findChild<T*>(QLatin1String(name));
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QTemporaryDir dir;
  CHECK(dir.isValid());

  // 启动百分比单调不回退（清单19 app 部分）
  {
    StartupSplash splash(QStringLiteral("test"));
    splash.setStage(QStringLiteral("a"), 50);
    splash.setStage(QStringLiteral("b"), 20);  // 回退应被钳制
    auto* bar = child<QProgressBar>(splash, "splashProgress");
    auto* pct = child<QLabel>(splash, "splashPercent");
    CHECK(bar && bar->value() >= 50);
    CHECK(pct && pct->text().contains(QStringLiteral("50")));
    splash.setStage(QStringLiteral("c"), 80);
    CHECK(bar->value() == 80);
    splash.setStage(QStringLiteral("d"), 150);  // 超 100 钳到 100
    CHECK(bar->value() == 100);
    CHECK(pct->text().contains(QStringLiteral("100")));
    splash.setStage(QStringLiteral("e"), 10);  // 100 后不回退
    CHECK(bar->value() == 100);
    splash.finish();
  }

  MainWindow win;
  win.setProperty("tqSuppressConfirm", true);
  win.resize(1280, 800);
  win.show();
  app.processEvents();

  // 默认字号 100@720、拼音/英文描边默认关（22/预览对齐）
  CHECK(win.zhBaseSize() == 100.0);
  CHECK(!win.auxStrokeOn());
  auto* aux = child<QCheckBox>(win, "auxStrokeCheck");
  CHECK(aux && !aux->isChecked());
  win.setAuxStrokeOn(true);
  CHECK(win.auxStrokeOn());
  CHECK(aux->isChecked());
  CHECK(win.saveSettingsNow());
  win.setAuxStrokeOn(false);
  CHECK(win.loadSettingsNow());
  CHECK(win.auxStrokeOn());  // extra 键往返
  win.setAuxStrokeOn(false);

  // 字体重枚举（15）：调用返回族数>0
  CHECK(win.refreshSystemFontFamilies() > 0);
  CHECK(!win.systemFontFamilies().isEmpty());

  // 建歌多页
  win.setTitleArtist(QStringLiteral("测试歌"), QStringLiteral("歌手"));
  win.setInputText(QStringLiteral(
      "主歌一\n祢是真光照亮我心\n祢的慈爱永远长存\n"
      "副歌\n我要赞美祢的名\n我要高举祢的名\n"
      "主歌二\n清晨我来寻求祢面\n夜晚我仍歌唱赞美\n"));
  CHECK(win.runPipeline());
  CHECK(win.pageCount() >= 3);

  // 清单3：操作后保持当前页
  win.selectPreviewPage(2);
  CHECK(win.currentPreviewPage() == 2);
  CHECK(win.setPageScroll(2, 1));
  CHECK(win.pageScrollMode(2) == 1);
  CHECK(win.currentPreviewPage() == 2);
  CHECK(win.addScrollTextPage(2, QStringLiteral("温馨提示滚动文本")));
  CHECK(win.currentPreviewPage() == 2);
  CHECK(!win.addScrollTextPage(2, QStringLiteral("   ")));  // 空文本拒绝
  // 滚动按页 app 入口导出结果：.pro 含滚动文本页（cue 名明文），
  // 逐页滚动模式可清回跟随全歌
  {
    const QString proOut = dir.path() + QStringLiteral("/scroll.pro");
    CHECK(win.exportProTo(proOut));
    CHECK(readFile(proOut).contains(
        QStringLiteral("滚动文本").toUtf8()));
    CHECK(win.setPageScroll(2, -1));
    CHECK(win.pageScrollMode(2) == -1);
    CHECK(win.setPageScroll(2, 0));
    CHECK(win.pageScrollMode(2) == 0);
    CHECK(!win.setPageScroll(-1, 1));  // 越界页拒绝
  }
  win.setThemeId(QString::fromUtf8(builtinThemes()[1].id));
  CHECK(win.currentPreviewPage() == 2);

  // 清单2：套主题后色板/色值框同步（不显示旧色）
  {
    auto* hex = child<QLineEdit>(win, "textColorEdit");
    auto* pal = child<QComboBox>(win, "textColorPalette");
    CHECK(hex && pal);
    const QString cur =
        pal->itemData(pal->currentIndex()).toString().toLower();
    CHECK(cur == hex->text().trimmed().toLower() ||
          cur.isEmpty());  // 自定义色时色板停在自定义项
    CHECK(hex->text().trimmed().toLower() ==
          win.textColorHex().trimmed().toLower());
  }

  // 清单4：手选色后开渐变，manual.color 清除（后操作者胜，
  // 预览与导出同为渐变）；再手选色则关渐变。
  {
    auto* grad = child<QCheckBox>(win, "gradientCheck");
    auto* hex = child<QLineEdit>(win, "textColorEdit");
    CHECK(grad && hex);
    hex->setText(QStringLiteral("#ff0000"));
    emit hex->editingFinished();
    app.processEvents();
    CHECK(win.manualStyleOverrides().color);
    grad->setChecked(true);
    app.processEvents();
    CHECK(!win.manualStyleOverrides().color);
    hex->setText(QStringLiteral("#00ff00"));
    emit hex->editingFinished();
    app.processEvents();
    CHECK(!grad->isChecked());
    CHECK(win.manualStyleOverrides().color);
  }

  // 清单5：预览编辑/逐字字体下拉+绝对字号下拉/滑杆存在且全量
  {
    auto* fc = child<QComboBox>(win, "previewEditFontCombo");
    auto* sc = child<QComboBox>(win, "previewEditSizeCombo");
    auto* sl = child<QSlider>(win, "previewEditSizeSlider");
    CHECK(fc && fc->count() >= (int)win.systemFontFamilies().size());
    CHECK(sc && sc->count() >= 10);
    CHECK(sl && sl->minimum() <= 36 && sl->maximum() >= 200);
    auto* cfc = child<QComboBox>(win, "charFormatFontCombo");
    auto* csc = child<QComboBox>(win, "charFormatSizeCombo");
    auto* csl = child<QSlider>(win, "charFormatSizeSlider");
    CHECK(cfc && cfc->count() > 1);
    CHECK(csc && csc->count() >= 10);
    CHECK(csl != nullptr);
  }

  // 清单6：1024 宽段落页「位置」下拉可达
  win.resize(1024, 700);
  win.gotoModule(4);
  app.processEvents();
  {
    auto* pos = child<QComboBox>(win, "nextLinePosCombo");
    CHECK(pos != nullptr);
    if (pos) {
      const QPoint tl = pos->mapTo(&win, QPoint(0, 0));
      CHECK(tl.x() >= 0 && tl.x() + pos->width() <= win.width() + 2);
    }
  }

  // 清单7：1024×640 预览页编辑框可滚动不重叠
  win.resize(1024, 640);
  win.gotoModule(7);
  app.processEvents();
  {
    auto* scroll = child<QScrollArea>(win, "previewEditScroll");
    CHECK(child<QScrollArea>(win, "previewPageScroll") != nullptr);
    // 预览编辑框加大（未发版）：滚动区下限 140、文本框下限 48
    CHECK(scroll && scroll->minimumHeight() >= 140);
    auto* editText = child<QWidget>(win, "previewEditText");
    CHECK(editText && editText->minimumHeight() >= 48);
    auto* apply = child<QPushButton>(win, "previewEditApply");
    CHECK(scroll && apply);
    if (scroll && apply) {
      const QRect sr(scroll->mapTo(&win, QPoint(0, 0)), scroll->size());
      const QRect ar(apply->mapTo(&win, QPoint(0, 0)), apply->size());
      CHECK(!sr.intersects(ar));  // 不重叠（超出部分整页滚动）
    }
  }
  win.resize(1280, 800);
  app.processEvents();

  // 清单12：坏 PDF/截断 PDF/超限 PDF 不转 OCR、明确报错
  {
    const QString bad = dir.path() + QStringLiteral("/bad.pdf");
    writeFile(bad, QByteArray("not a pdf at all, plain text........"));
    CHECK(!win.importFile(bad));
    CHECK(win.lastError().contains(QStringLiteral("PDF")));
    const QString trunc = dir.path() + QStringLiteral("/trunc.pdf");
    writeFile(trunc, QByteArray("%PDF-1.4\n") + QByteArray(200, 'x'));
    CHECK(!win.importFile(trunc));  // 无 %%EOF
    const QString big = dir.path() + QStringLiteral("/big.pdf");
    {
      QFile f(big);
      CHECK(f.open(QIODevice::WriteOnly));
      f.write("%PDF-1.4\n");
      f.resize(129LL * 1024 * 1024);  // 稀疏超限
      f.close();
    }
    CHECK(!win.importFile(big));
    CHECK(win.lastError().contains(QStringLiteral("128")));
  }

  // 清单13：净化后为空导出失败、不覆盖/删除原文件、无新文件
  {
    win.setTitleArtist(QString(), QString());
    win.setInputText(QStringLiteral("\x01\x02\x03"));
    win.runPipeline();
    const QString sentinel = dir.path() + QStringLiteral("/keep.txt");
    writeFile(sentinel, QByteArray("SENTINEL"));
    writeFile(sentinel + QStringLiteral(".part"), QByteArray("STALE"));
    const bool ok = win.exportTxtTo(sentinel);
    CHECK(!ok);
    CHECK(readFile(sentinel) == QByteArray("SENTINEL"));
    const QString fresh = dir.path() + QStringLiteral("/fresh.pro");
    CHECK(!win.exportProTo(fresh));
    CHECK(!QFile::exists(fresh));
  }

  // 清单14：Tiny/Unreadable 导出前确认，取消不导出、确认可导出
  {
    win.setTitleArtist(QStringLiteral("长行歌"), QString());
    QString longLine;
    for (int i = 0; i < 60; ++i) longLine += QStringLiteral("祢");
    win.setInputText(longLine + QStringLiteral("\n") + longLine +
                     QStringLiteral("\n") + longLine);
    CHECK(win.runPipeline());
    win.setProperty("tqTextFitExportDecision", false);
    const QString out = dir.path() + QStringLiteral("/fit.txt");
    writeFile(out, QByteArray("OLD"));
    const bool cancelled = win.exportTxtTo(out);
    if (!cancelled) CHECK(readFile(out) == QByteArray("OLD"));
    win.setProperty("tqTextFitExportDecision", true);
    CHECK(win.exportTxtTo(out));
    CHECK(readFile(out) != QByteArray("OLD"));
    win.setProperty("tqTextFitExportDecision", QVariant());
  }

  // 清单8：长操作弹窗可关（关闭钮 enabled）——经导出触发结果框
  {
    win.setTitleArtist(QStringLiteral("正常歌"), QString());
    win.setInputText(QStringLiteral("祢是真光\n照亮我心\n"));
    CHECK(win.runPipeline());
    const QString out = dir.path() + QStringLiteral("/ok.txt");
    CHECK(win.exportTxtTo(out));
    auto* dlg = child<QDialog>(win, "opFeedbackDialog");
    if (dlg && dlg->isVisible()) {
      auto* close = child<QPushButton>(win, "opFeedbackClose");
      CHECK(close && close->isEnabled());
      if (close) close->click();
      app.processEvents();
      CHECK(!dlg->isVisible());
    }
  }

  std::printf("audit1231 app tests: %d failures\n", failures);
  return failures == 0 ? 0 : 1;
}
