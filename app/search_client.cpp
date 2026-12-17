// 全网搜索真实 transport 实现。URL/浏览器头/备用形状来源见 .hpp 文件头。
#include "search_client.hpp"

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
}  // namespace

SearchNetClient::SearchNetClient(QObject* parent)
    : QObject(parent), nam_(new QNetworkAccessManager(this)) {}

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
  // Electron 一致口径：查询串后加「 歌词」。
  return QString::fromUtf8(query.queryString()) + QStringLiteral(" 歌词");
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

SearchTransportResponse SearchNetClient::perform(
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
  const int timeoutMs =
      request.timeoutMs >= 100 ? request.timeoutMs : config_.timeoutMs;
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
  QTimer watchdog;
  watchdog.setSingleShot(true);
  QObject::connect(&watchdog, &QTimer::timeout, reply, [&] {
    timedOut = true;
    reply->abort();
  });
  watchdog.start(timeoutMs);
  QEventLoop loop;
  QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  loop.exec();
  watchdog.stop();

  const int status =
      reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  const QNetworkReply::NetworkError netError = reply->error();
  const QByteArray body = timedOut ? QByteArray() : reply->readAll();
  const QByteArray contentType =
      reply->header(QNetworkRequest::ContentTypeHeader).toByteArray();
  reply->deleteLater();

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

// ---- 候选正文抓取 + 多来源（0.3.0 服务批）----
// 线路口径同文件头：直连优先、网络错误/超时/5xx 才走备用线路、
// 401/403 明确拒绝不回退；备用默认 Enzonic 搜索应用（配置可改/off）。
namespace {
QString stripSlash(QString s) {
  while (s.endsWith(QLatin1Char('/'))) s.chop(1);
  return s;
}
QString settingsValue(const QString& settingsDir, const char* envName,
                      const char* key) {
  const QString env = qEnvironmentVariable(envName).trimmed();
  if (!env.isEmpty()) return env;
  QString dir = settingsDir;
  if (dir.isEmpty())
    dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  if (dir.isEmpty()) return QString();
  QSettings st(dir + QStringLiteral("/settings.ini"), QSettings::IniFormat);
  return st.value(QString::fromUtf8(key)).toString().trimmed();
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
  return settingsValue(settingsDir, "LYRICTOOL_MUSIXMATCH_KEY",
                       "tqQtMusixmatchKey");
}

SearchNetClient::RawResponse SearchNetClient::performGet(
    const QUrl& url, bool browserHeaders,
    const std::map<QString, QString>& extraHeaders) {
  RawResponse out;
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
  QTimer watchdog;
  watchdog.setSingleShot(true);
  QObject::connect(&watchdog, &QTimer::timeout, reply, [&] {
    timedOut = true;
    reply->abort();
  });
  watchdog.start(timeoutMs);
  QEventLoop loop;
  QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  loop.exec();
  watchdog.stop();
  out.status =
      reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  out.timeout = timedOut;
  out.networkError = !timedOut &&
                     reply->error() != QNetworkReply::NoError &&
                     out.status < 400;
  out.body = timedOut ? QByteArray() : reply->readAll();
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
    const lyriccore::SearchCandidate& candidate) {
  BodyResult result;
  const QString url = QString::fromUtf8(candidate.url).trimmed();
  result.host = QUrl(url).host().toLower();
  if (!candidate.text.empty()) {
    result.ok = true;
    result.text = QString::fromUtf8(candidate.text);
    result.usedRoute = QStringLiteral("direct");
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
  // 直连腿（有内存会话 Cookie 时带上；凭据本身从不经过本工具）
  std::map<QString, QString> headers;
  const QString host = QUrl(url).host().toLower();
  if (auto it = sessionCookies_.find(host); it != sessionCookies_.end())
    headers[QStringLiteral("Cookie")] = it->second;
  RawResponse direct = performGet(QUrl(url), true, headers);
  result.statusCode = direct.status;
  bool loginWall = false;
  bool captchaWall = false;
  bool parseEmpty = false;
  if (direct.timeout) result.failureKind = QStringLiteral("timeout");
  else if (direct.networkError)
    result.failureKind = QStringLiteral("network");
  else if (direct.status >= 400)
    result.failureKind = QStringLiteral("http");
  if (!direct.networkError && !direct.timeout && direct.status >= 200 &&
      direct.status < 300) {
    const std::string html = decodeBody(direct.body, direct.contentType);
    loginWall = lyriccore::isLoginWallHtml(html);
    const QString lowHtml = QString::fromUtf8(html).toLower();
    captchaWall = lowHtml.contains(QStringLiteral("captcha")) ||
                  lowHtml.contains(QStringLiteral("安全验证")) ||
                  lowHtml.contains(QStringLiteral("verify you are human")) ||
                  lowHtml.contains(QStringLiteral("attention required"));
    const std::string text =
        lyriccore::extractLyricsFromHtml(html, candidate.url);
    if (!text.empty() && !loginWall) {
      result.ok = true;
      result.text = QString::fromUtf8(text);
      result.usedRoute = QStringLiteral("direct");
      result.failureKind.clear();
      return result;
    }
    parseEmpty = text.empty();
    if (captchaWall) result.failureKind = QStringLiteral("captcha");
    else if (loginWall) result.failureKind = QStringLiteral("login-wall");
    else if (parseEmpty)
      result.failureKind = QStringLiteral("parse-empty");
  }
  if (direct.status == 401 || direct.status == 403) {
    // 明确拒绝不回退备用（换路治不好权限）；技术手段至此穷尽，
    // 命中登录门才提示登录后抓取。
    fillLoginGate(/*backupDone=*/true, direct.status, loginWall);
    result.failureKind = QStringLiteral("http");
    result.error = result.needsLogin
        ? QStringLiteral("来源需要登录（HTTP %1）。可点「登录后抓取」在系统浏览器登录后粘贴会话重试。").arg(direct.status)
        : QStringLiteral("来源拒绝访问（HTTP %1），可能需要登录；请打开来源页复制歌词。").arg(direct.status);
    return result;
  }
  // 备用线路腿：自有中转 {base}/fetch?url=；Enzonic 搜索应用无此
  // 端点（实测只有 /search-check），不 invent 调用，视为不可用。
  const QString base = stripSlash(config_.fallbackBaseUrl.trimmed());
  bool backupDone = base.isEmpty() || isEnzonicSearchBase(base);
  if (!backupDone) {
    const QUrl fetchUrl(base + QStringLiteral("/fetch?url=") +
                        QString::fromUtf8(QUrl::toPercentEncoding(url)));
    RawResponse backup = performGet(fetchUrl, false);
    backupDone = true;
    result.statusCode = backup.status;
    if (backup.status == 401 || backup.status == 403) {
      fillLoginGate(true, backup.status, loginWall);
      result.failureKind = QStringLiteral("http");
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
      if (text.trimmed().isEmpty()) {
        const std::string html = decodeBody(backup.body, backup.contentType);
        text = QString::fromUtf8(
            lyriccore::extractLyricsFromHtml(html, candidate.url));
      }
      if (!text.trimmed().isEmpty()) {
        result.ok = true;
        result.text = text;
        result.usedRoute = QStringLiteral("backup");
        result.failureKind.clear();
        return result;
      }
    }
  }
  fillLoginGate(backupDone, direct.status, loginWall);
  if (result.failureKind.isEmpty())
    result.failureKind = result.needsLogin
                             ? QStringLiteral("login-wall")
                             : QStringLiteral("parse-empty");
  result.error = result.needsLogin
      ? QStringLiteral("直连与备用线路都已试过仍抓不到正文，这个来源需要登录。可点「登录后抓取」。")
      : QStringLiteral(
            "正文没抓到。点「查看来源」打开，复制回来粘到下方框里编辑生成预览。");
  return result;
}

std::vector<lyriccore::SearchCandidate> SearchNetClient::fetchExtraSources(
    const lyriccore::SearchQuery& query) {
  std::vector<lyriccore::SearchCandidate> out;
  const QString title = QString::fromUtf8(query.title).trimmed();
  const QString artist = QString::fromUtf8(query.artist).trimmed();
  const QString q = (title + QLatin1Char(' ') + artist).trimmed();
  auto appendUnique = [&out](std::vector<lyriccore::SearchCandidate> cs) {
    for (auto& c : cs) {
      bool dup = false;
      for (const auto& e : out)
        if (e.text == c.text && e.source == c.source) dup = true;
      if (!dup) out.push_back(c);
    }
  };
  // LRCLIB 直连（Electron wmFetchLRCLIBDirect 第一式）
  const QString lrclibBase = stripSlash(config_.lrclibBaseUrl.trimmed());
  bool lrclibGot = false;
  if (!lrclibBase.isEmpty() && !q.isEmpty()) {
    QString u = lrclibBase + QStringLiteral("/api/search?q=") +
                QString::fromUtf8(QUrl::toPercentEncoding(q));
    if (!title.isEmpty())
      u += QStringLiteral("&track_name=") +
           QString::fromUtf8(QUrl::toPercentEncoding(title));
    RawResponse r = performGet(QUrl(u), false);
    if (!r.networkError && !r.timeout && r.status >= 200 && r.status < 300) {
      auto cs = lyriccore::parseLrclibCandidates(
          r.body.toStdString(), "LRCLIB 歌词库", query.title, u.toStdString());
      lrclibGot = !cs.empty();
      appendUnique(cs);
    }
    // 直连失败/无结果才走备用 /lrclib（401 不回退）
    const QString base = stripSlash(config_.fallbackBaseUrl.trimmed());
    if (!lrclibGot && !base.isEmpty() && !isEnzonicSearchBase(base) &&
        r.status != 401 && r.status != 403) {
      const QUrl bu(base + QStringLiteral("/lrclib?q=") +
                    QString::fromUtf8(QUrl::toPercentEncoding(q)));
      RawResponse br = performGet(bu, false);
      if (!br.networkError && !br.timeout && br.status >= 200 &&
          br.status < 300)
        appendUnique(lyriccore::parseLrclibCandidates(
            br.body.toStdString(), "LRCLIB 歌词库 · 备用线路", query.title,
            bu.toString().toStdString()));
    }
  }
  // Musixmatch（有密钥才查；无密钥不发请求）
  if (!config_.musixmatchKey.trimmed().isEmpty() && !title.isEmpty()) {
    const QString base = stripSlash(config_.musixmatchBaseUrl.trimmed());
    const QUrl u(base + QStringLiteral("/matcher.lyrics.get?q_track=") +
                 QString::fromUtf8(QUrl::toPercentEncoding(title)) +
                 QStringLiteral("&q_artist=") +
                 QString::fromUtf8(QUrl::toPercentEncoding(artist)) +
                 QStringLiteral("&apikey=") +
                 QString::fromUtf8(QUrl::toPercentEncoding(
                     config_.musixmatchKey.trimmed())));
    RawResponse r = performGet(u, false);
    if (!r.networkError && !r.timeout && r.status >= 200 && r.status < 300)
      appendUnique(lyriccore::parseMusixmatchCandidates(
          r.body.toStdString(), query.title, query.artist));
  }
  // 中央共享歌库（默认现有中央库 Worker；Electron 口径：
  // GET /search?q=<歌名 歌手> 只回元数据，再 GET /song?id= 取正文。
  // 直连失败且备用是自有中转时走 {备用}/shared 前缀（relay 形状）；
  // Enzonic 搜索应用无此端点，不 invent。401/403 不回退。）
  const QString central = stripSlash(config_.centralBaseUrl.trimmed());
  if (!central.isEmpty() && !q.isEmpty()) {
    const QString backupBase = stripSlash(config_.fallbackBaseUrl.trimmed());
    auto centralGet = [&](const QString& path) -> RawResponse {
      RawResponse r = performGet(QUrl(central + path), false);
      const bool retryable =
          r.networkError || r.timeout || r.status >= 500;
      if (retryable && r.status != 401 && r.status != 403 &&
          !backupBase.isEmpty() && !isEnzonicSearchBase(backupBase))
        r = performGet(QUrl(backupBase + QStringLiteral("/shared") + path),
                       false);
      return r;
    };
    RawResponse r = centralGet(
        QStringLiteral("/search?q=") +
        QString::fromUtf8(QUrl::toPercentEncoding(q)));
    if (!r.networkError && !r.timeout && r.status >= 200 && r.status < 300) {
      // 列表项若已带正文直接采信；否则按 id 取全文（最多 5 首入池）。
      auto withText = lyriccore::parseCentralCandidates(
          r.body.toStdString(), "中央共享歌库");
      appendUnique(withText);
      if (withText.empty()) {
        int fetched = 0;
        for (const auto& ref :
             lyriccore::parseCentralSearchList(r.body.toStdString())) {
          if (ref.id.empty() || fetched >= 5) continue;
          ++fetched;
          RawResponse sr = centralGet(
              QStringLiteral("/song?id=") +
              QString::fromUtf8(QUrl::toPercentEncoding(
                  QString::fromUtf8(ref.id))));
          if (!sr.networkError && !sr.timeout && sr.status >= 200 &&
              sr.status < 300)
            appendUnique(lyriccore::parseCentralSong(
                sr.body.toStdString(), "中央共享歌库", ref.title));
        }
      }
    }
  }
  qCInfo(lcSearch) << "extra sources candidates" << int(out.size());
  return out;
}
