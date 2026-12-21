// P1 回归（2026-12-21）：
// 1) 空歌词导出拦截：改成空/空白/只有段落名后 .pro/.pptx/.txt/
//    .probundle/.proTheme/打印PDF/复制分页一律报错、不写文件、
//    不覆盖原文件、不报成功；core 导出函数无有效歌词页返回空。
// 2) OCR 子进程超时/取消：假进程卡死时超时杀进程（含孙进程）、
//    取消杀进程且不降级再跑、正常假引擎照常出字。Windows 用
//    cmd.exe 假进程走同一 CreateProcess/Job 路径。
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>
#if !defined(_WIN32)
#include <csignal>
#include <unistd.h>
#endif
#include "../app/mainwindow.hpp"
#include "lyriccore/extras040.hpp"
#include "lyriccore/import.hpp"
#include "lyriccore/model.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pptx_export.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/txt_export.hpp"
using namespace lyriccore;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)

static QByteArray readFile(const QString& path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) return {};
  return f.readAll();
}
static bool writeFile(const QString& path, const QByteArray& data) {
  QFile f(path);
  return f.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
         f.write(data) == data.size();
}
static double elapsedSec(std::chrono::steady_clock::time_point t0) {
  return std::chrono::duration<double>(
             std::chrono::steady_clock::now() - t0)
      .count();
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QTemporaryDir dir;
  CHECK(dir.isValid());

  // ---------- core：有效歌词页判定 ----------
  CHECK(!hasExportableLyricPages({}));
  {
    Page title; title.isTitlePage = true; title.lines = {"歌名", "歌手"};
    CHECK(!hasExportableLyricPages({title}));
    Page blank; blank.lines = {"", "  ", "　"};
    CHECK(!hasExportableLyricPages({title, blank}));
    Page labelOnly; labelOnly.lines = {"主歌一"};
    labelOnly.sourceSections = {-2}; labelOnly.sourceLines = {-1};
    CHECK(!hasExportableLyricPages({title, labelOnly}));
    Page transOnly; transOnly.lines = {""};
    transOnly.translations = {"Amazing grace"};
    CHECK(!hasExportableLyricPages({transOnly}));
    Page lyric; lyric.lines = {"奇异恩典"};
    CHECK(hasExportableLyricPages({title, lyric}));
  }

  // ---------- core：无有效歌词页导出返回空 ----------
  {
    Song song; song.title = "歌名"; song.artist = "歌手";
    const auto titleOnly = paginate(song);  // 只有歌名页
    CHECK(!titleOnly.empty());
    CHECK(exportPro(song, titleOnly, ProOptions{}).empty());
    CHECK(exportPptx(song, titleOnly, PptxOptions{}).empty());
    CHECK(exportTxt(titleOnly).empty());
    CHECK(exportPro(song, {}, ProOptions{}).empty());
    CHECK(exportPptx(song, {}, PptxOptions{}).empty());
    CHECK(exportTxt({}).empty());
    CHECK(buildProBundle("歌名", {}, "", {}, "", {}).empty());
    // 有效歌词照常导出（不越做越差）
    Song ok = parsePlainText("主歌一\n奇异恩典何等甘甜\n我罪已得赦免");
    ok.title = "奇异恩典";
    const auto pages = paginate(ok);
    CHECK(hasExportableLyricPages(pages));
    CHECK(!exportPro(ok, pages, ProOptions{}).empty());
    CHECK(!exportPptx(ok, pages, PptxOptions{}).empty());
    CHECK(!exportTxt(pages).empty());
    CHECK(!buildProBundle(ok.title, exportPro(ok, pages, ProOptions{}),
                          "", {}, "", {})
               .empty());
  }

  // ---------- OCR 子进程：超时/取消/正常/启动失败 ----------
  {
    // 启动失败快速返回，不挂起
    const auto t0 = std::chrono::steady_clock::now();
    const auto missing = runCliProcess(
        "/nonexistent/ocr-engine-xyz", {}, 5000);
    CHECK(!missing.started);
    CHECK(elapsedSec(t0) < 3.0);
  }
#if defined(_WIN32)
  const std::string echoExe = "cmd.exe";
  const std::vector<std::string> echoArgs = {"/C", "echo hello-ocr"};
  const std::string sleepExe = "cmd.exe";
  const std::vector<std::string> sleepArgs = {
      "/C", "ping -n 6 127.0.0.1 >nul"};
#else
  const QString echoScript = dir.path() + "/fake-echo.sh";
  const QString sleepScript = dir.path() + "/fake-sleep.sh";
  const QString grandchildPidFile = dir.path() + "/grandchild.pid";
  CHECK(writeFile(echoScript, "#!/bin/sh\necho hello-ocr\n"));
  CHECK(writeFile(sleepScript,
                  ("#!/bin/sh\nsleep 5 &\necho $! > " +
                   grandchildPidFile + "\nwait\n")
                      .toUtf8()));
  QFile::setPermissions(echoScript, QFile::permissions(echoScript) |
                                        QFile::ExeOwner);
  QFile::setPermissions(sleepScript, QFile::permissions(sleepScript) |
                                         QFile::ExeOwner);
  const std::string echoExe = echoScript.toStdString();
  const std::vector<std::string> echoArgs;
  const std::string sleepExe = sleepScript.toStdString();
  const std::vector<std::string> sleepArgs;
#endif
  {
    const auto ok = runCliProcess(echoExe, echoArgs, 10000);
    CHECK(ok.started && !ok.timedOut && !ok.cancelled);
    CHECK(ok.exitCode == 0);
    CHECK(ok.output.find("hello-ocr") != std::string::npos);
  }
  {
    // 卡死假进程：300ms 超时杀掉，远小于其 5 秒睡眠
    const auto t0 = std::chrono::steady_clock::now();
    const auto timed = runCliProcess(sleepExe, sleepArgs, 300);
    CHECK(timed.started && timed.timedOut && !timed.cancelled);
    CHECK(elapsedSec(t0) < 3.0);
#if !defined(_WIN32)
    // 孙进程（sleep）随进程组一并被杀，不留孤儿
    const int gpid = QString::fromUtf8(readFile(grandchildPidFile))
                         .trimmed()
                         .toInt();
    CHECK(gpid > 0);
    bool grandchildDead = false;
    for (int i = 0; i < 50 && gpid > 0; ++i) {
      if (kill(gpid, 0) != 0) { grandchildDead = true; break; }
      usleep(100000);
    }
    CHECK(grandchildDead);
#endif
  }
  {
    // 取消：200ms 后取消检查命中，杀进程返回 cancelled
    const auto t0 = std::chrono::steady_clock::now();
    const auto cancelled = runCliProcess(
        sleepExe, sleepArgs, 60000, [t0] { return elapsedSec(t0) > 0.2; });
    CHECK(cancelled.started && cancelled.cancelled && !cancelled.timedOut);
    CHECK(elapsedSec(t0) < 3.0);
  }
#if !defined(_WIN32)
  {
    // 引擎级：假 tesseract 卡死 -> 超时报错（errorCode=timeout）
    const QString img = dir.path() + "/page.png";
    CHECK(writeFile(img, "png-bytes"));
    TesseractCliOcrEngine engine(sleepExe, "eng", "");
    engine.setTimeoutMs(300);
    const auto t0 = std::chrono::steady_clock::now();
    const OcrResult r = engine.recognize(img.toStdString());
    CHECK(!r.ok);
    CHECK(r.errorCode == "timeout");
    CHECK(r.error.find("超时") != std::string::npos);
    CHECK(elapsedSec(t0) < 3.0);
    // 假 tesseract 正常出字
    TesseractCliOcrEngine echoEngine(echoExe, "eng", "");
    echoEngine.setTimeoutMs(10000);
    const OcrResult okR = echoEngine.recognize(img.toStdString());
    CHECK(okR.ok);
    CHECK(okR.text.find("hello-ocr") != std::string::npos);
    // 取消不降级：首选 Paddle 被取消后兜底 tesseract 不得再跑
    PaddleResolution pres;
    pres.found = pres.usable = true;
    pres.exePath = sleepExe;
    auto paddle = std::make_unique<PaddleCliOcrEngine>(pres, "eng");
    paddle->setTimeoutMs(60000);
    const auto cancelAt = std::chrono::steady_clock::now();
    paddle->setCancelCheck(
        [cancelAt] { return elapsedSec(cancelAt) > 0.2; });
    auto fallback = std::make_unique<TesseractCliOcrEngine>(echoExe, "eng", "");
    FallbackOcrEngine fb(std::move(paddle), std::move(fallback));
    const auto t1 = std::chrono::steady_clock::now();
    const OcrResult cr = fb.recognize(img.toStdString());
    CHECK(!cr.ok);
    CHECK(cr.errorCode == "cancelled");
    CHECK(elapsedSec(t1) < 3.0);
  }
#endif

  // ---------- app：改成空歌词后各导出入口拦截 ----------
  MainWindow win;
  win.setSettingsDir(dir.path());
  CHECK(win.loadSettingsNow());
  win.setCanvasSize(1280, 720);
  const QString validLyrics = QStringLiteral(
      "主歌一\n奇异恩典何等甘甜\n我罪已得赦免\n\n副歌\n赞美主名");
  auto restoreValid = [&]() {
    win.setTitleArtist(QStringLiteral("奇异恩典"), QStringLiteral("歌手"));
    win.setInputText(validLyrics);
    CHECK(win.runPipeline());
  };
  restoreValid();
  const QString proPath = dir.path() + "/song.pro";
  const QString pptxPath = dir.path() + "/song.pptx";
  const QString txtPath = dir.path() + "/song.txt";
  const QString bundlePath = dir.path() + "/song.probundle";
  const QString pdfPath = dir.path() + "/song.pdf";
  CHECK(win.exportProTo(proPath));
  CHECK(win.exportPptxTo(pptxPath));
  CHECK(win.exportTxtTo(txtPath));
  CHECK(win.exportProBundleTo(bundlePath));
  const QByteArray proBytes = readFile(proPath);
  const QByteArray pptxBytes = readFile(pptxPath);
  const QByteArray txtBytes = readFile(txtPath);
  const QByteArray bundleBytes = readFile(bundlePath);
  CHECK(!proBytes.isEmpty() && !pptxBytes.isEmpty() &&
        !txtBytes.isEmpty() && !bundleBytes.isEmpty());
  CHECK(writeFile(pdfPath, "SENTINEL-PDF"));
  QDir themeDir(dir.path() + "/themes");
  CHECK(themeDir.mkpath(QStringLiteral(".")));
  CHECK(writeFile(themeDir.filePath("keep.proTheme"), "SENTINEL-THEME"));

  auto expectBlocked = [&](const QString& emptyText, auto&& doExport,
                           const QString& path,
                           const QByteArray& before) {
    restoreValid();
    win.setInputText(emptyText);
    CHECK(!doExport());
    CHECK(readFile(path) == before);          // 原文件不被覆盖
    CHECK(!QFile::exists(path + ".part"));    // 不留 .part
    CHECK(!win.statusText().contains(QStringLiteral("已导出")));
    CHECK(win.statusText().contains(QStringLiteral("歌词")));
  };
  expectBlocked(QString(), [&] { return win.exportProTo(proPath); },
                proPath, proBytes);
  expectBlocked(QStringLiteral("  \n\n　"),
                [&] { return win.exportPptxTo(pptxPath); }, pptxPath,
                pptxBytes);
  expectBlocked(QString(), [&] { return win.exportTxtTo(txtPath); },
                txtPath, txtBytes);
  expectBlocked(QStringLiteral("主歌一\n副歌\n"),
                [&] { return win.exportProTo(proPath); }, proPath,
                proBytes);
  expectBlocked(QString(),
                [&] { return win.exportProBundleTo(bundlePath); },
                bundlePath, bundleBytes);
  expectBlocked(QString(),
                [&] { return win.printLyricsToPdf(pdfPath); }, pdfPath,
                QByteArray("SENTINEL-PDF"));
  // .proTheme：不新增文件、已有文件不动
  {
    restoreValid();
    const QStringList before = themeDir.entryList(QDir::Files);
    win.setInputText(QStringLiteral("主歌一\n副歌\n"));
    CHECK(!win.exportProThemeTo(themeDir.path()));
    CHECK(themeDir.entryList(QDir::Files) == before);
    CHECK(readFile(themeDir.filePath("keep.proTheme")) ==
          QByteArray("SENTINEL-THEME"));
  }
  // 复制分页：空歌词不覆盖剪贴板
  {
    restoreValid();
    QGuiApplication::clipboard()->setText(QStringLiteral("SENTINEL-CLIP"));
    win.setInputText(QString());
    CHECK(!win.copyPagedText());
    CHECK(QGuiApplication::clipboard()->text() ==
          QStringLiteral("SENTINEL-CLIP"));
  }
  // 恢复有效歌词后仍可正常导出
  restoreValid();
  CHECK(win.exportProTo(proPath));
  CHECK(win.exportTxtTo(txtPath));

  std::printf("p1 empty/ocr tests: %d failures\n", failures);
  return failures == 0 ? 0 : 1;
}
