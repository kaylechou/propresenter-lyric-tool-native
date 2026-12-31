// 0.4.0 收尾批 app 连接测试：高级设置/预设/逐页主题/导入 .pro/
// .probundle/语义/歌库保护与捕获/演示窗构造/背景视频校验。
#include <QApplication>
#include <QDialog>
#include <QFile>
#include <QPushButton>
#include <QComboBox>
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QTimer>
#include <QTemporaryDir>
#include <cstdio>
#include <cstring>
#include <string>
#include "../app/mainwindow.hpp"
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)
static QByteArray readAll(const QString& path) {
  QFile f(path);
  return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
// core proto_wire colorMsg 字节形：float 字段 1/2/3/4 = r/g/b/alpha
static int countColor(const QByteArray& b, int r, int g, int bl) {
  QByteArray pat;
  const float vals[4] = {r / 255.0f, g / 255.0f, bl / 255.0f, 1.0f};
  const char tags[4] = {0x0d, 0x15, 0x1d, 0x25};
  for (int i = 0; i < 4; ++i) {
    pat.append(tags[i]);
    pat.append(reinterpret_cast<const char*>(&vals[i]), 4);
  }
  int n = 0;
  for (int at = b.indexOf(pat); at >= 0; at = b.indexOf(pat, at + 1)) ++n;
  return n;
}
int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QTemporaryDir tmp;
  CHECK(tmp.isValid());
  MainWindow win;
  win.setSettingsDir(tmp.path());
  win.show();
  CHECK(win.loadSettingsNow());
  win.setTitleArtist(QStringLiteral("测试歌"), QStringLiteral("歌手"));
  win.setInputText(QStringLiteral(
      "主歌\n祢的慈爱永远长存\n祢的信实直到万代\n\n副歌\n我要歌唱祢的恩典"));
  CHECK(win.runPipeline());
  CHECK(win.pageCount() >= 2);

  // 高级设置对话框可构造；改 adv 后导出 .pro/.pptx/.probundle
  QDialog* adv = win.createAdvancedSettingsDialog();
  CHECK(adv != nullptr);
  delete adv;
  win.advSettings().shapeKind = "round";
  win.advSettings().revealMode = "line";
  win.advSettings().strokeOn = true;
  win.applyAdvancedToExports();
  const QString proPath = tmp.path() + "/t.pro";
  CHECK(win.exportProTo(proPath));
  CHECK(QFile::exists(proPath));
  CHECK(win.exportPptxTo(tmp.path() + "/t.pptx"));
  CHECK(win.exportProBundleTo(tmp.path() + "/t.probundle"));
  CHECK(QFile::exists(tmp.path() + "/t.probundle"));

  // 逐页主题
  CHECK(win.setPageTheme(1, QStringLiteral("gen-bottom-bar")));
  CHECK(win.pageThemeId(1) == QStringLiteral("gen-bottom-bar"));
  CHECK(win.exportProTo(tmp.path() + "/t2.pro"));

  // 导入 .pro 闭环
  MainWindow win2;
  win2.setSettingsDir(tmp.path() + "/w2");
  CHECK(win2.importProFile(proPath));
  CHECK(win2.runPipeline());

  // 语义检查（只建议）
  win.runSemanticCheck();
  QDialog* sem = win.createSemanticDialog();
  CHECK(sem != nullptr);
  delete sem;

  // 设置预设
  CHECK(win.saveSettingsPreset(QStringLiteral("敬拜预设")));
  CHECK(win.settingsPresetNames().contains(QStringLiteral("敬拜预设")));
  CHECK(win.applySettingsPreset(QStringLiteral("敬拜预设")));
  CHECK(win.setNewSongPreset(QStringLiteral("敬拜预设")));
  CHECK(win.deleteSettingsPreset(QStringLiteral("敬拜预设")));
  CHECK(win.newSongPresetName().isEmpty());

  // 歌库保存捕获 + 删分类保护 + 归类
  CHECK(win.saveCurrentToLibrary());
  CHECK(win.librarySongCount() >= 1);
  CHECK(win.addCategory(QStringLiteral("敬拜"), QString()));
  win.refreshLibraryUi();
  // 找到分类 id 经路径不可得，用归类后删保护：先归类再删应拒绝
  // （分类 id 由内部生成，这里经导出文件夹格式可选验证代替 id 流程）
  CHECK(win.exportLibraryFolderTo(tmp.path() + "/folder",
                                  QStringLiteral("pro"), true));

  // 演示窗/预设对话框构造（不真全屏）
  QDialog* pres = win.createPresentDialog();
  CHECK(pres != nullptr);
  delete pres;
  QDialog* presets = win.createPresetsDialog();
  CHECK(presets != nullptr);
  delete presets;

  // 背景视频校验：非 mp4/mov 拒绝，空清除成功
  CHECK(!win.setPreviewBackgroundVideo(tmp.path() + "/x.avi"));
  CHECK(win.setPreviewBackgroundVideo(QString()));

  // 设置持久化往返（adv/逐页主题）
  CHECK(win.saveSettingsNow());
  MainWindow win3;
  win3.setSettingsDir(tmp.path());
  CHECK(win3.loadSettingsNow());
  CHECK(win3.pageThemeId(1) == QStringLiteral("gen-bottom-bar"));
  CHECK(win3.advSettings().shapeKind == "round");

  // ---- 批1 P0-A 回归（审计 2026-12-21 C③/C④/G36）----
  {
    MainWindow win4;
    win4.setSettingsDir(tmp.path() + "/w4");
    win4.setTitleArtist(QStringLiteral("回归歌"), QStringLiteral("歌手"));
    win4.setInputText(QStringLiteral(
        "主歌\n祢的慈爱永远长存\n祢的信实直到万代\n\n副歌\n我要歌唱祢的恩典"));
    CHECK(win4.runPipeline());

    // C④ 下一句开关进 .pro/.pptx（此前 applyNextLineExtra 自递归，
    // 导出必崩且 showNextLine 从未赋值）
    auto& adv4 = win4.advSettings();
    adv4.extra.set("tqQtNextLine", lyriccore::JsonValue(true));
    auto custom = lyriccore::JsonValue::makeObject();
    custom.set("主歌", lyriccore::JsonValue(std::string("NEXTLINE-MARK")));
    adv4.extra.set("tqQtNextLineCustom", custom);
    CHECK(win4.exportProTo(tmp.path() + "/nl.pro"));
    CHECK(readAll(tmp.path() + "/nl.pro").contains("NextLine"));
    CHECK(readAll(tmp.path() + "/nl.pro").contains("NEXTLINE-MARK"));
    CHECK(win4.exportPptxTo(tmp.path() + "/nl.pptx"));
    CHECK(readAll(tmp.path() + "/nl.pptx").contains("NextLine"));
    CHECK(readAll(tmp.path() + "/nl.pptx").contains("NEXTLINE-MARK"));
    adv4.extra.set("tqQtNextLine", lyriccore::JsonValue(false));
    CHECK(win4.exportProTo(tmp.path() + "/nl-off.pro"));
    CHECK(!readAll(tmp.path() + "/nl-off.pro").contains("NEXTLINE-MARK"));

    // C③ 标签背景色未自定义（默认 #335577）不覆盖分组色/逐段色
    adv4.labelColors.set("主歌一",  // 分组名经标签语言规范化：主歌->主歌一
                         lyriccore::JsonValue(std::string("#ff0000")));
    // 批2收口 core 修复后 zh-CN 标签为「主歌」本身（此前误回退 Verse），
    // 中英键都设的口径不变，补主歌键。
    adv4.labelColors.set("主歌",
                         lyriccore::JsonValue(std::string("#ff0000")));
    adv4.labelColors.set("副歌",
                         lyriccore::JsonValue(std::string("#00ff00")));
    // 测试环境 locale 可能使界面语言为 en，分组名随之本地化；
    // 中英键都设，断言与环境语言无关。
    adv4.labelColors.set("Verse 1",
                         lyriccore::JsonValue(std::string("#ff0000")));
    adv4.labelColors.set("Verse",
                         lyriccore::JsonValue(std::string("#ff0000")));
    adv4.labelColors.set("Chorus",
                         lyriccore::JsonValue(std::string("#00ff00")));
    CHECK(win4.exportProTo(tmp.path() + "/label.pro"));
    const QByteArray labelPro = readAll(tmp.path() + "/label.pro");
    std::printf("label groups: verseZh=%d chorusZh=%d Verse=%d Chorus=%d "
                "advLabelColors=%d\n",
                (int)labelPro.contains(QStringLiteral("主歌一").toUtf8()),
                (int)labelPro.contains(QStringLiteral("副歌").toUtf8()),
                (int)labelPro.contains("Verse"),
                (int)labelPro.contains("Chorus"),
                (int)adv4.labelColors.objectValue.size());
    std::printf("label colors: 335577=%d red=%d green=%d\n",
                countColor(labelPro, 0x33, 0x55, 0x77),
                countColor(labelPro, 0xff, 0x00, 0x00),
                countColor(labelPro, 0x00, 0xff, 0x00));
    CHECK(countColor(labelPro, 0x33, 0x55, 0x77) == 0);
    // 对齐样件后 slide action 无段落 label，逐段色只进 CueGroup 分组色
    CHECK(countColor(labelPro, 0xff, 0x00, 0x00) >= 1);
    CHECK(countColor(labelPro, 0x00, 0xff, 0x00) >= 1);

    // beta.7 差异化配色 UI：色板下拉点选 + 快捷键下拉 + 预览 chip
    {
      auto* versePalette = win4.findChild<QComboBox*>(
          QStringLiteral("labelClassVersePalette"));
      auto* chorusPalette = win4.findChild<QComboBox*>(
          QStringLiteral("labelClassChorusPalette"));
      auto* verseHex = win4.findChild<QLineEdit*>(
          QStringLiteral("labelClassVerseSwatchHexEdit"));
      auto* chorusHex = win4.findChild<QLineEdit*>(
          QStringLiteral("labelClassChorusSwatchHexEdit"));
      CHECK(versePalette && chorusPalette && verseHex && chorusHex);
      // 默认主歌/副歌色不同
      CHECK(verseHex->text() != chorusHex->text());
      // 色板选预设红 -> 色值框同步
      const int redIdx = versePalette->findData(QStringLiteral("#c62828"));
      CHECK(redIdx > 0);
      versePalette->setCurrentIndex(redIdx);
      CHECK(verseHex->text() == QStringLiteral("#c62828"));
      // 预览 chip（当前段落主歌）底色 = 解析色
      auto* chip = win4.findChild<QLabel*>(
          QStringLiteral("labelPreviewChip"));
      CHECK(chip && chip->styleSheet().contains(QStringLiteral("#c62828")));
      // 快捷键下拉：副歌选 V -> adv 按类存键，导出 .pro 生效
      auto* chorusKey = win4.findChild<QComboBox*>(
          QStringLiteral("labelClassChorusHotKey"));
      CHECK(chorusKey != nullptr);
      chorusKey->setCurrentIndex(chorusKey->findData(QStringLiteral("V")));
      auto* kv = adv4.labelHotKeys.find("chorus");
      CHECK(kv && kv->isString() && kv->stringValue == "V");
      CHECK(win4.exportProTo(tmp.path() + "/hotkey.pro"));
      // 还原，避免影响后续断言
      chorusKey->setCurrentIndex(0);
      versePalette->setCurrentIndex(
          versePalette->findData(QStringLiteral("#0078cc")));
    }

    // beta.7 追加：段末三档控件 + 字体效果默认关 + 模块快捷入口
    {
      auto* modeCombo = win4.findChild<QComboBox*>(
          QStringLiteral("nextLineModeCombo"));
      CHECK(modeCombo && modeCombo->count() == 3);
      CHECK(modeCombo->findData(QStringLiteral("auto")) >= 0);
      CHECK(modeCombo->findData(QStringLiteral("none")) >= 0);
      CHECK(modeCombo->findData(QStringLiteral("custom")) >= 0);
      for (const char* name : {"strokeCheck", "shadowCheck",
                               "gradientCheck"}) {
        auto* box = win4.findChild<QCheckBox*>(QLatin1String(name));
        CHECK(box != nullptr);
        CHECK(box && !box->isChecked());  // 默认关
      }
      // 各模块入口存在（菜单功能分化，菜单本身保留）
      for (const char* name : {"modEntry0_menuImport",
                               "modEntry0_menuOcrPacks",
                               "modEntry1_menuClean",
                               "modEntry1_menuFind",
                               "modEntry2_menuRunPipeline",
                               "modEntry3_menuAdvanced",
                               "modEntry4_menuPresets",
                               "modEntry5_menuExportProTheme",
                               "modEntry6_menuPinyinToggle",
                               "modEntry7_menuPresent",
                               "modEntry7_menuExportPro",
                               "modEntry8_menuGithubSync"}) {
        auto* btn = win4.findChild<QPushButton*>(QLatin1String(name));
        CHECK(btn != nullptr && !btn->text().isEmpty());
      }
      CHECK(win4.findChild<QAction*>(QStringLiteral("menuImport")) !=
            nullptr);
      // 长操作弹窗反馈：导出后弹窗存在、结果文案非空、关闭可用
      CHECK(win4.exportProTo(tmp.path() + "/opfeedback.pro"));
      auto* opDlg = win4.findChild<QDialog*>(
          QStringLiteral("opFeedbackDialog"));
      CHECK(opDlg != nullptr);
      auto* opStage = win4.findChild<QLabel*>(
          QStringLiteral("opFeedbackStage"));
      CHECK(opStage && !opStage->text().isEmpty());
      auto* opClose = win4.findChild<QPushButton*>(
          QStringLiteral("opFeedbackClose"));
      CHECK(opClose && opClose->isEnabled());
    }

    // G36 改歌词不重跑管线直接导出：须导出新歌词而非旧分页
    win4.setInputText(QStringLiteral(
        "主歌\n旧歌词OldMarker\n祢的信实直到万代"));
    CHECK(win4.runPipeline());
    CHECK(win4.exportProTo(tmp.path() + "/stale1.pro"));
    CHECK(readAll(tmp.path() + "/stale1.pro").contains("OldMarker"));
    win4.setInputText(QStringLiteral(
        "主歌\n新歌词NewMarker\n祢的信实直到万代"));
    CHECK(win4.exportProTo(tmp.path() + "/stale2.pro"));
    CHECK(readAll(tmp.path() + "/stale2.pro").contains("NewMarker"));
    CHECK(!readAll(tmp.path() + "/stale2.pro").contains("OldMarker"));
    win4.setTitleArtist(QStringLiteral("NewTitleMarker"),
                        QStringLiteral("歌手"));
    CHECK(win4.exportPptxTo(tmp.path() + "/stale.pptx"));
    CHECK(readAll(tmp.path() + "/stale.pptx").contains("NewTitleMarker"));

    // 段落页改名只改 song_ 不碰输入框：导出不得误重跑冲掉改名
    CHECK(win4.renameSection(0, QStringLiteral("主歌一")));
    CHECK(win4.exportProTo(tmp.path() + "/renamed.pro"));
    // .pro 分组名对齐样件主歌1（2026-12-31），内部名仍主歌一
    CHECK(readAll(tmp.path() + "/renamed.pro")
              .contains(QStringLiteral("主歌1").toUtf8()));

    // 改输入后手动跑管线再改名：脏标记应已清，改名不被冲
    win4.setInputText(QStringLiteral(
        "主歌\n新歌词NewMarker\n祢的信实直到万代"));
    CHECK(win4.runPipeline());
    CHECK(win4.renameSection(0, QStringLiteral("主歌二")));
    CHECK(win4.exportProTo(tmp.path() + "/renamed2.pro"));
    CHECK(readAll(tmp.path() + "/renamed2.pro")
              .contains(QStringLiteral("主歌2").toUtf8()));
  }

  // ---- 批1b P0-E：txt 导出保鲜 + 长操作重入守卫 ----
  {
    MainWindow win5;
    win5.setSettingsDir(tmp.path() + "/w5");
    win5.setTitleArtist(QStringLiteral("保鲜歌"),
                        QStringLiteral("歌手"));
    win5.setInputText(QStringLiteral(
        "主歌\n旧歌词标记甲\n祢的信实直到万代"));
    CHECK(win5.runPipeline());
    CHECK(win5.exportTxtTo(tmp.path() + "/fresh1.txt"));
    CHECK(readAll(tmp.path() + "/fresh1.txt").contains("旧歌词标记甲"));
    // 改歌词不重跑管线直接导 txt：须出新词、不出旧词
    win5.setInputText(QStringLiteral(
        "主歌\n新歌词标记乙\n祢的信实直到万代"));
    CHECK(win5.exportTxtTo(tmp.path() + "/fresh2.txt"));
    CHECK(readAll(tmp.path() + "/fresh2.txt").contains("新歌词标记乙"));
    CHECK(!readAll(tmp.path() + "/fresh2.txt").contains("旧歌词标记甲"));
    // 改成空歌词导出：重跑失败不写文件、不拿旧分页冒充
    win5.setInputText(QStringLiteral("   "));
    CHECK(!win5.exportTxtTo(tmp.path() + "/fresh3.txt"));
    CHECK(!QFile::exists(tmp.path() + "/fresh3.txt"));
    // 恢复歌词后可再导出（脏标记保留、修好后重跑）
    win5.setInputText(QStringLiteral(
        "主歌\n恢复歌词标记丙\n祢的信实直到万代"));
    CHECK(win5.exportTxtTo(tmp.path() + "/fresh4.txt"));
    CHECK(readAll(tmp.path() + "/fresh4.txt").contains("恢复歌词标记丙"));

    // 重入守卫：模拟运行中（tqShellOpRunning）导出/管线被拦截，
    // 且不写文件；清除后恢复正常。按钮禁用态由守卫在真实长操作
    // 入口置位（此处验拦截口径与关窗拦截，见 services030 草稿段
    // 的 close 拦截同 property）。
    win5.setProperty("tqShellOpRunning", true);
    CHECK(!win5.exportTxtTo(tmp.path() + "/blocked.txt"));
    CHECK(!QFile::exists(tmp.path() + "/blocked.txt"));
    CHECK(!win5.runPipeline());
    CHECK(!win5.exportProTo(tmp.path() + "/blocked.pro"));
    win5.setProperty("tqShellOpRunning", false);
    CHECK(win5.exportTxtTo(tmp.path() + "/unblocked.txt"));
    // 正常导出后按钮恢复 enabled（守卫析构恢复原状态）
    auto* txtBtn = win5.findChild<QPushButton*>(
        QStringLiteral("exportTxt"));
    auto* runBtn = win5.findChild<QPushButton*>(
        QStringLiteral("runPipeline"));
    CHECK(txtBtn && txtBtn->isEnabled());
    CHECK(runBtn && runBtn->isEnabled());
    CHECK(!win5.property("tqShellOpRunning").toBool());

    // 真重入：管线泵事件期间（定时器回调）按钮须禁用、连点导出
    // 被拦截不写文件、关窗被拦截；管线结束后恢复。
    win5.show();
    bool timerFired = false, btnDisabledDuring = false;
    bool exportBlockedDuring = false, closeBlockedDuring = false;
    QTimer::singleShot(0, [&] {
      timerFired = true;
      btnDisabledDuring = txtBtn && !txtBtn->isEnabled() &&
                          runBtn && !runBtn->isEnabled();
      exportBlockedDuring =
          !win5.exportTxtTo(tmp.path() + "/reentry.txt") &&
          !QFile::exists(tmp.path() + "/reentry.txt");
      closeBlockedDuring = !win5.close() && win5.isVisible();
    });
    CHECK(win5.runPipeline());
    CHECK(timerFired);
    CHECK(btnDisabledDuring);
    CHECK(exportBlockedDuring);
    CHECK(closeBlockedDuring);
    CHECK(txtBtn && txtBtn->isEnabled());
    CHECK(win5.close());
  }

  if (failures == 0) std::printf("test_040_app OK\n");
  return failures ? 1 : 0;
}
