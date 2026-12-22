#pragma once
// 全网搜索真实 transport（app 层，Qt Network）：实现 core 的
// SearchTransport 注入点。core 只做状态机/解析/共识，本层只发请求、
// 把响应喂 core 解析器（parseSearchHtml 四态判定），不自创判定口径。
//
// URL 口径来源（不自创）：
//   直连四引擎照备用线路中转 worker 的 ENGINES 定义
//   （files/lyric-search-relay/worker.js L335-350）与 Electron 客户端
//   直连（index.html L5860 DDG、L5940 Google）：查询串 = 歌名+歌手
//   再加「 歌词」（Electron wmFetch* 一致口径），百度 rn=10、
//   Bing cn.bing.com+mkt=zh-CN、DDG html.duckduckgo.com/html/、
//   Google num=10&hl=zh-CN。引擎顺序照 Electron WM_RELAY_ENGINES
//   （百度→Bing→DuckDuckGo→Google，index.html L5972）。
//   浏览器头照中转 BROWSER_HEADERS（worker.js L53-66，2026-11-09
//   实测：百度/Bing 反爬只认完整浏览器头，只发 UA 会回验证码/空壳）。
// 线路口径（ARCHITECTURE §9）：直连优先；网络错误/超时/5xx 才由
// core 状态机改走备用线路；401/403 明确拒绝不回退（core 判定）。
// 备用线路默认 = Enzonic 上的普通搜索网页应用 jksearch-hono
// （2026-12-16 实测通：GET /search-check?q= 返回四引擎状态元数据，
// Bing/DDG 有结果、无验证码；它不是监控探针，也不做通用转发）。
// 直连优先，只有直连网络错误/超时/5xx 才走备用；备用确认某引擎
// 可达后客户端直连重试该引擎一次（现部署版不回结果链接，如实报错，
// 不编造候选；升级版服务端见 tools/enzonic-search-app，search-check
// 响应带 links 时客户端直接采信）。配置可改：环境变量
// LYRICTOOL_SEARCH_BACKUP_BASE 或 QSettings tqQtSearchBackupBase
// 覆盖基址，填 off 关闭备用；填自有中转基址则走 Electron 形状
// GET {base}/web?q=<查询+歌词>&engine=<key>。
// 日志纪律：只记引擎/线路/状态码/候选数/耗时，绝不记查询词与正文。
//
// 同步形状：core SearchTransport 是同步回调，本层用 QNetworkAccessManager
// + 局部 QEventLoop 同步等待（整腿超时中止）。在 UI 线程调用时嵌套
// 事件循环仍处理界面事件，暂停/停止按钮可点、请求在 core 阶段边界
// 生效（同线程无竞态）；调用方须防重入（MainWindow 以运行标志守卫）。
#include <QObject>
#include <QString>
#include <atomic>
#include <functional>
#include <optional>
#include "lyriccore/search.hpp"

class QNetworkAccessManager;

class SearchNetClient : public QObject {
  Q_OBJECT
 public:
  struct Config {
    // 备用线路基址，默认 Enzonic 搜索网页应用（见文件头）；空 = 不兜底。
    QString fallbackBaseUrl =
        QStringLiteral("https://jksearch-hono.enzonic.dev");
    int timeoutMs = 15000;  // 每腿超时（中转 TIMEOUT_MS 同为 15s）
    // 0.3.0 多来源：LRCLIB 直连基址（官方免费库，可注入假服务端）；
    // 中央共享歌库基址默认现有中央库 Worker（Electron SS_CENTRAL_DIRECT）；
    // Musixmatch 密钥本地设置注入，无密钥不查该来源。
    QString lrclibBaseUrl = QStringLiteral("https://lrclib.net");
    QString centralBaseUrl =
        QStringLiteral("https://shared.ckaylechou.de5.net");
    QString musixmatchBaseUrl =
        QStringLiteral("https://api.musixmatch.com/ws/1.1");
    QString musixmatchKey;
  };

  explicit SearchNetClient(QObject* parent = nullptr);

  void setConfig(const Config& config) { config_ = config; }
  Config config() const { return config_; }

  // core 注入点：返回可直接 setTransport 的同步传输函数。
  lyriccore::SearchTransport transport();

  // 四引擎默认配置（直连模板 + 备用基址，默认 Enzonic 搜索应用）。
  // directUrl/fallbackUrl 为模板：%1=编码后查询串（歌名 歌手 歌词），
  // 备用模板另有 %2=引擎 key（baidu/bing/duckduckgo/google）。
  static lyriccore::SearchClient::Config defaultSearchConfig(
      const QString& fallbackBaseUrl, int timeoutMs = 15000);
  // 备用基址来源：环境变量优先，其次 QSettings（settingsDir 空时
  // 用 AppDataLocation/settings.ini，同更新检查口径）；默认空。
  static QString fallbackBaseFromEnvOrSettings(const QString& settingsDir);
  static QString defaultFallbackBase();
  static QString defaultCentralBase();
  // Enzonic 搜索应用基址判定（走 /search-check 形状而非中转 /web）。
  static bool isEnzonicSearchBase(const QString& base);
  // /search-check 响应 -> 传输响应：captcha 记受限；带 links 时采信
  // 候选；只有元数据时 error 含标记 enzonic-alive-no-links（perform
  // 据此直连重试一次）。离线单测直接验。
  static lyriccore::SearchTransportResponse mapEnzonicSearchCheck(
      lyriccore::SearchEngineKind kind, int statusCode,
      const QByteArray& body);

