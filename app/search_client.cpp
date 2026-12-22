// 全网搜索真实 transport 实现。URL/浏览器头/备用形状来源见 .hpp 文件头。
#include "search_client.hpp"

#include "network_watch.hpp"
#include "secret_store.hpp"

#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QStandardPaths>
#include <QStringConverter>
#include <QTimer>
#include <QUrl>

Q_LOGGING_CATEGORY(lcSearch, "lyric.search")

namespace {
using lyriccore::SearchEngineKind;
using lyriccore::SearchRoute;
using lyriccore::SearchTransportResponse;

// 浏览器头照中转 BROWSER_HEADERS（worker.js L53-66）。
// Accept-Encoding 不手工声明：Qt Network 自动协商并解压 gzip/deflate，
// 手工声明 br 会拿到 Qt 解不了的 Brotli 正文。
void applyBrowserHeaders(QNetworkRequest& request) {
  request.setRawHeader(
      "User-Agent",
      "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
      "(KHTML, like Gecko) Chrome/126.0.0.0 Safari/537.36");
  request.setRawHeader(
      "Accept",
      "text/html,application/xhtml+xml,application/xml;q=0.9,"
      "image/avif,image/webp,image/apng,*/*;q=0.8");
  request.setRawHeader("Accept-Language", "zh-CN,zh;q=0.9,en;q=0.8");
  request.setRawHeader("Sec-Fetch-Dest", "document");
  request.setRawHeader("Sec-Fetch-Mode", "navigate");
  request.setRawHeader("Sec-Fetch-Site", "none");
  request.setRawHeader("Sec-Fetch-User", "?1");
  request.setRawHeader("Sec-CH-UA",
                       "\"Not/A)Brand\";v=\"8\", \"Chromium\";v=\"126\", "
                       "\"Google Chrome\";v=\"126\"");
  request.setRawHeader("Sec-CH-UA-Mobile", "?0");
  request.setRawHeader("Sec-CH-UA-Platform", "\"Windows\"");
  request.setRawHeader("Upgrade-Insecure-Requests", "1");
}

// 正文解码：优先响应头 charset，其次 UTF-8；UTF-8 解出大量替换符
// 时回落 GB18030（百度旧页形态）。解析器吃 UTF-8 std::string。
std::string decodeBody(const QByteArray& body, const QByteArray& contentType) {
  QString charset;
  const int pos = contentType.toLower().indexOf("charset=");
  if (pos >= 0) {
    charset = QString::fromLatin1(contentType.mid(pos + 8))
                  .split(QLatin1Char(';'))
                  .first()
                  .trimmed()
                  .remove(QLatin1Char('"'));
  }
  if (!charset.isEmpty() &&
      charset.compare(QStringLiteral("utf-8"), Qt::CaseInsensitive) != 0) {
    auto decoder = QStringDecoder(charset.toLatin1().constData());
    if (decoder.isValid()) return QString(decoder.decode(body)).toUtf8().toStdString();
  }
  QString text = QString::fromUtf8(body);
  if (text.count(QChar(0xFFFD)) > 8) {
    auto gb = QStringDecoder("GB18030");
    if (gb.isValid()) {
      const QString alt = QString(gb.decode(body));
      if (alt.count(QChar(0xFFFD)) < text.count(QChar(0xFFFD))) text = alt;
    }
  }
  return text.toUtf8().toStdString();
}

bool hostIsOrSub(const QString& host, const char* domain) {
  const QString d = QString::fromLatin1(domain);
  return host == d || host.endsWith(QLatin1Char('.') + d);
}
// 归一化比对串（app 层轻量版）：去空白标点、英文小写、祢→你。
// 繁简等价由 core searchCandidateRelevance 兜底，本层只做标题核对。
QString normForMatch(QString s) {
  s = s.toLower();
  s.replace(QStringLiteral("祢"), QStringLiteral("你"));
  s.replace(QStringLiteral("禰"), QStringLiteral("你"));
  QString out;
  for (const QChar ch : s)
    if (ch.isLetterOrNumber()) out += ch;
  return out;
}
QStringList nonEmptyLines(const QString& text) {
  QStringList out;
  for (const QString& raw : text.split(QLatin1Char('\n'))) {
    const QString line = raw.trimmed();
    if (!line.isEmpty()) out << line;
  }
  return out;
}
}  // namespace

SearchNetClient::SearchNetClient(QObject* parent)
    : QObject(parent), nam_(new QNetworkAccessManager(this)) {
  NetworkWatch::instance().registerManager(nam_);
}

// 网络切换重试：请求在途时开/关 VPN，旧线路失败不算数——
// 代号已变且本腿网络错误/超时（非取消、非明确拒绝）时，
// 在新环境同腿重试一次，搜索不沿用旧失败。
SearchTransportResponse SearchNetClient::perform(
    const lyriccore::SearchTransportRequest& request) {
  NetworkWatch& watch = NetworkWatch::instance();
  watch.checkBeforeRequest();
  const quint64 gen = watch.generation();
  SearchTransportResponse resp = performOnce(request);
  if ((resp.networkError || resp.timeout) && !cancelRequested() &&
      watch.generation() != gen) {
    qCInfo(lcSearch) << "network changed mid-search, retrying leg";
    resp = performOnce(request);
  }
  return resp;
}
SearchNetClient::RawResponse SearchNetClient::performGet(
    const QUrl& url, bool browserHeaders,
    const std::map<QString, QString>& extraHeaders) {
  NetworkWatch& watch = NetworkWatch::instance();
  watch.checkBeforeRequest();
  const quint64 gen = watch.generation();
  RawResponse resp = performGetOnce(url, browserHeaders, extraHeaders);
  if ((resp.networkError || resp.timeout) && !resp.cancelled &&
      !cancelRequested() && watch.generation() != gen) {
    qCInfo(lcSearch) << "network changed mid-fetch, retrying";
    resp = performGetOnce(url, browserHeaders, extraHeaders);
  }
  return resp;
}

lyriccore::SearchTransport SearchNetClient::transport() {
  return [this](const lyriccore::SearchTransportRequest& request) {
    return perform(request);
  };
}

std::optional<SearchEngineKind> SearchNetClient::kindFromName(
    const QString& engineName) {
  const QString n = engineName.trimmed().toLower();
  if (n == QStringLiteral("baidu") || engineName.contains(QStringLiteral("百度")))
    return SearchEngineKind::Baidu;
  if (n == QStringLiteral("bing")) return SearchEngineKind::Bing;
  if (n == QStringLiteral("duckduckgo") || n == QStringLiteral("ddg"))
    return SearchEngineKind::DuckDuckGo;
  if (n == QStringLiteral("google")) return SearchEngineKind::Google;
  return std::nullopt;
}

QString SearchNetClient::engineKey(SearchEngineKind kind) {
  switch (kind) {
    case SearchEngineKind::Baidu: return QStringLiteral("baidu");
    case SearchEngineKind::Bing: return QStringLiteral("bing");
    case SearchEngineKind::DuckDuckGo: return QStringLiteral("duckduckgo");
    case SearchEngineKind::Google: return QStringLiteral("google");
  }
  return QString();
}

QString SearchNetClient::engineLabel(SearchEngineKind kind) {
  switch (kind) {
    case SearchEngineKind::Baidu: return QStringLiteral("百度");
    case SearchEngineKind::Bing: return QStringLiteral("Bing");
    case SearchEngineKind::DuckDuckGo: return QStringLiteral("DuckDuckGo");
    case SearchEngineKind::Google: return QStringLiteral("Google");
  }
  return QString();
}

QString SearchNetClient::directUrlTemplate(SearchEngineKind kind) {
  // 中转 ENGINES（worker.js L335-350）原样，%1 为编码后查询串。
  switch (kind) {
    case SearchEngineKind::Google:
      return QStringLiteral("https://www.google.com/search?q=%1&num=10&hl=zh-CN");
    case SearchEngineKind::Bing:
      return QStringLiteral("https://cn.bing.com/search?q=%1&mkt=zh-CN");
    case SearchEngineKind::Baidu:
      return QStringLiteral("https://www.baidu.com/s?wd=%1&rn=10");
    case SearchEngineKind::DuckDuckGo:
      return QStringLiteral("https://html.duckduckgo.com/html/?q=%1");
  }
  return QString();
}

QString SearchNetClient::queryText(const lyriccore::SearchQuery& query) {
  // Electron 一致口径：查询串后加「 歌词」。审计 S4 例外：引号精确式
  // 追加「歌词」会稀释精确性；已带 lyrics/歌词后缀不重复追加。
  const QString qs = QString::fromUtf8(query.queryString());
  if (qs.contains(QLatin1Char('"')) ||
      qs.endsWith(QStringLiteral("lyrics"), Qt::CaseInsensitive) ||
      qs.endsWith(QStringLiteral("歌词")))
    return qs;
  return qs + QStringLiteral(" 歌词");
}

