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
// 备用线路：注入点默认空——生产路由未定案，绝不写死任何生产端点；
// 可经环境变量 LYRICTOOL_SEARCH_BACKUP_BASE 或 QSettings 键
// tqQtSearchBackupBase 注入备用基址，形状照 Electron 备用线路
// GET {base}/web?q=<查询+歌词>&engine=<key>，响应 JSON
// {ok,results:[{title,url,snippet}],error}（index.html L6023 起）。
// 日志纪律：只记引擎/线路/状态码/候选数/耗时，绝不记查询词与正文。
//
// 同步形状：core SearchTransport 是同步回调，本层用 QNetworkAccessManager
// + 局部 QEventLoop 同步等待（整腿超时中止）。在 UI 线程调用时嵌套
// 事件循环仍处理界面事件，暂停/停止按钮可点、请求在 core 阶段边界
// 生效（同线程无竞态）；调用方须防重入（MainWindow 以运行标志守卫）。
#include <QObject>
#include <QString>
#include <optional>
#include "lyriccore/search.hpp"

class QNetworkAccessManager;

class SearchNetClient : public QObject {
  Q_OBJECT
 public:
  struct Config {
    // 备用线路基址，默认空（空 = 不兜底，只直连）。
    QString fallbackBaseUrl;
    int timeoutMs = 15000;  // 每腿超时（中转 TIMEOUT_MS 同为 15s）
    // 0.3.0 多来源：LRCLIB 直连基址（官方免费库，可注入假服务端）；
    // 中央共享歌库基址默认空（生产端点未定案不写死，注入才查）；
    // Musixmatch 密钥本地设置注入，无密钥不查该来源。
    QString lrclibBaseUrl = QStringLiteral("https://lrclib.net");
    QString centralBaseUrl;
    QString musixmatchBaseUrl =
        QStringLiteral("https://api.musixmatch.com/ws/1.1");
    QString musixmatchKey;
  };

  explicit SearchNetClient(QObject* parent = nullptr);

  void setConfig(const Config& config) { config_ = config; }
  Config config() const { return config_; }

  // core 注入点：返回可直接 setTransport 的同步传输函数。
  lyriccore::SearchTransport transport();

  // 四引擎默认配置（直连模板 + 备用基址注入，默认空）。
  // directUrl/fallbackUrl 为模板：%1=编码后查询串（歌名 歌手 歌词），
  // 备用模板另有 %2=引擎 key（baidu/bing/duckduckgo/google）。
  static lyriccore::SearchClient::Config defaultSearchConfig(
      const QString& fallbackBaseUrl, int timeoutMs = 15000);
  // 备用基址来源：环境变量优先，其次 QSettings（settingsDir 空时
  // 用 AppDataLocation/settings.ini，同更新检查口径）；默认空。
  static QString fallbackBaseFromEnvOrSettings(const QString& settingsDir);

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


  // ---- 候选正文抓取 + 多来源（0.3.0 服务批，同步形状同 transport）----
  struct BodyResult {
    bool ok = false;
    QString text;       // 抓到的歌词正文
    QString error;      // 失败说明（受限/需登录/全部线路失败等）
    bool restricted = false;  // 受限来源（不抓正文，提示查看来源）
    int statusCode = 0;
    QString usedRoute;  // direct / backup
  };
  // 点开候选抓正文：直连优先（浏览器头、重定向、charset 解码、
  // core extractLyricsFromHtml）；网络错误/超时/5xx/提取为空才走
  // 备用线路 {base}/fetch?url=（Electron 备用形状，默认空不兜底）；
  // 401/403 明确拒绝不回退。受限来源直接返回 restricted 不发请求。
  BodyResult fetchCandidateBody(const lyriccore::SearchCandidate& candidate);
  // LRCLIB（直连优先、备用 /lrclib 兜底）+ Musixmatch（有密钥才查）
  // + 中央库（基址注入才查）候选，全部有正文、入共识池。
  std::vector<lyriccore::SearchCandidate> fetchExtraSources(
      const lyriccore::SearchQuery& query);
  // 中央库基址/Musixmatch 密钥来源：env 优先，其次 QSettings
  // （tqQtCentralBase / tqQtMusixmatchKey），默认空。
  static QString centralBaseFromEnvOrSettings(const QString& settingsDir);
  static QString musixmatchKeyFromEnvOrSettings(const QString& settingsDir);

 private:
  struct RawResponse { int status = 0; QByteArray body; QByteArray contentType; bool networkError = false; bool timeout = false; };
  RawResponse performGet(const QUrl& url, bool browserHeaders);
  lyriccore::SearchTransportResponse perform(
      const lyriccore::SearchTransportRequest& request);
  Config config_;
  QNetworkAccessManager* nam_ = nullptr;
};
