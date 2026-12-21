// 全网搜索 core 离线测试：注入假服务端，不发任何真实网络请求。
// 覆盖：直连成功不走备用线路、直连不通走备用线路、401/403 不回退、
// 停止/暂停/继续状态迁移（阶段边界生效）、受限提示条件、
// 四引擎结果页 HTML 样本解析（fixtures/search，构造样本非联网抓取）、
// 共识聚类/高亮推荐（Electron wmConsensus 口径，只推荐不覆盖）。
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "lyriccore/search.hpp"
using namespace lyriccore;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)

static SearchCandidate cand(const std::string& title, const std::string& text,
                            const std::string& url = "") {
  SearchCandidate c;
  c.title = title;
  c.snippet = text;
  c.text = text;
  c.url = url;
  return c;
}
// 共识测试候选：带独立域名（独立来源按域名计）。
static SearchCandidate srcCand(const std::string& host,
                               const std::string& text,
                               const std::string& source = "网页搜索") {
  SearchCandidate c;
  c.title = host;
  c.source = source;
  c.url = "https://" + host + "/song";
  c.text = text;
  return c;
}
static std::string gFixtureDir = "tests/fixtures/search";
static std::string fixture(const std::string& name) {
  std::ifstream in(gFixtureDir + "/" + name, std::ios::binary);
  std::ostringstream ss;
  ss << in.rdbuf();
  if (ss.str().empty())
    std::printf("FIXTURE MISSING/EMPTY: %s\n", name.c_str());
  return ss.str();
}
static SearchTransportResponse okResp(std::vector<SearchCandidate> cs) {
  SearchTransportResponse r;
  r.statusCode = 200;
  r.candidates = std::move(cs);
  return r;
}
static SearchClient::Config twoEngines() {
  SearchClient::Config cfg;
  // 测试用假地址（.invalid 不可达，且传输层为假服务端，绝不真发）。
  cfg.engines = {{"EngineA", "https://a.invalid/direct",
                  "https://a.invalid/fallback", true},
                 {"EngineB", "https://b.invalid/direct",
                  "https://b.invalid/fallback", true}};
  return cfg;
}