QString SearchNetClient::buildUrl(const QString& urlTemplate,
                                  const lyriccore::SearchQuery& query,
                                  SearchEngineKind kind) {
  const QString encoded = QString::fromUtf8(
      QUrl::toPercentEncoding(queryText(query)));
  // 单遍替换：编码后查询含 %20 等序列，先后 replace 会把 %2 误当
  // 引擎占位腐蚀查询（实测 %20 -> bing0），故逐字扫描模板。
  QString url;
  for (int i = 0; i < urlTemplate.size(); ++i) {
    if (urlTemplate[i] == QLatin1Char('%') && i + 1 < urlTemplate.size() &&
        (urlTemplate[i + 1] == QLatin1Char('1') ||
         urlTemplate[i + 1] == QLatin1Char('2'))) {
      url += urlTemplate[i + 1] == QLatin1Char('1') ? encoded
                                                    : engineKey(kind);
      ++i;
    } else {
      url += urlTemplate[i];
    }
  }
  return url;
}

QString SearchNetClient::defaultFallbackBase() {
  return QStringLiteral("https://jksearch-hono.enzonic.dev");
}
QString SearchNetClient::defaultCentralBase() {
  return QStringLiteral("https://shared.ckaylechou.de5.net");
}
bool SearchNetClient::isEnzonicSearchBase(const QString& base) {
  return QUrl(base.trimmed()).host().endsWith(QStringLiteral(".enzonic.dev"));
}
lyriccore::SearchTransportResponse SearchNetClient::mapEnzonicSearchCheck(
    SearchEngineKind kind, int statusCode, const QByteArray& body) {
  SearchTransportResponse resp;
  resp.statusCode = statusCode;
  const QJsonDocument doc = QJsonDocument::fromJson(body);
  if (!doc.isObject()) {
    resp.error = "备用线路响应无法解析";
    if (statusCode >= 200 && statusCode < 300) resp.statusCode = 502;
    return resp;
  }
  const QString want = engineKey(kind) == QStringLiteral("duckduckgo")
                           ? QStringLiteral("ddg")
                           : engineKey(kind);
  for (const QJsonValue& v :
       doc.object().value(QStringLiteral("results")).toArray()) {
    const QJsonObject e = v.toObject();
    if (e.value(QStringLiteral("engine")).toString() != want) continue;
    if (e.value(QStringLiteral("captcha")).toBool()) {
      resp.statusCode = 200;
      resp.restricted = true;
      resp.error = "引擎受限（验证码/限流）";
      return resp;
    }
    // 升级版服务端在 search-check 里带 links 时直接采信候选。
    for (const QJsonValue& lv :
         e.value(QStringLiteral("links")).toArray()) {
      const QJsonObject item = lv.toObject();
      const QString url = item.value(QStringLiteral("url")).toString();
      if (!url.startsWith(QStringLiteral("http"))) continue;
      lyriccore::SearchCandidate c;
      c.title = item.value(QStringLiteral("title"))
                    .toString(QStringLiteral("搜索结果"))
                    .trimmed().toUtf8().toStdString();
      if (c.title.empty()) c.title = "搜索结果";
      c.snippet = item.value(QStringLiteral("snippet")).toString()
                      .trimmed().toUtf8().toStdString();
      c.url = url.toUtf8().toStdString();
      c.source = ("网页搜索 · " + engineLabel(kind) + "（备用线路）")
                     .toUtf8().toStdString();
      c.needsFetch = true;
      resp.candidates.push_back(c);
    }
    if (!resp.candidates.empty()) {
      resp.statusCode = 200;
      return resp;
    }
    const int markers = e.value(QStringLiteral("b_algo")).toInt() +
                        e.value(QStringLiteral("result_links")).toInt() +
                        e.value(QStringLiteral("h3")).toInt();
    if (e.value(QStringLiteral("status")).toInt() == 200 && markers > 0) {
      // 现部署版只回元数据：引擎可达但无链接，perform 直连重试一次。
      resp.statusCode = 502;
      resp.error = "enzonic-alive-no-links";
      return resp;
    }
    resp.statusCode = 502;
    resp.error = "备用线路未确认该引擎可用";
    return resp;
  }
  resp.statusCode = 502;
  resp.error = "备用线路响应缺少该引擎结果";
  return resp;
}

lyriccore::SearchClient::Config SearchNetClient::defaultSearchConfig(
    const QString& fallbackBaseUrl, int timeoutMs) {
  lyriccore::SearchClient::Config cfg;
  cfg.timeoutMs = timeoutMs < 100 ? 100 : timeoutMs;
  QString base = fallbackBaseUrl.trimmed();
  while (base.endsWith(QLatin1Char('/'))) base.chop(1);
  // 备用模板：Enzonic 搜索应用走实测端点 /search-check?q=%1；
  // 自有中转基址走 Electron 形状 /web?q=%1&engine=%2；基址空不兜底。
  const QString fallback =
      base.isEmpty() ? QString()
      : isEnzonicSearchBase(base)
          ? base + QStringLiteral("/search-check?q=%1")
          : base + QStringLiteral("/web?q=%1&engine=%2");
  // 顺序照 Electron WM_RELAY_ENGINES：百度→Bing→DuckDuckGo→Google。
  const SearchEngineKind order[] = {SearchEngineKind::Baidu,
                                    SearchEngineKind::Bing,
                                    SearchEngineKind::DuckDuckGo,
                                    SearchEngineKind::Google};
  for (const auto kind : order) {
    lyriccore::SearchEngineConfig engine;
    engine.name = engineLabel(kind).toUtf8().toStdString();
    engine.directUrl = directUrlTemplate(kind).toUtf8().toStdString();
    engine.fallbackUrl = fallback.toUtf8().toStdString();
    engine.enabled = true;
    cfg.engines.push_back(engine);
  }
  return cfg;
}

namespace {
// 配置值解析：未配置 -> 默认基址；填 off/none -> 空（关闭该腿）。
QString configuredBase(const QString& envValue, const QString& settingsDir,
                       const char* key, const QString& fallbackDefault) {
  QString v = envValue.trimmed();
  if (v.isEmpty()) {
    QString dir = settingsDir;
    if (dir.isEmpty())
      dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!dir.isEmpty()) {
      QSettings st(dir + QStringLiteral("/settings.ini"),
                   QSettings::IniFormat);
      if (st.contains(QString::fromUtf8(key)))
        v = st.value(QString::fromUtf8(key)).toString().trimmed();
      else
        return fallbackDefault;
    } else {
      return fallbackDefault;
    }
  }
  if (v.isEmpty()) return fallbackDefault;
  if (v.compare(QStringLiteral("off"), Qt::CaseInsensitive) == 0 ||
      v.compare(QStringLiteral("none"), Qt::CaseInsensitive) == 0)
    return QString();
  return v;
}
}  // namespace
QString SearchNetClient::fallbackBaseFromEnvOrSettings(
    const QString& settingsDir) {
  return configuredBase(
      qEnvironmentVariable("LYRICTOOL_SEARCH_BACKUP_BASE"), settingsDir,
      "tqQtSearchBackupBase", defaultFallbackBase());
}

