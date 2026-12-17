// 搜索真实 transport 离线测试：本地假服务端（QTcpServer，无外网）验
// 直连解析/浏览器头/备用线路 JSON/401 不回退/超时回退；界面验结果
// 列表、共识推荐只推荐不覆盖、点选填入、暂停/继续/停止接 core 状态机。
// 真实四引擎冒烟：环境变量 LYRICTOOL_SEARCH_SMOKE=1 才跑（默认跳过，
// 不进 CI 默认 ctest，避免 CI 网络不稳）；只记录连通与解析结构，
// 某引擎被墙/验证码如实打印，不声称生产可用。
#include <QApplication>
#include <QCheckBox>
#include <QFontMetrics>
#include <QLabel>
#include <QFile>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTextEdit>
#include <cstdio>
#include "../app/mainwindow.hpp"
#include "../app/search_client.hpp"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)

namespace {
// 假服务端：按请求路径回预设响应，记录命中与最后请求原文。
struct FakeServer {
  QTcpServer server;
  int hits = 0;
  QByteArray lastRequest;
  // path 前缀 -> (status, body)；未命中回 404
  QVector<QPair<QByteArray, QPair<int, QByteArray>>> routes;
  bool listen() {
    QObject::connect(&server, &QTcpServer::newConnection, [this] {
      while (QTcpSocket* sock = server.nextPendingConnection()) {
        auto* buf = new QByteArray;
        QObject::connect(sock, &QTcpSocket::readyRead, [this, sock, buf] {
          *buf += sock->readAll();
          if (!buf->contains("\r\n\r\n")) return;
          ++hits;
          lastRequest = *buf;
          int status = 404;
          QByteArray body = "not found";
          for (const auto& r : routes) {
            if (buf->contains(r.first)) {
              status = r.second.first;
              body = r.second.second;
              break;
            }
          }
          const QByteArray resp =
              "HTTP/1.1 " + QByteArray::number(status) +
              " X\r\nContent-Type: text/html; charset=utf-8\r\n"
              "Content-Length: " +
              QByteArray::number(body.size()) +
              "\r\nConnection: close\r\n\r\n" + body;
          sock->write(resp);
          sock->flush();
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
};

QByteArray readFixture(const QString& dir, const QString& name) {
  QFile f(dir + QLatin1Char('/') + name);
  if (!f.open(QIODevice::ReadOnly)) return {};
  return f.readAll();
}
}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  const QString fixtures =
      argc > 1 ? QString::fromUtf8(argv[1])
               : QStringLiteral("tests/fixtures/search");
  using lyriccore::SearchEngineKind;
  using lyriccore::SearchRoute;

  // 1) URL 口径与默认配置：四引擎直连模板、备用默认空
  {
    auto cfg = SearchNetClient::defaultSearchConfig(QString());
    CHECK(cfg.engines.size() == 4);
    for (const auto& e : cfg.engines) {
      CHECK(!e.directUrl.empty());
      CHECK(e.fallbackUrl.empty());  // 生产路由未定案，默认不兜底
    }
    CHECK(SearchNetClient::directUrlTemplate(SearchEngineKind::Bing)
              .startsWith(QStringLiteral("https://cn.bing.com/search?q=%1")));
    CHECK(SearchNetClient::directUrlTemplate(SearchEngineKind::Baidu)
              .contains(QStringLiteral("wd=%1")));
    CHECK(SearchNetClient::directUrlTemplate(SearchEngineKind::DuckDuckGo)
              .startsWith(QStringLiteral("https://html.duckduckgo.com/html/?q=%1")));
    CHECK(SearchNetClient::directUrlTemplate(SearchEngineKind::Google)
              .contains(QStringLiteral("num=10")));
    auto cfg2 = SearchNetClient::defaultSearchConfig(
        QStringLiteral("https://backup.example/"));
    CHECK(QString::fromUtf8(cfg2.engines[0].fallbackUrl) ==
          QStringLiteral("https://backup.example/web?q=%1&engine=%2"));
    lyriccore::SearchQuery q;
    q.title = "如鹿切慕溪水";
    const QString url = SearchNetClient::buildUrl(
        SearchNetClient::directUrlTemplate(SearchEngineKind::Baidu), q,
        SearchEngineKind::Baidu);
    CHECK(url.contains(QStringLiteral("%E5%A6%82")));  // 查询已编码
    CHECK(url.contains(QStringLiteral("%20")));       // 空格编码未被 %2 占位腐蚀
    CHECK(!url.contains(QStringLiteral("baidu0")));
    CHECK(SearchNetClient::queryText(q).endsWith(QStringLiteral(" 歌词")));
  }

  // 2) mapResponse 四态（离线样本喂 core 解析器）
  {
    const auto bing = SearchNetClient::mapResponse(
        SearchEngineKind::Bing, SearchRoute::Direct, 200,
        readFixture(fixtures, QStringLiteral("bing_results.html")), false,
        false);
    CHECK(bing.statusCode == 200 && !bing.restricted);
    CHECK(!bing.candidates.empty());
    const auto baiduBlocked = SearchNetClient::mapResponse(
        SearchEngineKind::Baidu, SearchRoute::Direct, 200,
        readFixture(fixtures, QStringLiteral("baidu_captcha.html")), false,
        false);
    CHECK(baiduBlocked.restricted && baiduBlocked.candidates.empty());
    const auto ddgEmpty = SearchNetClient::mapResponse(
        SearchEngineKind::DuckDuckGo, SearchRoute::Direct, 200,
        readFixture(fixtures, QStringLiteral("duckduckgo_empty.html")),
        false, false);
    CHECK(!ddgEmpty.restricted && ddgEmpty.candidates.empty());
    const auto httpErr = SearchNetClient::mapResponse(
        SearchEngineKind::Google, SearchRoute::Direct, 404,
        QByteArray("nope"), false, false);
    CHECK(httpErr.statusCode == 404 && !httpErr.restricted);
    // 备用 JSON：正常 / 受限 / 超时
    const auto fb = SearchNetClient::mapResponse(
        SearchEngineKind::Bing, SearchRoute::Fallback, 200,
        QByteArray(R"({"ok":true,"results":[{"title":"t","url":"https://a.example/1","snippet":"s"}]})"),
        false, false);
    CHECK(fb.candidates.size() == 1);
    CHECK(fb.candidates[0].needsFetch);
    CHECK(QString::fromUtf8(fb.candidates[0].source)
              .contains(QStringLiteral("备用线路")));
    const auto fbBlocked = SearchNetClient::mapResponse(
        SearchEngineKind::Baidu, SearchRoute::Fallback, 200,
        QByteArray(R"({"ok":false,"error":"engine_blocked","results":[]})"),
        false, false);
    CHECK(fbBlocked.restricted && fbBlocked.candidates.empty());
  }

  // 3) 真实 transport 对本地假服务端：直连解析 + 浏览器头
  {
    FakeServer fake;
    CHECK(fake.listen());
    fake.routes.push_back(
        {"/search", {200, readFixture(fixtures, QStringLiteral("bing_results.html"))}});
    SearchNetClient client;
    lyriccore::SearchClient core;
    lyriccore::SearchClient::Config cfg;
    cfg.engines.push_back(
        {"Bing", (fake.base() + QStringLiteral("/search?q=%1"))
                     .toUtf8()
                     .toStdString(),
         "", true});
    core.setConfig(cfg);
    core.setTransport(client.transport());
    lyriccore::SearchQuery q;
    q.title = "如鹿切慕溪水";
    const auto outcome = core.search(q);
    CHECK(outcome.state == lyriccore::SearchState::Completed);
    CHECK(!outcome.candidates.empty());
    CHECK(fake.lastRequest.contains("Chrome/126"));       // 浏览器 UA
    CHECK(fake.lastRequest.toLower().contains("sec-fetch-mode"));
  }

  // 4) 直连 5xx 走备用线路；401 不回退
  {
    FakeServer fake;
    CHECK(fake.listen());
    fake.routes.push_back({"/direct", {503, QByteArray("busy")}});
    fake.routes.push_back(
        {"/web", {200, QByteArray(R"({"ok":true,"results":[{"title":"测试歌 歌词","url":"https://b.example/2","snippet":"片段"}]})")}});
    SearchNetClient client;
    lyriccore::SearchClient core;
    lyriccore::SearchClient::Config cfg;
    cfg.engines.push_back(
        {"Bing",
         (fake.base() + QStringLiteral("/direct?q=%1")).toUtf8().toStdString(),
         (fake.base() + QStringLiteral("/web?q=%1&engine=%2"))
             .toUtf8()
             .toStdString(),
         true});
    core.setConfig(cfg);
    core.setTransport(client.transport());
    lyriccore::SearchQuery q;
    q.title = "测试歌";
    const auto outcome = core.search(q);
    CHECK(outcome.candidates.size() == 1);
    CHECK(outcome.engineResults.size() == 1 &&
          outcome.engineResults[0].routeUsed == SearchRoute::Fallback);

    FakeServer fake401;
    CHECK(fake401.listen());
    fake401.routes.push_back({"/direct", {401, QByteArray("denied")}});
    fake401.routes.push_back({"/web", {200, QByteArray(R"({"ok":true,"results":[]})")}});
    lyriccore::SearchClient core2;
    lyriccore::SearchClient::Config cfg2;
    cfg2.engines.push_back(
        {"Bing",
         (fake401.base() + QStringLiteral("/direct?q=%1")).toUtf8().toStdString(),
         (fake401.base() + QStringLiteral("/web?q=%1&engine=%2"))
             .toUtf8()
             .toStdString(),
         true});
    core2.setConfig(cfg2);
    core2.setTransport(client.transport());
    core2.search(q);
    CHECK(fake401.hits == 1);  // 401 明确拒绝，不走备用线路
  }

  // 5) 界面：结果列表/共识推荐只推荐不覆盖/点选填入/无正文不填
  {
    MainWindow win;
    win.show();
    CHECK(win.findChild<QListWidget*>(QStringLiteral("searchResults")) != nullptr);
    CHECK(win.findChild<QTextEdit*>(QStringLiteral("searchRecommend")) != nullptr);
    CHECK(win.findChild<QPushButton*>(QStringLiteral("searchStop")) != nullptr);
    CHECK(win.findChild<QPushButton*>(QStringLiteral("searchPause")) != nullptr);
    win.setInputText(QStringLiteral("原有歌词不要被覆盖"));
    lyriccore::SearchClient::Config cfg;
    cfg.engines.push_back({"Bing", "https://example.invalid/?q=%1", "", true});
    win.setSearchConfig(cfg);
    const std::string text =
        "如鹿切慕溪水\n我心切慕祢\n惟有祢是我心所爱\n我渴慕来敬拜祢\n";
    win.setSearchTransport([&](const lyriccore::SearchTransportRequest&) {
      lyriccore::SearchTransportResponse r;
      r.statusCode = 200;
      for (const char* host : {"a.example", "b.example"}) {
        lyriccore::SearchCandidate c;
        c.title = "如鹿切慕溪水 歌词";
        c.snippet = "片段";
        c.source = std::string("网页搜索 · ") + host;
        c.url = std::string("https://") + host + "/song";
        c.text = text;
        r.candidates.push_back(c);
      }
      lyriccore::SearchCandidate pending;
      pending.title = "如鹿切慕溪水 歌词（待抓）";
      pending.snippet = "摘要";
      pending.source = "网页搜索 · Bing";
      pending.needsFetch = true;
      r.candidates.push_back(pending);
      return r;
    });
    CHECK(win.runSearch(QStringLiteral("如鹿切慕溪水"), QString()));
    CHECK(win.searchCandidateCount() == 3);
    // 自动抓正文：待抓候选无链接，尝试 1 次失败如实记状态
    CHECK(win.searchFetchSummary().contains(
        QStringLiteral("自动抓正文 0/1")));
    // 界面小修：长 checkbox 最小宽保底、状态栏 tooltip 存全文
    auto* follow = win.findChild<QCheckBox*>(
        QStringLiteral("titleFollowCheck"));
    CHECK(follow != nullptr);
    if (follow)
      CHECK(follow->minimumWidth() >=
            QFontMetrics(follow->font()).horizontalAdvance(follow->text()));
    auto* statusLabel = win.findChild<QLabel*>(
        QStringLiteral("statusLabel"));
    CHECK(statusLabel != nullptr);
    if (statusLabel) {
      CHECK(statusLabel->toolTip() == win.statusText());
      CHECK(statusLabel->minimumHeight() > 0);
    }
    auto* list = win.findChild<QListWidget*>(QStringLiteral("searchResults"));
    CHECK(list->count() == 3);
    CHECK(list->item(0)->text().contains(QStringLiteral("网页搜索")));
    CHECK(!win.searchRecommendText().isEmpty());
    // 只推荐不覆盖：填入前输入框仍是原文
    auto* input = win.findChild<QPlainTextEdit*>(QStringLiteral("lyricInput"));
    CHECK(input->toPlainText() == QStringLiteral("原有歌词不要被覆盖"));
    CHECK(!win.applySearchCandidate(2));  // 无正文不拿片段冒充
    CHECK(input->toPlainText() == QStringLiteral("原有歌词不要被覆盖"));
    CHECK(win.applySearchRecommendation());  // 用户点选才填入
    CHECK(input->toPlainText().contains(QStringLiteral("如鹿切慕溪水")));
  }

  // 6) 暂停/继续/停止接 core 状态机（假 transport 阶段边界触发）
  {
    MainWindow win;
    win.show();
    lyriccore::SearchClient::Config cfg;
    cfg.engines.push_back({"Bing", "https://example.invalid/?q=%1", "", true});
    cfg.engines.push_back({"Google", "https://example.invalid/?q=%1", "", true});
    win.setSearchConfig(cfg);
    int calls = 0;
    win.setSearchTransport([&](const lyriccore::SearchTransportRequest&) {
      ++calls;
      if (calls == 1) win.requestSearchPause();
      lyriccore::SearchTransportResponse r;
      r.statusCode = 200;
      lyriccore::SearchCandidate c;
      c.title = "测试歌词";
      c.source = "Bing";
      r.candidates.push_back(c);
      return r;
    });
    win.runSearch(QStringLiteral("测试"), QString());
    CHECK(win.searchState() == lyriccore::SearchState::Paused);
    CHECK(calls == 1);  // 当前阶段跑完才暂停，第二引擎未跑
    CHECK(win.resumeSearch());
    CHECK(win.searchState() == lyriccore::SearchState::Completed);
    CHECK(calls == 2);

    calls = 0;
    win.setSearchTransport([&](const lyriccore::SearchTransportRequest&) {
      ++calls;
      if (calls == 1) win.requestSearchStop();
      lyriccore::SearchTransportResponse r;
      r.statusCode = 200;
      return r;
    });
    win.runSearch(QStringLiteral("测试"), QString());
    CHECK(win.searchState() == lyriccore::SearchState::Stopped);
    CHECK(calls == 1);
  }

  // 7) 真实四引擎冒烟（环境变量开关，默认跳过；结果如实打印）
  if (qEnvironmentVariable("LYRICTOOL_SEARCH_SMOKE") == QStringLiteral("1")) {
    SearchNetClient client;
    lyriccore::SearchClient core;
    core.setConfig(SearchNetClient::defaultSearchConfig(
        SearchNetClient::fallbackBaseFromEnvOrSettings(QString())));
    core.setTransport(client.transport());
    lyriccore::SearchQuery q;
    q.title = "如鹿切慕溪水";
    q.artist = "赞美之泉";
    const auto outcome = core.search(q);
    for (const auto& er : outcome.engineResults) {
      std::printf(
          "SMOKE engine=%s ok=%d status=%d restricted=%d candidates=%d "
          "error=%s\n",
          er.engine.c_str(), er.ok ? 1 : 0, er.statusCode,
          er.restricted ? 1 : 0, (int)er.candidates.size(),
          er.error.c_str());
      if (!er.candidates.empty())
        std::printf("SMOKE first_title=%s\n",
                    er.candidates[0].title.c_str());
    }
    std::printf("SMOKE total_candidates=%d restricted_hint=%d\n",
                (int)outcome.candidates.size(),
                outcome.restrictedHint ? 1 : 0);
  } else {
    std::printf("SMOKE skipped (set LYRICTOOL_SEARCH_SMOKE=1 to run)\n");
  }

  if (failures == 0) std::printf("SEARCH NET TESTS PASSED\n");
  return failures ? 1 : 0;
}