int main(int argc, char** argv) {
  if (argc > 1) gFixtureDir = argv[1];
  const SearchQuery query{"如鹿切慕溪水", ""};
  CHECK(query.queryString() == "如鹿切慕溪水");
  CHECK((SearchQuery{"歌名", "歌手"}.queryString() == "歌名 歌手"));

  // ---- 默认骨架：无配置不发请求、优雅失败 ----
  {
    SearchClient client;
    int calls = 0;
    client.setTransport([&](const SearchTransportRequest&) {
      ++calls;
      return okResp({});
    });
    auto out = client.search(query);
    CHECK(out.state == SearchState::Failed && calls == 0);
    CHECK(client.state() == SearchState::Failed);
    // 空查询同样不发请求
    SearchClient c2(twoEngines());
    c2.setTransport([&](const SearchTransportRequest&) {
      ++calls;
      return okResp({});
    });
    CHECK(c2.search(SearchQuery{"", ""}).state == SearchState::Failed);
    CHECK(calls == 0);
  }

  // ---- 直连成功不走备用线路 ----
  {
    SearchClient client(twoEngines());
    std::vector<SearchRoute> routes;
    client.setTransport([&](const SearchTransportRequest& req) {
      routes.push_back(req.route);
      CHECK(req.query.title == "如鹿切慕溪水");
      return okResp({cand(req.engine + " 结果", "如鹿切慕溪水\n唯有祢是我心所爱",
                          "https://example.invalid/" + req.engine)});
    });
    auto out = client.search(query);
    CHECK(out.state == SearchState::Completed);
    CHECK(routes.size() == 2);
    CHECK(routes[0] == SearchRoute::Direct && routes[1] == SearchRoute::Direct);
    CHECK(out.candidates.size() == 2);
    CHECK(out.engineResults[0].routeUsed == SearchRoute::Direct);
    CHECK(out.comparison.has_value());
    CHECK(!out.restrictedHint);  // 无受限不提示（哪怕候选 < 3）
  }

  // ---- 直连不通（网络错误/超时/5xx）走备用线路 ----
  for (int mode = 0; mode < 3; ++mode) {
    SearchClient client(twoEngines());
    std::vector<SearchRoute> routes;
    client.setTransport([&](const SearchTransportRequest& req) {
      routes.push_back(req.route);
      if (req.route == SearchRoute::Direct) {
        SearchTransportResponse r;
        if (mode == 0) r.networkError = true;
        if (mode == 1) r.timeout = true;
        if (mode == 2) r.statusCode = 503;
        return r;
      }
      return okResp({cand("备用结果", "如鹿切慕溪水",
                          "https://example.invalid/fb/" + req.engine)});
    });
    auto out = client.search(query);
    CHECK(out.state == SearchState::Completed);
    CHECK(routes.size() == 4);  // 每引擎 直连→备用线路
    CHECK(routes[0] == SearchRoute::Direct &&
          routes[1] == SearchRoute::Fallback);
    CHECK(out.engineResults[0].routeUsed == SearchRoute::Fallback);
    CHECK(out.engineResults[0].attemptedRoutes.size() == 2);
  }

  // ---- 401/403 明确拒绝不回退 ----
  for (int code : {401, 403}) {
    SearchClient client(twoEngines());
    int fallbackCalls = 0;
    client.setTransport([&](const SearchTransportRequest& req) {
      if (req.route == SearchRoute::Fallback) ++fallbackCalls;
      SearchTransportResponse r;
      r.statusCode = code;
      return r;
    });
    auto out = client.search(query);
    CHECK(fallbackCalls == 0);
    CHECK(out.state == SearchState::Failed);  // 两引擎均被拒
    CHECK(out.engineResults[0].attemptedRoutes.size() == 1);
    CHECK(!out.engineResults[0].routeUsed.has_value());
  }
  // 一引擎 401、另一引擎成功：整体完成，401 引擎不回退
  {
    SearchClient client(twoEngines());
    int fallbackCalls = 0;
    client.setTransport([&](const SearchTransportRequest& req) {
      if (req.route == SearchRoute::Fallback) ++fallbackCalls;
      if (req.engine == "EngineA") {
        SearchTransportResponse r;
        r.statusCode = 401;
        return r;
      }
      return okResp({cand("B 结果", "如鹿切慕溪水", "https://example.invalid/b")});
    });
    auto out = client.search(query);
    CHECK(out.state == SearchState::Completed && fallbackCalls == 0);
    CHECK(out.candidates.size() == 1);
  }
  // 线路判定纯函数口径
  {
    SearchTransportResponse r;
    r.statusCode = 401;
    CHECK(SearchClient::isExplicitRejection(r));
    CHECK(!SearchClient::isFallbackEligible(r));
    r.statusCode = 500;
    CHECK(SearchClient::isFallbackEligible(r));
    r.statusCode = 404;
    CHECK(!SearchClient::isFallbackEligible(r));
    r.statusCode = 0;
    r.networkError = true;
    CHECK(SearchClient::isFallbackEligible(r));
  }

  // ---- 暂停/继续：阶段边界生效（当前引擎跑完才暂停）----
  {
    SearchClient client(twoEngines());
    int calls = 0;
    client.setTransport([&](const SearchTransportRequest& req) {
      ++calls;
      if (calls == 1) CHECK(client.requestPause());  // 阶段中请求
      return okResp({cand(req.engine, "如鹿切慕溪水\n唯有祢是我心所爱",
                          "https://example.invalid/" + req.engine)});
    });
    CHECK(!client.requestPause());   // Idle 不接受
    CHECK(!client.requestStop());    // Idle 不接受
    auto out = client.search(query);
    CHECK(out.state == SearchState::Paused);
    CHECK(calls == 1);               // 只跑完第一个引擎阶段
    CHECK(out.candidates.size() == 1);
    CHECK(!out.comparison.has_value());
    // 暂停中再次 search 不启动新搜索
    CHECK(client.search(query).state == SearchState::Paused && calls == 1);
    auto done = client.resume();
    CHECK(done.state == SearchState::Completed);
    CHECK(calls == 2 && done.candidates.size() == 2);
    CHECK(done.comparison.has_value());
    // 完成后 resume 无动作
    CHECK(client.resume().state == SearchState::Completed && calls == 2);
  }

  // ---- 停止：阶段边界生效、不可继续、可重新搜索 ----
  {
    SearchClient client(twoEngines());
    int calls = 0;
    bool stopOnce = true;
    client.setTransport([&](const SearchTransportRequest& req) {
      ++calls;
      if (stopOnce) {
        stopOnce = false;
        CHECK(client.requestStop());
        CHECK(client.state() == SearchState::StopRequested);
      }
      return okResp({cand(req.engine, "如鹿切慕溪水",
                          "https://example.invalid/" + req.engine)});
    });
    auto out = client.search(query);
    CHECK(out.state == SearchState::Stopped);
    CHECK(calls == 1);  // 当前阶段跑完，后续引擎不再查
    CHECK(client.resume().state == SearchState::Stopped && calls == 1);
    auto again = client.search(query);  // 重新搜索重置
    CHECK(again.state == SearchState::Completed && calls == 3);
  }

  // ---- 暂停中停止：直接在该边界转 Stopped ----
  {
    SearchClient client(twoEngines());
    int calls = 0;
    client.setTransport([&](const SearchTransportRequest& req) {
      ++calls;
      if (calls == 1) client.requestPause();
      return okResp({cand(req.engine, "如鹿切慕溪水",
                          "https://example.invalid/" + req.engine)});
    });
    CHECK(client.search(query).state == SearchState::Paused);
    CHECK(client.requestStop());
    CHECK(client.state() == SearchState::Stopped);
    CHECK(client.resume().state == SearchState::Stopped && calls == 1);
  }

  // ---- 受限提示：候选 < 3 且确有引擎受限才提示 ----
  CHECK(shouldShowSearchRestrictedHint(0, true));
  CHECK(shouldShowSearchRestrictedHint(2, true));
  CHECK(!shouldShowSearchRestrictedHint(3, true));
  CHECK(!shouldShowSearchRestrictedHint(2, false));
  CHECK(!shouldShowSearchRestrictedHint(0, false));
  {
    // 一引擎受限（429）、候选共 2 个 → 提示
    SearchClient client(twoEngines());
    client.setTransport([&](const SearchTransportRequest& req) {
      if (req.engine == "EngineA") {
        SearchTransportResponse r;
        r.statusCode = 429;
        r.restricted = true;
        return r;
      }
      return okResp({cand("一", "如鹿切慕溪水", "https://example.invalid/1"),
                     cand("二", "唯有祢是我心所爱", "https://example.invalid/2")});
    });
    auto out = client.search(query);
    CHECK(out.state == SearchState::Completed);
    CHECK(out.anyEngineRestricted && out.candidates.size() == 2);
    CHECK(out.restrictedHint);
  }
  {
    // 有受限但候选 >= 3 → 不提示
    SearchClient client(twoEngines());
    client.setTransport([&](const SearchTransportRequest& req) {
      if (req.engine == "EngineA") {
        SearchTransportResponse r;
        r.statusCode = 200;
        r.restricted = true;
        r.candidates = {cand("一", "如鹿切慕溪水", "https://example.invalid/1")};
        return r;
      }
      return okResp({cand("二", "唯有祢是我心所爱", "https://example.invalid/2"),
                     cand("三", "我的灵单单降服于祢", "https://example.invalid/3")});
    });
    auto out = client.search(query);
    CHECK(out.anyEngineRestricted && out.candidates.size() == 3);
    CHECK(!out.restrictedHint);
  }

  // ---- 去重：同 URL 只留一份 ----
  {
    SearchClient client(twoEngines());
    client.setTransport([&](const SearchTransportRequest&) {
      return okResp({cand("同", "如鹿切慕溪水", "https://example.invalid/same")});
    });
    auto out = client.search(query);
    CHECK(out.candidates.size() == 1);
    CHECK(out.engineResults.size() == 2);
  }

  // ---- 1.1.1 相关性过滤：真机样本「你使一切都更新 / 约书亚乐团」----
  {
    const SearchQuery song{"你使一切都更新", "约书亚乐团"};
    auto web = [](const std::string& title, const std::string& url,
                  const std::string& snippet = "") {
      SearchCandidate c;
      c.title = title;
      c.snippet = snippet;
      c.url = url;
      c.needsFetch = true;
      return c;
    };
    // 垃圾：搜索引擎首页/汉典单字/维基百科/无关歌
    CHECK(!isRelevantSearchCandidate(
        song, web("百度一下，你就知道", "https://www.baidu.com/")));
    CHECK(!isRelevantSearchCandidate(
        song, web("你_汉典", "https://www.zdic.net/hans/%E4%BD%A0")));
    CHECK(!isRelevantSearchCandidate(
        song, web("一切都更新 - 维基百科",
                  "https://zh.wikipedia.org/wiki/x")));
    CHECK(!isRelevantSearchCandidate(
        song, web("别的歌 歌词 - 别人", "https://example.com/other")));
    CHECK(!isRelevantSearchCandidate(
        song, web("更新_汉语词典", "https://example.com/dict")));
    // 好结果：核心「一切都更新」（去你使）、繁体歌手、祢写法、歌手+歌词
    CHECK(isRelevantSearchCandidate(
        song, web("一切都更新 歌词 - 约书亚乐团 | Mulanci",
                  "https://www.mulanci.org/lyric/sl314375/")));
    CHECK(isRelevantSearchCandidate(
        song, web("約書亞樂團 - 一切都更新 < 詩歌 | jgospel.net",
                  "https://www.jgospel.net/c/2/11787/x.aspx")));
    CHECK(isRelevantSearchCandidate(
        song, web("祢使一切都更新 歌词", "https://example.com/a")));
    // 审计 S2（批4-C）：合集/列表页降权，不再占自动抓正文名额
    CHECK(!isRelevantSearchCandidate(
        song, web("约书亚乐团 歌词合集", "https://example.com/b")));
    // 过滤计数+排序：垃圾丢弃、相关保留
    int filtered = 0;
    auto kept = filterRelevantSearchCandidates(
        song,
        {web("百度一下", "https://www.baidu.com/"),
         web("一切都更新 歌词 - 约书亚乐团",
             "https://www.mulanci.org/lyric/sl314375/"),
         web("你_汉典", "https://www.zdic.net/hans/x")},
        &filtered);
    CHECK(kept.size() == 1 && filtered == 2);
    // 变体：祢写法、繁体歌手、引号精确核心都在
    auto variants = searchQueryVariants(song);
    bool hasNi = false, hasTrad = false, hasQuotedCore = false;
    for (const auto& v : variants) {
      if (v.title.find("祢使一切都更新") != std::string::npos) hasNi = true;
      if (v.artist.find("約書亞樂團") != std::string::npos) hasTrad = true;
      if (v.title == "\"一切都更新\"") hasQuotedCore = true;
      CHECK(v.queryString() != song.queryString());
    }
    CHECK(hasNi && hasTrad && hasQuotedCore);
    // 祢原查询的变体含你写法
    bool hasYou = false;
    for (const auto& v :
         searchQueryVariants(SearchQuery{"祢使一切都更新", "约书亚乐团"}))
      if (v.title.find("你使一切都更新") != std::string::npos) hasYou = true;
    CHECK(hasYou);
  }
  // 变体重试：零相关引擎用变体再搜、合并去重；401 引擎不重试
  {
    SearchClient client(twoEngines());
    int callsA = 0, callsB = 0;
    std::vector<std::string> titlesB;
    client.setTransport([&](const SearchTransportRequest& req) {
      if (req.engine == "EngineA") {
        ++callsA;
        SearchTransportResponse r;
        r.statusCode = 401;
        return r;
      }
      ++callsB;
      titlesB.push_back(req.query.title);
      if (req.query.title.find("祢") == std::string::npos)
        return okResp({[] {
          SearchCandidate c;
          c.title = "百度一下，你就知道";
          c.url = "https://www.baidu.com/";
          c.needsFetch = true;
          return c;
        }()});
      SearchCandidate good;
      good.title = "一切都更新 歌词 - 约书亚乐团 | Mulanci";
      good.url = "https://www.mulanci.org/lyric/sl314375/";
      good.needsFetch = true;
      return okResp({good});
    });
    auto out = client.search(SearchQuery{"你使一切都更新", "约书亚乐团"});
    CHECK(out.state == SearchState::Completed);
    CHECK(callsA == 1);  // 401 明确拒绝：不回退、不变体重试
    CHECK(callsB == 3);  // 原查询直连垃圾->备用仍垃圾->祢变体命中
    CHECK(out.candidates.size() == 1);
    CHECK(out.filteredCandidates >= 1);
    CHECK(out.variantRounds == 1);
    if (!out.candidates.empty())
      CHECK(out.candidates[0].url.find("mulanci") != std::string::npos);
  }
  // 直连垃圾全过滤 -> 同查询走备用线路（Enzonic）拿好结果
  {
    SearchClient::Config cfg;
    cfg.engines = {{"Bing", "https://bing.invalid/direct",
                    "https://backup.invalid/search-check", true}};
    SearchClient client(cfg);
    std::vector<SearchRoute> routes;
    client.setTransport([&](const SearchTransportRequest& req) {
      routes.push_back(req.route);
      SearchCandidate c;
      c.needsFetch = true;
      if (req.route == SearchRoute::Direct) {
        c.title = "你_汉典";
        c.url = "https://www.zdic.net/hans/x";
      } else {
        c.title = "一切都更新 歌词 - 约书亚乐团 | Mulanci";
        c.url = "https://www.mulanci.org/lyric/sl314375/";
      }
      return okResp({c});
    });
    auto out = client.search(SearchQuery{"你使一切都更新", "约书亚乐团"});
    CHECK(out.candidates.size() == 1);
    CHECK(routes.size() == 2 && routes[0] == SearchRoute::Direct &&
          routes[1] == SearchRoute::Fallback);
    CHECK(out.engineResults[0].routeUsed == SearchRoute::Fallback);
    CHECK(out.filteredCandidates >= 1);
  }
  // 全垃圾：变体跑满仍空，不硬留垃圾
  {
    SearchClient::Config cfg;
    cfg.engines = {{"Bing", "https://bing.invalid/direct", "", true}};
    SearchClient client(cfg);
    int calls = 0;
    client.setTransport([&](const SearchTransportRequest&) {
      ++calls;
      SearchCandidate c;
      c.title = "百度一下，你就知道";
      c.url = "https://www.baidu.com/";
      c.needsFetch = true;
      return okResp({c});
    });
    auto out = client.search(SearchQuery{"你使一切都更新", "约书亚乐团"});
    CHECK(out.candidates.empty());
    CHECK(out.variantRounds == 3);
    CHECK(calls == 4);  // 原查询 + 3 轮变体
  }

  // ---- 四引擎结果页样本解析（fixtures/search，构造样本）----
  {
    // Bing：b_algo 块、b_caption 摘要、p 回落、附加类名、重复不去重、
    // 广告块与无标题块跳过。
    auto r = parseSearchHtml(SearchEngineKind::Bing,
                             fixture("bing_results.html"), 200);
    CHECK(r.verdict == SearchPageVerdict::Results);
    CHECK(r.candidates.size() == 5);
    if (r.candidates.size() == 5) {
      CHECK(r.candidates[0].title == "如鹿切慕溪水 歌词 - 赞美之泉");
      CHECK(r.candidates[0].url ==
            "https://www.example-lyrics.com/song/ru-lu-qie-mu-xi-shui");
      CHECK(r.candidates[0].snippet.find("2024年1月2日") !=
            std::string::npos);
      CHECK(r.candidates[0].snippet.find("& 敬拜") != std::string::npos);
      CHECK(r.candidates[0].source == "网页搜索 · Bing");
      CHECK(r.candidates[0].needsFetch && r.candidates[0].text.empty());
      CHECK(r.candidates[1].snippet == "我的灵单单降服于祢，祢是我的力量盾牌。");
      CHECK(r.candidates[2].snippet == "无 b_caption 时退回第一个 p 作摘要。");
      CHECK(r.candidates[3].title == "As the Deer 歌词对照");
      CHECK(r.candidates[4].url == r.candidates[0].url);  // 中转不去重
    }
    auto blocked = parseSearchHtml(SearchEngineKind::Bing,
                                   fixture("bing_blocked.html"), 200);
    CHECK(blocked.verdict == SearchPageVerdict::Blocked);
    CHECK(blocked.blockedKind == "captcha" && blocked.candidates.empty());
    auto empty = parseSearchHtml(SearchEngineKind::Bing,
                                 fixture("bing_empty.html"), 200);
    CHECK(empty.verdict == SearchPageVerdict::Empty);
    CHECK(empty.candidates.empty() && empty.blockedKind.empty());
  }
  {
    // DuckDuckGo：uddg 解码（含内嵌 &）、直链、非 http 跳过、实体、
    // 来源带主机名、无摘要。
    auto r = parseSearchHtml(SearchEngineKind::DuckDuckGo,
                             fixture("duckduckgo_results.html"), 200);
    CHECK(r.verdict == SearchPageVerdict::Results);
    CHECK(r.candidates.size() == 4);
    if (r.candidates.size() == 4) {
      CHECK(r.candidates[0].title == "如鹿切慕溪水 歌词");
      CHECK(r.candidates[0].url ==
            "https://www.example-lyrics.com/song/ru-lu?from=ddg&lang=zh");
      CHECK(r.candidates[0].snippet == "如鹿切慕溪水，唯有祢是我心所爱。");
      CHECK(r.candidates[0].source == "网页搜索 · www.example-lyrics.com");
      CHECK(r.candidates[1].url == "https://hymns.example.net/ru-lu");
      CHECK(r.candidates[1].snippet == "我的灵单单降服于祢 & 敬拜。");
      CHECK(r.candidates[2].title == "As the Deer & 歌词对照");
      CHECK(r.candidates[2].snippet == "It's my soul's desire · 中英对照");
      CHECK(r.candidates[3].snippet.empty());
    }
    auto blocked = parseSearchHtml(SearchEngineKind::DuckDuckGo,
                                   fixture("duckduckgo_blocked.html"), 200);
    CHECK(blocked.verdict == SearchPageVerdict::Blocked);
    auto empty = parseSearchHtml(SearchEngineKind::DuckDuckGo,
                                 fixture("duckduckgo_empty.html"), 200);
    CHECK(empty.verdict == SearchPageVerdict::Empty);
  }
  {
    // 百度：h3>a + c-abstract 按下标配对（第三条缺摘要，第四条摘要
    // 错配给第三条、第四条为空——继承中转口径，见 SEARCH_ALIGN）。
    auto r = parseSearchHtml(SearchEngineKind::Baidu,
                             fixture("baidu_results.html"), 200);
    CHECK(r.verdict == SearchPageVerdict::Results);
    CHECK(r.candidates.size() == 4);
    if (r.candidates.size() == 4) {
      // 中转 stripTags 标签换空格：<em>如鹿切慕溪水</em>_歌词 带空格。
      CHECK(r.candidates[0].title == "如鹿切慕溪水 _歌词 - 赞美之泉");
      CHECK(r.candidates[0].url == "http://www.baidu.com/link?url=abcDEF123");
      CHECK(r.candidates[0].source == "网页搜索 · 百度");
      CHECK(r.candidates[0].snippet.find("唯有祢是我心所爱") !=
            std::string::npos);
      CHECK(r.candidates[1].snippet == "我的灵单单降服于祢 & 敬拜。");
      CHECK(r.candidates[2].snippet.find("第四条的摘要") !=
            std::string::npos);  // 下标错配（已知脆弱行为）
      CHECK(r.candidates[3].snippet.empty());
    }
    auto blocked = parseSearchHtml(SearchEngineKind::Baidu,
                                   fixture("baidu_captcha.html"), 200);
    CHECK(blocked.verdict == SearchPageVerdict::Blocked);
    CHECK(blocked.blockedKind == "captcha");
    auto empty = parseSearchHtml(SearchEngineKind::Baidu,
                                 fixture("baidu_empty.html"), 200);
    CHECK(empty.verdict == SearchPageVerdict::Empty);
  }
  {
    // Google：div.g + /url?q= 解码、VwiC3b/IsZvec 摘要、重复去重、
    // 站内链接跳过、无 h3 用链接文字、直链不取（Electron 缺口）。
    auto r = parseSearchHtml(SearchEngineKind::Google,
                             fixture("google_results.html"), 200);
    CHECK(r.verdict == SearchPageVerdict::Results);
    CHECK(r.candidates.size() == 3);
    if (r.candidates.size() == 3) {
      CHECK(r.candidates[0].title == "如鹿切慕溪水 歌词 - 赞美之泉");
      CHECK(r.candidates[0].url ==
            "https://www.example-lyrics.com/song/ru-lu");
      CHECK(r.candidates[0].snippet == "如鹿切慕溪水，唯有祢是我心所爱。");
      CHECK(r.candidates[0].source == "网页搜索 · Google");
      CHECK(r.candidates[1].snippet == "我的灵单单降服于祢 & 敬拜。");
      CHECK(r.candidates[2].title == "无 h3 时用链接文字作标题");
    }
    // 无 div.g 时 #search 内 /url?q=http 回落（页眉链接不取、无摘要）。
    auto fb = parseSearchHtml(SearchEngineKind::Google,
                              fixture("google_fallback.html"), 200);
    CHECK(fb.candidates.size() == 2);
    if (fb.candidates.size() == 2) {
      CHECK(fb.candidates[0].url ==
            "http://www.example-lyrics.com/song/ru-lu");
      CHECK(fb.candidates[0].snippet.empty());
      CHECK(fb.candidates[1].title == "无 h3 的回落结果");
    }
    auto blocked = parseSearchHtml(SearchEngineKind::Google,
                                   fixture("google_blocked.html"), 200);
    CHECK(blocked.verdict == SearchPageVerdict::Blocked);
    CHECK(blocked.blockedKind == "enablejs");
    auto empty = parseSearchHtml(SearchEngineKind::Google,
                                 fixture("google_no_results.html"), 200);
    CHECK(empty.verdict == SearchPageVerdict::Empty);
  }
  {
    // 拦截判定细节：硬信号组合、裸 captcha 分引擎、状态码。
    using K = SearchEngineKind;
    CHECK(searchBlockedKind(K::Google, "<p>captcha</p>") == "captcha");
    CHECK(searchBlockedKind(K::DuckDuckGo, "<script>var captcha=1;</script>")
              .empty());  // 裸 captcha 不误判（Electron 口径）
    CHECK(searchBlockedKind(K::Bing, "<p>captcha</p>").empty());
    CHECK(searchBlockedKind(K::Baidu, "<p>captcha</p>").empty());
    CHECK(searchBlockedKind(K::DuckDuckGo,
                            "captcha please verify") == "captcha");
    CHECK(searchBlockedKind(K::Google, "sorry unusual traffic") ==
          "captcha");
    CHECK(searchBlockedKind(K::Google, "consent.google.com") == "consent");
    CHECK(searchBlockedKind(K::Google, "attention required") == "attention");
    CHECK(searchBlockedKind(K::Google, "accounts.google.com/signin") ==
          "login");
    CHECK(searchBlockedKind(K::Baidu, "百度安全验证") == "captcha");
    CHECK(searchBlockedKind(K::Baidu, "<title>安全验证码-独立验证</title> seccaptcha") == "captcha");
    CHECK(searchBlockedKind(K::Bing, "challenge.aspx") == "captcha");
    CHECK(searchBlockedKind(K::DuckDuckGo, "anomaly") == "captcha");
    // 429/403/503 即拦截，哪怕页面带结果块；404 为 HttpError 不采信。
    std::string bing = fixture("bing_results.html");
    auto r429 = parseSearchHtml(K::Bing, bing, 429);
    CHECK(r429.verdict == SearchPageVerdict::Blocked &&
          r429.blockedKind == "http" && r429.candidates.empty());
    CHECK(parseSearchHtml(K::Bing, bing, 403).verdict ==
          SearchPageVerdict::Blocked);
    CHECK(parseSearchHtml(K::Bing, bing, 503).verdict ==
          SearchPageVerdict::Blocked);
    auto r404 = parseSearchHtml(K::Bing, bing, 404);
    CHECK(r404.verdict == SearchPageVerdict::HttpError &&
          r404.candidates.empty());
    // 封顶：Bing/百度 10、DDG/Google 5；显式传 10 走中转口径。
    std::string manyBing, manyDdg, manyGoogle, manyBaidu;
    for (int i = 0; i < 12; ++i) {
      std::string n = std::to_string(i);
      manyBing += "<li class=\"b_algo\"><h2><a href=\"https://e" + n +
                  ".example.com/\">标题" + n + "</a></h2></li>";
      manyBaidu += "<h3><a href=\"http://www.baidu.com/link?url=" + n +
                   "\">标题" + n + "</a></h3>";
      manyDdg += "<div class=\"result\"><a class=\"result__a\" "
                 "href=\"https://e" +
                 n + ".example.com/\">标题" + n + "</a></div>";
      manyGoogle += "<div class=\"g\"><a href=\"/url?q=https://e" + n +
                    ".example.com/&amp;sa=U\"><h3>标题" + n +
                    "</h3></a></div>";
    }
    CHECK(parseSearchHtml(K::Bing, manyBing, 200).candidates.size() == 10);
    CHECK(parseSearchHtml(K::Baidu, manyBaidu, 200).candidates.size() == 10);
    CHECK(parseSearchHtml(K::DuckDuckGo, manyDdg, 200).candidates.size() ==
          5);
    CHECK(parseSearchHtml(K::Google, manyGoogle, 200).candidates.size() ==
          5);
    CHECK(parseSearchHtml(K::DuckDuckGo, manyDdg, 200, 10)
              .candidates.size() == 10);
    // 实体单遍解码：&amp;lt; 只解成字面 &lt;。
    CHECK(decodeSearchHtmlEntities("&amp;lt;") == "&lt;");
    CHECK(decodeSearchHtmlEntities("a&nbsp;b&#39;c&#x27;d") == "a b'c'd");
    CHECK(decodeSearchHtmlEntities("&unknown;") == "&unknown;");
  }

  // ---- 共识比对（Electron wmConsensus 口径）----
  const std::string kSong =
      "如鹿切慕溪水\n唯有祢是我心所爱\n我的灵单单降服于祢\n祢是我的力量盾牌";
  {
    // 三个独立来源完全一致：same 组、推荐代表、逐行一致、只推荐不覆盖。
    std::vector<SearchCandidate> cs = {srcCand("a.example.com", kSong),
                                       srcCand("b.example.com", kSong),
                                       srcCand("c.example.com", kSong)};
    std::string userText = "用户现有文本，不要动我";
    auto cmp = compareSearchCandidates(cs);
    CHECK(cmp.groups.size() == 1 && cmp.groups[0].kind == "same");
    CHECK(cmp.independentSources == 3 && !cmp.singleSource);
    CHECK(cmp.recommendedIndex == 0);  // 行数/来源序全平取靠前
    CHECK(cmp.recommendedText == kSong);
    CHECK(std::fabs(cmp.confidence - 1.0) < 1e-9);
    CHECK(cmp.lineMarks.size() == 4);
    for (const auto& mark : cmp.lineMarks) CHECK(mark.consensus);
    CHECK(cmp.differences[0].empty() && cmp.differences[1].empty());
    CHECK(std::fabs(cmp.similarity[0][1] - 1.0) < 1e-9);
    CHECK(userText == "用户现有文本，不要动我");
    cmp.recommendedText = "改掉副本";
    CHECK(cs[0].text == kSong);  // 副本与候选原文互不影响
  }
  {
    // 代表挑选：行数多者胜；平局 LRCLIB 来源序优先（哪怕靠后）。
    std::string longer = kSong + "\n我渴慕来敬拜祢";
    auto cmp = compareSearchCandidates({srcCand("a.example.com", kSong),
                                        srcCand("b.example.com", longer),
                                        srcCand("c.example.com", longer)});
    CHECK(cmp.recommendedIndex == 1);
    CHECK(cmp.recommendedText == longer);
    // 代表独有行标待核对（高亮），其余行一致。
    CHECK(cmp.lineMarks.size() == 5);
    CHECK(cmp.lineMarks[4].consensus);  // b/c 两源都有
    auto cmp2 = compareSearchCandidates(
        {srcCand("a.example.com", kSong, "网页搜索"),
         srcCand("lrclib.net", kSong, "LRCLIB 歌词库")});
    CHECK(cmp2.recommendedIndex == 1);
    // Musixmatch 片段（非最长）不当代表。
    auto cmp3 = compareSearchCandidates(
        {srcCand("musixmatch.com", kSong, "Musixmatch"),
         srcCand("b.example.com", longer)});
    CHECK(cmp3.recommendedIndex == 1);
  }
  {
    // 相近组：4 行中 3 行相同、1 行不同 → Jaccard 3/5=0.6 记 sim。
    std::string variant =
        "如鹿切慕溪水\n唯有祢是我心所爱\n我的灵单单降服于祢\n完全不同的一行";
    auto cmp = compareSearchCandidates({srcCand("a.example.com", kSong),
                                        srcCand("b.example.com", variant)});
    CHECK(cmp.groups.size() == 1 && cmp.groups[0].kind == "sim");
    CHECK(cmp.independentSources == 2);
    bool sawOnly = false, sawMissing = false;
    int other = cmp.recommendedIndex == 0 ? 1 : 0;
    for (const auto& d : cmp.differences[other]) {
      if (d.kind == SearchDiffKind::OnlyInCandidate) sawOnly = true;
      if (d.kind == SearchDiffKind::MissingFromCandidate) sawMissing = true;
    }
    CHECK(sawOnly && sawMissing);
    // 代表独有行非一致（待核对高亮）。
    bool sawHighlight = false;
    for (const auto& mark : cmp.lineMarks)
      if (!mark.consensus) sawHighlight = true;
    CHECK(sawHighlight);
  }
  {
    // 包含关系：短文本 4 行全在长文本 20 行内 → 相近成组。
    std::string longText = kSong;
    for (int i = 0; i < 16; ++i)
      longText += "\n额外歌词行第" + std::to_string(i) + "句敬拜";
    auto cmp = compareSearchCandidates({srcCand("a.example.com", kSong),
                                        srcCand("b.example.com", longText)});
    CHECK(cmp.groups.size() == 1 && cmp.groups[0].kind == "sim");
    CHECK(cmp.recommendedIndex == 1);  // 代表取行数多者
  }
  {
    // 同域名两份 + 异域名一份不同文本：无 >=2 独立来源组，不硬推。
    std::string other =
        "奇异恩典何等甘甜\n我罪已得赦免\n前我失丧今被寻回\n瞎眼今得看见";
    auto cmp = compareSearchCandidates({srcCand("a.example.com", kSong),
                                        srcCand("a.example.com", kSong),
                                        srcCand("b.example.com", other)});
    CHECK(cmp.groups.empty());
    CHECK(cmp.recommendedIndex == -1 && cmp.recommendedText.empty());
    CHECK(!cmp.singleSource);
    // 仅一个来源入池：给出文本但标未交叉验证、confidence=0。
    auto single = compareSearchCandidates({srcCand("a.example.com", kSong)});
    CHECK(single.singleSource && single.recommendedIndex == 0);
    CHECK(single.recommendedText == kSong);
    CHECK(single.confidence == 0.0 && single.independentSources == 1);
    for (const auto& mark : single.lineMarks) CHECK(!mark.consensus);
    // 空候选。
    auto empty = compareSearchCandidates({});
    CHECK(empty.recommendedIndex == -1 && empty.groups.empty());
  }
  {
    // 入池门槛：无正文（只有摘要）notext、<4 行 short，都不入池。
    SearchCandidate snippetOnly = srcCand("a.example.com", "");
    snippetOnly.snippet = kSong;
    auto cmp = compareSearchCandidates(
        {snippetOnly, srcCand("b.example.com", "只有一行\n只有两行"),
         srcCand("c.example.com", kSong), srcCand("d.example.com", kSong)});
    CHECK(cmp.totalCandidates == 4 && cmp.textCandidates == 3);
    CHECK(cmp.pendingCandidates == 1 && cmp.poolCandidates == 2);
    CHECK(cmp.excluded.size() == 2);
    CHECK(cmp.excluded[0].reason == "notext");
    CHECK(cmp.excluded[1].reason == "short");
    CHECK(cmp.independentSources == 2);
    // 段落名行不计行数：3 行歌词 + 段落名仍不足 4 行。
    auto cmp2 = compareSearchCandidates(
        {srcCand("a.example.com", "主歌一\n如鹿切慕溪水\n唯有祢是我心所爱\n"
                                  "我的灵单单降服于祢")});
    CHECK(cmp2.poolCandidates == 0 && cmp2.excluded[0].reason == "short");
  }
  {
    // 繁简/全角/标点归一：繁体版与简体版行键一致，聚为 same 组。
    std::string trad =
        "讚美之泉敬拜\n這是我們的敬拜\n獻上我們的愛\n靈裏敬拜讚美";
    std::string simp =
        "赞美之泉敬拜\n这是我们的敬拜\n献上我们的爱\n灵里敬拜赞美";
    CHECK(searchConsensusLineKey("讚美之泉，敬拜！") ==
          searchConsensusLineKey("赞美之泉 敬拜"));
    CHECK(searchConsensusLineKey("Ａｓ ｔｈｅ Ｄｅｅｒ") == "asthedeer");
    auto cmp = compareSearchCandidates({srcCand("a.example.com", trad),
                                        srcCand("b.example.com", simp)});
    CHECK(cmp.groups.size() == 1 && cmp.groups[0].kind == "same");
    // 推荐文本繁转简（展示口径）。
    CHECK(cmp.recommendedText.find("赞美之泉") != std::string::npos);
    // 统一口径（library_ops 短语+OpenCC，§8-C2）：旧内嵌表缺的请/诞
    // 与短语歧义头发/出发，行键与简体一致；祢守卫行键不变、不出禰。
    CHECK(searchConsensusLineKey("聖靈請祢來") ==
          searchConsensusLineKey("圣灵请祢来"));
    CHECK(searchConsensusLineKey("聖誕快樂") ==
          searchConsensusLineKey("圣诞快乐"));
    CHECK(searchConsensusLineKey("頭髮") == searchConsensusLineKey("头发"));
    CHECK(searchConsensusLineKey("出發") == searchConsensusLineKey("出发"));
    CHECK(searchConsensusLineKey("唯有祢是我心所爱").find("禰") ==
          std::string::npos);
    CHECK(cmp.recommendedText.find("禰") == std::string::npos);
    CHECK(cmp.differences[0].empty() && cmp.differences[1].empty());
  }
  {
    // 两组共识：主组 3 源、第二组 2 源（>=主组-1）提示对比；
    // 主组 4 源、第二组 2 源则不提示。
    std::string other =
        "奇异恩典何等甘甜\n我罪已得赦免\n前我失丧今被寻回\n瞎眼今得看见";
    auto cmp = compareSearchCandidates({srcCand("a.example.com", kSong),
                                        srcCand("b.example.com", kSong),
                                        srcCand("c.example.com", kSong),
                                        srcCand("d.example.com", other),
                                        srcCand("e.example.com", other)});
    CHECK(cmp.groups.size() == 2);
    CHECK(cmp.independentSources == 3 && cmp.secondGroup == 1);
    CHECK(cmp.groups[1].domains.size() == 2);
    auto cmp2 = compareSearchCandidates({srcCand("a.example.com", kSong),
                                         srcCand("b.example.com", kSong),
                                         srcCand("c.example.com", kSong),
                                         srcCand("d.example.com", kSong),
                                         srcCand("e.example.com", other),
                                         srcCand("f.example.com", other)});
    CHECK(cmp2.independentSources == 4 && cmp2.secondGroup == -1);
    // 不同语言不聚类：英文版与中文版各单源，无共识。
    std::string english =
        "As the deer pants for the water\nSo my soul longs after You\n"
        "You alone are my heart desire\nAnd I long to worship You";
    auto cmp3 = compareSearchCandidates({srcCand("a.example.com", kSong),
                                         srcCand("b.example.com", english)});
    CHECK(cmp3.groups.empty() && cmp3.recommendedIndex == -1);
  }
  {
    // 展示文本清理：杂项行（版权/下载/域名行）与括号拼音去掉，
    // 段落名保留；入池行数按清理后计。
    std::string messy =
        "主歌一\n如鹿（ru lu）切慕溪水\n唯有祢是我心所爱\n"
        "我的灵单单降服于祢\n祢是我的力量盾牌\n"
        "版权所有 © a.example.com\n点击下载 App";
    auto cmp = compareSearchCandidates({srcCand("a.example.com", messy),
                                        srcCand("b.example.com", kSong)});
    CHECK(cmp.groups.size() == 1);
    CHECK(cmp.recommendedText.find("版权") == std::string::npos);
    CHECK(cmp.recommendedText.find("ru lu") == std::string::npos);
  }
  {
    // 入池上限：55 个来源只保留 relScore 最高的 30 个。
    std::vector<SearchCandidate> many;
    for (int i = 0; i < 55; ++i) {
      auto c = srcCand("s" + std::to_string(i) + ".example.com", kSong);
      c.relScore = i;
      many.push_back(c);
    }
    auto cmp = compareSearchCandidates(many);
    CHECK(cmp.poolCandidates == 30);
    int capExcluded = 0;
    for (const auto& e : cmp.excluded)
      if (e.reason == "cap") ++capExcluded;
    CHECK(capExcluded == 25);
    CHECK(cmp.independentSources == 30);
  }
  {
    // 单行相似度（wmLineSim 口径）。
    CHECK(std::fabs(searchTextSimilarity("如鹿切慕溪水", "如鹿切慕溪水") -
                    1.0) < 1e-9);
    CHECK(searchTextSimilarity("如鹿切慕溪水", "完全无关的内容啊") < 0.5);
    CHECK(searchTextSimilarity("", "") == 0.0);  // Electron：空行=0
    CHECK(searchTextSimilarity("有字", "") == 0.0);
    CHECK(searchTextSimilarity("如鹿，切慕溪水。", "如鹿 切慕溪水") == 1.0);
    // 包含（短边>=4）=0.92。
    CHECK(std::fabs(searchTextSimilarity("如鹿切慕", "如鹿切慕溪水啊") -
                    0.92) < 1e-9);
  }

  if (!failures) std::printf("SEARCH TESTS PASSED\n");
  return failures ? 1 : 0;
}