SearchTransportResponse SearchNetClient::mapResponse(
    SearchEngineKind kind, SearchRoute route, int statusCode,
    const QByteArray& body, bool networkError, bool timeout) {
  SearchTransportResponse resp;
  resp.statusCode = statusCode;
  resp.networkError = networkError;
  resp.timeout = timeout;
  if (timeout) {
    resp.error = "请求超时";
    return resp;
  }
  if (networkError) {
    resp.error = "网络不通";
    return resp;
  }
  if (route == SearchRoute::Fallback) {
    // Enzonic /search-check 形状：{query,results:[{engine,status,...}]}
    {
      const QJsonDocument probe = QJsonDocument::fromJson(body);
      const QJsonArray arr =
          probe.object().value(QStringLiteral("results")).toArray();
      if (!arr.isEmpty() &&
          arr.first().toObject().contains(QStringLiteral("engine")))
        return mapEnzonicSearchCheck(kind, statusCode, body);
    }
    // 备用线路 /web JSON：{ok,results:[{title,url,snippet}],error}
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isObject()) {
      resp.error = "备用线路响应无法解析";
      if (statusCode >= 200 && statusCode < 300) resp.statusCode = 502;
      return resp;
    }
    const QJsonObject root = doc.object();
    if (!root.value(QStringLiteral("ok")).toBool()) {
      const QString err = root.value(QStringLiteral("error")).toString();
      if (err.contains(QStringLiteral("blocked"))) {
        // 引擎受限：200 + restricted、无候选，core 记受限不误报失败。
        resp.statusCode = 200;
        resp.restricted = true;
        resp.error = "引擎受限（验证码/限流）";
      } else if (err.contains(QStringLiteral("timeout"))) {
        resp.statusCode = 0;
        resp.timeout = true;
        resp.error = "请求超时";
      } else {
        if (statusCode >= 200 && statusCode < 300) resp.statusCode = 502;
        resp.error = "备用线路请求失败";
      }
      return resp;
    }
    resp.statusCode = statusCode >= 200 && statusCode < 300 ? statusCode : 200;
    for (const QJsonValue& v :
         root.value(QStringLiteral("results")).toArray()) {
      const QJsonObject item = v.toObject();
      const QString url = item.value(QStringLiteral("url")).toString();
      if (!url.startsWith(QStringLiteral("http"))) continue;
      lyriccore::SearchCandidate c;
      c.title = item.value(QStringLiteral("title"))
                    .toString(QStringLiteral("搜索结果"))
                    .trimmed()
                    .toUtf8()
                    .toStdString();
      if (c.title.empty()) c.title = "搜索结果";
      c.snippet = item.value(QStringLiteral("snippet"))
                      .toString()
                      .trimmed()
                      .toUtf8()
                      .toStdString();
      c.url = url.toUtf8().toStdString();
      // 来源后缀属传输腿（SEARCH_ALIGN 未核实项 5）：备用腿在此加。
      c.source = ("网页搜索 · " + engineLabel(kind) + "（备用线路）")
                     .toUtf8()
                     .toStdString();
      c.needsFetch = true;
      resp.candidates.push_back(c);
    }
    return resp;
  }
  // 直连：喂 core 解析器，四态判定全走 core。
  const std::string html = decodeBody(body, QByteArray());
  const auto parsed = lyriccore::parseSearchHtml(kind, html, statusCode);
  using lyriccore::SearchPageVerdict;
  switch (parsed.verdict) {
    case SearchPageVerdict::Results:
    case SearchPageVerdict::Empty:
      // 干净 0 条不是受限（core 口径），正常返回空候选。
      resp.statusCode = statusCode >= 200 && statusCode < 300 ? statusCode : 200;
      resp.candidates = parsed.candidates;
      break;
    case SearchPageVerdict::Blocked:
      resp.restricted = true;
      resp.candidates.clear();
      resp.error = "引擎受限（验证码/限流）";
      // 状态码原样保留：429/403/503 时 core 据此判回退资格
      // （403 明确拒绝不回退、503 可回退）；200 拦截页记 200+受限。
      resp.statusCode = statusCode;
      break;
    case SearchPageVerdict::HttpError:
      resp.statusCode = statusCode;
      resp.error = "请求失败（状态码 " + std::to_string(statusCode) + "）";
      break;
  }
  return resp;
}

SearchTransportResponse SearchNetClient::performOnce(
    const lyriccore::SearchTransportRequest& request) {
  const auto kind = kindFromName(QString::fromUtf8(request.engine));
  SearchTransportResponse resp;
  if (!kind) {
    resp.networkError = true;
    resp.error = "未知搜索引擎";
    return resp;
  }
  const QString urlText =
      buildUrl(QString::fromUtf8(request.url), request.query, *kind);
  const QUrl url(urlText);
  if (!url.isValid() || url.scheme().isEmpty()) {
    resp.networkError = true;
    resp.error = "搜索线路未配置";
    return resp;
  }
  if (cancelRequested()) {
    resp.statusCode = 499;
    resp.error = "已取消";
    return resp;
  }
  int timeoutMs =
      request.timeoutMs >= 100 ? request.timeoutMs : config_.timeoutMs;
  // 备用 search-check 服务端串行查四引擎，实测 3.3-9.3s（本机），
  // 大陆+冷启动易超 15s：备用腿下限 30s，直连不变。
  if (request.route == SearchRoute::Fallback &&
      isEnzonicSearchBase(urlText) && timeoutMs < 30000)
    timeoutMs = 30000;
  QNetworkRequest netRequest(url);
  applyBrowserHeaders(netRequest);
  netRequest.setTransferTimeout(timeoutMs);
  netRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                          QNetworkRequest::NoLessSafeRedirectPolicy);
  netRequest.setMaximumRedirectsAllowed(5);

  QElapsedTimer timer;
  timer.start();
  QNetworkReply* reply = nam_->get(netRequest);
  bool timedOut = false;
  bool cancelled = false;
  QTimer watchdog;
  watchdog.setSingleShot(true);
  QObject::connect(&watchdog, &QTimer::timeout, reply, [&] {
    timedOut = true;
    reply->abort();
  });
  watchdog.start(timeoutMs);
  QTimer cancelPoll;
  QObject::connect(&cancelPoll, &QTimer::timeout, reply, [&] {
    if (cancelRequested()) {
      cancelled = true;
      reply->abort();
    }
  });
  cancelPoll.start(100);
  QEventLoop loop;
  QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  loop.exec();
  watchdog.stop();
  cancelPoll.stop();

  const int status =
      reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  const QNetworkReply::NetworkError netError = reply->error();
  const QByteArray body =
      (timedOut || cancelled) ? QByteArray() : reply->readAll();
  const QByteArray contentType =
      reply->header(QNetworkRequest::ContentTypeHeader).toByteArray();
  reply->deleteLater();
  if (cancelled) {
    // 499：不可回退（不触发备用腿）、不算受限，core 记失败/已取消，
    // 停止在下一阶段边界结算。最坏取消延迟约 100ms 轮询。
    resp.statusCode = 499;
    resp.error = "已取消";
    return resp;
  }

  // Qt 对 4xx/5xx 也置 netError：有 HTTP 状态时以状态码为准，
  // 无状态（或 2xx 后断连）才算网络错误（同 translate_client 口径）。
  const bool networkError =
      !timedOut && netError != QNetworkReply::NoError && status < 400;
  SearchTransportResponse mapped;
  if (request.route == SearchRoute::Direct && !networkError && !timedOut) {
    // 直连需按响应头 charset 解码后再喂解析器（mapResponse 内为 UTF-8）。
    mapped = mapResponse(*kind, request.route, status,
                         QByteArray::fromStdString(
                             decodeBody(body, contentType)),
                         false, false);
  } else {
    mapped = mapResponse(*kind, request.route, status, body, networkError,
                         timedOut);
  }
  // Enzonic 备用确认引擎可达但现部署版不回链接：直连重试该引擎一次，
  // 成功则候选标备用线路；仍失败如实报错，不编造候选。
  if (request.route == SearchRoute::Fallback &&
      mapped.error == "enzonic-alive-no-links") {
    const QString directUrl =
        buildUrl(directUrlTemplate(*kind), request.query, *kind);
    RawResponse retry = performGet(QUrl(directUrl), true);
    if (!retry.networkError && !retry.timeout) {
      auto again = mapResponse(
          *kind, SearchRoute::Direct, retry.status,
          QByteArray::fromStdString(
              decodeBody(retry.body, retry.contentType)),
          false, false);
      if (!again.candidates.empty()) {
        for (auto& c : again.candidates)
          if (c.source.find("备用线路") == std::string::npos)
            c.source += "（备用线路）";
        mapped = again;
      } else if (again.restricted) {
        mapped = again;
      } else {
        mapped.error =
            "备用线路确认该引擎可达，但未返回结果链接，直连重试仍无结果";
      }
    } else {
      mapped.error =
          "备用线路确认该引擎可达，但未返回结果链接，直连重试仍不通";
    }
  }
  qCInfo(lcSearch) << "search leg" << engineKey(*kind)
                   << (request.route == SearchRoute::Fallback
                           ? "备用线路"
                           : "直连")
                   << "status" << mapped.statusCode << "restricted"
                   << mapped.restricted << "candidates"
                   << int(mapped.candidates.size()) << "elapsedMs"
                   << timer.elapsed();
  return mapped;
}

// ---- 批3-C：每来源状态文案 / 垃圾过滤 / 正文去污染（纯函数）----
QString SearchNetClient::sourceStatusLine(const SourceStatus& st) {
QString line = st.source;
if (st.kind == QStringLiteral("ok"))
line += QStringLiteral(" 已回 %1 条").arg(st.count);
else if (st.kind == QStringLiteral("empty"))
line += QStringLiteral(" 无结果");
else if (st.kind == QStringLiteral("timeout"))
line += QStringLiteral(" 超时，已跳过");
else if (st.kind == QStringLiteral("captcha"))
line += QStringLiteral(" 受限（验证码/人机验证），已跳过");
else if (st.kind == QStringLiteral("restricted"))
line += QStringLiteral(" 受限，已跳过");
else if (st.kind == QStringLiteral("http"))
line += QStringLiteral(" 失败（HTTP %1），已跳过").arg(st.statusCode);
else if (st.kind == QStringLiteral("network"))
line += QStringLiteral(" 网络不通，已跳过");
else if (st.kind == QStringLiteral("parse-empty"))
line += QStringLiteral(" 页面打开了但解析不出歌词正文");
else if (st.kind == QStringLiteral("cancelled"))
line += QStringLiteral(" 已取消");
else if (st.kind == QStringLiteral("skipped"))
line += QStringLiteral(" 未查询");
else
line += QStringLiteral(" 失败，已跳过");
if (!st.route.isEmpty())
line += QStringLiteral("（%1）")
.arg(st.route == QStringLiteral("backup")
? QStringLiteral("备用线路")
: QStringLiteral("直连"));
if (st.filtered > 0)
line += QStringLiteral("，已过滤垃圾/不相关 %1 条").arg(st.filtered);
if (!st.detail.isEmpty()) line += QStringLiteral("；") + st.detail;
return line;
}

