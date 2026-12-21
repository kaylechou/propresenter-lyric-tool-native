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
#include <QElapsedTimer>
#include <QTimer>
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

  // 7) 批3-C 垃圾过滤：百度首页/汉典单字/合集页丢弃，正常页与
  //    视频页保留，百度跳转链接保留。
  {
    const auto parsed = lyriccore::parseSearchHtml(
        SearchEngineKind::Bing,
        readFixture(fixtures, QStringLiteral("junk_results.html"))
            .toStdString(),
        200);
    CHECK(parsed.candidates.size() == 5);
    int junk = 0;
    const auto kept =
        SearchNetClient::filterJunkCandidates(parsed.candidates, &junk);
    CHECK(junk == 3);
    CHECK(kept.size() == 2);
    bool hasGood = false, hasVideo = false;
    for (const auto& c : kept) {
      if (c.url.find("lyrics.example.com") != std::string::npos)
        hasGood = true;
      if (c.url.find("youtube.com") != std::string::npos) hasVideo = true;
    }
    CHECK(hasGood && hasVideo);
    lyriccore::SearchCandidate baiduLink;
    baiduLink.title = "如鹿切慕溪水 歌词";
    baiduLink.url = "https://www.baidu.com/link?url=abc";
    CHECK(!SearchNetClient::isJunkSearchCandidate(baiduLink));
    lyriccore::SearchCandidate login;
    login.title = "用户登录 - 歌词站";
    login.url = "https://lyrics.example.com/login";
    CHECK(SearchNetClient::isJunkSearchCandidate(login));
  }

  // 8) 批3-C 正文去污染：容器优先、无容器歌名定位+尾部截断、
  //    裸 captcha 不误报、组合信号才算验证码墙。
  {
    const QString polluted = QString::fromUtf8(
        readFixture(fixtures, QStringLiteral("body_polluted.html")));
    const QString body = SearchNetClient::extractBodyText(
        polluted, QStringLiteral("https://lyrics.example.com/rulu"),
        QStringLiteral("如鹿切慕溪水"), QStringLiteral("赞美之泉"));
    CHECK(body.contains(QStringLiteral("我心切慕祢")));
    CHECK(!body.contains(QStringLiteral("相关歌曲")));
    CHECK(!body.contains(QStringLiteral("用户评论")));
    CHECK(!body.contains(QStringLiteral("热门歌曲")));
    CHECK(!SearchNetClient::looksLikeCaptchaWall(polluted));
    const QString noContainer = QString::fromUtf8(
        readFixture(fixtures, QStringLiteral("body_no_container.html")));
    const QString body2 = SearchNetClient::extractBodyText(
        noContainer, QStringLiteral("https://lyrics.example.com/rulu"),
        QStringLiteral("如鹿切慕溪水"), QStringLiteral("赞美之泉"));
    CHECK(body2.contains(QStringLiteral("惟有祢是我心所爱")));
    CHECK(!body2.contains(QStringLiteral("另一首完全不同的歌")));
    CHECK(!body2.contains(QStringLiteral("评论内容不要进正文")));
    CHECK(!body2.contains(QStringLiteral("热门歌单")));
    CHECK(SearchNetClient::looksLikeCaptchaWall(
        QStringLiteral("<html>百度安全验证 captcha verify</html>")));
    CHECK(SearchNetClient::looksLikeLoginWall(
        QStringLiteral("<html>登录后查看完整歌词</html>")));
    CHECK(SearchNetClient::cleanFetchedBodyText(
              QStringLiteral("首页\n登录\n相关歌曲\n另一首歌"))
              .isEmpty());
  }

  // 9) 批3-C 每来源状态文案 + 额外来源相关性（错歌不入池）。
  {
    SearchNetClient::SourceStatus st;
    st.source = QStringLiteral("LRCLIB 歌词库");
    st.kind = QStringLiteral("timeout");
    CHECK(SearchNetClient::sourceStatusLine(st)
              .contains(QStringLiteral("超时")));
    st.kind = QStringLiteral("captcha");
    CHECK(SearchNetClient::sourceStatusLine(st)
              .contains(QStringLiteral("验证码")));
    st.kind = QStringLiteral("empty");
    st.filtered = 2;
    const QString emptyLine = SearchNetClient::sourceStatusLine(st);
    CHECK(emptyLine.contains(QStringLiteral("无结果")) &&
          emptyLine.contains(QStringLiteral("已过滤")));
    st.kind = QStringLiteral("skipped");
    st.filtered = 0;
    st.detail = QStringLiteral("未设置密钥");
    CHECK(SearchNetClient::sourceStatusLine(st)
              .contains(QStringLiteral("未查询")));

    lyriccore::SearchQuery q;
    q.title = "如鹿切慕溪水";
    q.artist = "赞美之泉";
    lyriccore::SearchCandidate wrong;
    wrong.title = "完全另一首歌 · 别人";
    wrong.text = "错歌一行\n错歌二行\n错歌三行\n错歌四行\n";
    QString why;
    CHECK(!SearchNetClient::candidateMatchesQuery(q, wrong, &why));
    CHECK(!why.isEmpty());
    lyriccore::SearchCandidate right;
    right.title = "如鹿切慕溪水 · 赞美之泉";
    right.text = wrong.text;
    CHECK(SearchNetClient::candidateMatchesQuery(q, right));
  }

  // 10) 批3-C 额外来源逐来源状态：LRCLIB 错歌过滤、Musixmatch
  //     无密钥未查询、中央库列表错歌过滤后取正文。
  {
    FakeServer fake;
    CHECK(fake.listen());
    fake.routes.push_back(
        {"/api/search",
         {200, readFixture(fixtures,
                           QStringLiteral("extra_lrclib_mixed.json"))}});
    fake.routes.push_back(
        {"/song?id=7",
         {200, QByteArray(
                   "{\"title\":\"如鹿切慕溪水\",\"artist\":\"赞美之泉\","
                   "\"lyrics\":\"如鹿切慕溪水\\n我心切慕祢\\n"
                   "惟有祢是我心所爱\\n我渴慕来敬拜祢\\n"
                   "我灵单单降服于祢\"}")}});
    fake.routes.push_back(
        {"/search?q=",
         {200, readFixture(fixtures,
                           QStringLiteral("extra_central_list.json"))}});
    SearchNetClient client;
    SearchNetClient::Config cfg;
    cfg.fallbackBaseUrl.clear();
    cfg.lrclibBaseUrl = fake.base();
    cfg.centralBaseUrl = fake.base();
    cfg.musixmatchKey.clear();
    client.setConfig(cfg);
    lyriccore::SearchQuery q;
    q.title = "如鹿切慕溪水";
    q.artist = "赞美之泉";
    QStringList seen;
    const auto extra = client.fetchExtraSourcesDetailed(
        q, [&](const SearchNetClient::SourceStatus& st) {
          seen << SearchNetClient::sourceStatusLine(st);
        });
    CHECK(extra.statuses.size() == 3);
    CHECK(seen.size() == 3);  // 完成一个来源即回调，实时呈现
    CHECK(extra.statuses[0].kind == QStringLiteral("ok"));
    CHECK(extra.statuses[0].filtered == 1);  // LRCLIB 错歌过滤
    CHECK(extra.statuses[1].kind == QStringLiteral("skipped"));
    CHECK(extra.statuses[2].kind == QStringLiteral("ok"));
    CHECK(extra.statuses[2].filtered == 1);  // 中央库错歌过滤
    CHECK(extra.candidates.size() == 2);
    for (const auto& c : extra.candidates)
      CHECK(c.text.find("错歌") == std::string::npos);
    // 取消后三来源都报已取消、不发请求凑数。
    client.requestCancel();
    const auto cancelled = client.fetchExtraSourcesDetailed(q);
    CHECK(cancelled.cancelled && cancelled.candidates.empty());
    CHECK(cancelled.statuses.size() == 3);
    for (const auto& st : cancelled.statuses)
      CHECK(st.kind == QStringLiteral("cancelled"));
    client.resetCancel();
  }

  // 11) 批3-C 额外来源失败分类：HTTP/无结果不静默。
  {
    FakeServer fake;
    CHECK(fake.listen());
    fake.routes.push_back({"/api/search", {500, QByteArray("busy")}});
    fake.routes.push_back(
        {"/matcher.lyrics.get",
         {200, QByteArray("{\"message\":{\"header\":{\"status_code\":404},"
                          "\"body\":{}}}")}});
    fake.routes.push_back(
        {"/search?q=", {200, QByteArray("{\"ok\":true,\"results\":[]}")}});
    SearchNetClient client;
    SearchNetClient::Config cfg;
    cfg.fallbackBaseUrl.clear();
    cfg.lrclibBaseUrl = fake.base();
    cfg.centralBaseUrl = fake.base();
    cfg.musixmatchBaseUrl = fake.base();
    cfg.musixmatchKey = QStringLiteral("test-key");
    client.setConfig(cfg);
    lyriccore::SearchQuery q;
    q.title = "如鹿切慕溪水";
    const auto extra = client.fetchExtraSourcesDetailed(q);
    CHECK(extra.candidates.empty());
    CHECK(extra.statuses.size() == 3);
    CHECK(extra.statuses[0].kind == QStringLiteral("http"));
    CHECK(extra.statuses[0].statusCode == 500);
    CHECK(extra.statuses[1].kind == QStringLiteral("empty"));
    CHECK(extra.statuses[2].kind == QStringLiteral("empty"));
  }

  // 12) 批3-C 共识：污染正文去污染后入池，推荐只推荐不覆盖，
  //     待核对行高亮标记；多来源不一致不硬推。
  {
    const QString polluted = QString::fromUtf8(
        readFixture(fixtures, QStringLiteral("body_polluted.html")));
    const QString cleaned = SearchNetClient::extractBodyText(
        polluted, QStringLiteral("https://a.example/rulu"),
        QStringLiteral("如鹿切慕溪水"), QStringLiteral("赞美之泉"));
    std::vector<lyriccore::SearchCandidate> cands;
    auto mk = [](const char* host, const std::string& text) {
      lyriccore::SearchCandidate c;
      c.title = "如鹿切慕溪水 歌词";
      c.source = std::string("网页搜索 · ") + host;
      c.url = std::string("https://") + host + "/rulu";
      c.text = text;
      return c;
    };
    cands.push_back(mk("a.example", cleaned.toUtf8().toStdString()));
    cands.push_back(mk("b.example",
                       "如鹿切慕溪水\n我心切慕祢\n惟有祢是我心所爱\n"
                       "我渴慕来敬拜祢\n祢是我的力量盾牌\n"
                       "我灵单单降服于祢\n"));
    cands.push_back(mk("c.example",
                       "如鹿切慕溪水\n我心切慕祢\n惟有祢是我心所爱\n"
                       "我渴慕来敬拜祢\n祢是我的力量盾牌\n"
                       "这一行只有本站有\n"));
    const auto before = cands;
    const auto cmp = lyriccore::compareSearchCandidates(cands);
    CHECK(cmp.recommendedIndex >= 0);
    CHECK(cmp.independentSources >= 2);
    CHECK(cmp.recommendedText.find("相关歌曲") == std::string::npos);
    CHECK(cmp.recommendedText.find("用户评论") == std::string::npos);
    bool anyUnmarked = false, anyConsensus = false;
    for (const auto& mark : cmp.lineMarks) {
      if (mark.consensus) anyConsensus = true;
      else anyUnmarked = true;
    }
    CHECK(anyConsensus);
    (void)anyUnmarked;
    // 入参不被改动（只推荐副本）。
    CHECK(cands.size() == before.size());
    for (size_t i = 0; i < cands.size(); ++i)
      CHECK(cands[i].text == before[i].text);
    // 两首完全不同的歌：不形成共识、不硬推。
    std::vector<lyriccore::SearchCandidate> diff;
    diff.push_back(mk("a.example",
                      "甲歌第一行\n甲歌第二行\n甲歌第三行\n甲歌第四行\n"
                      "甲歌第五行\n"));
    diff.push_back(mk("b.example",
                      "乙歌第一行\n乙歌第二行\n乙歌第三行\n乙歌第四行\n"
                      "乙歌第五行\n"));
    const auto cmp2 = lyriccore::compareSearchCandidates(diff);
    CHECK(cmp2.recommendedIndex == -1);
    CHECK(cmp2.recommendedText.empty());
  }

  // 13) 批3-C 界面集成：垃圾过滤+每来源状态上屏、只推荐不覆盖；
  //     自动抓正文段可取消（在途请求中止、保留已到结果）。
  {
    FakeServer fake;
    CHECK(fake.listen());
    fake.routes.push_back(
        {"/api/search",
         {200, readFixture(fixtures,
                           QStringLiteral("extra_lrclib_mixed.json"))}});
    fake.routes.push_back(
        {"/search?q=",
         {200, QByteArray("{\"ok\":true,\"results\":[]}")}});
    MainWindow win;
    win.show();
    win.setInputText(QStringLiteral("原有歌词不要被覆盖"));
    win.setSearchNetConfig(QString(), fake.base(), fake.base(), QString());
    win.setExtraSourcesEnabled(true);
    lyriccore::SearchClient::Config cfg;
    cfg.engines.push_back({"Bing", "https://example.invalid/?q=%1", "", true});
    win.setSearchConfig(cfg);
    win.setSearchTransport([](const lyriccore::SearchTransportRequest&) {
      lyriccore::SearchTransportResponse r;
      r.statusCode = 200;
      lyriccore::SearchCandidate junk;
      junk.title = "百度一下，你就知道";
      junk.source = "网页搜索 · Bing";
      junk.url = "https://www.baidu.com/";
      junk.needsFetch = true;
      r.candidates.push_back(junk);
      lyriccore::SearchCandidate good;
      good.title = "如鹿切慕溪水 歌词";
      good.source = "网页搜索 · a.example";
      good.url = "https://a.example/rulu";
      good.text =
          "如鹿切慕溪水\n我心切慕祢\n惟有祢是我心所爱\n"
          "我渴慕来敬拜祢\n祢是我的力量盾牌\n";
      r.candidates.push_back(good);
      return r;
    });
    CHECK(win.runSearch(QStringLiteral("如鹿切慕溪水"),
                        QStringLiteral("赞美之泉")));
    const QString statuses = win.searchSourceStatusText();
    CHECK(statuses.contains(QStringLiteral("LRCLIB")));
    CHECK(statuses.contains(QStringLiteral("Musixmatch")));
    CHECK(statuses.contains(QStringLiteral("未查询")));
    CHECK(statuses.contains(QStringLiteral("中央共享歌库")));
    CHECK(statuses.contains(QStringLiteral("已过滤垃圾")));
    auto* input = win.findChild<QPlainTextEdit*>(QStringLiteral("lyricInput"));
    CHECK(input->toPlainText() == QStringLiteral("原有歌词不要被覆盖"));
    CHECK(!win.searchRecommendText().isEmpty());
    auto* recTitle =
        win.findChild<QLabel*>(QStringLiteral("searchRecommendTitle"));
    CHECK(recTitle && recTitle->text().contains(QStringLiteral("代表")));
  }
  {
    // 在途正文请求取消：假服务端只接受不回复，300ms 后点停止。
    QTcpServer slow;
    CHECK(slow.listen(QHostAddress::LocalHost, 0));
    QObject::connect(&slow, &QTcpServer::newConnection, [&slow] {
      while (QTcpSocket* sock = slow.nextPendingConnection())
        sock->setParent(&slow);  // 保持连接不回复
    });
    MainWindow win;
    win.show();
    win.setInputText(QStringLiteral("原有歌词不要被覆盖"));
    lyriccore::SearchClient::Config cfg;
    cfg.engines.push_back({"Bing", "https://example.invalid/?q=%1", "", true});
    win.setSearchConfig(cfg);
    const QString slowUrl =
        QStringLiteral("http://127.0.0.1:%1/song").arg(slow.serverPort());
    win.setSearchTransport(
        [slowUrl](const lyriccore::SearchTransportRequest&) {
          lyriccore::SearchTransportResponse r;
          r.statusCode = 200;
          lyriccore::SearchCandidate c;
          c.title = "如鹿切慕溪水 歌词";
          c.source = "网页搜索 · slow.example";
          c.url = slowUrl.toUtf8().toStdString();
          c.needsFetch = true;
          r.candidates.push_back(c);
          return r;
        });
    QTimer::singleShot(300, &win, [&win] { win.requestSearchStop(); });
    QElapsedTimer timer;
    timer.start();
    win.runSearch(QStringLiteral("如鹿切慕溪水"), QString());
    CHECK(timer.elapsed() < 5000);  // 不等 15s 超时，取消即停
    CHECK(win.searchSourceStatusText().contains(QStringLiteral("已取消")));
    CHECK(win.searchCandidateCount() == 1);  // 已到结果保留
    auto* input = win.findChild<QPlainTextEdit*>(QStringLiteral("lyricInput"));
    CHECK(input->toPlainText() == QStringLiteral("原有歌词不要被覆盖"));
  }

  // 14) 真实四引擎冒烟（环境变量开关，默认跳过；结果如实打印）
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