  // ---- 纯函数（离线单测直接验，不发网络）----
  static std::optional<lyriccore::SearchEngineKind> kindFromName(
      const QString& engineName);
  static QString engineKey(lyriccore::SearchEngineKind kind);
  static QString engineLabel(lyriccore::SearchEngineKind kind);
  // 直连 URL 模板（%1 占位），口径见文件头。
  static QString directUrlTemplate(lyriccore::SearchEngineKind kind);
  // 查询串：歌名+歌手（core queryString）+「 歌词」。
  static QString queryText(const lyriccore::SearchQuery& query);
  static QString buildUrl(const QString& urlTemplate,
                          const lyriccore::SearchQuery& query,
                          lyriccore::SearchEngineKind kind);
  // 响应 → core 传输响应：直连走 parseSearchHtml 四态
  // （Results/Empty 正常返回；Blocked 记 restricted、无候选；
  // HttpError 原样状态码）；备用线路走 /web JSON 形状。
  // networkError/timeout 由调用方（真实请求层）置位后传入。
  static lyriccore::SearchTransportResponse mapResponse(
      lyriccore::SearchEngineKind kind, lyriccore::SearchRoute route,
      int statusCode, const QByteArray& body, bool networkError,
      bool timeout);


  // ---- 每来源状态（批3-C）：引擎之外的来源（LRCLIB/Musixmatch/
  // 中央库/正文抓取）也逐来源报成功/无结果/超时/验证码/受限/失败
  // 原因，不再静默。kind 取值：ok/empty/timeout/captcha/restricted/
  // http/network/parse-empty/cancelled/skipped。count=采信候选数，
  // filtered=因垃圾/不相关被过滤数，route=direct/backup，
  // detail=给用户看的补充（下一步/过滤原因，不含查询词与正文）。
  struct SourceStatus {
    QString source;
    QString kind;
    int count = 0;
    int filtered = 0;
    int statusCode = 0;
    QString route;
    QString detail;
  };
  using SourceStatusCallback = std::function<void(const SourceStatus&)>;
  // 状态行文案（中文源文案，界面经动态翻译层渲染；离线单测直接验）。
  static QString sourceStatusLine(const SourceStatus& status);

  // ---- 取消（批3-C，与现有暂停/停止机制协调）----
  // 现有机制：core SearchClient::requestStop 在引擎阶段边界生效。
  // 本令牌补上阶段内与阶段后（额外来源/自动抓正文）的取消：在途
  // 请求约 100ms 内中止，后续来源不再发起。MainWindow 的停止按钮
  // 同时调 core requestStop 与本 requestCancel；新搜索开始时
  // resetCancel。暂停仍只在引擎边界（额外来源段暂停=停止后重搜，
  // 不假装可续）。
  void requestCancel() { cancelRequested_.store(true); }
  void resetCancel() { cancelRequested_.store(false); }
  bool cancelRequested() const { return cancelRequested_.load(); }

  // ---- 垃圾过滤 / 正文去污染 / 额外来源相关性（纯函数，离线验）----
  // core 相关性过滤之外的垃圾：搜索引擎首页/搜索页、词典百科、
  // 单字页、歌词合集/歌单/全部歌曲等列表页、登录/下载页。
  // 视频页不算垃圾（保留候选，只是不自动抓正文）。
  static bool isJunkSearchCandidate(
      const lyriccore::SearchCandidate& candidate);
  static std::vector<lyriccore::SearchCandidate> filterJunkCandidates(
      const std::vector<lyriccore::SearchCandidate>& candidates,
      int* filteredCount = nullptr);
  // 额外来源（LRCLIB/中央库等有正文候选）入池前核对标题/歌手与
  // 查询是否相符，错歌不入池、不凑共识配额。reason 给过滤原因。
  static bool candidateMatchesQuery(
      const lyriccore::SearchQuery& query,
      const lyriccore::SearchCandidate& candidate,
      QString* reason = nullptr);
  // 正文去污染：整页转文本后按歌名定位歌词块、截掉相关推荐/评论/
  // 导航等尾部与头部杂项；清理后不足 4 行返回空（不拿污染冒充）。
  static QString cleanFetchedBodyText(const QString& text,
                                      const QString& title = QString(),
                                      const QString& artist = QString());
  // 正文提取：优先歌词容器（class/id/data 属性含 lyric/lrc 等），
  // 其次 core 整页提取，再走 cleanFetchedBodyText 去污染。
  static QString extractBodyText(const QString& html, const QString& url,
                                 const QString& title = QString(),
                                 const QString& artist = QString());
  // 验证码墙组合信号：裸 captcha 一词（正常页脚本常见）不算，
  // 须强短语或 captcha+verify/challenge/robot 等组合（同 core
  // 搜索页判定口径，修 S12 误报）。
  static bool looksLikeCaptchaWall(const QString& html);
  static bool looksLikeLoginWall(const QString& html);