bool SearchNetClient::isJunkSearchCandidate(
const lyriccore::SearchCandidate& candidate) {
const QString url = QString::fromUtf8(candidate.url).trimmed();
const QUrl qurl(url);
const QString host = qurl.host().toLower();
const QString path = qurl.path().toLower();
const QString title = QString::fromUtf8(candidate.title);
const QString normTitle = normForMatch(title);
if (!host.isEmpty()) {
static const char* kJunkHosts[] = {
"wikipedia.org", "wiktionary.org", "zdic.net", "dict.cn",
"iciba.com", "hanyu.baidu.com", "baike.baidu.com",
"zhidao.baidu.com", "dict.baidu.com", "fanyi.baidu.com",
"translate.google.com", "dictionary.cambridge.org",
"merriam-webster.com", "dictionary.com", "thefreedictionary.com",
};
for (const char* d: kJunkHosts)
if (hostIsOrSub(host, d)) return true;
// youdao 只丢词典子域/路径，整站不一刀切（core 口径更严，此处
// 只补 core 未覆盖的形态，不放宽 core 已过滤的）。
if (host.startsWith(QStringLiteral("dict.")) ||
host.startsWith(QStringLiteral("dictionary.")))
return true;
const bool searchHost =
hostIsOrSub(host, "baidu.com") || hostIsOrSub(host, "bing.com") ||
hostIsOrSub(host, "google.com") ||
hostIsOrSub(host, "duckduckgo.com") ||
hostIsOrSub(host, "sogou.com") || hostIsOrSub(host, "so.com") ||
hostIsOrSub(host, "yandex.com") || hostIsOrSub(host, "ecosia.org");
// 百度 /link?url= 是跳转到真实页，保留；首页与搜索页本身丢弃。
if (searchHost &&
(path.isEmpty() || path == QStringLiteral("/") ||
path == QStringLiteral("/s") ||
path.startsWith(QStringLiteral("/search")) ||
path.startsWith(QStringLiteral("/html")) ||
path.startsWith(QStringLiteral("/web"))))
return true;
}
static const char* kJunkTitle[] = {
"百度一下", "百度首页", "汉典", "新华字典", "维基百科",
"百度百科", "百科全书", "在线字典", "在线词典", "汉语词典",
"汉语字典", "成语词典", "单字解释", "拼音部首", "笔画顺序",
};
for (const char* t: kJunkTitle)
if (normTitle.contains(normForMatch(QString::fromUtf8(t)))) return true;
const bool dictLike = normTitle.contains(QStringLiteral("字典")) ||
normTitle.contains(QStringLiteral("词典")) ||
normTitle.contains(QStringLiteral("百科"));
if (dictLike &&!normTitle.contains(QStringLiteral("歌词")) &&
!normTitle.contains(QStringLiteral("lyrics")))
return true;
// 列表/合集页：抓回来是整页歌名列表，污染共识且占自动抓名额。
// 标题明确带合集/歌单/全部歌曲等且不是单首歌词页时丢弃。
static const char* kListTitle[] = {
"歌词合集", "歌曲合集", "歌词大全", "全部歌曲", "所有歌曲",
"歌手主页", "艺人主页", "专辑列表", "歌曲列表", "热门歌单",
"精选歌单", "歌单推荐",
};
for (const char* t: kListTitle)
if (normTitle.contains(normForMatch(QString::fromUtf8(t)))) return true;
// 登录/注册/下载落地页（标题形态）：无歌词正文。
if (normTitle == QStringLiteral("登录") ||
normTitle.startsWith(QStringLiteral("用户登录")) ||
normTitle.startsWith(QStringLiteral("会员登录")) ||
normTitle.contains(QStringLiteral("下载app")) ||
normTitle.contains(QStringLiteral("手机版下载")))
return true;
return false;
}

std::vector<lyriccore::SearchCandidate>
SearchNetClient::filterJunkCandidates(
const std::vector<lyriccore::SearchCandidate>& candidates,
int* filteredCount) {
std::vector<lyriccore::SearchCandidate> out;
int filtered = 0;
for (const auto& c: candidates) {
if (isJunkSearchCandidate(c)) {
++filtered;
continue;
}
out.push_back(c);
}
if (filteredCount) *filteredCount = filtered;
return out;
}

bool SearchNetClient::candidateMatchesQuery(
const lyriccore::SearchQuery& query,
const lyriccore::SearchCandidate& candidate, QString* reason) {
auto fail = [&](const QString& why) {
if (reason) *reason = why;
return false;
};
if (isJunkSearchCandidate(candidate))
return fail(QStringLiteral("垃圾结果（词典/百科/合集等）"));
const QString qTitle = QString::fromUtf8(query.title).trimmed();
const QString qArtist = QString::fromUtf8(query.artist).trimmed();
if (qTitle.isEmpty() && qArtist.isEmpty()) return true;
// core 相关性：标题含歌名核心 90/100、摘要含核心 60、歌手+歌词 40。
// 额外来源标题是歌曲元数据（歌名 · 歌手），无歌词字样时歌手单
// 命中只有 0 分，故另做标题核对：标题含歌名（归一化）或含歌手
// 且正文首行含歌名，才算相符。
const double rel = lyriccore::searchCandidateRelevance(query, candidate);
if (rel >= 60.0) return true;
const QString candTitle = QString::fromUtf8(candidate.title);
const QString normCand = normForMatch(candTitle);
const QString normQTitle = normForMatch(qTitle);
const QString normQArtist = normForMatch(qArtist);
if (!normQTitle.isEmpty() && normCand.contains(normQTitle)) return true;
// 去代词前缀核心（如「一切都更新」）与繁简差异交给 core 分数：
// rel>=40 是歌手+歌词字样，额外来源无此字样时不靠它放行错歌。
if (!normQArtist.isEmpty() && normCand.contains(normQArtist)) {
const QStringList lines =
nonEmptyLines(QString::fromUtf8(candidate.text));
if (!lines.isEmpty() &&!normQTitle.isEmpty() &&
normForMatch(lines.first()).contains(normQTitle))
return true;
return fail(QStringLiteral("歌手相符但歌名对不上"));
}
if (rel >= 40.0) return true;
return fail(QStringLiteral("标题与歌名/歌手对不上"));
}

namespace {
// 正文杂项行判定：整行或行首标签命中才删，不误删歌词行内含词。
bool isBodyJunkLine(const QString& line) {
const QString l = line.trimmed();
const QString low = l.toLower();
static const char* kExact[] = {
"首页", "搜索", "登录", "注册", "分享", "收藏", "下载", "播放",
"暂停", "上一首", "下一首", "歌词", "lyrics", "广告", "评论",
"热门歌曲", "相关歌曲", "相关推荐", "猜你喜欢", "推荐歌曲",
"最新歌曲", "热门歌单", "排行榜", "专辑介绍", "歌手介绍",
"歌曲介绍", "版权声明", "免责声明", "sign in", "log in",
"copyright", "all rights reserved", "privacy policy",
"terms of use", "cookie", "advertisement",
};
for (const char* j: kExact)
if (low == QString::fromUtf8(j)) return true;
static const char* kPrefix[] = {
"相关歌曲", "相关推荐", "猜你喜欢", "热门歌曲", "推荐歌曲",
"最新歌曲", "热门歌单", "用户评论", "精彩评论", "全部评论",
"专辑：", "专辑:", "歌手：", "歌手:", "作词：", "作词:",
"作曲：", "作曲:", "编曲：", "编曲:", "发行时间", "播放量",
"下载量", "收藏量", "分享到", "扫码", "关注我们", "copyright",
"©", "icp备", "备案号",
};
for (const char* j: kPrefix)
if (low.startsWith(QString::fromUtf8(j))) return true;
if (low.startsWith(QStringLiteral("http://")) ||
low.startsWith(QStringLiteral("https://")) ||
low.startsWith(QStringLiteral("www.")))
return true;
// 纯数字/时间戳/播放计数行
bool anyLetter = false;
for (const QChar ch: l)
if (ch.isLetter()) anyLetter = true;
if (!anyLetter && l.size() <= 12) return true;
return false;
}
bool isSectionLabelLine(const QString& line) {
const QString l = line.trimmed();
static const char* kLabels[] = {
"主歌", "副歌", "桥段", "前奏", "间奏", "尾奏", "verse",
"chorus", "bridge", "intro", "outro", "pre-chorus", "hook",
"rap", "副歌一", "副歌二", "主歌一", "主歌二", "主歌三",
};
const QString low = l.toLower();
for (const char* j: kLabels) {
const QString label = QString::fromUtf8(j);
if (low == label || low == label + QStringLiteral(":") ||
low == label + QStringLiteral("：") ||
low == QStringLiteral("[") + label + QStringLiteral("]") ||
low == QStringLiteral(""))
return true;
}
return false;
}
// 尾部污染段标题：出现后其后整段截掉（相关/评论/推荐区）。
bool isTailSectionLine(const QString& line) {
const QString low = line.trimmed().toLower();
static const char* kTail[] = {
"相关歌曲", "相关推荐", "猜你喜欢", "热门歌曲", "推荐歌曲",
"最新歌曲", "热门歌单", "用户评论", "精彩评论", "全部评论",
"评论区", "网友评论", "related songs", "recommended",
"you may also like", "comments",
};
for (const char* j: kTail)
if (low == QString::fromUtf8(j) ||
low.startsWith(QString::fromUtf8(j) + QStringLiteral("：")) ||
low.startsWith(QString::fromUtf8(j) + QStringLiteral(":")))
return true;
return false;
}
} // namespace

