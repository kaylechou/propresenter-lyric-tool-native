#pragma once
// 全网搜索模块（core 层，纯 C++17、零 Qt 依赖、零真实网络依赖）。
//
// 线路口径（与 app/translate_client.hpp 一致）：
//   1. 先直连；只有网络错误 / 超时 / 服务端 5xx 才改走备用线路；
//   2. 提供方明确拒绝（401 / 403）立即失败、不回退；
//   3. 默认不启用任何生产端点：Config 默认无引擎、无地址、无密钥，
//      调用方显式配置后才可能发请求（本层不写死生产配置）。
// 界面文案口径：只用「备用线路 / 网络工具」等过审叫法。
// 日志口径：本层不写日志；调用方如需记录，只记线路、状态码、候选数，
// 绝不记歌名/歌手查询词与歌词正文。
//
// 停止/暂停/继续（1.8.1 口径）：非瞬时取消——请求只登记标志，
// 在阶段边界生效（一个引擎查询为一个阶段，其后是比对阶段），
// 当前阶段跑完才停/暂停，不打断在途请求。
//
// 结果比对：只返回推荐文本与差异/高亮标记（副本），
// 绝不直接改动用户现有文本，是否采用由用户在界面上决定。
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace lyriccore {

// ---- 查询与候选 ----

struct SearchQuery {
  std::string title;   // 歌名（可空，但与 artist 至少一项非空）
  std::string artist;  // 歌手（可空）
  // 拼给引擎的查询串：歌名 + 空格 + 歌手（空项跳过）。
  std::string queryString() const;
};

struct SearchCandidate {
  std::string title;    // 结果标题
  std::string snippet;  // 摘要
  std::string source;   // 来源（引擎名或站点名；空时由本层填引擎名）
  std::string url;      // 来源链接（可空）
  std::string text;     // 抓到的正文文本（可空；无正文不进共识比对池）
  bool needsFetch = false;  // 网页搜索结果：只有标题/摘要，点开才抓正文
  double relScore = 0.0;    // 相关性分（共识池超上限时按此保留，见下）
};

// ---- 搜索引擎结果页 HTML 解析（离线纯函数，不发网络请求）----
// 口径来源（2026-12-16 实读，样本与差异见 SEARCH_ALIGN.md）：
//   DuckDuckGo / Google：Electron 客户端直连解析（wmParseDDGHtml /
//     wmParseGoogleHtml，封顶 5 条）；
//   Bing / 百度：Electron 客户端无直连解析器，走备用线路中转解析
//     （lyric-search-relay worker 的 parseBing / parseBaidu，封顶 10 条）。
// 拦截判定以 Electron 客户端 wmBlockedPageInfo 的硬信号为准
// （裸 captcha 只在 Google 计拦截，其余引擎须组合信号，防正常页脚本
// 里的 captcha 一词误判），再叠加各引擎专有信号（百度安全验证、
// Bing challenge.aspx、DDG anomaly、Google enablejs/consent 等）
// 与 HTTP 429/403/503。拦截页一律不返回候选（先判拦截、后解析）。
enum class SearchEngineKind { Bing, DuckDuckGo, Baidu, Google };

enum class SearchPageVerdict {
  Results,    // 解析出 >=1 条候选
  Empty,      // 干净的 0 条（无结果页/空壳页，不是受限）
  Blocked,    // 验证码/拦截/限流页（blockedKind 给出信号类别）
  HttpError,  // 非 2xx 且非拦截状态码，候选不采信
};

struct SearchParseResult {
  SearchPageVerdict verdict = SearchPageVerdict::Empty;
  // Blocked 时的信号类别：consent / enablejs / captcha / attention /
  // login / http（429/403/503）；其余 verdict 为空。
  std::string blockedKind;
  std::vector<SearchCandidate> candidates;  // needsFetch=true、text 为空
};

// 拦截信号判定（公开以便传输层复用同一口径）：返回 blockedKind，
// 空串 = 未命中拦截。statusCode 传 0 表示未知（只看页面内容）。
std::string searchBlockedKind(SearchEngineKind engine,
                              const std::string& html, int statusCode = 0);
// 解析结果页。maxResults=0 用各引擎 Electron 封顶（Bing/百度 10、
// DDG/Google 5）；备用线路中转口径四引擎均为 10，调用方可显式传 10。
SearchParseResult parseSearchHtml(SearchEngineKind engine,
                                  const std::string& html,
                                  int statusCode = 0,
                                  std::size_t maxResults = 0);
// HTML 实体解码（单遍：&amp;lt; 只解成字面 &lt;，不二次解码）。
std::string decodeSearchHtmlEntities(const std::string& text);

// ---- 线路与传输（可注入，便于离线假服务端测试）----

enum class SearchRoute { Direct, Fallback };  // 直连 / 备用线路

struct SearchEngineConfig {
  std::string name;          // 引擎名，如 "Bing"（仅标识，不含生产地址）
  std::string directUrl;     // 直连地址（空 = 该引擎无直连）
  std::string fallbackUrl;   // 备用线路地址（空 = 不兜底）
  bool enabled = true;
};

struct SearchTransportRequest {
  SearchRoute route = SearchRoute::Direct;
  std::string engine;  // 引擎名
  std::string url;     // 本腿地址（来自配置，原样透传给传输层）
  SearchQuery query;
  int timeoutMs = 15000;
};

struct SearchTransportResponse {
  int statusCode = 0;        // HTTP 状态码；0 = 无响应
  bool networkError = false; // 连接失败等网络层错误
  bool timeout = false;      // 超时
  bool restricted = false;   // 引擎受限（验证码/限流页等，由传输层判定）
  std::vector<SearchCandidate> candidates;
  std::string error;         // 失败说明（不含查询词/正文）
};

// 传输层：app 层用真实网络实现，测试注入离线假服务端。
// 回调内可调用 SearchClient::requestPause/requestStop（阶段边界生效）。
using SearchTransport =
    std::function<SearchTransportResponse(const SearchTransportRequest&)>;

// ---- 状态机 ----

enum class SearchState {
  Idle,            // 未开始
  Running,         // 运行中
  PauseRequested,  // 已请求暂停，当前阶段跑完后暂停
  Paused,          // 已暂停（阶段边界），可继续
  StopRequested,   // 已请求停止，当前阶段跑完后停止
  Stopped,         // 已停止（保留已得部分结果，不可继续，只能重新搜索）
  Completed,       // 全部阶段完成
  Failed,          // 未配置/查询无效/全部引擎失败
};

enum class SearchStage {
  None,
  QueryingEngine,  // 查询某个引擎（每个引擎一个阶段）
  Comparing,       // 多来源比对（最后一个阶段）
  Finished,
};

// 阶段边界通知（进入阶段前调用）；回调内可请求暂停/停止，
// 该请求在进入本阶段前即生效（本阶段不再执行）。
using SearchProgressCallback =
    std::function<void(SearchStage stage, std::size_t engineIndex,
                       const std::string& engineName)>;
// 每引擎阶段完成回调（1.1.1 动态提示）：该引擎结果（成功/受限/
// 超时/失败/相关条数/过滤条数）+ 合并后相关候选总数 + 变体轮次。
struct SearchEngineResult;
using SearchEngineDoneCallback =
    std::function<void(const SearchEngineResult& result,
                       std::size_t mergedCandidates, int variantRounds)>;

struct SearchEngineResult {
  std::string engine;
  std::vector<SearchRoute> attemptedRoutes;  // 实际尝试过的线路（顺序）
  std::optional<SearchRoute> routeUsed;      // 成功所用线路（失败为空）
  int statusCode = 0;                        // 最后一腿状态码
  bool restricted = false;                   // 该引擎是否受限
  bool ok = false;
  std::string error;
  std::vector<SearchCandidate> candidates;   // 该引擎候选（未去重）
  int filteredCandidates = 0;  // 相关性过滤丢弃的垃圾条数（1.1.1）
  // 结构化失败分类（批4集成 S11）：ok/empty/restricted/timeout/
  // network/rejected/http/cancelled。界面按此分档，不再靠中文
  // error 子串猜超时/取消（文案改动即误判的脆弱口径）。
  std::string failureKind;
};

// ---- 结果比对（只推荐，不改用户文本）----

struct SearchLineMark {
  std::size_t lineIndex = 0;  // 推荐文本中的行号（非空行计数）
  std::string text;           // 该行原文
  bool consensus = false;     // true=多来源一致；false=仅推荐来源有此行（界面高亮）
};

enum class SearchDiffKind {
  OnlyInCandidate,       // 该候选有、推荐文本没有的行
  MissingFromCandidate,  // 推荐文本有、该候选没有的行
};

struct SearchLineDiff {
  SearchDiffKind kind = SearchDiffKind::OnlyInCandidate;
  std::string text;
};

// 一个共识组：>=2 个独立来源（不同域名）聚到一起才成组。
struct SearchConsensusGroup {
  int no = 0;                 // 组号（按成组先后，Electron 口径）
  std::string kind;           // "same"=相同 / "sim"=相近
  std::vector<int> memberIndices;   // 候选下标
  std::vector<std::string> domains; // 独立来源（域名或来源名，去重保序）
  int representativeIndex = -1;     // 代表候选（推荐文本取自它）
  int totalKeys = 0;                // 全组行键总数（选主组平局判据）
  int maxLines = 0;                 // 组内最多行数
};

struct SearchExcludedCandidate {
  int index = -1;
  std::string reason;  // notext=无正文 / short=行数不足 / cap=超池上限
};

struct SearchComparison {
  // 推荐候选下标：主共识组代表；仅一个来源入池时为该来源（未交叉
  // 验证，singleSource=true）；多来源未成共识时为 -1（不硬推）。
  int recommendedIndex = -1;
  std::string recommendedText;  // 推荐复制文本（副本，用户确认后才采用）
  double confidence = 0.0;      // 主组独立来源数 / 入池来源数（单源为 0）
  std::vector<double> scores;   // 每候选与其它入池候选的最高行键 Jaccard
  std::vector<std::vector<double>> similarity;  // 两两行键 Jaccard 矩阵
  std::vector<SearchLineMark> lineMarks;        // 推荐文本逐行高亮标记
  // 每候选相对推荐文本的行级差异（推荐候选自身为空）。
  std::vector<std::vector<SearchLineDiff>> differences;
  // ---- Electron 共识口径（wmConsensus*）----
  std::vector<SearchConsensusGroup> groups;  // 全部共识组（>=2 独立来源）
  int recommendedGroup = -1;   // 主组在 groups 中的下标；无共识为 -1
  int secondGroup = -1;        // 规模相近的第二组下标；无为 -1
  int independentSources = 0;  // 主组独立来源数（单源时为 1）
  bool singleSource = false;   // 仅一个来源入池，未经交叉验证
  std::size_t totalCandidates = 0;   // 全部候选数
  std::size_t textCandidates = 0;    // 有正文的候选数
  std::size_t pendingCandidates = 0; // 无正文、待抓取的候选数
  std::size_t poolCandidates = 0;    // 实际入池比对数
  std::vector<SearchExcludedCandidate> excluded;  // 未入池及原因
  // ---- 跨语言比对（增量批）：不同语言不合并共识（译文不是同一文本，
  // 不虚增 confidence），只给结构关联供界面提示「疑似同一首的另一语言版」。
  struct CrossLanguagePair {
    int a = -1, b = -1;          // 候选下标
    std::string langA, langB;    // zh-CN/en/ja/ko/...
    double score = 0.0;          // 结构分 0..1（行数比+重复行型+共享拉丁词）
    std::string kind;            // "structural"
  };
  std::vector<CrossLanguagePair> crossLanguagePairs;
  std::vector<std::string> languages;  // 入池语言（去重保序）
};

// 共识增量会话：候选分批到达（网页→多来源→点开抓正文）时增量入池，
// 去重（同 URL 同正文 / 同来源同正文）后重算；返回本批增量信息，
// 界面据此只刷新推荐区。replaceText 用于无正文候选抓到正文后原地更新。
struct SearchConsensusDelta {
  int added = 0, duplicates = 0, updated = 0;
  bool recommendationChanged = false;
  SearchComparison comparison;
};
class SearchConsensusSession {
 public:
  void reset();
  SearchConsensusDelta addCandidates(
      const std::vector<SearchCandidate>& batch);
  // 按下标更新正文（抓取到达）；下标无效返回空 delta（comparison 为现状）。
  SearchConsensusDelta replaceText(std::size_t index, const std::string& text);
  const std::vector<SearchCandidate>& candidates() const { return candidates_; }
  const SearchComparison& comparison() const { return comparison_; }
 private:
  std::vector<SearchCandidate> candidates_;
  SearchComparison comparison_;
  int lastRecommended_ = -2;
  std::string lastRecommendedText_;
};

// 单行相似度 0..1（Electron wmLineSim）：归一化（全角转半角、繁转简、
// 去 PUNCT_RE 标点与空白、转小写）后，相等=1、包含（短边>=4）=0.92、
// 其余为字符二元组集合 Dice 与编辑距离比的平均；任一为空=0。
double searchTextSimilarity(const std::string& a, const std::string& b);
// 共识行键（Electron wmConsensusKey）：全角转半角→繁转简（内置字表
// 兜底口径）→去标点空白转小写。公开以便界面/单测复用同一口径。
std::string searchConsensusLineKey(const std::string& line);
// 多来源共识比对（Electron wmConsensus* 口径）：
//   入池：有正文、解析后歌词行 >=4（段落名/杂项行不计）、行键 >=4，
//         每源最多取前 300 行键；入池 >50 时按 relScore 保留 30。
//   聚类：同语言两两比对，行键多重集 Jaccard >=0.9 记相同、>=0.6
//         记相近、>=0.3 且对称整体相似 >=0.75 记相近、短边被长边
//         包含 >=0.9（短边>=4 行）记相近；并查集合并成组。
//   选组：>=2 独立来源才成共识组；主组按独立来源数→行键总数→组号
//         选，第二组须独立来源数 >= 主组-1 才提示对比。
//   代表：片段（行数 < 组内最多 60%，或 Musixmatch 且非最长）靠后，
//         其余取行数多者，平局按来源序 LRCLIB<Musixmatch<网页。
// 入参只读，返回推荐副本与差异标记，不改动任何入参/用户文本；
// 推荐只供复制/查看，进文档仍须用户确认（只推荐、不覆盖）。
SearchComparison compareSearchCandidates(
    const std::vector<SearchCandidate>& candidates);

// 受限提示判定：候选 < 3 且确有引擎受限才提示（两者缺一不提示）。
bool shouldShowSearchRestrictedHint(std::size_t candidateCount,
                                    bool anyEngineRestricted);

// ---- 相关性过滤与查询变体（1.1.1 真机修复）----
// 背景：歌名「你使一切都更新」歌手「约书亚乐团」时 Bing 直连回百度
// 首页/汉典单字等垃圾、无正文无共识；Enzonic/DDG 回 mulanci 等
// 「一切都更新 歌词 - 约书亚乐团」好结果。规则：
//   1. 搜索引擎首页/词典/百科/单字页等无关结果一律丢弃（域名+标题）；
//   2. 候选标题/摘要须含歌名核心（全名、去首字你/祢、去「你使/祢使」
//      类代词+动词前缀后的核心，如「一切都更新」；简繁互转、你/祢
//      等价比对），或含歌手且带歌词/lyrics 字样；
//   3. 全过滤时不硬留垃圾（返回空，靠变体重试/其它引擎）。
// 已有正文的候选（LRCLIB/中央库等）不走此过滤（其标题为歌曲元数据，
// 由来源 API 按歌名歌手查询）；本函数只判无正文网页候选。
double searchCandidateRelevance(const SearchQuery& query,
                                const SearchCandidate& candidate);
bool isRelevantSearchCandidate(const SearchQuery& query,
                               const SearchCandidate& candidate);
// 过滤+按相关性分稳定排序（分高在前，供自动抓正文取前 N）；
// filteredCount 非空时回填被丢弃条数。
std::vector<SearchCandidate> filterRelevantSearchCandidates(
    const SearchQuery& query,
    const std::vector<SearchCandidate>& candidates,
    int* filteredCount = nullptr);
// 查询变体（不含原查询、去重、保序）：你↔祢、繁体歌名歌手、
// 简体歌名歌手、引号精确歌名。相关候选不足时逐轮重试。
std::vector<SearchQuery> searchQueryVariants(const SearchQuery& query);

// ---- 搜索结果 ----

struct SearchOutcome {
  SearchState state = SearchState::Idle;
  std::vector<SearchCandidate> candidates;  // 合并去重后的候选
  std::vector<SearchEngineResult> engineResults;
  bool anyEngineRestricted = false;
  bool restrictedHint = false;  // 见 shouldShowSearchRestrictedHint
  int filteredCandidates = 0;   // 相关性过滤丢弃总数（界面如实说明）
  int variantRounds = 0;        // 实际跑的查询变体轮数（你/祢、简繁、引号）
  std::optional<SearchComparison> comparison;  // 比对阶段完成后有值
  std::string error;  // Failed 时的说明（过审叫法，不含查询词）
};

// ---- 客户端 ----

class SearchClient {
 public:
  struct Config {
    // 默认空：不启用任何生产端点。Enzonic 搜索路由等备用线路候选
    // 待生产路由定案后由 app 层注入，此处不写死地址/密钥。
    std::vector<SearchEngineConfig> engines;
    int timeoutMs = 15000;  // 每腿超时（透传给传输层）
    // 相关候选少于此数且有「零相关」引擎（回垃圾/空结果）时，
    // 用查询变体对那些引擎逐轮重试（受限/401/403 引擎不重试，
    // 已有相关结果的引擎不重复打）；最多 maxVariantRounds 轮。
    std::size_t minRelevantCandidates = 3;
    int maxVariantRounds = 3;
  };

  SearchClient() = default;
  explicit SearchClient(Config config) : config_(std::move(config)) {}

  void setConfig(Config config) { config_ = std::move(config); }
  const Config& config() const { return config_; }
  void setTransport(SearchTransport transport) {
    transport_ = std::move(transport);
  }
  void setProgressCallback(SearchProgressCallback callback) {
    progress_ = std::move(callback);
  }
  void setEngineDoneCallback(SearchEngineDoneCallback callback) {
    engineDone_ = std::move(callback);
  }

  // 开始一次搜索（同步跑阶段循环；暂停/停止在阶段边界生效后返回）。
  // 运行中/暂停中调用不启动新搜索，返回当前快照。
  // 完成后（Completed/Stopped/Failed）可再次调用，重置上次结果。
  SearchOutcome search(const SearchQuery& query);
  // 继续已暂停的搜索；非 Paused 状态返回当前快照、不做任何事。
  SearchOutcome resume();
  // 请求暂停/停止：运行中只登记标志，当前阶段跑完才生效；
  // 暂停中请求停止则在该阶段边界直接转 Stopped。
  // 返回是否被接受（Idle/终态返回 false）。
  bool requestPause();
  bool requestStop();

  SearchState state() const { return state_; }
  SearchOutcome outcome() const;  // 当前快照（不推进阶段）

  // 线路判定（公开以便 app 层与单测复用同一口径）：
  // 只有网络错误/超时/5xx 才允许改走备用线路。
  static bool isFallbackEligible(const SearchTransportResponse& response);
  // 401/403 为提供方明确拒绝，绝不回退。
  static bool isExplicitRejection(const SearchTransportResponse& response);

 private:
  SearchOutcome runLoop();
  SearchEngineResult queryEngine(const SearchEngineConfig& engine,
                                 const SearchQuery& query);
  void rebuildMergedCandidates();
  bool settleAtBoundary();  // 边界结算暂停/停止；true=应退出循环
  // 变体重试阶段推进：返回 false 表示无更多变体阶段（或已达标）。
  bool advanceVariantStage();

  Config config_;
  SearchTransport transport_;
  SearchProgressCallback progress_;
  SearchEngineDoneCallback engineDone_;

  SearchState state_ = SearchState::Idle;
  SearchQuery query_;
  std::vector<SearchEngineConfig> activeEngines_;  // 本次启用的引擎
  std::size_t nextEngine_ = 0;
  bool comparingDone_ = false;
  bool pauseRequested_ = false;
  bool stopRequested_ = false;
  std::vector<SearchEngineResult> engineResults_;
  std::vector<SearchCandidate> candidates_;
  std::optional<SearchComparison> comparison_;
  std::string error_;
  // 变体重试状态（阶段边界可暂停/停止，resume 续跑同一轮次）。
  std::vector<SearchQuery> variants_;
  std::size_t nextVariant_ = 0;
  std::vector<std::size_t> variantEngines_;  // 本轮待查引擎下标
  std::size_t nextVariantEngine_ = 0;
  int variantRounds_ = 0;
};


// ---- 候选正文抓取与多来源候选（0.3.0 服务批）----
// 正文提取（离线纯函数）：剥 script/style/nav/header/footer/aside，
// br/p/div/li/tr/h* 换行，实体解码，折叠空行；Musixmatch 页优先取
// lyrics__content__ok 容器。提取不到歌词行返回空（调用方降级提示，
// 不拿片段冒充正文）。口径对齐 Electron wmExtractLyricsFromPage /
// wmStreamMusixmatch 的可离线部分；登录墙/受限判定见下。
std::string extractLyricsFromHtml(const std::string& html,
                                  const std::string& url = "");
// 受限来源（Apple Music / LyricFind 等不抓正文）：返回类别，空=可抓。
std::string restrictedCandidateKind(const std::string& url);
// LRCLIB 搜索响应（数组，plainLyrics）-> 有正文候选（Electron
// wmLrclibCandidates 口径：无 plainLyrics 跳过、按 id 去重）。
// 备用线路形状 {ok,results:[{title,artist,lyrics,sourceUrl}]} 同样接受。
std::vector<SearchCandidate> parseLrclibCandidates(
    const std::string& json, const std::string& sourceLabel,
    const std::string& fallbackTitle = "", const std::string& url = "");
// Musixmatch API 响应 message.body.lyrics.lyrics_body -> 候选；
// 剥离其自带版权声明尾行（Electron 口径）。无正文返回空。
std::vector<SearchCandidate> parseMusixmatchCandidates(
    const std::string& json, const std::string& fallbackTitle = "",
    const std::string& fallbackArtist = "");
// 中央共享歌库搜索响应：数组或 {ok,results|items|songs:[{id,title,
// artist,lyrics|text}]} -> 有正文候选，来源标中央库（入共识池）。
std::vector<SearchCandidate> parseCentralCandidates(
    const std::string& json, const std::string& sourceLabel);
// 中央库 /search?q= 列表项（Electron ssCentralNormSearch 口径：只有
// id/title/artist 等元数据、无正文；正文须再 GET /song?id=）。
struct CentralSongRef {
  std::string id, title, artist;
};
std::vector<CentralSongRef> parseCentralSearchList(const std::string& json);
// 中央库 /song?id= 响应 -> 有正文候选（{lyrics} / {song:{...}} /
// {ok,result:{...}} 等形状）；无正文返回空。
std::vector<SearchCandidate> parseCentralSong(
    const std::string& json, const std::string& sourceLabel,
    const std::string& fallbackTitle = "");

// ---- 登录后抓取（第二档，Electron wmTier2* 口径）----
// 穷尽技术手段才弹登录：直连与备用线路都已试（或备用不可用）、仍无
// 正文、且命中登录墙/已知登录源/401/403 时才允许提示登录。
struct LoginSourceInfo {
  std::string key, name, domain, loginUrl;
};
std::optional<LoginSourceInfo> loginSourceForUrl(const std::string& url);
bool isLoginWallHtml(const std::string& html);
struct LoginGateInput {
  bool directTried = false;
  bool backupTriedOrUnavailable = false;
  bool hasText = false;
  bool restrictedKind = false;  // Apple/LyricFind 等不抓类，永不弹登录
  int statusCode = 0;
  bool loginWall = false;
  bool knownLoginSource = false;
};
bool shouldOfferLogin(const LoginGateInput& in);

}  // namespace lyriccore
