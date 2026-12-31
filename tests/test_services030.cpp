// 0.3.0 服务批离线测试：假服务端（QTcpServer，无外网）验搜索正文
// 抓取/多来源共识、AI 多提供方、GitHub 同步、更新下载校验、反馈
// 列表、OCR 补包、草稿/打印/双击打开。真实接口只冒烟不声称生产可用。
#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
#include <QPushButton>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QElapsedTimer>
#include <QSettings>
#include <QTimer>
#include <QTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>
#include <functional>
#include <map>
#include "../app/mainwindow.hpp"
#include "../app/search_client.hpp"
#include "../app/translate_client.hpp"
#include "lyriccore/import.hpp"
#include "lyriccore/services.hpp"

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { \
  std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)

namespace {
// 假服务端：handler(method,path,body)->(status,body)，记录请求。
struct FakeServer {
  QTcpServer server;
  std::function<QPair<int, QByteArray>(const QString&, const QString&,
                                       const QByteArray&)>
      handler;
  QStringList requests;
  bool listen() {
    QObject::connect(&server, &QTcpServer::newConnection, [this] {
      while (QTcpSocket* sock = server.nextPendingConnection()) {
        auto* buf = new QByteArray;
        QObject::connect(sock, &QTcpSocket::readyRead, [this, sock, buf] {
          *buf += sock->readAll();
          const int headEnd = buf->indexOf("\r\n\r\n");
          if (headEnd < 0) return;
          const QString head = QString::fromLatin1(buf->left(headEnd));
          int contentLength = 0;
          for (const QString& line : head.split(QStringLiteral("\r\n")))
            if (line.startsWith(QStringLiteral("Content-Length:"),
                                Qt::CaseInsensitive))
              contentLength = line.mid(15).trimmed().toInt();
          if (buf->size() < headEnd + 4 + contentLength) return;
          const QStringList parts = head.split(QLatin1Char(' '));
          const QString method = parts.value(0);
          const QString path = parts.value(1);
          const QByteArray body = buf->mid(headEnd + 4, contentLength);
          requests << method + QLatin1Char(' ') + path;
          QPair<int, QByteArray> resp{404, "not found"};
          if (handler) resp = handler(method, path, body);
          const QByteArray out =
              "HTTP/1.1 " + QByteArray::number(resp.first) +
              " X\r\nContent-Type: application/json; charset=utf-8\r\n"
              "Content-Length: " +
              QByteArray::number(resp.second.size()) +
              "\r\nConnection: close\r\n\r\n" + resp.second;
          sock->write(out);
          sock->disconnectFromHost();
          delete buf;
        });
      }
    });
    return server.listen(QHostAddress::LocalHost, 0);
  }
  QString base() const {
    return QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
  }
  int hitsContaining(const QString& s) const {
    int n = 0;
    for (const QString& r : requests) if (r.contains(s)) ++n;
    return n;
  }
};
// 慢滴/停滞假服务端（P0-D）：按路径配置分块间隔或发一半停滞，
// 验无活动超时续期/停滞断开/取消。无外网。
struct DripServer {
  struct Route {
    int status = 200;
    QByteArray body;
    int chunk = 0;       // >0 时每 intervalMs 发 chunk 字节
    int intervalMs = 0;
    bool stall = false;  // 只发头部+少量字节后停滞
  };
  QTcpServer server;
  std::map<QString, Route> routes;
  bool listen() {
    QObject::connect(&server, &QTcpServer::newConnection, [this] {
      while (QTcpSocket* sock = server.nextPendingConnection()) {
        auto* buf = new QByteArray;
        QObject::connect(sock, &QTcpSocket::readyRead, [this, sock, buf] {
          *buf += sock->readAll();
          if (!buf->contains("\r\n\r\n")) return;
          const QString head = QString::fromLatin1(*buf);
          const QString path = QUrl(head.split(QLatin1Char(' ')).value(1)).path();
          delete buf;
          Route route{404, "not found", 0, 0, false};
          auto it = routes.find(path);
          if (it != routes.end()) route = it->second;
          sock->write("HTTP/1.1 " + QByteArray::number(route.status) +
                      " X\r\nContent-Length: " +
                      QByteArray::number(route.body.size()) +
                      "\r\nConnection: close\r\n\r\n");
          if (route.stall) {
            sock->write(route.body.left(10));
            sock->flush();
            return;  // 停滞：等客户端无活动超时断开
          }
          if (route.chunk > 0 && route.intervalMs > 0) {
            auto pos = std::make_shared<int>(0);
            auto* timer = new QTimer(sock);
            QObject::connect(timer, &QTimer::timeout, sock,
                             [sock, timer, route, pos] {
                               const int n = qMin(route.chunk,
                                                  (int)route.body.size() - *pos);
                               if (n > 0) sock->write(route.body.mid(*pos, n));
                               *pos += qMax(0, n);
                               if (*pos >= route.body.size()) {
                                 timer->stop();
                                 sock->disconnectFromHost();
                               }
                             });
            timer->start(route.intervalMs);
            return;
          }
          sock->write(route.body);
          sock->disconnectFromHost();
        });
      }
    });
    return server.listen(QHostAddress::LocalHost, 0);
  }
  QString base() const {
    return QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
  }
};
const char* kLyrics =
    "如鹿切慕溪水\n我的心切慕祢\n唯有祢是我心所爱\n我渴慕来敬拜祢\n"
    "祢是我的力量盾牌\n我灵单单降服于祢";
}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  using namespace lyriccore;

  // ---- core 纯函数 ----
  {
    const std::string html =
        "<html><head><style>x</style><script>bad</script></head><body>"
        "<nav>菜单</nav><div class=\"lyrics\"><p>第一行歌词</p>"
        "<p>第二行歌词<br>第三行歌词</p><p>第四行歌词</p></div>"
        "<footer>copyright</footer></body></html>";
    const std::string text = extractLyricsFromHtml(html);
    CHECK(text.find("第一行歌词") != std::string::npos);
    CHECK(text.find("bad") == std::string::npos);
    CHECK(text.find("菜单") == std::string::npos);
    CHECK(extractLyricsFromHtml("<p>只有一行</p>").empty());
    CHECK(restrictedCandidateKind("https://music.apple.com/x") ==
          "applemusic");
    auto lr = parseLrclibCandidates(
        "[{\"id\":1,\"trackName\":\"如鹿\",\"artistName\":\"赞美之泉\","
        "\"plainLyrics\":\"行一\\n行二\\n行三\\n行四\"},"
        "{\"id\":1,\"plainLyrics\":\"重复\"},{\"id\":2,\"plainLyrics\":\"\"}]",
        "LRCLIB 歌词库");
    CHECK(lr.size() == 1 && !lr[0].needsFetch);
    auto mx = parseMusixmatchCandidates(
        "{\"message\":{\"body\":{\"lyrics\":{\"lyrics_body\":"
        "\"行一\\n行二\\n******* This Lyrics is NOT for Commercial use\"}}}}",
        "如鹿", "赞美之泉");
    CHECK(mx.size() == 1 &&
          mx[0].text.find("Commercial") == std::string::npos);
    auto central = parseCentralCandidates(
        "{\"ok\":true,\"results\":[{\"id\":7,\"title\":\"如鹿\",\"artist\":\"赞美之泉\",\"album\":\"专辑\",\"updatedAt\":\"2026-12-01\",\"lyrics\":\"行一\"}]}",
        "中央共享歌库");
    CHECK(central.size() == 1 && central[0].source == "中央共享歌库");
    const std::string hex(64, 'a');
    CHECK(parseSha256File(hex + "  app.zip\n", "app.zip") == hex);
    CHECK(isSha256Hex(hex) && !isSha256Hex("xyz"));
    CHECK(base64Decode(base64Encode("歌词 abc")) == "歌词 abc");
    CHECK(lyricHash(" 行一 \r\n\r\n行二 ") == lyricHash("行一\n\n行二"));
    CHECK(lyricHash("").empty());
    Library lib;
    LibSong song; song.id = "s1"; song.title = "如鹿"; song.lyrics = kLyrics;
    lib.songs.push_back(song);
    auto idx = buildLibraryIndex(lib, 123, "desktop");
    auto entries = parseLibraryIndex(stringifyJson(idx, 0));
    CHECK(entries.size() == 1 && entries[0].lyrHash == lyricHash(kLyrics));
    auto round = parseSongSyncFile(serializeSongSyncFile(song, {"敬拜"}));
    CHECK(round && round->title == "如鹿" &&
          round->categories.size() == 1);
    auto put = buildGithubPutFilePayload("m", "内容", "sha1");
    CHECK(put.find("content") &&
          base64Decode(put.find("content")->stringValue) == "内容");
    auto issues = parseFeedbackIssues(
        "[{\"number\":3,\"title\":\"[bug] x\",\"state\":\"open\","
        "\"html_url\":\"https://example.invalid/3\"},"
        "{\"number\":4,\"title\":\"pr\",\"state\":\"open\","
        "\"pull_request\":{}}]");
    CHECK(issues.size() == 2 && issues[1].isPullRequest);
    CHECK(ocrLanguagePacks().size() == 29);
    CHECK(ocrPackDownloadUrl("chi_tra").find("chi_tra.traineddata") !=
          std::string::npos);
    CHECK(ocrPackDownloadUrl("nope").empty());
    PdfTextResult scanned; scanned.ok = false; scanned.error = "没有文本层";
    CHECK(pdfShouldFallbackToOcr(scanned));
    PdfTextResult enc; enc.ok = false; enc.error = "PDF 已加密";
    CHECK(!pdfShouldFallbackToOcr(enc));
    // 附件选择不选 .sha256，sha256Url 配对
    auto rel = parseUpdateReleaseJson(
        "{\"tag_name\":\"v9.9.9\",\"html_url\":\"https://x/r\",\"assets\":["
        "{\"name\":\"ProPagesTool-9.9.9-windows-x64.zip.sha256\","
        "\"browser_download_url\":\"https://x/a.zip.sha256\"},"
        "{\"name\":\"ProPagesTool-9.9.9-windows-x64.zip\","
        "\"browser_download_url\":\"https://x/a.zip\"}]}",
        "0.3.0", "windows");
    CHECK(rel.updateAvailable && rel.downloadName.find(".zip") !=
                                     std::string::npos &&
          rel.downloadName.find(".sha256") == std::string::npos);
    CHECK(rel.sha256Url == "https://x/a.zip.sha256");
  }

  FakeServer fake;
  CHECK(fake.listen());
  const QString base = fake.base();
  // GitHub Contents 内存仓
  std::map<QString, QString> ghFiles;  // path -> content(utf8)
  QByteArray assetBody = "fake-update-package-bytes";
  const QString assetSha = QString::fromLatin1(
      QCryptographicHash::hash(assetBody, QCryptographicHash::Sha256)
          .toHex());
  fake.handler = [&](const QString& method, const QString& path,
                     const QByteArray& body) -> QPair<int, QByteArray> {
    const QString p = QUrl(path).path();
    if (p == QStringLiteral("/lyric-page"))
      return {200, QByteArray("<html><body><div>") +
                       QString::fromUtf8(kLyrics)
                           .replace(QLatin1Char('\n'),
                                    QStringLiteral("<br>"))
                           .toUtf8() +
                       "</div></body></html>"};
    if (p == QStringLiteral("/denied")) return {401, "denied"};
    if (p == QStringLiteral("/fetch"))
      return {200, QByteArray("{\"ok\":true,\"text\":\"") +
                       QString::fromUtf8(kLyrics)
                           .replace(QLatin1Char('\n'),
                                    QStringLiteral("\\n"))
                           .toUtf8() +
                       "\"}"};
    if (p == QStringLiteral("/api/search"))
      return {200, QByteArray("[{\"id\":9,\"trackName\":\"如鹿\","
                              "\"plainLyrics\":\"") +
                       QString::fromUtf8(kLyrics)
                           .replace(QLatin1Char('\n'),
                                    QStringLiteral("\\n"))
                           .toUtf8() +
                       "\"}]"};
    if (p == QStringLiteral("/submit") && method == "POST") {
      static int submits = 0;
      if (++submits > 1)
        return {409, "{\"ok\":false,\"error\":\"already exists\"}"};
      return {200, "{\"ok\":true,\"id\":42}"};
    }
    if (p == QStringLiteral("/song"))
      return {200, QByteArray("{\"ok\":true,\"song\":{\"title\":\"如鹿\",\"lyrics\":\"") +
                       QString::fromUtf8(kLyrics)
                           .replace(QLatin1Char('\n'),
                                    QStringLiteral("\\n"))
                           .toUtf8() +
                       "\"}}"};
    if (p == QStringLiteral("/search"))
      return {200, QByteArray("{\"ok\":true,\"results\":[{\"id\":7,\"title\":\"如鹿\","
                              "\"artist\":\"赞美之泉\",\"album\":\"专辑\",\"updatedAt\":\"2026-12-01\",\"lyrics\":\"") +
                       QString::fromUtf8(kLyrics)
                           .replace(QLatin1Char('\n'),
                                    QStringLiteral("\\n"))
                           .toUtf8() +
                       "\"}]}"};
    if (p.contains(QStringLiteral("matcher.lyrics.get")))
      return {200, "{\"message\":{\"body\":{\"lyrics\":{\"lyrics_body\":"
                   "\"mx行一\\nmx行二\\nmx行三\\nmx行四\"}}}}"};
    if (p == QStringLiteral("/user/repos") && method == "POST")
      return {201, "{\"full_name\":\"me/lib\"}"};
    if (p.startsWith(QStringLiteral("/repos/me/lib/contents/"))) {
      const QString file = p.mid(QStringLiteral("/repos/me/lib/contents/")
                                     .size());
      if (method == "GET") {
        auto it = ghFiles.find(file);
        if (it == ghFiles.end()) return {404, "{\"message\":\"Not Found\"}"};
        const QString content =
            QString::fromUtf8(it->second.toUtf8().toBase64());
        return {200, QStringLiteral("{\"sha\":\"sha-%1\",\"content\":\"%2\"}")
                         .arg(file, content)
                         .toUtf8()};
      }
      if (method == "PUT") {
        auto doc = QJsonDocument::fromJson(body);
        const QString content = QString::fromUtf8(QByteArray::fromBase64(
            doc.object().value(QStringLiteral("content"))
                .toString()
                .toUtf8()));
        ghFiles[file] = content;
        return {201, "{\"content\":{\"sha\":\"new\"}}"};
      }
    }
    // 检查更新含预览版 beta：查 releases 列表，beta 版最高被选中
    if (p == QStringLiteral("/repos/kaylechou/propresenter-lyric-tool-"
                            "native/releases"))
      return {200, QStringLiteral(
                       "[{\"tag_name\":\"v9.9.8\",\"assets\":[]},"
                       "{\"tag_name\":\"v9.9.9-beta.1\","
                       "\"prerelease\":true,\"html_url\":\"%1/r\","
                       "\"assets\":[{\"name\":\"pkg.zip\","
                       "\"browser_download_url\":\"%1/pkg.zip\"},"
                       "{\"name\":\"pkg.zip.sha256\","
                       "\"browser_download_url\":\"%1/pkg.zip.sha256\"}]}]")
                       .arg(base)
                       .toUtf8()};
    if (p == QStringLiteral("/pkg.zip")) return {200, assetBody};
    if (p == QStringLiteral("/pkg.zip.sha256"))
      return {200, (assetSha + QStringLiteral("  pkg.zip\n")).toUtf8()};
    if (p == QStringLiteral("/bad.zip")) return {200, assetBody};
    if (p == QStringLiteral("/bad.zip.sha256"))
      return {200, QByteArray(64, '0') + "  bad.zip\n"};
    // P0-D：GitHub 404/403 限流、校验也取不到，镜像自带包+校验
    if (p == QStringLiteral("/gone.zip") ||
        p == QStringLiteral("/gone.zip.sha256"))
      return {404, "gone"};
    if (p == QStringLiteral("/download/gone.zip")) return {200, assetBody};
    if (p == QStringLiteral("/download/gone.zip.sha256"))
      return {200, (assetSha + QStringLiteral("  gone.zip\n")).toUtf8()};
    if (p == QStringLiteral("/limited.zip") ||
        p == QStringLiteral("/limited.zip.sha256"))
      return {403, "rate limited"};
    if (p == QStringLiteral("/download/limited.zip"))
      return {200, assetBody};
    if (p == QStringLiteral("/download/limited.zip.sha256"))
      return {200, (assetSha + QStringLiteral("  limited.zip\n")).toUtf8()};
    if (p == QStringLiteral("/nosha.zip")) return {200, assetBody};
    if (p == QStringLiteral("/nosha.zip.sha256")) return {404, "no sha"};
    if (p.endsWith(QStringLiteral("/issues")))
      return {200, "[{\"number\":7,\"title\":\"[bug] 测试\",\"state\":"
                   "\"open\",\"html_url\":\"https://example.invalid/7\"}]"};
    if (p.endsWith(QStringLiteral(".traineddata")))
      return {200, QByteArray(4096, 'x')};
    return {404, "not found"};
  };

  QTemporaryDir tmp;
  CHECK(tmp.isValid());

  // ---- 搜索正文抓取 + 多来源 + 共识链路 ----
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w1"));
    win.setSearchNetConfig(base, base, base, QStringLiteral("mxkey"), base);
    win.setExtraSourcesEnabled(true);
    SearchCandidate cand;
    cand.title = "如鹿"; cand.source = "网页搜索 · Bing";
    cand.url = (base + QStringLiteral("/lyric-page")).toStdString();
    cand.needsFetch = true;
    SearchOutcome outcome;
    outcome.state = SearchState::Completed;
    outcome.candidates = {cand};
    win.applySearchOutcome(outcome);
    CHECK(win.applySearchCandidate(0));  // 点开抓正文填入
    auto* input = win.findChild<QPlainTextEdit*>(
        QStringLiteral("lyricInput"));
    CHECK(input && input->toPlainText().contains(QStringLiteral("如鹿切慕")));
    CHECK(!win.searchRecommendText().isEmpty());  // 共识重算
    // 401 不回退备用线路
    const int fetchHits = fake.hitsContaining(QStringLiteral("/fetch"));
    SearchCandidate denied = cand;
    denied.url = (base + QStringLiteral("/denied")).toStdString();
    denied.text.clear(); denied.needsFetch = true;
    outcome.candidates = {denied};
    win.applySearchOutcome(outcome);
    CHECK(!win.applySearchCandidate(0));
    CHECK(fake.hitsContaining(QStringLiteral("/fetch")) == fetchHits);
    CHECK(win.searchBodyError().contains(QStringLiteral("401")));
    // 多来源入共识：runSearch 假引擎 + LRCLIB/中央/Musixmatch
    win.setSearchConfig(SearchNetClient::defaultSearchConfig(QString()));
    win.setSearchTransport(
        [](const SearchTransportRequest&) {
          SearchTransportResponse r;
          r.statusCode = 200;
          return r;
        });
    CHECK(win.runSearch(QStringLiteral("如鹿"), QStringLiteral("赞美之泉")));
    CHECK(win.searchCandidateCount() >= 2);
    CHECK(!win.searchRecommendText().isEmpty());
  }

  // ---- AI 多提供方 ----
  {
    CHECK(TranslateClient::aiProviders().size() == 9);
    TranslateClient::Config cfg;
    cfg.apiKey = QStringLiteral("sk-test");
    cfg.model = QStringLiteral("claude-haiku-4-5");
    cfg.authStyle = QStringLiteral("anthropic");
    auto built = TranslateClient::defaultBuildRequest(
        QUrl(QStringLiteral("https://api.anthropic.com/v1/messages")),
        QStringLiteral("歌词"), QStringLiteral("en"), cfg);
    CHECK(built.request.rawHeader("x-api-key") == "sk-test");
    CHECK(built.body.contains("\"system\""));
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w2"));
    CHECK(win.setAiProvider(QStringLiteral("deepseek")));
    CHECK(win.aiEndpoint().contains(QStringLiteral("deepseek.com")));
    CHECK(win.setAiModel(QStringLiteral("deepseek-chat")));
    win.setAiEndpointOverride(base + QStringLiteral("/v1"));
    CHECK(win.aiEndpoint().startsWith(base));
    CHECK(win.saveTranslateApiKey(QStringLiteral("key-deepseek")));
    CHECK(win.setAiProvider(QStringLiteral("kimi")));
    CHECK(!win.hasTranslateApiKey());  // 按提供方分键
    CHECK(win.setAiProvider(QStringLiteral("deepseek")));
    CHECK(win.hasTranslateApiKey());
    CHECK(!win.setAiProvider(QStringLiteral("nope")));
  }

  // ---- GitHub 同步：建仓/推送/拉取/冲突/删除不同步 ----
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w3"));
    win.setGithubSyncConfig(QStringLiteral("me"), QStringLiteral("lib"),
                            QStringLiteral("pat-test"), base);
    CHECK(win.githubCreateRepo());
    win.setTitleArtist(QStringLiteral("如鹿切慕溪水"),
                       QStringLiteral("赞美之泉"));
    win.setInputText(QString::fromUtf8(kLyrics));
    CHECK(win.saveCurrentToLibrary());
    CHECK(win.githubSyncPush());
    CHECK(ghFiles.count(QStringLiteral("library-index.json")) == 1);
    MainWindow win2;
    win2.setSettingsDir(tmp.path() + QStringLiteral("/w4"));
    win2.setGithubSyncConfig(QStringLiteral("me"), QStringLiteral("lib"),
                             QStringLiteral("pat-test"), base);
    CHECK(win2.githubSyncPull());
    CHECK(win2.librarySongCount() == 1);
    // 冲突：远端同 id 改歌词，本地再拉 -> 保留双方
    for (auto& kv : ghFiles)
      if (kv.first.startsWith(QStringLiteral("songs/")))
        kv.second.replace(QStringLiteral("如鹿切慕溪水"),
                          QStringLiteral("远端改过的第一行"));
    // 本地歌词也改（与远端不同）后拉取
    win2.setTitleArtist(QStringLiteral("如鹿切慕溪水"), QStringLiteral("赞美之泉"));
    win2.setInputText(QStringLiteral("本地改过的歌词\n第二行\n第三行\n第四行"));
    CHECK(win2.saveCurrentToLibrary());
    CHECK(win2.githubSyncPull());
    CHECK(win2.librarySongCount() >= 2);  // 冲突副本保留
    auto* dlg = win.createGithubSyncDialog();
    CHECK(dlg != nullptr);
    delete dlg;
    auto* central = win.createCentralLibraryDialogFixed();
    CHECK(central != nullptr);
    delete central;
    // 1.1.1 中央库上传/同步状态（假服务器，env 注入地址）
    qputenv("LYRICTOOL_CENTRAL_BASE", base.toUtf8());
    {
      MainWindow cwin;
      cwin.setSettingsDir(tmp.path() + QStringLiteral("/central"));
      cwin.setTitleArtist(QStringLiteral("如鹿切慕溪水"),
                          QStringLiteral("赞美之泉"));
      cwin.setInputText(QString::fromUtf8(kLyrics));
      auto* cdlg = cwin.createCentralLibraryDialogFixed();
      CHECK(cdlg != nullptr);
      auto* uploadBtn = cdlg->findChild<QPushButton*>(
          QStringLiteral("centralUploadBtn"));
      auto* consent = cdlg->findChild<QCheckBox*>(
          QStringLiteral("centralConsentCheck"));
      auto* syncLabel = cdlg->findChild<QLabel*>(
          QStringLiteral("centralSyncStatus"));
      auto* searchBtn2 = cdlg->findChild<QPushButton*>(
          QStringLiteral("centralSearchBtn"));
      auto* results = cdlg->findChild<QListWidget*>(
          QStringLiteral("centralResults"));
      CHECK(uploadBtn && consent && syncLabel && searchBtn2 && results);
      CHECK(cdlg->findChild<QLabel*>(
                QStringLiteral("centralUnsupportedNote")) != nullptr);
      if (searchBtn2) searchBtn2->click();
      CHECK(results && results->count() == 1);
      if (results && results->count() == 1)
        CHECK(results->item(0)->text().contains(
            QStringLiteral("2026-12-01")));
      // 未同意不上传
      if (uploadBtn) uploadBtn->click();
      CHECK(syncLabel &&
            syncLabel->text().contains(QStringLiteral("同意")));
      if (consent) consent->setChecked(true);
      if (uploadBtn) uploadBtn->click();
      CHECK(syncLabel &&
            syncLabel->text().contains(QStringLiteral("已同步")));
      // 再次上传：服务端 409 duplicate -> 已同步，不报错
      if (uploadBtn) uploadBtn->click();
      CHECK(syncLabel &&
            syncLabel->text().contains(QStringLiteral("已同步")));
      // P0-D：同意撤回双向落盘（取消勾选立即写 false，重开不回弹）
      if (consent) consent->setChecked(false);
      {
        QSettings st(tmp.path() + QStringLiteral("/central/settings.ini"),
                     QSettings::IniFormat);
        CHECK(st.contains(QStringLiteral("tqQtCentralConsent")) &&
              !st.value(QStringLiteral("tqQtCentralConsent")).toBool());
      }
      auto* cdlg2 = cwin.createCentralLibraryDialogFixed();
      auto* consent2 = cdlg2->findChild<QCheckBox*>(
          QStringLiteral("centralConsentCheck"));
      CHECK(consent2 && !consent2->isChecked());
      if (consent2) consent2->setChecked(true);
      {
        QSettings st(tmp.path() + QStringLiteral("/central/settings.ini"),
                     QSettings::IniFormat);
        CHECK(st.value(QStringLiteral("tqQtCentralConsent")).toBool());
      }
      delete cdlg2;
      delete cdlg;
    }
    qunsetenv("LYRICTOOL_CENTRAL_BASE");
  }

  // ---- 更新自动下载 + 校验 ----
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w5"));
    win.setEnzonicMirrorConfig(QStringLiteral("off"));  // 离线隔离默认镜像
    win.setUpdateApiBases(base, QString());
    win.checkForUpdates();
    // 异步检查：等事件循环
    for (int i = 0; i < 100 && win.updateCheckInFlight(); ++i)
      QTest::qWait(50);
    CHECK(win.updateAvailableKnown());
    CHECK(win.downloadUpdateTo(tmp.path()));
    CHECK(QFile::exists(tmp.path() + QStringLiteral("/pkg.zip")));
    const QString badDest = tmp.path() + QStringLiteral("/bad.zip");
    CHECK(!win.downloadUpdateFile(base + QStringLiteral("/bad.zip"),
                                  base + QStringLiteral("/bad.zip.sha256"),
                                  badDest));
    CHECK(!QFile::exists(badDest));  // 校验不过不落盘
    // P0-D：GitHub 404（含校验 404）换镜像，镜像自带 .sha256 校验
    win.setEnzonicMirrorConfig(base);
    const QString goneDest = tmp.path() + QStringLiteral("/gone.zip");
    CHECK(win.downloadUpdateFile(base + QStringLiteral("/gone.zip"),
                                 base + QStringLiteral("/gone.zip.sha256"),
                                 goneDest));
    CHECK(QFile::exists(goneDest));
    CHECK(win.lastDownloadRoute() == QStringLiteral("enzonic"));
    CHECK(win.statusText().contains(QStringLiteral("校验通过")));
    // P0-D：GitHub 403 限流同样换镜像
    const QString limitedDest = tmp.path() + QStringLiteral("/limited.zip");
    CHECK(win.downloadUpdateFile(
        base + QStringLiteral("/limited.zip"),
        base + QStringLiteral("/limited.zip.sha256"), limitedDest));
    CHECK(QFile::exists(limitedDest));
    CHECK(win.lastDownloadRoute() == QStringLiteral("enzonic"));
    // P0-D：包下到但各来源校验都取不到 -> 不保存未校验包、如实报错
    win.setEnzonicMirrorConfig(QStringLiteral("off"));
    const QString noshaDest = tmp.path() + QStringLiteral("/nosha.zip");
    CHECK(!win.downloadUpdateFile(base + QStringLiteral("/nosha.zip"),
                                  base + QStringLiteral("/nosha.zip.sha256"),
                                  noshaDest));
    CHECK(!QFile::exists(noshaDest));
    CHECK(win.statusText().contains(QStringLiteral("校验文件")));
    // P0-D：发布未带校验文件 -> 保存但文案明说未校验
    const QString plainDest = tmp.path() + QStringLiteral("/plain.zip");
    CHECK(win.downloadUpdateFile(base + QStringLiteral("/pkg.zip"),
                                 QString(), plainDest));
    CHECK(QFile::exists(plainDest));
    CHECK(win.statusText().contains(QStringLiteral("未校验")));
    CHECK(!win.statusText().contains(QStringLiteral("校验通过")));
  }

  // ---- P0-D 无活动超时/停滞换腿/取消（慢滴假服务端）----
  {
    DripServer drip;
    CHECK(drip.listen());
    const QString dbase = drip.base();
    const QByteArray dripBody(6000, 'd');
    const QString dripSha = QString::fromLatin1(
        QCryptographicHash::hash(dripBody, QCryptographicHash::Sha256)
            .toHex());
    // 12 块 x 120ms = 约 1.44s 总时长，无活动上限只给 350ms：
    // 整腿超时必失败，有进度续期才下得完。
    drip.routes[QStringLiteral("/drip.zip")] = {200, dripBody, 500, 120,
                                                false};
    drip.routes[QStringLiteral("/drip.zip.sha256")] = {
        200, (dripSha + QStringLiteral("  drip.zip\n")).toUtf8(), 0, 0,
        false};
    drip.routes[QStringLiteral("/stall.zip")] = {
        200, QByteArray(6000, 's'), 0, 0, true};
    drip.routes[QStringLiteral("/stall.zip.sha256")] = {404, "no", 0, 0,
                                                         false};
    drip.routes[QStringLiteral("/download/stall.zip")] = {200, assetBody, 0,
                                                           0, false};
    drip.routes[QStringLiteral("/download/stall.zip.sha256")] = {
        200, (assetSha + QStringLiteral("  stall.zip\n")).toUtf8(), 0, 0,
        false};
    const QByteArray slowBody(60000, 'x');
    const QString slowSha = QString::fromLatin1(
        QCryptographicHash::hash(slowBody, QCryptographicHash::Sha256)
            .toHex());
    drip.routes[QStringLiteral("/slow.zip")] = {200, slowBody, 500, 100,
                                                false};
    drip.routes[QStringLiteral("/slow.zip.sha256")] = {
        200, (slowSha + QStringLiteral("  slow.zip\n")).toUtf8(), 0, 0,
        false};
    qputenv("LYRICTOOL_DOWNLOAD_INACTIVITY_MS", "350");
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w9"));
    win.setEnzonicMirrorConfig(QStringLiteral("off"));
    QElapsedTimer timer;
    timer.start();
    CHECK(win.downloadUpdateFile(dbase + QStringLiteral("/drip.zip"),
                                 dbase + QStringLiteral("/drip.zip.sha256"),
                                 tmp.path() + QStringLiteral("/drip.zip")));
    CHECK(timer.elapsed() >= 1000);  // 确实慢滴超过无活动上限
    // 停滞腿无活动超时断开后换镜像（镜像包+镜像校验）
    win.setEnzonicMirrorConfig(dbase);
    timer.restart();
    CHECK(win.downloadUpdateFile(dbase + QStringLiteral("/stall.zip"),
                                 dbase + QStringLiteral("/stall.zip.sha256"),
                                 tmp.path() + QStringLiteral("/stall.zip")));
    CHECK(win.lastDownloadRoute() == QStringLiteral("enzonic"));
    CHECK(timer.elapsed() < 5000);
    // 取消：慢滴中点状态栏取消按钮，立即停、不保存、不换腿
    win.setEnzonicMirrorConfig(QStringLiteral("off"));
    QTimer::singleShot(300, &win, [&win] {
      auto* b = win.findChild<QPushButton*>(
          QStringLiteral("updateDownloadCancelBtn"));
      if (b) b->click();
    });
    timer.restart();
    CHECK(!win.downloadUpdateFile(dbase + QStringLiteral("/slow.zip"),
                                  dbase + QStringLiteral("/slow.zip.sha256"),
                                  tmp.path() + QStringLiteral("/slow.zip")));
    CHECK(!QFile::exists(tmp.path() + QStringLiteral("/slow.zip")));
    CHECK(win.statusText().contains(QStringLiteral("已取消")));
    CHECK(timer.elapsed() < 5000);
    qunsetenv("LYRICTOOL_DOWNLOAD_INACTIVITY_MS");
  }

  // ---- 反馈列表/回执、OCR 包、草稿、打印、双击打开 ----
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w6"));
    win.setUpdateApiBases(base, QString());
    win.recordFeedbackReceipt(QStringLiteral("[bug] 测试反馈"));
    CHECK(win.feedbackReceipts().size() == 1);
    CHECK(win.refreshFeedbackIssues());
    CHECK(win.feedbackIssueCount() == 1);
    auto* dlg = win.createFeedbackListDialog();
    CHECK(dlg != nullptr);
    delete dlg;
    win.setOcrPackBaseUrl(base);
    CHECK(win.downloadOcrPack(QStringLiteral("chi_tra")));
    CHECK(win.ocrPackInstalled(QStringLiteral("chi_tra")));
    auto* ocrDlg = win.createOcrPacksDialog();
    CHECK(ocrDlg != nullptr);
    if (ocrDlg) {
      auto* packList = ocrDlg->findChild<QListWidget*>(
          QStringLiteral("ocrPackList"));
      CHECK(packList && packList->count() == 29);
    }
    delete ocrDlg;
    // OCR 多引擎设置：默认 tesseract，保存/读回/密钥不回显口径
    CHECK(win.ocrEngineKind() == QStringLiteral("tesseract"));
    CHECK(win.saveOcrEngineSettings(
        QStringLiteral("cloud"), QStringLiteral("chi_sim+eng"),
        QString(), QString(), QStringLiteral("https://example.invalid/ocr"),
        QStringLiteral("vision-model"), QStringLiteral("secret-key")));
    CHECK(win.ocrEngineKind() == QStringLiteral("cloud"));
    CHECK(win.hasOcrCloudKey());
    auto* engDlg = win.createOcrEngineDialog();
    CHECK(engDlg != nullptr);
    if (engDlg) {
      auto* combo = engDlg->findChild<QComboBox*>(
          QStringLiteral("ocrEngineCombo"));
      CHECK(combo && combo->count() == 3 &&
            combo->currentData().toString() == QStringLiteral("cloud"));
      auto* keyEdit = engDlg->findChild<QLineEdit*>(
          QStringLiteral("ocrCloudKeyEdit"));
      CHECK(keyEdit && keyEdit->text().isEmpty());  // 密钥不回显
      auto* pdfStatus = engDlg->findChild<QLabel*>(
          QStringLiteral("ocrPdfRendererStatus"));
      CHECK(pdfStatus && !pdfStatus->text().isEmpty());
    }
    delete engDlg;
    CHECK(!win.pdfRendererStatusText().isEmpty());
    CHECK(win.clearOcrCloudKey());
    CHECK(!win.hasOcrCloudKey());
    CHECK(win.saveOcrEngineSettings(
        QStringLiteral("tesseract"), QStringLiteral("chi_sim+eng"),
        QString(), QString(), QString(), QString(), QString()));
    win.setTitleArtist(QStringLiteral("草稿歌"), QStringLiteral("歌手"));
    win.setInputText(QString::fromUtf8(kLyrics));
    CHECK(win.saveDraftNow());
    CHECK(win.hasDraft());
    MainWindow win2;
    win2.setSettingsDir(tmp.path() + QStringLiteral("/w6"));
    CHECK(win2.restoreDraft());
    auto* input = win2.findChild<QPlainTextEdit*>(
        QStringLiteral("lyricInput"));
    CHECK(input && input->toPlainText().contains(QStringLiteral("如鹿")));
    win2.clearDraft();
    CHECK(!win2.hasDraft());

    // ---- 批1b P0-E（G8 后半）：正常关窗清草稿/重启询问恢复 ----
    {
      const QString ddir = tmp.path() + QStringLiteral("/w6draft");
      MainWindow dw;
      dw.setSettingsDir(ddir);
      dw.setAutoSaveEnabled(true);
      dw.setTitleArtist(QStringLiteral("关窗歌"),
                        QStringLiteral("歌手"));
      dw.setInputText(QString::fromUtf8(kLyrics));
      CHECK(dw.saveDraftNow());
      CHECK(dw.hasDraft());
      dw.show();
      CHECK(dw.close());  // 正常关窗
      CHECK(!dw.hasDraft());  // 草稿已清除，下次启动不 resurrect
      // 崩溃场景模拟：草稿在、重启询问选「否」-> 不恢复且清除
      CHECK(dw.saveDraftNow());
      CHECK(dw.hasDraft());
      MainWindow dw2;
      dw2.setSettingsDir(ddir);
      dw2.setAutoSaveEnabled(true);
      dw2.show();
      QTimer::singleShot(100, [] {
        auto* mb = qobject_cast<QMessageBox*>(
            QApplication::activeModalWidget());
        if (mb && mb->button(QMessageBox::No))
          mb->button(QMessageBox::No)->click();
      });
      CHECK(!dw2.restoreDraft());
      CHECK(!dw2.hasDraft());
      // 询问选「是」-> 恢复且重分页（pageCount>0）
      CHECK(dw.saveDraftNow());
      QTimer::singleShot(100, [] {
        auto* mb = qobject_cast<QMessageBox*>(
            QApplication::activeModalWidget());
        if (mb && mb->button(QMessageBox::Yes))
          mb->button(QMessageBox::Yes)->click();
      });
      CHECK(dw2.restoreDraft());
      auto* dinput = dw2.findChild<QPlainTextEdit*>(
          QStringLiteral("lyricInput"));
      CHECK(dinput &&
            dinput->toPlainText().contains(QStringLiteral("如鹿")));
      CHECK(dw2.pageCount() > 0);
      // 长操作运行中关窗被拦截（tqShellOpRunning 同 import 守卫）
      dw2.setProperty("tqShellOpRunning", true);
      CHECK(!dw2.close());
      CHECK(dw2.isVisible());
      dw2.setProperty("tqShellOpRunning", false);
      CHECK(dw2.close());
      CHECK(!dw2.hasDraft());  // 正常关窗再次清草稿
      // 回归（Win CI）：清草稿须停防抖定时器，排队保存不得写回
      dw2.setInputText(QString::fromUtf8(kLyrics));
      dw2.clearDraft();
      QTest::qWait(900);
      CHECK(!dw2.hasDraft());
    }
    CHECK(win.runPipeline());
    const QString pdf = tmp.path() + QStringLiteral("/print.pdf");
    CHECK(win.printLyricsToPdf(pdf));
    CHECK(QFileInfo(pdf).size() > 0);
    const QString txt = tmp.path() + QStringLiteral("/song.txt");
    QFile f(txt);
    CHECK(f.open(QIODevice::WriteOnly));
    f.write(QString::fromUtf8(kLyrics).toUtf8());
    f.close();
    MainWindow win3;
    win3.setSettingsDir(tmp.path() + QStringLiteral("/w7"));
    CHECK(win3.openCommandLineFile(txt));
    // 扫描 PDF：无 OCR 工具时如实报错不假装
    const QString scanned =
        QStringLiteral(LYRIC_FIXTURES_DIR) +
        QStringLiteral("/pdf/scanned_image_only.pdf");
    if (QFile::exists(scanned)) {
      MainWindow win4;
      win4.setSettingsDir(tmp.path() + QStringLiteral("/w8"));
      const bool ok = win4.importFile(scanned);
      if (!ok) CHECK(win4.lastError().contains(QStringLiteral("OCR")) ||
                     win4.lastError().contains(QStringLiteral("扫描")));
    }
  }

  std::printf("services030 checks=%d failures=%d\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