QString SearchNetClient::cleanFetchedBodyText(const QString& text,
const QString& title,
const QString& artist) {
QStringList lines = nonEmptyLines(text);
if (lines.isEmpty()) return QString();
// 1) 截尾部污染段（相关/评论/推荐区之后整段不要）。
for (int i = 0; i < lines.size(); ++i) {
if (i >= 4 && isTailSectionLine(lines[i])) {
lines = lines.mid(0, i);
break;
}
}
// 2) 按歌名定位：歌名行（或歌名+歌手行）出现在前段时，从其后
// 开始（歌名行本身保留为首行供核对）；定位不到不强截。
const QString normTitle = normForMatch(title);
const QString normArtist = normForMatch(artist);
int start = 0;
if (!normTitle.isEmpty()) {
const int scan = qMin(lines.size(), 12);
for (int i = 0; i < scan; ++i) {
const QString nl = normForMatch(lines[i]);
if (nl == normTitle ||
(nl.contains(normTitle) &&
(normArtist.isEmpty() || nl.contains(normArtist)) &&
lines[i].size() <= title.size() + artist.size() + 12)) {
start = i;
break;
}
}
}
QStringList kept;
for (int i = start; i < lines.size(); ++i) {
const QString& line = lines[i];
if (isBodyJunkLine(line) &&!isSectionLabelLine(line)) continue;
// 歌名/歌手元数据行只保留首处，后面重复出现的多为推荐列表。
if (i > start &&!normTitle.isEmpty() &&
normForMatch(line) == normTitle)
continue;
kept << line;
}
// 3) 头尾再收：首尾杂项已删；歌词行（非段落名、非歌名行）不足
// 4 行视为没抓到，不拿导航/列表冒充正文。
int lyricLines = 0;
for (const QString& line: kept)
if (!isSectionLabelLine(line) && normForMatch(line)!= normTitle)
++lyricLines;
if (lyricLines < 4) return QString();
return kept.join(QLatin1Char('\n'));
}

QString SearchNetClient::extractBodyText(const QString& html,
const QString& url,
const QString& title,
const QString& artist) {
if (html.trimmed().isEmpty()) return QString();
// 1) 歌词容器优先：class/id/data 属性含 lyric/lrc/songtext 等的
// 元素，取其平衡闭合段喂 core 提取，再去污染；选歌词行最多者。
const QString low = html.toLower();
static const char* kMarkers[] = {
"data-lyrics-container", "lyrics__content", "lyric-content",
"lyrics-content", "lyric_content", "lyrics_content",
"song-lyrics", "songlyrics", "lyric-text", "lyrics-text",
"lrc-content", "lyric-box", "lyrics-box", "id=\"lyrics\"",
"id='lyrics'", "class=\"lyrics\"", "class='lyrics'",
"id=\"lyric\"", "class=\"lyric\"",
};
QString best;
int bestLines = 0;
for (const char* marker: kMarkers) {
int pos = 0;
const QString needle = QString::fromLatin1(marker);
while ((pos = low.indexOf(needle, pos)) >= 0) {
const int tagStart = low.lastIndexOf(QLatin1Char('<'), pos);
if (tagStart < 0) break;
// 标签名
int nameEnd = tagStart + 1;
while (nameEnd < low.size() &&
(low[nameEnd].isLetterOrNumber()))
++nameEnd;
const QString tag = low.mid(tagStart + 1, nameEnd - tagStart - 1);
if (tag.isEmpty()) break;
// 平衡扫描同名标签闭合（上限 200KB 防整页吞入）
const QString openNeedle = QStringLiteral("<") + tag;
const QString closeNeedle = QStringLiteral("</") + tag;
int depth = 0;
int scan = tagStart;
int segEnd = -1;
while (scan < low.size() && scan - tagStart < 200000) {
const int nextOpen = low.indexOf(openNeedle, scan);
const int nextClose = low.indexOf(closeNeedle, scan);
if (nextClose < 0) break;
if (nextOpen >= 0 && nextOpen < nextClose) {
++depth;
scan = nextOpen + openNeedle.size();
} else {
--depth;
const int gt = low.indexOf(QLatin1Char('>'), nextClose);
if (gt < 0) break;
scan = gt + 1;
if (depth <= 0) {
segEnd = scan;
break;
}
}
}
if (segEnd > tagStart) {
const QString seg = html.mid(tagStart, segEnd - tagStart);
const std::string raw = lyriccore::extractLyricsFromHtml(
seg.toUtf8().toStdString(), url.toUtf8().toStdString());
const QString cleaned = cleanFetchedBodyText(
QString::fromUtf8(raw), title, artist);
const int n = nonEmptyLines(cleaned).size();
if (n > bestLines) {
best = cleaned;
bestLines = n;
}
}
pos += needle.size();
}
}
if (bestLines >= 4) return best;
// 2) 整页提取 + 去污染（不整页污染入池）。
const std::string raw = lyriccore::extractLyricsFromHtml(
html.toUtf8().toStdString(), url.toUtf8().toStdString());
return cleanFetchedBodyText(QString::fromUtf8(raw), title, artist);
}

bool SearchNetClient::looksLikeCaptchaWall(const QString& html) {
const QString low = html.toLower();
static const char* kStrong[] = {
"百度安全验证", "安全验证", "人机验证", "请输入验证码",
"滑动验证", "verify you are human", "attention required",
"are you a robot", "unusual traffic", "sorry/index",
"challenge.aspx",
};
for (const char* s: kStrong)
if (low.contains(QString::fromUtf8(s))) return true;
if (!low.contains(QStringLiteral("captcha"))) return false;
static const char* kCombo[] = {"verify", "challenge", "robot",
"recaptcha", "hcaptcha", "turnstile"};
for (const char* s: kCombo)
if (low.contains(QString::fromLatin1(s))) return true;
return false;
}

bool SearchNetClient::looksLikeLoginWall(const QString& html) {
if (lyriccore::isLoginWallHtml(html.toUtf8().toStdString())) return true;
const QString low = html.toLower();
static const char* kPhrases[] = {
"登录后查看", "请先登录", "登录后才能", "登录后继续",
"会员登录后", "sign in to view", "log in to continue",
"login to view", "please log in",
};
for (const char* s: kPhrases)
if (low.contains(QString::fromUtf8(s))) return true;
return false;
}

// ---- 候选正文抓取 + 多来源（0.3.0 服务批）----
// 线路口径同文件头：直连优先、网络错误/超时/5xx 才走备用线路、
// 401/403 明确拒绝不回退；备用默认 Enzonic 搜索应用（配置可改/off）。
namespace {
QString stripSlash(QString s) {
  while (s.endsWith(QLatin1Char('/'))) s.chop(1);
  return s;
}
}  // namespace

QString SearchNetClient::centralBaseFromEnvOrSettings(
    const QString& settingsDir) {
  // 默认现有中央库 Worker；env/QSettings 覆盖，填 off 关闭。
  return configuredBase(qEnvironmentVariable("LYRICTOOL_CENTRAL_BASE"),
                        settingsDir, "tqQtCentralBase",
                        defaultCentralBase());
}
QString SearchNetClient::musixmatchKeyFromEnvOrSettings(
    const QString& settingsDir) {
  // env 优先（不落盘）；ini 键走 secret_store：旧明文读到即迁移
  // 回写受保护格式并清除明文，迁移失败返回空（按未配置处理、
  // 原文件保留），与翻译九家/GitHub PAT 同口径（批3集成）。
  const QString env =
      qEnvironmentVariable("LYRICTOOL_MUSIXMATCH_KEY").trimmed();
  if (!env.isEmpty()) return env;
  QString dir = settingsDir;
  if (dir.isEmpty())
    dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  if (dir.isEmpty()) return QString();
  return secretstore::loadSecret(dir + QStringLiteral("/settings.ini"),
                                 QStringLiteral("tqQtMusixmatchKey"),
                                 QStringLiteral("musixmatch.key"))
      .trimmed();
}

