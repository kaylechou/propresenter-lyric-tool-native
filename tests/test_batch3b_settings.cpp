// 批3B：设置 67 字段单一来源往返 + 密钥安全存储迁移 + OCR 语言包
// 可写目录（审计 G2/G6/G11、F22/F30）。
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QLineEdit>
#include <QSettings>
#include <QSpinBox>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#include "../app/mainwindow.hpp"
#include "../app/search_client.hpp"
#include "../app/secret_store.hpp"
#include "lyriccore/import.hpp"

static int failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::printf("FAIL %d %s\n", __LINE__, #cond);                        \
      ++failures;                                                          \
    }                                                                      \
  } while (0)
static bool near(double a, double b) { return std::abs(a - b) < 1e-6; }
static QByteArray readAll(const QString& path) {
  QFile f(path);
  return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
template <typename T>
static T* child(MainWindow& w, const char* name) {
  return w.findChild<T*>(QString::fromUtf8(name));
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QTemporaryDir tmp;
  CHECK(tmp.isValid());

  // ---- 1) 67 字段预设全字段往返（16 双轨字段必须真生效）----
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/s1"));
    CHECK(win.loadSettingsNow());
    win.setFontFamily(QStringLiteral("KaiTi"));
    win.setZhBaseSize(96);
    win.setPaginateOptions(30, 3, false);
    CHECK(win.setCanvasSize(1600, 900));
    child<QCheckBox>(win, "pinyinCheck")->setChecked(true);
    child<QCheckBox>(win, "toneCheck")->setChecked(false);
    child<QCheckBox>(win, "englishCheck")->setChecked(false);
    CHECK(win.setTargetLangCode(QStringLiteral("ja")));
    child<QDoubleSpinBox>(win, "lineHeightSpin")->setValue(1.4);
    child<QCheckBox>(win, "boldCheck")->setChecked(false);
    child<QCheckBox>(win, "italicCheck")->setChecked(true);
    child<QComboBox>(win, "alignCombo")->setCurrentIndex(0);
    child<QLineEdit>(win, "textColorEdit")
        ->setText(QStringLiteral("#aabbcc"));
    child<QSpinBox>(win, "nextLineSizeSpin")->setValue(42);
    auto& a = win.advSettings();
    a.pageBy = "chars"; a.mode = "flow"; a.labelAsTag = false;
    a.fontScale = 1.2;  // fontPt 应派生 96/1.2=80
    a.paraSpacing = 12; a.charSpacing = 3;
    a.marginL = 10; a.marginT = 20; a.marginR = 30; a.marginB = 40;
    a.strokeOn = true; a.strokeWidth = 9; a.strokeColor = "#112233";
    a.shadowOn = true; a.shadowAngle = 100; a.shadowOffset = 7;
    a.shadowRadius = 8; a.shadowOpacity = 0.5; a.shadowColor = "#445566";
    a.strokeStyle = 2; a.shapeKind = "round"; a.shapeFill = "#778899";
    a.shapeFillAlpha = 0.7; a.shapeStrokeOn = false; a.shapeStrokeW = 5;
    a.shapeStrokeColor = "#99aabb"; a.shapePos = "bottom";
    a.shapeRound = 0.4; a.shapeSides = 8; a.shapeW = 500; a.shapeH = 200;
    a.revealMode = "line";
    a.textGradOn = true; a.textGradFrom = "#010203";
    a.textGradTo = "#040506"; a.textGradAngle = 123; a.textTransform = 1;
    a.titleFontKey = "songti"; a.titlePt = 132; a.titleColor = "#ddeeff";
    a.titleBold = false; a.titleItalic = true; a.titleAlign = "right";
    a.labelColors.set("主歌", lyriccore::JsonValue(std::string("#ff0000")));
    a.labelHotKeys.set("主歌", lyriccore::JsonValue(std::string("A")));
    a.pyStyle = "above"; a.targetPlatform = "mac";
    a.nxSizeMode = "pt"; a.nxRatioA = 3; a.nxRatioB = 7;
    CHECK(win.saveSettingsPreset(QStringLiteral("全字段")));
    // 预设快照本身须含派生字段
    CHECK(near(a.fontPt, 80));
    CHECK(near(a.lineSpacingPct, 140));
    CHECK(a.fontKey == "kaiti");
    CHECK(a.canvasSize == "1600x900");
    CHECK(a.useTranslate == false && a.usePinyin == true);
    CHECK(a.pyTone == "none");
    CHECK(!a.transLangs.empty() && a.transLangs.front().code == "ja");
    CHECK(a.nxSizePt && near(*a.nxSizePt, 42));

    // 打乱全部镜像与 adv，再应用预设
    win.setFontFamily(QStringLiteral("Microsoft YaHei"));
    win.setZhBaseSize(60);
    win.setPaginateOptions(24, 2, true);
    CHECK(win.setCanvasSize(1280, 720));
    child<QCheckBox>(win, "pinyinCheck")->setChecked(false);
    child<QCheckBox>(win, "toneCheck")->setChecked(true);
    child<QCheckBox>(win, "englishCheck")->setChecked(true);
    CHECK(win.setTargetLangCode(QStringLiteral("en")));
    child<QDoubleSpinBox>(win, "lineHeightSpin")->setValue(1.0);
    win.advSettings().shapeKind = "none";
    win.advSettings().pageBy = "both";
    CHECK(win.applySettingsPreset(QStringLiteral("全字段")));
    CHECK(win.fontFamily() == QStringLiteral("KaiTi"));
    CHECK(near(win.zhBaseSize(), 96));
    CHECK(win.canvasWidth() == 1600 && win.canvasHeight() == 900);
    CHECK(child<QCheckBox>(win, "pinyinCheck")->isChecked());
    CHECK(!child<QCheckBox>(win, "toneCheck")->isChecked());
    CHECK(!child<QCheckBox>(win, "englishCheck")->isChecked());
    CHECK(win.targetLangCode() == QStringLiteral("ja"));
    CHECK(child<QSpinBox>(win, "maxCharsSpin")->value() == 30);
    CHECK(child<QSpinBox>(win, "maxLinesSpin")->value() == 3);
    CHECK(!child<QCheckBox>(win, "titlePageCheck")->isChecked());
    CHECK(child<QComboBox>(win, "pageByCombo")->currentIndex() == 2);
    CHECK(near(child<QDoubleSpinBox>(win, "lineHeightSpin")->value(), 1.4));
    CHECK(!child<QCheckBox>(win, "boldCheck")->isChecked());
    CHECK(child<QCheckBox>(win, "italicCheck")->isChecked());
    CHECK(child<QComboBox>(win, "alignCombo")->currentIndex() == 0);
    CHECK(child<QSpinBox>(win, "nextLineSizeSpin")->value() == 42);
    const auto& b = win.advSettings();
    CHECK(b.shapeKind == "round" && b.shapeW && near(*b.shapeW, 500));
    CHECK(b.titleFontKey == "songti" && near(b.titlePt, 132));
    CHECK(b.pyStyle == "above" && b.targetPlatform == "mac");
    CHECK(b.nxSizeMode == "pt" && b.nxSizePt && near(*b.nxSizePt, 42));
    CHECK(near(b.fontScale, 1.2) && near(b.fontPt, 80));

    // 持久化往返：保存 -> 新窗口载入，adv 快照与 UI 镜像一致
    CHECK(win.saveSettingsNow());
    const std::string snap1 = win.advSettings().serialize(-1);
    MainWindow win2;
    win2.setSettingsDir(tmp.path() + QStringLiteral("/s1"));
    CHECK(win2.loadSettingsNow());
    CHECK(win2.advSettings().serialize(-1) == snap1);
    CHECK(win2.fontFamily() == QStringLiteral("KaiTi"));
    CHECK(near(win2.zhBaseSize(), 96));
    CHECK(win2.canvasWidth() == 1600 && win2.canvasConfigured());
    CHECK(win2.targetLangCode() == QStringLiteral("ja"));
    CHECK(child<QCheckBox>(win2, "pinyinCheck")->isChecked());
    CHECK(!child<QCheckBox>(win2, "englishCheck")->isChecked());
    CHECK(win2.settingsPresetNames().contains(QStringLiteral("全字段")));
  }

  // ---- 2) 部分预设只覆盖存在字段（审计 G6）----
  {
    const QString dir = tmp.path() + QStringLiteral("/s2");
    QDir().mkpath(dir);
    QSettings st(dir + QStringLiteral("/settings.ini"),
                 QSettings::IniFormat);
    st.setValue(QStringLiteral("tqSettingsPresets"),
                QStringLiteral(
                    "[{\"id\":\"p1\",\"name\":\"部分\",\"settings\":"
                    "{\"fontPt\":50,\"lineSpacingPct\":150,"
                    "\"usePinyin\":false,\"canvasSize\":\"1920x1080\"},"
                    "\"savedAt\":1}]"));
    st.sync();
    MainWindow win;
    win.setSettingsDir(dir);
    CHECK(win.loadSettingsNow());
    child<QCheckBox>(win, "pinyinCheck")->setChecked(true);
    const QString fontBefore = win.fontFamily();
    CHECK(win.applySettingsPreset(QStringLiteral("部分")));
    CHECK(near(win.zhBaseSize(), 50));
    CHECK(near(child<QDoubleSpinBox>(win, "lineHeightSpin")->value(), 1.5));
    CHECK(!child<QCheckBox>(win, "pinyinCheck")->isChecked());
    CHECK(win.canvasWidth() == 1920 && win.canvasHeight() == 1080);
    // 未写字段不重置
    CHECK(win.fontFamily() == fontBefore);
    CHECK(child<QSpinBox>(win, "maxCharsSpin")->value() == 24);
  }

  // ---- 3) 密钥迁移：九家翻译 + PAT 旧明文 -> 受保护，明文清除 ----
  {
    const QString dir = tmp.path() + QStringLiteral("/s3");
    QDir().mkpath(dir);
    const QString ini = dir + QStringLiteral("/settings.ini");
    const QStringList providers = {
        QStringLiteral("gemini"), QStringLiteral("zhipu"),
        QStringLiteral("qwen"), QStringLiteral("siliconflow"),
        QStringLiteral("deepseek"), QStringLiteral("kimi"),
        QStringLiteral("doubao"), QStringLiteral("openai"),
        QStringLiteral("claude")};
    {
      QSettings st(ini, QSettings::IniFormat);
      for (const QString& id : providers) {
        const QString key = id == QStringLiteral("gemini")
            ? QStringLiteral("tqQtTranslateApiKey")
            : QStringLiteral("tqQtTranslateApiKey.") + id;
        st.setValue(key, QStringLiteral("plain-secret-") + id);
      }
      st.setValue(QStringLiteral("tqQtGhPat"),
                  QStringLiteral("plain-secret-pat"));
      st.setValue(QStringLiteral("tqQtMusixmatchKey"),
                  QStringLiteral("plain-secret-musixmatch"));
      st.sync();
    }
    MainWindow win;
    win.setSettingsDir(dir);
    CHECK(win.loadSettingsNow());
    const QByteArray iniBytes = readAll(ini);
    CHECK(!iniBytes.contains("plain-secret"));
    {
      QSettings st(ini, QSettings::IniFormat);
      for (const QString& id : providers) {
        const QString key = id == QStringLiteral("gemini")
            ? QStringLiteral("tqQtTranslateApiKey")
            : QStringLiteral("tqQtTranslateApiKey.") + id;
        CHECK(secretstore::isProtected(st.value(key).toString()));
      }
      CHECK(secretstore::isProtected(
          st.value(QStringLiteral("tqQtGhPat")).toString()));
      // 批3集成：Musixmatch 旧明文随设置载入迁移，search 读取不变
      CHECK(secretstore::isProtected(
          st.value(QStringLiteral("tqQtMusixmatchKey")).toString()));
    }
    qunsetenv("LYRICTOOL_MUSIXMATCH_KEY");
    CHECK(SearchNetClient::musixmatchKeyFromEnvOrSettings(dir) ==
          QStringLiteral("plain-secret-musixmatch"));
    CHECK(!readAll(ini).contains("plain-secret-musixmatch"));
    // env 优先于 ini（不落盘）
    qputenv("LYRICTOOL_MUSIXMATCH_KEY", "env-musixmatch-key");
    CHECK(SearchNetClient::musixmatchKeyFromEnvOrSettings(dir) ==
          QStringLiteral("env-musixmatch-key"));
    qunsetenv("LYRICTOOL_MUSIXMATCH_KEY");
    // 迁移后密钥仍可用（逐家切换读回有无）
    for (const QString& id : providers) {
      CHECK(win.setAiProvider(id));
      CHECK(win.hasTranslateApiKey());
    }
    // PAT 读回 + 显式清除
    QDialog* dlg = win.createGithubSyncDialog();
    CHECK(dlg != nullptr);
    CHECK(win.hasGithubPat());
    delete dlg;
    CHECK(win.clearGithubPat());
    CHECK(!win.hasGithubPat());
    {
      QSettings st(ini, QSettings::IniFormat);
      CHECK(!st.contains(QStringLiteral("tqQtGhPat")));
    }
    // 新保存密钥同样受保护；清除翻译密钥删键
    CHECK(win.setAiProvider(QStringLiteral("deepseek")));
    CHECK(win.saveTranslateApiKey(QStringLiteral("new-secret-value")));
    CHECK(!readAll(ini).contains("new-secret-value"));
    CHECK(win.hasTranslateApiKey());
    CHECK(win.saveTranslateApiKey(QString()));
    CHECK(!win.hasTranslateApiKey());
    {
      QSettings st(ini, QSettings::IniFormat);
      CHECK(!st.contains(QStringLiteral("tqQtTranslateApiKey.deepseek")));
    }
    // saveGithubSyncSettings 写 PAT 受保护
    CHECK(win.saveGithubSyncSettings(QStringLiteral("me"),
                                     QStringLiteral("lib"),
                                     QStringLiteral("pat-new-value")));
    CHECK(!readAll(ini).contains("pat-new-value"));
    CHECK(win.hasGithubPat());
  }

  // ---- 4) OCR 语言包：可写目录下载 + 已安装真实 + 识别认该目录 ----
  {
    MainWindow win;
    const QString dir = tmp.path() + QStringLiteral("/s4");
    win.setSettingsDir(dir);
    CHECK(win.ocrTessdataDir() == dir + QStringLiteral("/ocr-tessdata"));
    CHECK(!win.ocrPackInstalled(QStringLiteral("jpn")));
    // 本地假服务端发 >1024 字节包
    QTcpServer server;
    CHECK(server.listen(QHostAddress::LocalHost, 0));
    QObject::connect(&server, &QTcpServer::newConnection, &server,
                     [&server] {
                       QTcpSocket* sock = server.nextPendingConnection();
                       QObject::connect(
                           sock, &QTcpSocket::readyRead, sock, [sock] {
                             sock->readAll();
                             const QByteArray body(2048, 'x');
                             sock->write(
                                 "HTTP/1.1 200 OK\r\nContent-Length: " +
                                 QByteArray::number(body.size()) +
                                 "\r\nConnection: close\r\n\r\n" + body);
                             sock->disconnectFromHost();
                           });
                     });
    win.setOcrPackBaseUrl(
        QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()));
    CHECK(win.downloadOcrPack(QStringLiteral("jpn")));
    CHECK(win.ocrPackInstalled(QStringLiteral("jpn")));
    CHECK(QFileInfo(dir + QStringLiteral("/ocr-tessdata/jpn.traineddata"))
              .size() == 2048);
    CHECK(!QFile::exists(
        dir + QStringLiteral("/ocr-tessdata/jpn.traineddata.part")));
    server.close();

    // core 解析：随包 exe + 随包缺包 + 可写目录齐全 -> 用可写目录
    const QString fakeApp = tmp.path() + QStringLiteral("/fakeapp");
    QDir().mkpath(fakeApp + QStringLiteral("/ocr/bin"));
    QDir().mkpath(fakeApp + QStringLiteral("/ocr/tessdata"));
    {
      QFile exe(fakeApp + QStringLiteral("/ocr/bin/tesseract"));
      CHECK(exe.open(QIODevice::WriteOnly));
      exe.write("#!/bin/sh\n");
      exe.close();
      exe.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                         QFileDevice::ExeOwner);
      QFile pack(fakeApp + QStringLiteral("/ocr/tessdata/chi_sim.traineddata"));
      CHECK(pack.open(QIODevice::WriteOnly));
      pack.write(QByteArray(100, 'a'));
    }
    const QString extra = tmp.path() + QStringLiteral("/extra-tessdata");
    QDir().mkpath(extra);
    for (const char* code : {"chi_sim", "eng", "jpn"}) {
      QFile pack(extra + QLatin1Char('/') + QString::fromUtf8(code) +
                 QStringLiteral(".traineddata"));
      CHECK(pack.open(QIODevice::WriteOnly));
      pack.write(QByteArray(100, 'b'));
    }
    const auto res = lyriccore::resolveTesseract(
        fakeApp.toUtf8().toStdString(), "", lyriccore::OcrPlatform::Posix,
        "chi_sim+jpn", extra.toUtf8().toStdString());
    CHECK(res.found && res.usable);
    CHECK(res.tessdataDir == extra.toUtf8().toStdString());
    // 可写目录缺所需语言 -> 回退随包解析并点名缺失，不假装可用
    const auto res2 = lyriccore::resolveTesseract(
        fakeApp.toUtf8().toStdString(), "", lyriccore::OcrPlatform::Posix,
        "chi_sim+kor", extra.toUtf8().toStdString());
    CHECK(!res2.usable);
    CHECK(res2.tessdataDir != extra.toUtf8().toStdString());
  }

  std::printf(failures ? "batch3b FAILED %d\n" : "batch3b OK\n", failures);
  return failures ? 1 : 0;
}
