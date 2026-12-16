// 任务A（搜索/服务）离线测试：Enzonic 默认备用、中央库默认、
// 登录后抓取、共识增量/跨语言、更新选线、反馈 Worker 腿。
// 全部假服务端/纯函数，无外网；真实端点未在此验。
#include <QApplication>
#include <QCryptographicHash>
#include <QDialog>
#include <QFile>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <cstdio>
#include <functional>
#include "../app/mainwindow.hpp"
#include "../app/search_client.hpp"
#include "lyriccore/services.hpp"

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { \
  std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)

namespace {
struct FakeServer {
  QTcpServer server;
  std::function<QPair<int, QByteArray>(const QString&, const QString&,
                                       const QByteArray&, const QString&)>
      handler;  // method,path,body,head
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
          const QString method = parts.value(0), path = parts.value(1);
          const QByteArray body = buf->mid(headEnd + 4, contentLength);
          requests << method + QLatin1Char(' ') + path;
          QPair<int, QByteArray> resp{404, "not found"};
          if (handler) resp = handler(method, path, body, head);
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
  int hits(const QString& s) const {
    int n = 0;
    for (const QString& r : requests) if (r.contains(s)) ++n;
    return n;
  }
};
const char* kZh =
    "如鹿切慕溪水\n我的心切慕祢\n唯有祢是我心所爱\n我渴慕来敬拜祢\n"
    "如鹿切慕溪水\n我的心切慕祢";
const char* kEn =
    "As the deer pants for water\nSo my soul longs for You\n"
    "You alone are my heart desire\nAnd I long to worship You\n"
    "As the deer pants for water\nSo my soul longs for You";
lyriccore::SearchCandidate cand(const char* title, const char* source,
                                const char* text, const char* url = "") {
  lyriccore::SearchCandidate c;
  c.title = title; c.source = source; c.text = text; c.url = url;
  return c;
}
}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  using namespace lyriccore;
  QTemporaryDir tmp;
  CHECK(tmp.isValid());

  // 1) Enzonic 默认备用 + 配置可改/off + search-check 映射
  {
    SearchNetClient::Config cfg;
    CHECK(cfg.fallbackBaseUrl ==
          QStringLiteral("https://jksearch-hono.enzonic.dev"));
    CHECK(cfg.centralBaseUrl ==
          QStringLiteral("https://shared.ckaylechou.de5.net"));
    const QString dir = tmp.path() + QStringLiteral("/cfg");
    CHECK(SearchNetClient::fallbackBaseFromEnvOrSettings(dir) ==
          SearchNetClient::defaultFallbackBase());
    CHECK(SearchNetClient::centralBaseFromEnvOrSettings(dir) ==
          SearchNetClient::defaultCentralBase());
    QDir().mkpath(dir);
    QSettings st(dir + QStringLiteral("/settings.ini"),
                 QSettings::IniFormat);
    st.setValue(QStringLiteral("tqQtSearchBackupBase"),
                QStringLiteral("off"));
    st.setValue(QStringLiteral("tqQtCentralBase"),
                QStringLiteral("https://central.example"));
    st.sync();
    CHECK(SearchNetClient::fallbackBaseFromEnvOrSettings(dir).isEmpty());
    CHECK(SearchNetClient::centralBaseFromEnvOrSettings(dir) ==
          QStringLiteral("https://central.example"));
    auto sc = SearchNetClient::defaultSearchConfig(
        SearchNetClient::defaultFallbackBase());
    CHECK(QString::fromUtf8(sc.engines[0].fallbackUrl)
              .contains(QStringLiteral("/search-check?q=%1")));
    auto relay = SearchNetClient::defaultSearchConfig(
        QStringLiteral("https://backup.example"));
    CHECK(QString::fromUtf8(relay.engines[0].fallbackUrl)
              .contains(QStringLiteral("/web?q=%1&engine=%2")));
    // 实测形状样本（2026-12-16 retry log 口径，缩减）
    const QByteArray meta =
        "{\"query\":\"x\",\"results\":["
        "{\"engine\":\"bing\",\"status\":200,\"b_algo\":18,\"captcha\":false},"
        "{\"engine\":\"baidu\",\"status\":200,\"captcha\":true}]}";
    auto alive = SearchNetClient::mapEnzonicSearchCheck(
        SearchEngineKind::Bing, 200, meta);
    CHECK(alive.error == "enzonic-alive-no-links" &&
          alive.candidates.empty());  // 不编造候选
    auto blocked = SearchNetClient::mapEnzonicSearchCheck(
        SearchEngineKind::Baidu, 200, meta);
    CHECK(blocked.restricted);
    const QByteArray withLinks =
        "{\"results\":[{\"engine\":\"ddg\",\"status\":200,\"captcha\":false,"
        "\"links\":[{\"title\":\"如鹿\",\"url\":\"https://example.com/a\","
        "\"snippet\":\"s\"}]}]}";
    auto linked = SearchNetClient::mapEnzonicSearchCheck(
        SearchEngineKind::DuckDuckGo, 200, withLinks);
    CHECK(linked.candidates.size() == 1 && linked.candidates[0].needsFetch);
  }

  // 2) 中央库列表/单首解析 + 登录门纯函数
  {
    auto list = parseCentralSearchList(
        "{\"results\":[{\"id\":7,\"title\":\"如鹿\",\"artist\":\"赞美之泉\"}]}");
    CHECK(list.size() == 1 && list[0].id == "7");
    auto song = parseCentralSong(
        "{\"song\":{\"title\":\"如鹿\",\"lyrics\":\"行一\\n行二\"}}",
        "中央共享歌库");
    CHECK(song.size() == 1 && song[0].text.find("行一") != std::string::npos);
    CHECK(parseCentralSong("{\"lyrics\":\"<html>err</html>\"}", "x").empty());
    auto info = loginSourceForUrl("https://www.uta-net.com/song/1/");
    CHECK(info && info->key == "utanet");
    CHECK(isLoginWallHtml("<input type=\"password\">"));
    LoginGateInput gate;
    gate.directTried = true; gate.knownLoginSource = true;
    CHECK(!shouldOfferLogin(gate));  // 备用未试，不弹登录
    gate.backupTriedOrUnavailable = true;
    CHECK(shouldOfferLogin(gate));
    gate.restrictedKind = true;
    CHECK(!shouldOfferLogin(gate));
  }

  // 4) 共识增量 + 跨语言关联（不合并）
  {
    SearchConsensusSession session;
    auto d1 = session.addCandidates(
        {cand("如鹿", "网页 · a.com", kZh, "https://a.com/1")});
    CHECK(d1.added == 1 && d1.comparison.singleSource);
    auto d2 = session.addCandidates(
        {cand("如鹿", "网页 · a.com", kZh, "https://a.com/1"),
         cand("如鹿", "中央共享歌库", kZh),
         cand("As the Deer", "网页 · b.com", kEn, "https://b.com/1")});
    CHECK(d2.added == 2 && d2.duplicates == 1);
    CHECK(d2.comparison.independentSources >= 2);
    CHECK(!d2.comparison.crossLanguagePairs.empty());
    CHECK(d2.comparison.languages.size() == 2);
    // 跨语言不虚增：主组独立来源仍为中文两源
    CHECK(d2.comparison.independentSources == 2);
    auto d3 = session.replaceText(0, kZh);
    CHECK(d3.updated == 0);
  }

  // 5) 更新选线 + 普鲁文/反馈纯函数
  {
    auto routes = updateDownloadRoutes("https://gh/a.zip",
                                       "https://pluwen/a.zip",
                                       "https://backup/a.zip");
    CHECK(routes.size() == 3 && routes[0].name == "github" &&
          routes[1].name == "pluwen" && routes[2].name == "backup");
    PluwenConfig pc; pc.base = "https://file.pluwen.com"; pc.shareId = "S1";
    CHECK(pluwenTokenUrl(pc) ==
          "https://file.pluwen.com/api/shares/S1/token");
    CHECK(parsePluwenToken("{\"token\":\"t1\"}") == "t1");
    CHECK(parsePluwenFileId(
              "{\"files\":[{\"id\":\"f9\",\"name\":\"pkg.zip\"}]}",
              "pkg.zip") == "f9");
    CHECK(pluwenCookieHeader(pc, "t1") == "share_S1_token=t1");
    auto fr = defaultFeedbackRoutes();
    CHECK(fr.workerBase == "https://feedback.ckaylechou.de5.net" &&
          fr.tgLegEnabled && !fr.emailLegEnabled);
    FeedbackForm form;
    form.category = FeedbackCategory::Bug;
    form.title = "标题"; form.body = "正文";
    form.contact = "a@example.com"; form.appVersion = "0.4.0";
    const std::string payload =
        stringifyJson(buildFeedbackWorkerPayload(form), -1);
    CHECK(payload.find("\"type\":\"问题\"") != std::string::npos);
    CHECK(payload.find("a@example.com") != std::string::npos);
    CHECK(parseFeedbackWorkerId("{\"ok\":true,\"id\":\"fb1\"}") == "fb1");
    CHECK(parseFeedbackWorkerId("{\"ok\":false,\"id\":\"fb1\"}").empty());
    // contact 不进公开 Issue
    CHECK(buildGithubIssueUrl(defaultUpdateRepo(), form)
              .find("a%40example.com") == std::string::npos);
  }

  // 假服务端：中央两段取文 / 登录 Cookie / 普鲁文下载 / 反馈 Worker
  FakeServer fake;
  CHECK(fake.listen());
  const QString base = fake.base();
  QByteArray pkgBody = "pluwen-package-bytes";
  const QString pkgSha = QString::fromLatin1(
      QCryptographicHash::hash(pkgBody, QCryptographicHash::Sha256).toHex());
  QString feedbackBody, cookieSeen;
  fake.handler = [&](const QString& method, const QString& path,
                     const QByteArray& body, const QString& head)
      -> QPair<int, QByteArray> {
    const QString p = QUrl(path).path();
    if (p == QStringLiteral("/search"))
      return {200, "{\"results\":[{\"id\":7,\"title\":\"如鹿\","
                   "\"artist\":\"赞美之泉\"}]}"};
    if (p == QStringLiteral("/song"))
      return {200, QByteArray("{\"song\":{\"title\":\"如鹿\",\"lyrics\":\"") +
                       QString::fromUtf8(kZh)
                           .replace(QLatin1Char('\n'),
                                    QStringLiteral("\\n"))
                           .toUtf8() +
                       "\"}}"};
    if (p == QStringLiteral("/api/search")) return {200, "[]"};
    if (p == QStringLiteral("/login-wall")) {
      if (head.contains(QStringLiteral("session=abc"))) {
        cookieSeen = QStringLiteral("yes");
        return {200, QByteArray("<html><body><div>") +
                         QString::fromUtf8(kZh)
                             .replace(QLatin1Char('\n'),
                                      QStringLiteral("<br>"))
                             .toUtf8() +
                         "</div></body></html>"};
      }
      return {200, "<html><body><form><input type=\"password\">"
                   "</form></body></html>"};
    }
    if (p == QStringLiteral("/gh-pkg.zip")) return {500, "boom"};
    if (p == QStringLiteral("/pkg.zip.sha256"))
      return {200, (pkgSha + QStringLiteral("  pkg.zip\n")).toUtf8()};
    if (p == QStringLiteral("/api/shares/S1/token") && method == "POST")
      return {200, "{\"token\":\"t1\"}"};
    if (p == QStringLiteral("/api/shares/S1"))
      return {200, "{\"files\":[{\"id\":\"f9\",\"name\":\"pkg.zip\"}]}"};
    if (p == QStringLiteral("/api/shares/S1/files/f9")) {
      if (!head.contains(QStringLiteral("share_S1_token=t1")))
        return {403, "no cookie"};
      return {200, pkgBody};
    }
    if (p == QStringLiteral("/submit") && method == "POST") {
      feedbackBody = QString::fromUtf8(body);
      return {200, "{\"ok\":true,\"id\":\"fb42\"}"};
    }
    return {404, "not found"};
  };

  // 中央库：/search?q= 列表 -> /song?id= 正文入池
  {
    SearchNetClient client;
    SearchNetClient::Config cfg;
    cfg.fallbackBaseUrl = SearchNetClient::defaultFallbackBase();
    cfg.lrclibBaseUrl = base;
    cfg.centralBaseUrl = base;
    client.setConfig(cfg);
    SearchQuery q; q.title = "如鹿"; q.artist = "赞美之泉";
    auto extra = client.fetchExtraSources(q);
    CHECK(extra.size() == 1 &&
          extra[0].source == "中央共享歌库" && !extra[0].text.empty());
    CHECK(fake.hits(QStringLiteral("/search?q=")) >= 1);
    CHECK(fake.hits(QStringLiteral("/song?id=7")) >= 1);
  }

  // 登录：穷尽后 needsLogin -> 粘贴 Cookie（内存）重试成功
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w1"));
    win.setSearchNetConfig(SearchNetClient::defaultFallbackBase(), base,
                           base, QString(), base);
    SearchCandidate c;
    c.title = "如鹿"; c.source = "网页搜索 · Bing";
    c.url = (base + QStringLiteral("/login-wall")).toStdString();
    c.needsFetch = true;
    SearchOutcome outcome;
    outcome.state = SearchState::Completed;
    outcome.candidates = {c};
    win.applySearchOutcome(outcome);
    CHECK(!win.fetchSearchCandidateBody(0));
    CHECK(win.searchNeedsLogin());
    auto* dlg = win.createLoginFetchDialog(0);
    CHECK(dlg != nullptr);
    CHECK(dlg->findChild<QLineEdit*>(QStringLiteral("loginCookieEdit")) !=
          nullptr);
    delete dlg;
    CHECK(!win.submitLoginCookieAndFetch(0, QStringLiteral("no-equals")));
    CHECK(win.submitLoginCookieAndFetch(
        0, QStringLiteral("Cookie: session=abc; other=1")));
    CHECK(cookieSeen == QStringLiteral("yes"));
    CHECK(!win.searchNeedsLogin());
    // Cookie 不落盘
    QFile settingsFile(tmp.path() +
                       QStringLiteral("/w1/settings.ini"));
    if (settingsFile.open(QIODevice::ReadOnly))
      CHECK(!settingsFile.readAll().contains("session=abc"));
  }

  // 更新：GitHub 500 -> 普鲁文（配置）成功
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w2"));
    win.setEnzonicMirrorConfig(QStringLiteral("off"));  // 离线隔离默认镜像
    win.setPluwenConfig(base, QStringLiteral("S1"));
    const QString dest = tmp.path() + QStringLiteral("/pkg.zip");
    CHECK(win.downloadUpdateFile(base + QStringLiteral("/gh-pkg.zip"),
                                 base + QStringLiteral("/pkg.zip.sha256"),
                                 dest));
    CHECK(win.lastDownloadRoute() == QStringLiteral("pluwen"));
    CHECK(QFile::exists(dest));
  }

  // 反馈：Worker 主腿提交（TG/Issues 服务端触发，邮件关）
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w3"));
    win.setFeedbackWorkerBase(base);
    auto* dlg = win.createFeedbackDialog();
    auto* title = dlg->findChild<QLineEdit*>(
        QStringLiteral("feedbackTitle"));
    auto* body = dlg->findChild<QPlainTextEdit*>(
        QStringLiteral("feedbackBody"));
    auto* openBtn = dlg->findChild<QPushButton*>(
        QStringLiteral("feedbackOpenBtn"));
    CHECK(title && body && openBtn);
    title->setText(QStringLiteral("测试标题"));
    body->setPlainText(QStringLiteral("测试正文"));
    openBtn->click();
    CHECK(feedbackBody.contains(QStringLiteral("测试标题")));
    CHECK(win.feedbackReceipts().join(QStringLiteral(" "))
              .contains(QStringLiteral("fb42")));
    delete dlg;
  }

  std::printf("search_services_a: %d checks, %d failures\n", checks,
              failures);
  if (failures == 0) std::printf("SEARCH SERVICES A TESTS PASSED\n");
  return failures ? 1 : 0;
}