SearchNetClient::RawResponse SearchNetClient::performGetOnce(
    const QUrl& url, bool browserHeaders,
    const std::map<QString, QString>& extraHeaders) {
  RawResponse out;
  if (cancelRequested()) {
    out.cancelled = true;
    return out;
  }
  if (!url.isValid() || url.scheme().isEmpty()) {
    out.networkError = true;
    return out;
  }
  const int timeoutMs = config_.timeoutMs >= 100 ? config_.timeoutMs : 15000;
  QNetworkRequest request(url);
  if (browserHeaders) applyBrowserHeaders(request);
  else request.setRawHeader("User-Agent", "ProPagesTool");
  for (const auto& [k, v] : extraHeaders)
    request.setRawHeader(k.toUtf8(), v.toUtf8());
  request.setTransferTimeout(timeoutMs);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  request.setMaximumRedirectsAllowed(5);
  QNetworkReply* reply = nam_->get(request);
  bool timedOut = false;
  bool cancelled = false;
  QTimer watchdog;
  watchdog.setSingleShot(true);
  QObject::connect(&watchdog, &QTimer::timeout, reply, [&] {
    timedOut = true;
    reply->abort();
  });
  watchdog.start(timeoutMs);
  QTimer cancelPoll;
  QObject::connect(&cancelPoll, &QTimer::timeout, reply, [&] {
    if (cancelRequested()) {
      cancelled = true;
      reply->abort();
    }
  });
  cancelPoll.start(100);
  QEventLoop loop;
  QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  loop.exec();
  watchdog.stop();
  cancelPoll.stop();
  out.status =
      reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  out.timeout = timedOut;
  out.cancelled = cancelled;
  out.networkError = !timedOut && !cancelled &&
                     reply->error() != QNetworkReply::NoError &&
                     out.status < 400;
  out.body = (timedOut || cancelled) ? QByteArray() : reply->readAll();
  out.contentType =
      reply->header(QNetworkRequest::ContentTypeHeader).toByteArray();
  reply->deleteLater();
  return out;
}

bool SearchNetClient::setSessionCookie(const QString& url,
                                       const QString& cookieHeader) {
  const QString host = QUrl(url.trimmed()).host().toLower();
  QString cookie = cookieHeader.trimmed();
  if (cookie.startsWith(QStringLiteral("Cookie:"), Qt::CaseInsensitive))
    cookie = cookie.mid(7).trimmed();
  // 只接受 Cookie 头形状（name=value; ...），拒绝换行注入；仅内存保存。
  if (host.isEmpty() || !cookie.contains(QLatin1Char('=')) ||
      cookie.contains(QLatin1Char('\n')) ||
      cookie.contains(QLatin1Char('\r')))
    return false;
  sessionCookies_[host] = cookie;
  return true;
}
bool SearchNetClient::hasSessionCookie(const QString& url) const {
  return sessionCookies_.count(QUrl(url.trimmed()).host().toLower()) > 0;
}

SearchNetClient::BodyResult SearchNetClient::fetchCandidateBody(
    const lyriccore::SearchCandidate& candidate, const QString& queryTitle,
    const QString& queryArtist) {
  BodyResult result;
  const QString url = QString::fromUtf8(candidate.url).trimmed();
  result.host = QUrl(url).host().toLower();
  // 去污染定位标题：查询歌名优先，否则候选标题去掉站点后缀。
  QString locateTitle = queryTitle.trimmed();
  if (locateTitle.isEmpty()) {
    locateTitle = QString::fromUtf8(candidate.title)
                      .split(QStringLiteral(" - "))
                      .first()
                      .split(QStringLiteral(" | "))
                      .first()
                      .trimmed();
    locateTitle.remove(QStringLiteral("歌词"));
    locateTitle = locateTitle.trimmed();
  }
  if (!candidate.text.empty()) {
    const QString cleaned = cleanFetchedBodyText(
        QString::fromUtf8(candidate.text), locateTitle, queryArtist);
    result.ok = true;
    result.text = cleaned.isEmpty() ? QString::fromUtf8(candidate.text)
                                    : cleaned;
    result.usedRoute = QStringLiteral("direct");
    return result;
  }
  if (cancelRequested()) {
    result.cancelled = true;
    result.failureKind = QStringLiteral("cancelled");
    result.error = QStringLiteral("已取消抓取正文。");
    return result;
  }
  const std::string restricted =
      lyriccore::restrictedCandidateKind(candidate.url);
  if (!restricted.empty()) {
    result.restricted = true;
    result.failureKind = QStringLiteral("restricted");
    result.error = QStringLiteral("来源受限，不能直接抓取正文；请点「查看来源」打开后复制回来。");
    return result;
  }
  if (!url.startsWith(QStringLiteral("http"))) {
    result.failureKind = QStringLiteral("no-url");
    result.error = QStringLiteral("候选没有可抓取的链接。");
    return result;
  }
  const auto loginInfo = lyriccore::loginSourceForUrl(candidate.url);
  auto fillLoginGate = [&](bool backupDone, int status, bool wall) {
    lyriccore::LoginGateInput gate;
    gate.directTried = true;
    gate.backupTriedOrUnavailable = backupDone;
    gate.hasText = false;
    gate.restrictedKind = false;
    gate.statusCode = status;
    gate.loginWall = wall;
    gate.knownLoginSource = loginInfo.has_value();
    if (lyriccore::shouldOfferLogin(gate)) {
      result.needsLogin = true;
      result.loginUrl = loginInfo
          ? QString::fromUtf8(loginInfo->loginUrl)
          : QUrl(url).scheme() + QStringLiteral("://") + QUrl(url).host();
      result.loginName = loginInfo ? QString::fromUtf8(loginInfo->name)
                                   : QUrl(url).host();
    }
  };
  auto kindText = [](const QString& kind, int status) {
    if (kind == QStringLiteral("timeout")) return QStringLiteral("超时");
    if (kind == QStringLiteral("network")) return QStringLiteral("网络不通");
    if (kind == QStringLiteral("http"))
      return QStringLiteral("HTTP %1").arg(status);
    if (kind == QStringLiteral("captcha"))
      return QStringLiteral("验证码/人机验证拦截");
    if (kind == QStringLiteral("login-wall"))
      return QStringLiteral("需要登录");
    if (kind == QStringLiteral("cancelled")) return QStringLiteral("已取消");
    if (kind == QStringLiteral("parse-empty"))
      return QStringLiteral("解析不出歌词正文");
    return kind;
  };
  // 直连腿（有内存会话 Cookie 时带上；凭据本身从不经过本工具）
  std::map<QString, QString> headers;
  const QString host = QUrl(url).host().toLower();
  if (auto it = sessionCookies_.find(host); it != sessionCookies_.end())
    headers[QStringLiteral("Cookie")] = it->second;
  RawResponse direct = performGet(QUrl(url), true, headers);
  result.statusCode = direct.status;
  result.directStatusCode = direct.status;
  bool loginWall = false;
  if (direct.cancelled) {
    result.cancelled = true;
    result.failureKind = QStringLiteral("cancelled");
    result.directFailureKind = result.failureKind;
    result.error = QStringLiteral("已取消抓取正文。");
    return result;
  }
  if (direct.timeout) result.failureKind = QStringLiteral("timeout");
  else if (direct.networkError)
    result.failureKind = QStringLiteral("network");
  else if (direct.status >= 400)
    result.failureKind = QStringLiteral("http");
  if (!direct.networkError && !direct.timeout && direct.status >= 200 &&
      direct.status < 300) {
    const std::string html = decodeBody(direct.body, direct.contentType);
    const QString qhtml = QString::fromUtf8(html);
    loginWall = looksLikeLoginWall(qhtml);
    const bool captchaWall = looksLikeCaptchaWall(qhtml);
    const QString text = extractBodyText(qhtml, url, locateTitle,
                                         queryArtist);
    if (!text.trimmed().isEmpty() && !loginWall) {
      result.ok = true;
      result.text = text;
      result.usedRoute = QStringLiteral("direct");
      result.failureKind.clear();
      return result;
    }
    if (captchaWall) result.failureKind = QStringLiteral("captcha");
    else if (loginWall) result.failureKind = QStringLiteral("login-wall");
    else result.failureKind = QStringLiteral("parse-empty");
  }
  result.directFailureKind = result.failureKind;
  if (direct.status == 401 || direct.status == 403) {
    // 明确拒绝不回退备用（换路治不好权限）；技术手段至此穷尽，
    // 命中登录门才提示登录后抓取。
    fillLoginGate(/*backupDone=*/true, direct.status, loginWall);
    result.failureKind = QStringLiteral("http");
    result.directFailureKind = result.failureKind;
    result.detail = QStringLiteral("直连：HTTP %1（明确拒绝，不走备用线路）")
                        .arg(direct.status);
    result.error = result.needsLogin
        ? QStringLiteral("来源需要登录（HTTP %1）。可点「登录后抓取」在系统浏览器登录后粘贴会话重试。").arg(direct.status)
        : QStringLiteral("来源拒绝访问（HTTP %1），可能需要登录；请打开来源页复制歌词。").arg(direct.status);
    return result;
  }
  // 备用线路腿：自有中转 {base}/fetch?url=；Enzonic 搜索应用无此
  // 端点（实测只有 /search-check），不 invent 调用，视为不可用。
  const QString base = stripSlash(config_.fallbackBaseUrl.trimmed());
  bool backupDone = base.isEmpty() || isEnzonicSearchBase(base);
  bool backupTried = false;
  if (!backupDone && !cancelRequested()) {
    backupTried = true;
    const QUrl fetchUrl(base + QStringLiteral("/fetch?url=") +
                        QString::fromUtf8(QUrl::toPercentEncoding(url)));
    RawResponse backup = performGet(fetchUrl, false);
    backupDone = true;
    result.backupStatusCode = backup.status;
    if (backup.cancelled) {
      result.cancelled = true;
      result.backupFailureKind = QStringLiteral("cancelled");
      result.failureKind = QStringLiteral("cancelled");
      result.detail = QStringLiteral("直连：%1；备用线路：已取消")
                          .arg(kindText(result.directFailureKind,
                                        result.directStatusCode));
      result.error = QStringLiteral("已取消抓取正文。");
      return result;
    }
    if (backup.timeout) result.backupFailureKind = QStringLiteral("timeout");
    else if (backup.networkError)
      result.backupFailureKind = QStringLiteral("network");
    else if (backup.status >= 400)
      result.backupFailureKind = QStringLiteral("http");
    if (backup.status == 401 || backup.status == 403) {
      fillLoginGate(true, backup.status, loginWall);
      result.failureKind = QStringLiteral("http");
      result.statusCode = backup.status;
      result.detail =
          QStringLiteral("直连：%1；备用线路：HTTP %2（明确拒绝）")
              .arg(kindText(result.directFailureKind,
                            result.directStatusCode))
              .arg(backup.status);
      result.error = QStringLiteral("备用线路拒绝访问（HTTP %1）。")
                         .arg(backup.status);
      return result;
    }
    if (!backup.networkError && !backup.timeout && backup.status >= 200 &&
        backup.status < 300) {
      const QJsonDocument doc = QJsonDocument::fromJson(backup.body);
      QString text;
      if (doc.isObject()) {
        const QJsonObject root = doc.object();
        if (root.value(QStringLiteral("ok")).toBool())
          text = root.value(QStringLiteral("text")).toString();
      }
      if (!text.trimmed().isEmpty())
        text = cleanFetchedBodyText(text, locateTitle, queryArtist);
      if (text.trimmed().isEmpty()) {
        const std::string html = decodeBody(backup.body, backup.contentType);
        text = extractBodyText(QString::fromUtf8(html), url, locateTitle,
                               queryArtist);
      }
      if (!text.trimmed().isEmpty()) {
        result.ok = true;
        result.text = text;
        result.usedRoute = QStringLiteral("backup");
        result.failureKind.clear();
        result.statusCode = backup.status;
        return result;
      }
      result.backupFailureKind = QStringLiteral("parse-empty");
    }
    // 最终分类取备用腿（决定结果的那条），状态码与原因对齐（S12）。
    if (!result.backupFailureKind.isEmpty()) {
      result.failureKind = result.backupFailureKind;
      result.statusCode = backup.status;
    }
  }
  fillLoginGate(backupDone, direct.status, loginWall);
  if (result.failureKind.isEmpty())
    result.failureKind = result.needsLogin
                             ? QStringLiteral("login-wall")
                             : QStringLiteral("parse-empty");
  result.detail =
      QStringLiteral("直连：%1").arg(kindText(result.directFailureKind,
                                              result.directStatusCode));
  if (backupTried)
    result.detail +=
        QStringLiteral("；备用线路：%1")
            .arg(kindText(result.backupFailureKind,
                          result.backupStatusCode));
  else
    result.detail += QStringLiteral("；备用线路不可用");
  result.error = result.needsLogin
      ? QStringLiteral("直连与备用线路都已试过仍抓不到正文，这个来源需要登录。可点「登录后抓取」。")
      : QStringLiteral(
            "正文没抓到（%1）。点「查看来源」打开，复制回来粘到下方框里编辑生成预览。")
            .arg(result.detail);
  return result;
}