  // ---- 候选正文抓取 + 多来源（0.3.0 服务批，同步形状同 transport）----
  struct BodyResult {
    bool ok = false;
    QString text;       // 抓到的歌词正文
    QString error;      // 失败说明（受限/需登录/全部线路失败等）
    bool restricted = false;  // 受限来源（不抓正文，提示查看来源）
    int statusCode = 0;
    QString usedRoute;  // direct / backup
    // 登录后抓取：穷尽直连+备用仍无正文且命中登录门时才为 true。
    bool needsLogin = false;
    QString loginUrl, loginName;
    // 失败差异化（1.1.1）：restricted/no-url/http/timeout/network/
    // captcha/login-wall/parse-empty/backup；host 为来源域名。
    // 界面与日志共用此分类拼每来源原因+下一步。
    QString failureKind;
    QString host;
    // 双腿分别记录（批3-C，修 S12 原因与状态码对不上）：最终
    // failureKind/statusCode 取决定结果的那条腿，detail 拼双腿说明。
    QString directFailureKind, backupFailureKind;
    int directStatusCode = 0, backupStatusCode = 0;
    QString detail;
    bool cancelled = false;
  };
  // 会话 Cookie：用户在系统浏览器登录后手动粘贴 Cookie 头，
// 只存内存（不落盘、不进日志），关程序即失效；凭据本身从不经过本工具。
  bool setSessionCookie(const QString& url, const QString& cookieHeader);
  bool hasSessionCookie(const QString& url) const;
  void clearSessionCookies() { sessionCookies_.clear(); }
  // 点开候选抓正文：直连优先（浏览器头、重定向、charset 解码、
  // core extractLyricsFromHtml）；网络错误/超时/5xx/提取为空才走
  // 自有中转备用 {base}/fetch?url=（Enzonic 搜索应用无此端点、不调用）；
  // 401/403 明确拒绝不回退。受限来源直接返回 restricted 不发请求。
  BodyResult fetchCandidateBody(const lyriccore::SearchCandidate& candidate,
                                const QString& queryTitle = QString(),
                                const QString& queryArtist = QString());
  // LRCLIB（直连优先、备用 /lrclib 兜底）+ Musixmatch（有密钥才查）
  // + 中央库（基址注入才查）候选，全部有正文、入共识池。
  std::vector<lyriccore::SearchCandidate> fetchExtraSources(
      const lyriccore::SearchQuery& query);
  // 同上 + 每来源状态（完成一个来源即回调一个，实时呈现；含
  // skipped/cancelled/empty/timeout/captcha/http/network 与过滤数）。
  // 候选入池前核对标题/歌手相关性，错歌过滤并计数说明。
  struct ExtraSourcesResult {
    std::vector<lyriccore::SearchCandidate> candidates;
    std::vector<SourceStatus> statuses;
    bool cancelled = false;
  };
  ExtraSourcesResult fetchExtraSourcesDetailed(
      const lyriccore::SearchQuery& query,
      const SourceStatusCallback& onStatus = nullptr);
  // 中央库基址/Musixmatch 密钥来源：env 优先，其次 QSettings
  // （tqQtCentralBase / tqQtMusixmatchKey，后者经 secret_store
  // 受保护存储、旧明文读到即迁移），默认空。
  static QString centralBaseFromEnvOrSettings(const QString& settingsDir);
  static QString musixmatchKeyFromEnvOrSettings(const QString& settingsDir);

 private:
  struct RawResponse { int status = 0; QByteArray body; QByteArray contentType; bool networkError = false; bool timeout = false; bool cancelled = false; };
  RawResponse performGet(
      const QUrl& url, bool browserHeaders,
      const std::map<QString, QString>& extraHeaders = {});
  RawResponse performGetOnce(
      const QUrl& url, bool browserHeaders,
      const std::map<QString, QString>& extraHeaders);
  lyriccore::SearchTransportResponse perform(
      const lyriccore::SearchTransportRequest& request);
  lyriccore::SearchTransportResponse performOnce(
      const lyriccore::SearchTransportRequest& request);
  Config config_;
  std::atomic<bool> cancelRequested_{false};
  QNetworkAccessManager* nam_ = nullptr;
  std::map<QString, QString> sessionCookies_;  // host -> Cookie 头（仅内存）
};
