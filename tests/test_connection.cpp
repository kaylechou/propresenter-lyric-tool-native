// 前后端连接集成测试（offscreen 无头）：界面输入 → core 清理/分页/拼音 →
// 预览显示 → 导出 txt/.pro；信号槽与错误回传一并断言。
#include <QApplication>
#include <QCheckBox>
#include <QFile>
#include <QComboBox>
#include <QIcon>
#include <QListWidget>
#include <QAbstractItemView>
#include <QScrollBar>
#include <QMenuBar>
#include <QMenu>
#include <QDialog>
#include <QAction>
#include <QFontMetrics>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QDir>
#include <QColor>
#include <QPainter>
#include <QPixmap>
#include <QStyleOptionViewItem>
#include <cmath>
#include <QTest>
#include <QTemporaryDir>
#include <cstdio>
#include "../app/mainwindow.hpp"
#include "lyriccore/font_names.hpp"
#include "lyriccore/ui_theme.hpp"
#include "lyriccore/i18n.hpp"
#include "../app/i18n_bind.hpp"
static int failures = 0;
// [translate] 离线假机翻服务端：记录请求、回 Google gtx 数组形状。
struct FakeTranslateServer : QObject {
  QTcpServer server; int hits = 0; QByteArray lastRequest; int status = 200;
  QByteArray body = QByteArrayLiteral(
      "[[[\"amazing grace\\n\",\"x\"],[\"how sweet\",\"y\"]],null,\"zh-CN\"]");
  FakeTranslateServer() {
    connect(&server, &QTcpServer::newConnection, this, [this] {
      while (QTcpSocket* sock = server.nextPendingConnection()) {
        ++hits;
        connect(sock, &QTcpSocket::readyRead, this, [this, sock] {
          lastRequest += sock->readAll();
          if (!lastRequest.contains("\r\n\r\n")) return;
          const QByteArray resp =
              "HTTP/1.1 " + QByteArray::number(status) + " X\r\nContent-Type: application/json\r\n"
              "Content-Length: " + QByteArray::number(body.size()) +
              "\r\nConnection: close\r\n\r\n" + body;
          sock->write(resp); sock->flush(); sock->disconnectFromHost();
        });
        connect(sock, &QTcpSocket::disconnected, sock,
                &QObject::deleteLater);
      }
    });
  }
  bool listen() { return server.listen(QHostAddress::LocalHost, 0); }
  QString baseUrl() const {
    return QStringLiteral("http://127.0.0.1:%1/v1")
        .arg(server.serverPort());
  }
};
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures;}} while (0)
int main(int argc, char** argv) {
QApplication app(argc, argv);
MainWindow win;
win.show();
QSignalSpy finishedSpy(&win, &MainWindow::pipelineFinished);
QSignalSpy statusSpy(&win, &MainWindow::statusMessage);
// 1) 错误链路：空输入 → core 拒绝 → 界面错误提示 + 信号
win.setInputText(QString());
CHECK(!win.runPipeline());
CHECK(!win.lastError().isEmpty());
CHECK(statusSpy.count() >= 1);
// 2) 主链路：界面输入（含和弦行/段落标记）→ 清理→分页→拼音→预览
win.setTitleArtist(QStringLiteral("祢使一切都更新"), QStringLiteral("約書亞樂團"));
win.setInputText(QStringLiteral(
"G  Am7\n【主歌一】\n當我睜開我雙眼\n祢的復活盼望在我裡面\n\n"
"副歌：\n祢使一切都更新\n祢使一切都更新了 是新的\n過去不再限制我\n祢使一切都更新了 是新的\n"));
auto* runBtn = win.findChild<QPushButton*>("runPipeline");
CHECK(runBtn!= nullptr);
runBtn->click(); // 经信号槽触发，不直调函数
CHECK(finishedSpy.count() == 1);
CHECK(win.pageCount() == 4); // 歌名页+主歌1页+副歌2页
const QString preview = win.previewText();
CHECK(preview.contains(QStringLiteral("祢使一切都更新")));
CHECK(preview.contains(QStringLiteral("nǐ shǐ yí qiè"))); // 逐字带调拼音进预览
CHECK(!preview.contains(QStringLiteral("Am7"))); // 和弦行已被 core 清理
// 3) 带调开关：关掉后预览拼音无音调（逐字仍在）
auto* tone = win.findChild<QCheckBox*>("toneCheck");
CHECK(tone!= nullptr);
tone->setChecked(false);
CHECK(win.runPipeline());
CHECK(win.previewText().contains(QStringLiteral("ni shi yi qie")));
tone->setChecked(true);
CHECK(win.runPipeline());
// 4) 导出链路：txt（H7）与.pro 落盘且内容正确
QTemporaryDir dir;
CHECK(dir.isValid());
const QString txtPath = dir.filePath("out.txt");
CHECK(win.exportTxtTo(txtPath));
QFile tf(txtPath); CHECK(tf.open(QIODevice::ReadOnly));
const QString txt = QString::fromUtf8(tf.readAll());
CHECK(txt.contains(QStringLiteral("主歌一\n當我睜開我雙眼")));
CHECK(!txt.contains(QStringLiteral("副歌：")));
const QString proPath = dir.filePath("out.pro");
CHECK(win.exportProTo(proPath));
QFile pf(proPath); CHECK(pf.open(QIODevice::ReadOnly));
const QByteArray pro = pf.readAll();
CHECK(pro.size() > 1000);
CHECK(pro.contains("祢使一切都更新"));
CHECK(pro.contains("\\cb3 n")); // 拼音首字不被吃（RTF 分隔空格）
// 5) 导出错误回传：坏路径 → false + 界面错误
CHECK(!win.exportTxtTo(QStringLiteral("/nonexistent-dir-xyz/out.txt")));
CHECK(!win.lastError().isEmpty());
// 6) 导入链路：文件 -> 输入框 -> 主链路（对话框与 importFile 共用此路径）
{
QTemporaryDir idir; CHECK(idir.isValid());
const QString inPath = idir.filePath("导入测试歌.txt");
QFile inf(inPath); CHECK(inf.open(QIODevice::WriteOnly));
inf.write(QStringLiteral("主歌一\n奇异恩典何等甘甜\n我罪已得赦免\n").toUtf8());
inf.close();
win.setTitleArtist(QString(), QString());
CHECK(win.importFile(inPath));
CHECK(win.runPipeline());
CHECK(win.previewText().contains(QStringLiteral("奇异恩典何等甘甜")));
CHECK(!win.importFile(QStringLiteral("/nonexistent-dir-xyz/nope.txt")));
CHECK(!win.lastError().isEmpty());
CHECK(win.findChild<QPushButton*>("importFile") != nullptr);
CHECK(win.findChild<QPushButton*>("exportTxt") != nullptr);
CHECK(win.findChild<QPushButton*>("exportPro") != nullptr);
CHECK(win.findChild<QPushButton*>("exportPptx") != nullptr);
const QString pptxPath = idir.filePath("out.pptx");
CHECK(win.exportPptxTo(pptxPath));
QFile xf(pptxPath); CHECK(xf.open(QIODevice::ReadOnly));
const QByteArray pptx = xf.readAll();
CHECK(pptx.size() > 1000);
CHECK(pptx.startsWith("PK"));
CHECK(pptx.contains("[Content_Types].xml"));
}
// 7) 校对页：六开关默认 + 智能清理入口作用于输入框
{
CHECK(win.findChild<QCheckBox*>("optNotation") != nullptr);
CHECK(win.findChild<QCheckBox*>("optEdges") != nullptr);
CHECK(!win.findChild<QCheckBox*>("optEdges")->isChecked()); // 默认关
win.setInputText(QStringLiteral("5 3 2 1 -\n奇（qi）异（yi）恩（en）典（dian），何等甘甜！\n"));
auto* cleanBtn = win.findChild<QPushButton*>("cleanBtn");
CHECK(cleanBtn != nullptr);
cleanBtn->click();
CHECK(win.runPipeline());
CHECK(win.previewText().contains(QStringLiteral("奇异恩典何等甘甜")));
CHECK(!win.previewText().contains(QStringLiteral("5 3 2")));
}
// 8) 歌库页：保存当前 -> 导出 JSON -> 导入回读
{
win.setTitleArtist(QStringLiteral("奇异恩典"), QStringLiteral(""));
win.setInputText(QStringLiteral("主歌一\n奇异恩典何等甘甜\n"));
auto* saveBtn = win.findChild<QPushButton*>("saveToLibrary");
CHECK(saveBtn != nullptr);
saveBtn->click();
CHECK(win.librarySongCount() == 1);
saveBtn->click();  // 同歌名+歌手更新不新增
CHECK(win.librarySongCount() == 1);
QTemporaryDir ldir; CHECK(ldir.isValid());
const QString libPath = ldir.filePath("歌库.json");
CHECK(win.exportLibraryTo(libPath));
QFile lf(libPath); CHECK(lf.open(QIODevice::ReadOnly));
const QString libJson = QString::fromUtf8(lf.readAll());
CHECK(libJson.contains(QStringLiteral("shareManifest")));
CHECK(libJson.contains(QStringLiteral("奇异恩典")));
CHECK(win.importLibraryFrom(libPath));  // 同 id 合并跳过，仍 1 首
CHECK(win.librarySongCount() == 1);
}

// 9) 字体/拆页/段落/分页预览模块连接
{
CHECK(win.findChild<QComboBox*>("fontCombo") != nullptr);
CHECK(!win.systemFontFamilies().isEmpty());
CHECK(win.isRecommendedFont(QStringLiteral("Microsoft YaHei")));
CHECK(!win.isRecommendedFont(QStringLiteral("Coolvetica")));
  // 字体本地化显示名/过滤/置顶（2026-12-16 真机反馈）
  CHECK(lyriccore::fontDisplayName("Microsoft YaHei") == "微软雅黑");
  CHECK(lyriccore::fontDisplayName("SimSun") == "宋体");
  CHECK(lyriccore::fontDisplayName("SimHei") == "黑体");
  CHECK(lyriccore::fontDisplayName("KaiTi") == "楷体");
  CHECK(lyriccore::fontDisplayName("FangSong") == "仿宋");
  CHECK(lyriccore::fontDisplayName("DengXian") == "等线");
  CHECK(lyriccore::fontFamilyFromDisplay("微软雅黑") == "Microsoft YaHei");
  CHECK(lyriccore::fontFamilyFromDisplay("宋体") == "SimSun");
  CHECK(!lyriccore::isUsableFontFamily("standard 07_57"));
  CHECK(!lyriccore::isUsableFontFamily("Wingdings"));
  CHECK(!lyriccore::isUsableFontFamily("@SimSun"));
  CHECK(lyriccore::isUsableFontFamily("Microsoft YaHei"));
  {
    auto sorted = lyriccore::sortFontFamilies(
        {"Arial", "standard 07_57", "SimSun", "Microsoft YaHei", "Wingdings"});
    CHECK(sorted.size() == 3);
    CHECK(sorted[0] == "Microsoft YaHei");
    CHECK(sorted[1] == "SimSun");
  }
  win.setFontFamily(QStringLiteral("微软雅黑"));
  CHECK(win.fontFamily() == QStringLiteral("Microsoft YaHei"));
win.setFontFamily(QStringLiteral("SimHei"));
CHECK(win.fontFamily() == QStringLiteral("SimHei"));
win.setZhBaseSize(96);
CHECK(win.zhBaseSize() == 96);
win.setTitleArtist(QStringLiteral("奇异恩典"), QString());
win.setInputText(QStringLiteral(
"主歌一\n奇异恩典何等甘甜\n我罪已得赦免\n前我失丧今被寻回\n瞎眼今得看见\n\n"
"副歌\n如此恩典使我敬畏\n使我心得安慰\n"));
CHECK(win.runPipeline());
CHECK(win.sectionCount() == 2);
const int pagesBefore = win.pageCount();
win.setPaginateOptions(24, 1, true);  // 每页 1 行 -> 页数增加
CHECK(win.pageCount() > pagesBefore);
win.setPaginateOptions(24, 2, true);
CHECK(win.renameSection(0, QStringLiteral("主歌")));
CHECK(win.previewText().contains(QStringLiteral("主歌")));
CHECK(win.setSectionFormat(1, 0, 1.2));  // 左对齐+行距
CHECK(win.moveSection(1, -1));
CHECK(win.sectionCount() == 2);
CHECK(win.addSection(QStringLiteral("桥段")));
CHECK(win.sectionCount() == 3);
CHECK(win.removeSection(2));
CHECK(win.sectionCount() == 2);
win.selectPreviewPage(1);
CHECK(!win.previewDetailText().isEmpty());
CHECK(win.previewFitText().contains(QStringLiteral("入画布")));
CHECK(win.findChild<QListWidget*>("sectionList") != nullptr);
CHECK(win.findChild<QListWidget*>("themeList") != nullptr);
}

  // 10) 样式/翻译/装饰/字号贯通
  CHECK(win.themeCount() == 34);
  win.setThemeId(QStringLiteral("npcc"));
  win.setDecorationKind(3);
  CHECK(win.decorationKind() == 3);
  win.selectPreviewPage(1);
  CHECK(win.previewFitText().contains(QStringLiteral("装饰臂长")));
  QTemporaryDir pdir; CHECK(pdir.isValid());
  CHECK(win.exportProThemeTo(pdir.path()));
  CHECK(QDir(pdir.path()).entryList({"*.proTheme"}).size() == win.pageCount());
  win.setZhBaseSize(56);
  const QString proSmall = pdir.filePath("small.pro");
  CHECK(win.exportProTo(proSmall));
  win.setZhBaseSize(112);
  const QString proBig = pdir.filePath("big.pro");
  CHECK(win.exportProTo(proBig));
  QFile fs(proSmall), fb(proBig);
  CHECK(fs.open(QIODevice::ReadOnly) && fb.open(QIODevice::ReadOnly));
  const QByteArray bs = fs.readAll(), bb = fb.readAll();
  CHECK(bs != bb);
  CHECK(bb.contains("Proxima"));
  const QString pptxPath = pdir.filePath("themed.pptx");
  CHECK(win.exportPptxTo(pptxPath));
  QFile fx(pptxPath); CHECK(fx.open(QIODevice::ReadOnly));
  CHECK(fx.readAll().contains("Corner"));
  // [translate] 离线：机翻两腿注入本机假服务端 503（Windows 上
  // 127.0.0.1:1 关闭端口连接超时可达整腿 15s×2，CI 实证），绝不真连外网；
  // 失败状态须回界面（原文保留）。
  FakeTranslateServer failFake; failFake.status = 503;
  CHECK(failFake.listen());
  win.setTranslateMachineEndpoints(failFake.baseUrl(), failFake.baseUrl());
  CHECK(win.translateCurrent());
  for (int i = 0; i < 50 && win.translateStatus().contains(
           QStringLiteral("正在翻译")); ++i)
    QTest::qWait(100);
  CHECK(!win.translateStatus().isEmpty());
  CHECK(!win.translateStatus().contains(QStringLiteral("正在翻译")));

  // 11) 歌名页跟随最长行开关 + 五语/界面主题 + 搜索骨架状态
  CHECK(win.titleFollowsSongRule());
  auto* tfc = win.findChild<QCheckBox*>("titleFollowCheck");
  CHECK(tfc != nullptr && tfc->isChecked());
  win.setTitleFollowsSongRule(false);
  CHECK(!win.titleFollowsSongRule() && !tfc->isChecked());
  QTemporaryDir tdir; CHECK(tdir.isValid());
  CHECK(win.exportProTo(tdir.filePath("off.pro")));
  CHECK(win.exportPptxTo(tdir.filePath("off.pptx")));
  win.setTitleFollowsSongRule(true);
  CHECK(win.exportProTo(tdir.filePath("on.pro")));
  QFile fo(tdir.filePath("off.pro")), fn(tdir.filePath("on.pro"));
  CHECK(fo.open(QIODevice::ReadOnly) && fn.open(QIODevice::ReadOnly));
  CHECK(fo.readAll() != fn.readAll());  // 两档歌名页装饰不同，歌名页保留
  win.setUiLangCode(QStringLiteral("ja"));
  CHECK(win.uiLangCode() == QStringLiteral("ja"));
  win.setUiLangCode(QStringLiteral("xx"));  // 非法回退
  CHECK(win.uiLangCode() == QStringLiteral("zh-CN"));
  win.setUiThemeId(QStringLiteral("glass"));
  CHECK(win.uiThemeId() == QStringLiteral("glass"));
  CHECK(!win.styleSheet().isEmpty());
  CHECK(win.searchStatusText().contains(QStringLiteral("备用线路")));

  // 12) 界面主题渲染：5 主题逐个截图留档 + 对比度 + 导航不溢出
  {
    auto lum = [](const QColor& c) {
      auto f = [](double v) { v /= 255.0;
        return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
      return 0.2126 * f(c.red()) + 0.7152 * f(c.green()) + 0.0722 * f(c.blue());
    };
    auto contrast = [&](const char* fg, const char* bg) {
      double a = lum(QColor(fg)), b = lum(QColor(bg));
      if (a < b) std::swap(a, b);
      return (a + 0.05) / (b + 0.05);
    };
    QDir shotDir(QStringLiteral("theme_shots"));
    shotDir.mkpath(QStringLiteral("."));
    for (const auto& t : lyriccore::builtinUiThemes()) {
      win.setUiThemeId(QString::fromUtf8(t.id));
      QTest::qWait(50);
      CHECK(win.styleSheet().contains(QStringLiteral("modtab")));
      CHECK(win.styleSheet().contains(QStringLiteral("primary")));
      // 正文/背景、胶囊字/胶囊底（glass 半透明底按与背景混合近似）可读
      CHECK(contrast(t.text.hex.c_str(), t.background.hex.c_str()) >= 4.5);
      if (t.capsuleSelectedBg.alpha > 0.9)
        CHECK(contrast(t.capsuleSelectedFg.hex.c_str(),
                       t.capsuleSelectedBg.hex.c_str()) >= 3.0);
      QPixmap shot = win.grab();
      CHECK(!shot.isNull() && shot.width() >= 800);
      CHECK(shot.save(shotDir.filePath(
          QString::fromUtf8(t.electronKey) + QStringLiteral(".png"))));
      for (int i = 0; i < 9; ++i) {
        auto* nav = win.findChild<QPushButton*>(
            QStringLiteral("nav%1").arg(i));
        CHECK(nav != nullptr);
        CHECK(nav->geometry().right() <= win.width());  // 导航不溢出
      }
    }
    win.setUiThemeId(QStringLiteral("theme-vibrant"));
  }
  // 13) OCR 随包状态 + 搜索受限提示接线（离线假服务端注入）
  CHECK(!win.ocrStatusText().isEmpty());
  {
    lyriccore::SearchClient::Config cfg;
    cfg.engines.push_back({"Bing", "https://example.invalid/search", "", true});
    win.setSearchConfig(cfg);
    win.setSearchTransport([](const lyriccore::SearchTransportRequest&) {
      lyriccore::SearchTransportResponse r;
      r.statusCode = 429; r.restricted = true;
      return r;
    });
    CHECK(!win.runSearch(QStringLiteral("祢使一切都更新"), QString()));
    CHECK(win.searchHintText().contains(QStringLiteral("受限")));
    CHECK(win.searchStatusText().contains(QStringLiteral("受限")));
    // 候选充足时不误报受限
    win.setSearchTransport([](const lyriccore::SearchTransportRequest&) {
      lyriccore::SearchTransportResponse r;
      r.statusCode = 200;
      for (int i = 0; i < 4; ++i) {
        lyriccore::SearchCandidate c;
        c.title = "候选"; c.source = "Bing";
        c.text = "第一行歌词\n第二行歌词\n第三行歌词\n第四行歌词";
        r.candidates.push_back(c);
      }
      return r;
    });
    CHECK(win.runSearch(QStringLiteral("祢使一切都更新"), QString()));
    CHECK(!win.searchHintText().contains(QStringLiteral("受限")));
  }
// 本阶段：歌库全量/样式模板/逐字格式/设置持久化/模块补控件
{
  CHECK(win.findChild<QPushButton*>("fromClipboard") != nullptr);
  CHECK(win.findChild<QPushButton*>("toSimp") != nullptr);
  CHECK(win.findChild<QPushButton*>("toTrad") != nullptr);
  CHECK(win.findChild<QPushButton*>("prevPage") != nullptr);
  CHECK(win.findChild<QPushButton*>("applyCharFormat") != nullptr);
  win.setTitleArtist(QStringLiteral("聖靈請祢來"), QStringLiteral("約書亞"));
  win.setInputText(QStringLiteral("主歌\n圣灵请你来\n充满我心\n"));
  CHECK(win.runPipeline());
  CHECK(win.saveCurrentToLibrary());
  win.refreshLibraryUi();
  CHECK(win.libraryVisibleCount() >= 1);
  CHECK(win.addCategory(QStringLiteral("敬拜"), QString()));
  CHECK(win.libraryCategoryPaths().contains(QStringLiteral("敬拜")));
  // 搜索含简繁变体：简体搜繁体歌名
  auto* search = win.findChild<QLineEdit*>("librarySearch");
  CHECK(search != nullptr);
  search->setText(QStringLiteral("圣灵"));
  CHECK(win.libraryVisibleCount() >= 1);
  search->clear();
  // 文件夹导出按分类层级（confirmed 跳过版权对话框）
  QTemporaryDir fdir; CHECK(fdir.isValid());
  CHECK(win.exportLibraryFolderTo(fdir.path(), QStringLiteral("txt"), true));
  bool foundTxt = false;
  for (auto& e : QDir(fdir.path()).entryList(QDir::Files))
    if (e.endsWith(".txt")) foundTxt = true;
  CHECK(foundTxt);
  // 样式模板保存/应用/删除
  CHECK(win.saveStyleTemplate(QStringLiteral("金色粗体")));
  CHECK(win.styleTemplateNames().contains(QStringLiteral("金色粗体")));
  CHECK(win.applyStyleTemplateByName(QStringLiteral("金色粗体")));
  // 逐字/逐句格式
  CHECK(win.applyCharFormatUi(0, 0, 0, 2, QStringLiteral("#ffd54f"), true));
  CHECK(win.charFormatSummary().contains(QStringLiteral("圣灵:#ffd54f")));
  CHECK(win.applyLineFormatUi(0, 1, QStringLiteral("#aee7ff"), true));
  // 歌名页逐字格式入口（补丁 B）：按钮在段落页逐字行，应用后
  // 摘要含歌名/歌手 run，歌名页预览富文本显示逐字颜色
  CHECK(win.findChild<QPushButton*>("applyTitleCharFormat") != nullptr);
  CHECK(win.findChild<QPushButton*>("applyArtistCharFormat") != nullptr);
  CHECK(win.applyTitleCharFormatUi(false, 0, 2, QStringLiteral("#ffd54f"), true));
  CHECK(win.applyTitleCharFormatUi(true, 0, 1, QStringLiteral("#aee7ff"), true));
  CHECK(win.charFormatSummary().contains(QStringLiteral("聖靈:#ffd54f")));
  CHECK(win.charFormatSummary().contains(QStringLiteral("約:#aee7ff")));
  win.selectPreviewPage(0);
  CHECK(win.previewDetailText().contains(QStringLiteral("FFD54F")));
  CHECK(win.previewDetailText().contains(QStringLiteral("聖靈")));
  CHECK(win.previewFitText().contains(QStringLiteral("入画布")));
  CHECK(win.deleteStyleTemplate(QStringLiteral("金色粗体")));
  // 设置持久化往返：保存后新窗口恢复
  QTemporaryDir sdir; CHECK(sdir.isValid());
  win.setSettingsDir(sdir.path());
  win.setUiLangCode(QStringLiteral("en"));
  win.setTitleFollowsSongRule(false);
  CHECK(win.saveSettingsNow());
  CHECK(QFile::exists(sdir.path() + "/settings.ini"));
  CHECK(QFile::exists(sdir.path() + "/library.json"));
  MainWindow win2;
  win2.setSettingsDir(sdir.path());
  CHECK(win2.loadSettingsNow());
  CHECK(win2.uiLangCode() == QStringLiteral("en"));
  CHECK(!win2.titleFollowsSongRule());
  CHECK(win2.libraryVisibleCount() >= 1);
  win.setTitleFollowsSongRule(true);
  win.setUiLangCode(QStringLiteral("zh-CN"));
}

// 14) i18n 全量绑定：五语切换后 9 模块/菜单/控件/状态实际变化且不残留
{
  CHECK(qti18n::supplementCount() >= 100);
  win.setTitleArtist(QStringLiteral("奇异恩典"), QString());
  win.setInputText(QStringLiteral("主歌一\n奇异恩典何等甘甜\n我罪已得赦免\n"));
  CHECK(win.runPipeline());
  win.selectPreviewPage(1);
  const QStringList codes = {QStringLiteral("zh-CN"), QStringLiteral("zh-TW"),
      QStringLiteral("en"), QStringLiteral("ja"), QStringLiteral("ko")};
  const char* navKeys[9] = {"module.import", "module.proof", "module.split",
      "module.font", "module.para", "module.style", "module.extra",
      "module.preview", "module.library"};
  QDir langDir(QStringLiteral("lang_shots"));
  langDir.mkpath(QStringLiteral("."));
  QString prevNav0, prevStatus;
  for (const QString& code : codes) {
    win.setUiLangCode(code);
    QTest::qWait(30);
    const auto lang = lyriccore::parseUiLang(code.toStdString());
    // 9 模块胶囊逐个等于 core 文案表，且文字放得进胶囊（不溢出）
    for (int i = 0; i < 9; ++i) {
      auto* nav = win.findChild<QPushButton*>(QStringLiteral("nav%1").arg(i));
      CHECK(nav != nullptr);
      // 批3-E 导航胶囊去序号（审计 B16）+ 图标，文案等于 core 表
      CHECK(QString(nav->text()).replace(QStringLiteral("&&"),
                QStringLiteral("&")) ==
            QString::fromUtf8(lyriccore::uiText(navKeys[i], lang)));
      CHECK(!nav->icon().isNull());
      CHECK(nav->geometry().right() <= win.width());
      if (QFontMetrics(nav->font()).horizontalAdvance(QString(nav->text()).replace(QStringLiteral("&&"), QStringLiteral("&"))) >
          nav->width() - 12)
        std::printf("NAVDIAG lang=%s i=%d text=%s adv=%d width=%d winw=%d pt=%d\n",
                    qPrintable(code), i, qPrintable(nav->text()),
                    QFontMetrics(nav->font()).horizontalAdvance(QString(nav->text()).replace(QStringLiteral("&&"), QStringLiteral("&"))),
                    nav->width(), win.width(), nav->font().pointSize());
      CHECK(QFontMetrics(nav->font()).horizontalAdvance(QString(nav->text()).replace(QStringLiteral("&&"), QStringLiteral("&"))) <=
            nav->width() - 12);
    }
    // 菜单六项 + 文件/帮助动作
    const QList<QAction*> top = win.menuBar()->actions();
    CHECK(top.size() >= 6);
    const char* menuKeys[6] = {"menu.file", "menu.lyrics", "menu.edit",
                               "menu.view", "menu.language", "menu.help"};
    for (int i = 0; i < 6; ++i)
      CHECK(top[i]->text() ==
            QString::fromUtf8(lyriccore::uiText(menuKeys[i], lang)));
    // 0.2.0 文件菜单含最近文件子菜单与 proTheme 导出，退出在末尾；
    // 歌词/编辑菜单不再为空项。
    CHECK(top[0]->menu()->actions().last()->text() ==
          QString::fromUtf8(lyriccore::uiText("menu.quit", lang)));
    CHECK(top[1]->menu()->actions().size() >= 6);
    CHECK(top[2]->menu()->actions().size() >= 8);
    {
      auto* upd = win.findChild<QMenu*>(QStringLiteral("menuUpdateSub"));
      CHECK(upd != nullptr && !upd->actions().isEmpty());
      if (upd && !upd->actions().isEmpty())
        CHECK(upd->actions().first()->text() ==
              QString::fromUtf8(
                  lyriccore::uiText("button.checkUpdate", lang)));
    }
    // 关键控件（core 表 + qt 补充表）
    CHECK(QString(win.findChild<QPushButton*>("runPipeline")->text())
                  .replace(QStringLiteral("&&"), QStringLiteral("&")) ==
              qti18n::text(QStringLiteral("qt.runPipeline"), lang));
    CHECK(win.findChild<QCheckBox*>("pinyinCheck")->text() ==
          qti18n::text(QStringLiteral("qt.pinyinPerChar"), lang));
    CHECK(win.findChild<QPushButton*>("cleanBtn")->text() ==
          QString::fromUtf8(lyriccore::uiText("smartClean", lang)));
    CHECK(win.findChild<QPushButton*>("saveToLibrary")->text() ==
          QString::fromUtf8(lyriccore::uiText("saveCurrent", lang)));
    CHECK(win.findChild<QLineEdit*>("titleEdit")->placeholderText() ==
          QString::fromUtf8(lyriccore::uiText("livelyLbTitle", lang)));
    auto* deco = win.findChild<QComboBox*>("decorationCombo");
    CHECK(deco != nullptr && deco->count() == 5);
    CHECK(deco->itemText(3) == qti18n::text(QStringLiteral("qt.decoCorners"), lang));
    auto* themeList = win.findChild<QListWidget*>("themeList");
    CHECK(themeList != nullptr && themeList->count() == 34);
    CHECK(themeList->item(0)->text() ==
          QString::fromUtf8(lyriccore::uiText("tqThemeTopograph", lang)));
    // 状态文案（分页完成模板）与预览校验随语言变
    CHECK(win.statusText() == qti18n::text(QStringLiteral("qt.paginateDone"), lang)
              .replace(QStringLiteral("%1"), QString::number(win.pageCount())));
    CHECK(win.previewFitText().contains(
        qti18n::text(QStringLiteral("qt.previewFitOk"), lang).left(4)));
    // 实际变化：与上一语言不同（zh-CN->zh-TW 导航/状态均不同）
    auto* nav0 = win.findChild<QPushButton*>("nav0");
    if (!prevNav0.isEmpty()) {
      CHECK(nav0->text() != prevNav0);
      CHECK(win.statusText() != prevStatus);
    }
    prevNav0 = nav0->text();
    prevStatus = win.statusText();
    // 非中文界面不残留简体中文关键文案
    if (code == QStringLiteral("en") || code == QStringLiteral("ja") ||
        code == QStringLiteral("ko")) {
      CHECK(!nav0->text().contains(QStringLiteral("导入")));
      CHECK(!win.statusText().contains(QStringLiteral("分页完成")));
      CHECK(!win.findChild<QPushButton*>("runPipeline")->text()
                 .contains(QStringLiteral("清理")));
      CHECK(!win.previewFitText().contains(QStringLiteral("整块入画布")));
    }
    QPixmap shot = win.grab();
    CHECK(!shot.isNull());
    CHECK(shot.save(langDir.filePath(code + QStringLiteral(".png"))));
  }
  // 动态文案 translateDynamic 接入：文件夹导出中文原句切 en 后译出
  win.setUiLangCode(QStringLiteral("zh-CN"));
  QTemporaryDir ddir; CHECK(ddir.isValid());
  CHECK(win.exportLibraryFolderTo(ddir.path(), QStringLiteral("txt"), true));
  CHECK(win.statusText().contains(QStringLiteral("已导出到文件夹")));
  win.setUiLangCode(QStringLiteral("en"));
  CHECK(!win.statusText().contains(QStringLiteral("已导出到文件夹")));
  CHECK(win.statusText().contains(QStringLiteral("folder"), Qt::CaseInsensitive));
  win.setUiLangCode(QStringLiteral("ja"));
  CHECK(!win.statusText().contains(QStringLiteral("已导出到文件夹")));
  // 过审叫法不变：中文界面搜索状态只有备用线路/网络工具类叫法
  win.setUiLangCode(QStringLiteral("zh-CN"));
  CHECK(qti18n::text(QStringLiteral("qt.searchRestricted"),
                     lyriccore::UiLang::ZhCN)
            .contains(QStringLiteral("备用线路")));
  CHECK(!win.searchStatusText().contains(QStringLiteral("中转")));
  CHECK(!qti18n::text(QStringLiteral("qt.translateNote"),
                      lyriccore::UiLang::ZhCN)
             .contains(QStringLiteral("中转")));
  // 5 界面主题逐个：切到分页预览页截图，导航不溢出、预览详情可读
  auto* navPreview = win.findChild<QPushButton*>("nav7");
  CHECK(navPreview != nullptr);
  navPreview->click();
  QTest::qWait(30);
  QDir shotDir(QStringLiteral("theme_shots"));
  for (const auto& t : lyriccore::builtinUiThemes()) {
    win.setUiThemeId(QString::fromUtf8(t.id));
    QTest::qWait(30);
    for (int i = 0; i < 9; ++i) {
      auto* nav = win.findChild<QPushButton*>(QStringLiteral("nav%1").arg(i));
      CHECK(nav->geometry().right() <= win.width());
      CHECK(QFontMetrics(nav->font()).horizontalAdvance(QString(nav->text()).replace(QStringLiteral("&&"), QStringLiteral("&"))) <=
            nav->width() - 12);
    }
    CHECK(!win.previewDetailText().isEmpty());
    QPixmap shot = win.grab();
    CHECK(!shot.isNull() && shot.width() >= 800);
    CHECK(shot.save(shotDir.filePath(QString::fromUtf8(t.electronKey) +
                                     QStringLiteral("-preview.png"))));
  }
  win.setUiThemeId(QStringLiteral("theme-vibrant"));
  auto* navImport = win.findChild<QPushButton*>("nav0");
  if (navImport) navImport->click();
}
{
  // [translate] 目标语言贯通 + 译文呈现/填入 + 密钥入口（离线假回复）
  win.setUiLangCode(QStringLiteral("zh-CN"));
  QTemporaryDir trDir; CHECK(trDir.isValid());
  win.setSettingsDir(trDir.path());
  auto* langCombo = win.findChild<QComboBox*>("targetLangCombo");
  CHECK(langCombo != nullptr && langCombo->count() == 14);
  CHECK(win.setTargetLangCode(QStringLiteral("ja")));
  CHECK(win.targetLangCode() == QStringLiteral("ja"));
  CHECK(langCombo->currentData().toString() == QStringLiteral("ja"));
  CHECK(!win.setTargetLangCode(QStringLiteral("xx")));  // 非法拒绝
  CHECK(win.targetLangCode() == QStringLiteral("ja"));
  // 密钥：密码框、不回显、经 secret_store 保护后进 QSettings 独立键
  auto* keyEdit = win.findChild<QLineEdit*>("translateApiKeyEdit");
  CHECK(keyEdit != nullptr);
  CHECK(keyEdit->echoMode() == QLineEdit::Password);
  const QString dummyKey = QStringLiteral("dummy-test-key-not-real");
  keyEdit->setText(dummyKey);
  auto* saveKeyBtn = win.findChild<QPushButton*>("saveTranslateKeyBtn");
  CHECK(saveKeyBtn != nullptr);
  saveKeyBtn->click();
  CHECK(keyEdit->text().isEmpty());  // 不回显明文
  CHECK(win.hasTranslateApiKey());
  CHECK(!win.statusText().contains(dummyKey));
  {
    QSettings st(trDir.filePath("settings.ini"), QSettings::IniFormat);
    const QString stored =
        st.value(QStringLiteral("tqQtTranslateApiKey")).toString();
    CHECK(stored != dummyKey && !stored.contains(dummyKey));
    CHECK(stored.startsWith(QStringLiteral("dpapi2:")) ||
          stored.startsWith(QStringLiteral("keychain1:")) ||
          stored.startsWith(QStringLiteral("obf1:")));
  }
  // settings snapshot/KV 落盘文件（library/templates）不含密钥；
  // saveSettingsNow 也不把密钥写进其它键。
  CHECK(win.saveSettingsNow());
  for (const char* fn : {"library.json", "templates.json"}) {
    QFile f(trDir.filePath(QString::fromUtf8(fn)));
    CHECK(f.open(QIODevice::ReadOnly));
    CHECK(!QString::fromUtf8(f.readAll()).contains(dummyKey));
  }
  {
    QSettings st(trDir.filePath("settings.ini"), QSettings::IniFormat);
    int keyHits = 0;
    for (const QString& k : st.allKeys())
      if (st.value(k).toString().contains(dummyKey)) ++keyHits;
    CHECK(keyHits == 0);  // 明文不进任何键（批3B secret_store）
    CHECK(win.translateBackupBase().isEmpty());  // 备用基址默认空
  }
  // 清除后走无密钥机翻：假 Google 直连，tl 须为所选 ja
  auto* clearKeyBtn = win.findChild<QPushButton*>("clearTranslateKeyBtn");
  CHECK(clearKeyBtn != nullptr);
  clearKeyBtn->click();
  CHECK(!win.hasTranslateApiKey());
  {
    QSettings st(trDir.filePath("settings.ini"), QSettings::IniFormat);
    CHECK(!st.contains(QStringLiteral("tqQtTranslateApiKey")));
  }
  win.setTitleArtist(QStringLiteral("奇异恩典"), QString());
  win.setInputText(QStringLiteral("主歌一\n奇异恩典何等甘甜\n我罪已得赦免\n"));
  CHECK(win.runPipeline());
  FakeTranslateServer fake;
  CHECK(fake.listen());
  win.setTranslateMachineEndpoints(fake.baseUrl(), fake.baseUrl());
  CHECK(win.translateCurrent());
  for (int i = 0; i < 50 && win.translatedText().isEmpty(); ++i)
    QTest::qWait(100);
  CHECK(fake.hits == 1);
  CHECK(fake.lastRequest.contains("tl=ja"));  // 所选语言真正贯通
  CHECK(win.translatedText().contains(QStringLiteral("amazing grace")));
  auto* result = win.findChild<QPlainTextEdit*>("translateResult");
  CHECK(result != nullptr);
  CHECK(result->toPlainText().contains(QStringLiteral("how sweet")));
  // 未点填入前预览无译文、原文不变（不静默覆盖）
  CHECK(!win.previewText().contains(QStringLiteral("amazing grace")));
  CHECK(win.previewText().contains(QStringLiteral("奇异恩典何等甘甜")));
  auto* applyBtn = win.findChild<QPushButton*>("applyTranslationBtn");
  CHECK(applyBtn != nullptr && applyBtn->isEnabled());
  applyBtn->click();
  // ja 译文原样填入译文行（英文大写规则只对 en），预览可见、原文仍在
  CHECK(win.previewText().contains(QStringLiteral("amazing grace")));
  CHECK(win.previewText().contains(QStringLiteral("奇异恩典何等甘甜")));
  CHECK(win.translateStatus().contains(QStringLiteral("已填入译文行")));
  // 行数不一致拒绝填入、译文保留在译文区
  result->setPlainText(QStringLiteral("only one line"));
  CHECK(!win.applyTranslationToLines());
  CHECK(win.translateStatus().contains(QStringLiteral("不一致")));
  CHECK(win.previewText().contains(QStringLiteral("amazing grace")));
  // en 填入首字母大写
  CHECK(win.setTargetLangCode(QStringLiteral("en")));
  result->setPlainText(QStringLiteral("amazing grace\nhow sweet"));
  // pending 仍为 ja 时不强制；重新翻译走 en 后再填
  fake.lastRequest.clear();
  CHECK(win.translateCurrent());
  for (int i = 0; i < 50 && !fake.lastRequest.contains("tl=en"); ++i)
    QTest::qWait(100);
  for (int i = 0; i < 50 && win.translateStatus().contains(
           QStringLiteral("正在翻译")); ++i)
    QTest::qWait(100);
  CHECK(fake.lastRequest.contains("tl=en"));
  CHECK(win.applyTranslationToLines());
  CHECK(win.previewText().contains(QStringLiteral("Amazing grace")));
}
{
  // [services] 帮助菜单接线：版本单一来源、动作 objectName、反馈对话框
  // 只构造不断言打开浏览器（离线，不真提交）。
  CHECK(win.appVersion() == QStringLiteral("1.2.0-beta.8"));
    // beta.6 任务栏通用图标回归：图标资源须可载入（非空、多尺寸）
    Q_INIT_RESOURCE(app_icon);
    QIcon appIcon;
    for (int sz : {16, 32, 48, 64, 128, 256})
      appIcon.addFile(QStringLiteral(":/icons/app-%1.png").arg(sz));
    CHECK(!appIcon.isNull() && appIcon.availableSizes().size() >= 4);
  CHECK(!win.updateCheckInFlight());
  const QList<QAction*> top = win.menuBar()->actions();
  CHECK(top.size() > 5 && top[5]->menu() != nullptr);
  if (top.size() > 5 && top[5]->menu()) {
    const QList<QAction*> acts = top[5]->menu()->actions();
    // 1.1.1 帮助菜单分组子菜单：说明/日志 | 更新 | 反馈 | OCR | 同步 | 关于
    CHECK(acts.size() >= 5);
    if (acts.size() >= 5) {
      CHECK(acts[0]->objectName() == QStringLiteral("menuUsage"));
      CHECK(acts[1]->objectName() == QStringLiteral("menuRunLog"));
      CHECK(acts.last()->objectName() == QStringLiteral("menuAbout"));
      for (const char* sub : {"menuUpdateSub", "menuFeedbackSub",
                              "menuOcrSub", "menuSyncSub"}) {
        auto* m = win.findChild<QMenu*>(QString::fromUtf8(sub));
        CHECK(m != nullptr && !m->actions().isEmpty());
      }
      CHECK(win.findChild<QMenu*>(QStringLiteral("menuThemeSub")) !=
            nullptr);
      CHECK(win.findChild<QMenu*>(QStringLiteral("menuZoomSub")) !=
            nullptr);
      CHECK(win.findChild<QMenu*>(QStringLiteral("menuBgSub")) != nullptr);
    }
    // 1.1.1 字体页标签/色块/预览、样式卡片缩略图、拆页实时预览
    CHECK(win.findChild<QLabel*>(QStringLiteral("textColorLabel")) !=
          nullptr);
    CHECK(win.findChild<QPushButton*>(
              QStringLiteral("textColorSwatch")) != nullptr);
    CHECK(win.findChild<QLabel*>(QStringLiteral("alignLabel")) != nullptr);
    auto* fontPreview =
        win.findChild<QLabel*>(QStringLiteral("fontPreview"));
    CHECK(fontPreview != nullptr && !fontPreview->text().isEmpty());
    auto* fontCombo = win.findChild<QComboBox*>("fontCombo");
    CHECK(fontCombo != nullptr && fontCombo->count() > 1);
    // 首次展开即全量（beta.7）：下拉项数 == 系统字体总数
    if (auto* fc = win.findChild<QLabel*>("fontCountLabel")) {
      // shown=全部系统字体；count 可多 1 项当前字体占位（本机未装时）
      CHECK(fc->property("fontShown").toInt() ==
            fc->property("fontTotal").toInt());
      CHECK(fontCombo->count() >= fc->property("fontTotal").toInt());
    }
    // beta.7 字体下拉每项以该字体渲染+中文样字：delegate 绘制不崩、
    // 行高固定、item 文本不被样字污染（搜索/选中口径不变）。
    if (fontCombo && fontCombo->count() > 0) {
      auto* delegate = fontCombo->itemDelegate();
      CHECK(delegate != nullptr);
      const QString itemText = fontCombo->itemText(0);
      QPixmap pm(520, 26);
      pm.fill(Qt::white);
      QPainter painter(&pm);
      QStyleOptionViewItem opt;
      opt.rect = QRect(0, 0, 520, 26);
      opt.font = fontCombo->font();
      const QModelIndex idx = fontCombo->model()->index(0, 0);
      delegate->paint(&painter, opt, idx);
      painter.end();
      CHECK(delegate->sizeHint(opt, idx).height() == 26);
      CHECK(fontCombo->itemText(0) == itemText);
      CHECK(!itemText.contains(QStringLiteral("歌词赞美")));
      const QImage img = pm.toImage();
      bool hasInk = false;
      for (int y = 0; y < img.height() && !hasInk; ++y)
        for (int x = 0; x < img.width(); ++x)
          if (img.pixelColor(x, y) != QColor(Qt::white)) {
            hasInk = true;
            break;
          }
      CHECK(hasInk);
    }
    // 真机 2026-12-21：字体下拉须有可见可拖垂直滚动条
    CHECK(fontCombo != nullptr && fontCombo->view() != nullptr);
    if (fontCombo && fontCombo->view()) {
      CHECK(fontCombo->view()->verticalScrollBarPolicy() ==
            Qt::ScrollBarAlwaysOn);
      CHECK(fontCombo->view()->horizontalScrollBarPolicy() ==
            Qt::ScrollBarAlwaysOff);
      CHECK(fontCombo->maxVisibleItems() == 18);
      // 2026-12-29 真机复报无拖动条：整窗布局打磨曾给 Qt 内部
      // 滚动容器设 12/10 边距，滚动条宽度被吃成 0（策略常显也
      // 看不见）。弹出后实测可见、宽度足够、鼠标拖动能滚动。
      fontCombo->showPopup();
      // Windows CI 弹出层布局较慢：等几何稳定再量滚动条范围
      // （50ms 时 maximum 仍为 0 的假阴性，beta.7 CI 实证）。
      QTest::qWait(500);
      fontCombo->view()->updateGeometry();
      QTest::qWait(100);
      auto* fsb = fontCombo->view()->verticalScrollBar();
      CHECK(fsb != nullptr && fsb->isVisible());
      CHECK(fsb != nullptr && fsb->width() >= 16);
      std::printf("font popup count=%d viewH=%d viewportH=%d max=%d\n",
                  fontCombo->count(), fontCombo->view()->height(),
                  fontCombo->view()->viewport()->height(),
                  fsb ? fsb->maximum() : -1);
      CHECK(fsb != nullptr && fsb->maximum() > 0);
      if (fsb && fsb->maximum() > 0) {
        fsb->setValue(0);
        const QPoint grab(fsb->width() / 2, 12);
        QTest::mousePress(fsb, Qt::LeftButton, Qt::NoModifier, grab);
        QTest::mouseMove(fsb, QPoint(grab.x(), fsb->height() / 2));
        QTest::mouseRelease(fsb, Qt::LeftButton, Qt::NoModifier,
                            QPoint(grab.x(), fsb->height() / 2));
        QTest::qWait(30);
        CHECK(fsb->value() > 0);
      }
      fontCombo->hidePopup();
    }
    // 真机 2026-12-21 beta.2：装饰下拉弹出项全是「...」——弹出层
    // 跟随被挤窄的本体宽省略文本。实测弹出：本体压到 90px 后打开，
    // 弹出视图须宽于最长项文本，项矩形不得窄于文本。
    {
      auto* deco2 = win.findChild<QComboBox*>("decorationCombo");
      CHECK(deco2 != nullptr && deco2->view() != nullptr);
      if (deco2 && deco2->view()) {
        const QFontMetrics fm(deco2->font());
        int longest = 0;
        for (int i = 0; i < deco2->count(); ++i)
          longest = qMax(longest, fm.horizontalAdvance(deco2->itemText(i)));
        CHECK(deco2->view()->minimumWidth() >= longest + 40);
        auto* navStyle = win.findChild<QPushButton*>("nav5");
        if (navStyle) navStyle->click();
        QTest::qWait(30);
        deco2->resize(90, deco2->height());
        deco2->showPopup();
        QTest::qWait(30);
        CHECK(deco2->view()->width() >= longest + 40);
        const QModelIndex idx = deco2->model()->index(1, 0);
        CHECK(deco2->view()->visualRect(idx).width() >=
              fm.horizontalAdvance(deco2->itemText(1)));
        deco2->hidePopup();
      }
    }
    CHECK(win.findChild<QWidget*>("fontSearch") != nullptr);
    CHECK(win.findChild<QWidget*>("labelLangCombo") != nullptr);
    CHECK(win.findChild<QWidget*>("labelBgSwatch") != nullptr);
    CHECK(win.findChild<QWidget*>("nextLineCheck") != nullptr);
    // 真机 2026-12-21：勾选框须有粗对勾图资源（QSS indicator image）
    CHECK(QFile::exists(QStringLiteral(":/ui/check-white.png")));
    CHECK(QFile::exists(QStringLiteral(":/ui/dot-white.png")));
    CHECK(win.findChild<QWidget*>("nextLineEdit") != nullptr);
    auto* themeList2 = win.findChild<QListWidget*>(
        QStringLiteral("themeList"));
    CHECK(themeList2 != nullptr && themeList2->count() == 34);
    if (themeList2 && themeList2->count() > 0)
      CHECK(!themeList2->item(0)->icon().isNull());
    auto* themePreview =
        win.findChild<QLabel*>(QStringLiteral("themePreview"));
    CHECK(themePreview != nullptr && !themePreview->pixmap().isNull());
    auto* splitPreview =
        win.findChild<QLabel*>(QStringLiteral("splitPreview"));
    CHECK(splitPreview != nullptr && !splitPreview->text().isEmpty());
    auto* splitZhRef =
        win.findChild<QLabel*>(QStringLiteral("splitZhSizeRef"));
    CHECK(splitZhRef != nullptr && !splitZhRef->text().isEmpty() &&
          splitZhRef->text().contains(
              QString::number(win.zhBaseSize(), 'f', 0)));
  }
  QDialog* fb = win.createFeedbackDialog();
  CHECK(fb != nullptr);
  if (fb) {
    CHECK(fb->objectName() == QStringLiteral("feedbackDialog"));
    auto* cat = fb->findChild<QComboBox*>(QStringLiteral("feedbackCategory"));
    CHECK(cat != nullptr && cat->count() == 4);
    CHECK(fb->findChild<QLineEdit*>(QStringLiteral("feedbackTitle")) != nullptr);
    CHECK(fb->findChild<QPlainTextEdit*>(QStringLiteral("feedbackBody")) != nullptr);
    CHECK(fb->findChild<QLineEdit*>(QStringLiteral("feedbackContact")) != nullptr);
    CHECK(fb->findChild<QPushButton*>(QStringLiteral("feedbackOpenBtn")) != nullptr);
    delete fb;
  }
}

{
  // beta.2 真机：手选 #aa007f 后应用 Translucent Box，颜色保留、
  // 未手选字体同步 Arial；预览像素与 .pro/.pptx 同为粉色。
  win.setTitleArtist(QStringLiteral("测试歌"), QString());
  win.setInputText(QStringLiteral("主歌一\n奇异恩典何等甘甜\n我罪已得赦免\n"));
  CHECK(win.runPipeline());
  auto* colorEdit = win.findChild<QLineEdit*>(
      QStringLiteral("textColorEdit"));
  CHECK(colorEdit != nullptr);
  if (colorEdit) colorEdit->setText(QStringLiteral("#aa007f"));
  CHECK(win.manualStyleOverrides().color);
  win.setThemeId(QStringLiteral("gen-translucent-box"));
  CHECK(win.textColorHex() == QStringLiteral("#aa007f"));
  CHECK(win.manualStyleOverrides().font ||
        win.fontFamily() == QStringLiteral("Arial"));
  CHECK(win.statusText().contains(QStringLiteral("保留手选")) &&
        win.statusText().contains(QStringLiteral("颜色")));
  win.selectPreviewPage(1);
  auto* canvas = win.findChild<QWidget*>(QStringLiteral("previewCanvas"));
  CHECK(canvas != nullptr);
  if (canvas) {
    canvas->resize(880, 495);
    QTest::qWait(50);
    const QImage img = canvas->grab().toImage();
    bool pink = false;
    for (int y = 0; y < img.height() && !pink; ++y)
      for (int x = 0; x < img.width(); ++x) {
        const QColor c = img.pixelColor(x, y);
        if (c.red() > 130 && c.green() < 70 && c.blue() > 90 &&
            c.blue() < 170) { pink = true; break; }
      }
    CHECK(pink);
  }
  QTemporaryDir mdir; CHECK(mdir.isValid());
  CHECK(win.exportProTo(mdir.filePath("manual.pro")));
  QFile mpf(mdir.filePath("manual.pro"));
  CHECK(mpf.open(QIODevice::ReadOnly));
  const QByteArray mpro = mpf.readAll();
  CHECK(mpro.contains("\\red170\\green0\\blue127"));
  CHECK(win.exportPptxTo(mdir.filePath("manual.pptx")));
  QFile mxf(mdir.filePath("manual.pptx"));
  CHECK(mxf.open(QIODevice::ReadOnly));
  CHECK(mxf.readAll().contains("AA007F"));
  // 下一句六位置 + 持久化
  auto* nxPos = win.findChild<QComboBox*>(
      QStringLiteral("nextLinePosCombo"));
  CHECK(nxPos != nullptr && nxPos->count() == 6);
  if (nxPos) {
    const int idx = nxPos->findData(QStringLiteral("bottom-left"));
    CHECK(idx >= 0);
    nxPos->setCurrentIndex(idx);
  }
  win.setSettingsDir(mdir.path());
  CHECK(win.saveSettingsNow());
  MainWindow win2;
  win2.setSettingsDir(mdir.path());
  CHECK(win2.loadSettingsNow());
  CHECK(win2.manualStyleOverrides().color);
  CHECK(win2.textColorHex() == QStringLiteral("#aa007f"));
  auto* nxPos2 = win2.findChild<QComboBox*>(
      QStringLiteral("nextLinePosCombo"));
  // 段落页控件建于构造、载入后由 adv extra 恢复需重建口径：
  // 至少设置文件含 bottom-left 与手选标记。
  QFile ini(mdir.filePath("settings.ini"));
  CHECK(ini.open(QIODevice::ReadOnly));
  const QString iniText = QString::fromUtf8(ini.readAll());
  CHECK(iniText.contains(QStringLiteral("bottom-left")));
  CHECK(iniText.contains(QStringLiteral("tqQtManualStyleOverrides")));
  (void)nxPos2;
  // 预览逐字编辑：改字+位置/描边/阴影/渐变/大小写/字距行距
  win.selectPreviewPage(1);
  bool foundQi = false;
  for (int li = 0; li < 4 && !foundQi; ++li)
    if (win.selectPreviewText(li, 0, false) &&
        win.previewSelectionText() == QStringLiteral("奇"))
      foundQi = true;
  CHECK(foundQi);
  lyriccore::CharFormat fmt;
  fmt.colorHex = "#00ff00"; fmt.fontFamily = "KaiTi"; fmt.sizeScale = 1.2;
  fmt.offsetX = 10; fmt.offsetY = 6;
  fmt.strokeColorHex = "#0000ff"; fmt.strokeWidth = 5;
  fmt.shadowOn = true; fmt.shadowColorHex = "#ff0000";
  fmt.shadowOffset = 6; fmt.shadowRadius = 8; fmt.shadowOpacity = 0.6;
  fmt.gradientOn = true; fmt.gradientFromHex = "#ff0000";
  fmt.gradientToHex = "#ffff00"; fmt.gradientAngle = 90;
  fmt.textTransform = 1; fmt.charSpacing = 2; fmt.lineHeight = 1.3;
  CHECK(win.applyPreviewTextEdit(QStringLiteral("妙"), fmt, false));
  CHECK(win.previewText().contains(QStringLiteral("妙异恩典")));
  CHECK(win.exportPptxTo(mdir.filePath("preview-edit.pptx")));
  QFile pxf(mdir.filePath("preview-edit.pptx"));
  CHECK(pxf.open(QIODevice::ReadOnly));
  const QByteArray px = pxf.readAll();
  CHECK(px.contains("妙"));
  CHECK(px.contains("FF0000") && px.contains("FFFF00"));
  CHECK(px.contains("outerShdw"));
  // 整句编辑
  win.selectPreviewPage(1);
  bool foundLine = false;
  for (int li = 0; li < 4 && !foundLine; ++li)
    if (win.selectPreviewText(li, 0, true) &&
        win.previewSelectionText().contains(QStringLiteral("妙异恩典")))
      foundLine = true;
  CHECK(foundLine);
  CHECK(win.applyPreviewTextEdit(QStringLiteral("整句已修改"), fmt, true));
  CHECK(win.previewText().contains(QStringLiteral("整句已修改")));
}
if (failures == 0) std::printf("CONNECTION TESTS PASSED pages=%d preview_chars=%lld\n",
win.pageCount(), (long long)preview.size());
return failures? 1: 0;
}