std::vector<lyriccore::SearchCandidate> SearchNetClient::fetchExtraSources(
    const lyriccore::SearchQuery& query) {
  return fetchExtraSourcesDetailed(query).candidates;
}

SearchNetClient::ExtraSourcesResult
SearchNetClient::fetchExtraSourcesDetailed(
    const lyriccore::SearchQuery& query,
    const SourceStatusCallback& onStatus) {
  ExtraSourcesResult result;
  auto emitStatus = [&](SourceStatus st) {
    result.statuses.push_back(st);
    if (onStatus) onStatus(st);
  };
  auto appendUnique = [&](std::vector<lyriccore::SearchCandidate> cs) {
    for (auto& c : cs) {
      bool dup = false;
      for (const auto& e : result.candidates)
        if (e.text == c.text && e.source == c.source) dup = true;
      if (!dup) result.candidates.push_back(c);
    }
  };
  // 入池前相关性核对：错歌过滤计数，返回采信数。
  auto acceptRelevant = [&](std::vector<lyriccore::SearchCandidate> cs,
                            int& filtered) {
    std::vector<lyriccore::SearchCandidate> keep;
    for (auto& c : cs) {
      QString why;
      if (candidateMatchesQuery(query, c, &why))
        keep.push_back(std::move(c));
      else
        ++filtered;
    }
    const int before = (int)result.candidates.size();
    appendUnique(std::move(keep));
    return (int)result.candidates.size() - before;
  };
  auto rawKind = [](const RawResponse& r) {
    if (r.cancelled) return QStringLiteral("cancelled");
    if (r.timeout) return QStringLiteral("timeout");
    if (r.networkError) return QStringLiteral("network");
    if (r.status == 429) return QStringLiteral("captcha");
    if (r.status >= 400) return QStringLiteral("http");
    return QString();
  };
  const QString title = QString::fromUtf8(query.title).trimmed();
  const QString artist = QString::fromUtf8(query.artist).trimmed();
  const QString q = (title + QLatin1Char(' ') + artist).trimmed();

  // ---- LRCLIB（直连优先、备用 /lrclib 兜底；401/403 不回退）----
  {
    SourceStatus st;
    st.source = QStringLiteral("LRCLIB 歌词库");
    const QString lrclibBase = stripSlash(config_.lrclibBaseUrl.trimmed());
    if (cancelRequested()) {
      st.kind = QStringLiteral("cancelled");
      result.cancelled = true;
    } else if (lrclibBase.isEmpty() || q.isEmpty()) {
      st.kind = QStringLiteral("skipped");
      st.detail = q.isEmpty() ? QStringLiteral("无歌名/歌手")
                              : QStringLiteral("未配置该来源");
    } else {
      QString u = lrclibBase + QStringLiteral("/api/search?q=") +
                  QString::fromUtf8(QUrl::toPercentEncoding(q));
      if (!title.isEmpty())
        u += QStringLiteral("&track_name=") +
             QString::fromUtf8(QUrl::toPercentEncoding(title));
      RawResponse r = performGet(QUrl(u), false);
      st.route = QStringLiteral("direct");
      st.statusCode = r.status;
      int filtered = 0;
      int accepted = 0;
      if (!r.networkError && !r.timeout && !r.cancelled && r.status >= 200 &&
          r.status < 300)
        accepted = acceptRelevant(
            lyriccore::parseLrclibCandidates(r.body.toStdString(),
                                             "LRCLIB 歌词库", query.title,
                                             u.toStdString()),
            filtered);
      // 直连失败/无采信才走备用 /lrclib（401/403 明确拒绝不回退，
      // 取消也不回退）。
      const QString base = stripSlash(config_.fallbackBaseUrl.trimmed());
      if (accepted == 0 && !r.cancelled && !cancelRequested() &&
          !base.isEmpty() && !isEnzonicSearchBase(base) &&
          r.status != 401 && r.status != 403) {
        const QUrl bu(base + QStringLiteral("/lrclib?q=") +
                      QString::fromUtf8(QUrl::toPercentEncoding(q)));
        RawResponse br = performGet(bu, false);
        if (!br.networkError && !br.timeout && !br.cancelled &&
            br.status >= 200 && br.status < 300) {
          const int got = acceptRelevant(
              lyriccore::parseLrclibCandidates(
                  br.body.toStdString(), "LRCLIB 歌词库 · 备用线路",
                  query.title, bu.toString().toStdString()),
              filtered);
          if (got > 0) {
            accepted = got;
            st.route = QStringLiteral("backup");
            st.statusCode = br.status;
          }
        } else if (!rawKind(br).isEmpty() && rawKind(r).isEmpty()) {
          // 直连有响应但无采信、备用失败：如实报备用失败原因。
          st.detail = QStringLiteral("备用线路%1")
                          .arg(br.timeout ? QStringLiteral("超时")
                               : br.status >= 400
                                   ? QStringLiteral("HTTP %1").arg(br.status)
                                   : QStringLiteral("网络不通"));
        }
      }
      st.count = accepted;
      st.filtered = filtered;
      if (r.cancelled || cancelRequested()) {
        st.kind = accepted > 0 ? QStringLiteral("ok")
                               : QStringLiteral("cancelled");
        result.cancelled = true;
      } else if (accepted > 0) {
        st.kind = QStringLiteral("ok");
      } else if (!rawKind(r).isEmpty()) {
        st.kind = rawKind(r);
        st.detail = st.kind == QStringLiteral("captcha")
                        ? QStringLiteral("限流/验证码，下一步靠其它来源")
                        : QStringLiteral("下一步靠其它来源");
      } else {
        st.kind = QStringLiteral("empty");
        st.detail = filtered > 0
                        ? QStringLiteral("回来的歌名对不上，已过滤")
                        : QStringLiteral("该库无此歌或无正文");
      }
    }
    emitStatus(st);
  }

  // ---- Musixmatch（有密钥才查；无密钥如实报未查询及原因）----
  {
    SourceStatus st;
    st.source = QStringLiteral("Musixmatch");
    if (cancelRequested()) {
      st.kind = QStringLiteral("cancelled");
      result.cancelled = true;
    } else if (config_.musixmatchKey.trimmed().isEmpty() ||
               title.isEmpty()) {
      st.kind = QStringLiteral("skipped");
      st.detail = title.isEmpty()
                      ? QStringLiteral("无歌名")
                      : QStringLiteral("未设置密钥，在设置里填后才查");
    } else {
      const QString base = stripSlash(config_.musixmatchBaseUrl.trimmed());
      const QUrl u(base + QStringLiteral("/matcher.lyrics.get?q_track=") +
                   QString::fromUtf8(QUrl::toPercentEncoding(title)) +
                   QStringLiteral("&q_artist=") +
                   QString::fromUtf8(QUrl::toPercentEncoding(artist)) +
                   QStringLiteral("&apikey=") +
                   QString::fromUtf8(QUrl::toPercentEncoding(
                       config_.musixmatchKey.trimmed())));
      RawResponse r = performGet(u, false);
      st.route = QStringLiteral("direct");
      st.statusCode = r.status;
      int filtered = 0;
      int accepted = 0;
      int apiStatus = 0;
      if (!r.networkError && !r.timeout && !r.cancelled && r.status >= 200 &&
          r.status < 300) {
        const QJsonDocument doc = QJsonDocument::fromJson(r.body);
        apiStatus = doc.object()
                        .value(QStringLiteral("message"))
                        .toObject()
                        .value(QStringLiteral("header"))
                        .toObject()
                        .value(QStringLiteral("status_code"))
                        .toInt();
        if (apiStatus == 0 || apiStatus == 200)
          accepted = acceptRelevant(
              lyriccore::parseMusixmatchCandidates(r.body.toStdString(),
                                                   query.title, query.artist),
              filtered);
      }
      st.count = accepted;
      st.filtered = filtered;
      if (r.cancelled || cancelRequested()) {
        st.kind = accepted > 0 ? QStringLiteral("ok")
                               : QStringLiteral("cancelled");
        result.cancelled = true;
      } else if (accepted > 0) {
        st.kind = QStringLiteral("ok");
      } else if (apiStatus == 401 || apiStatus == 403) {
        st.kind = QStringLiteral("http");
        st.statusCode = apiStatus;
        st.detail = QStringLiteral("密钥被拒绝，检查设置里的密钥");
      } else if (apiStatus == 404) {
        st.kind = QStringLiteral("empty");
        st.detail = QStringLiteral("该库无此歌");
      } else if (!rawKind(r).isEmpty()) {
        st.kind = rawKind(r);
        st.detail = QStringLiteral("下一步靠其它来源");
      } else {
        st.kind = QStringLiteral("empty");
        st.detail = QStringLiteral("该库无此歌或无正文");
      }
    }
    emitStatus(st);
  }

  // ---- 中央共享歌库（搜索列表先核相关性，再逐首取正文，最多 5）----
  {
    SourceStatus st;
    st.source = QStringLiteral("中央共享歌库");
    const QString central = stripSlash(config_.centralBaseUrl.trimmed());
    if (cancelRequested()) {
      st.kind = QStringLiteral("cancelled");
      result.cancelled = true;
    } else if (central.isEmpty() || q.isEmpty()) {
      st.kind = QStringLiteral("skipped");
      st.detail = q.isEmpty() ? QStringLiteral("无歌名/歌手")
                              : QStringLiteral("未配置该来源");
    } else {
      const QString backupBase = stripSlash(config_.fallbackBaseUrl.trimmed());
      bool usedBackup = false;
      auto centralGet = [&](const QString& path) -> RawResponse {
        RawResponse r = performGet(QUrl(central + path), false);
        const bool retryable =
            r.networkError || r.timeout || r.status >= 500;
        if (retryable && !r.cancelled && r.status != 401 &&
            r.status != 403 && !backupBase.isEmpty() &&
            !isEnzonicSearchBase(backupBase)) {
          RawResponse br =
              performGet(QUrl(backupBase + QStringLiteral("/shared") + path),
                         false);
          if (!br.cancelled) {
            usedBackup = true;
            return br;
          }
          return br;
        }
        return r;
      };
      RawResponse r = centralGet(
          QStringLiteral("/search?q=") +
          QString::fromUtf8(QUrl::toPercentEncoding(q)));
      st.statusCode = r.status;
      int filtered = 0;
      int accepted = 0;
      int bodyFailed = 0;
      if (!r.networkError && !r.timeout && !r.cancelled && r.status >= 200 &&
          r.status < 300) {
        auto withText = lyriccore::parseCentralCandidates(
            r.body.toStdString(), "中央共享歌库");
        if (!withText.empty()) {
          accepted = acceptRelevant(std::move(withText), filtered);
        } else {
          int fetched = 0;
          for (const auto& ref :
               lyriccore::parseCentralSearchList(r.body.toStdString())) {
            if (cancelRequested()) break;
            if (ref.id.empty() || fetched >= 5) continue;
            // 取正文前先核标题/歌手，错歌不占取正文名额。
            lyriccore::SearchCandidate probe;
            probe.title = ref.artist.empty()
                              ? ref.title
                              : ref.title + " · " + ref.artist;
            QString why;
            if (!candidateMatchesQuery(query, probe, &why)) {
              ++filtered;
              continue;
            }
            ++fetched;
            RawResponse sr = centralGet(
                QStringLiteral("/song?id=") +
                QString::fromUtf8(QUrl::toPercentEncoding(
                    QString::fromUtf8(ref.id))));
            if (!sr.networkError && !sr.timeout && !sr.cancelled &&
                sr.status >= 200 && sr.status < 300) {
              const int got = acceptRelevant(
                  lyriccore::parseCentralSong(sr.body.toStdString(),
                                              "中央共享歌库", ref.title),
                  filtered);
              accepted += got;
              if (got == 0) ++bodyFailed;
            } else if (!sr.cancelled) {
              ++bodyFailed;
            }
          }
        }
      }
      st.count = accepted;
      st.filtered = filtered;
      st.route = usedBackup ? QStringLiteral("backup")
                            : QStringLiteral("direct");
      if (r.cancelled || cancelRequested()) {
        st.kind = accepted > 0 ? QStringLiteral("ok")
                               : QStringLiteral("cancelled");
        result.cancelled = true;
      } else if (accepted > 0) {
        st.kind = QStringLiteral("ok");
        if (bodyFailed > 0)
          st.detail = QStringLiteral("另有 %1 首取正文失败").arg(bodyFailed);
      } else if (!rawKind(r).isEmpty()) {
        st.kind = rawKind(r);
        st.detail = QStringLiteral("下一步靠其它来源");
      } else {
        st.kind = QStringLiteral("empty");
        st.detail = filtered > 0
                        ? QStringLiteral("回来的歌名对不上，已过滤")
                    : bodyFailed > 0
                        ? QStringLiteral("%1 首取正文失败").arg(bodyFailed)
                        : QStringLiteral("中央库无此歌");
      }
    }
    emitStatus(st);
  }

  qCInfo(lcSearch) << "extra sources candidates"
                   << int(result.candidates.size()) << "cancelled"
                   << result.cancelled;
  return result;
}
