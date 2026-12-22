// 翻译网络层骨架实现。接口形状来源与待对齐项见 translate_client.hpp 文件头。
// 日志纪律：只记线路（直连/备用线路）、主机名、状态码、耗时、文本长度、
// 目标语言；不记歌词/译文正文，不记密钥，不记完整 URL（可能带查询参数）。
#include "translate_client.hpp"
#include "network_watch.hpp"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QUrlQuery>

Q_LOGGING_CATEGORY(lcTranslate, "lyric.translate")

namespace {

QString langNameFor(const QString& code) {
  return TranslateClient::targetLangName(code);
}

}  // namespace

struct TranslateClient::Job {
  QString text;
  QString targetLang;
  QElapsedTimer timer;
  QNetworkReply* reply = nullptr;  // 当前腿的回复（取消用）
  bool cancelled = false;
  quint64 netGeneration = 0;       // 本腿开始时的网络代号
  bool retriedAfterNetChange = false;
};

TranslateClient::TranslateClient(QObject* parent)
    : QObject(parent),
      nam_(new QNetworkAccessManager(this)),
      builder_(&TranslateClient::defaultBuildRequest),
      parser_(&TranslateClient::defaultParseResponse) {
  NetworkWatch::instance().registerManager(nam_);
}

TranslateClient::~TranslateClient() = default;

void TranslateClient::setRequestBuilder(RequestBuilder builder) {
  customBuilder_ = static_cast<bool>(builder);
  builder_ = builder ? std::move(builder)
                     : RequestBuilder(&TranslateClient::defaultBuildRequest);
}

// 目标语言集单一来源：照 Electron AI_LANG_NAMES（index.html 约
// 19626 行，translate_client.hpp 文件头核实记录）14 种。
QVector<std::pair<QString, QString>> TranslateClient::targetLanguages() {
  return {
      {QStringLiteral("en"), QStringLiteral("English")},
      {QStringLiteral("ja"), QStringLiteral("日本語")},
      {QStringLiteral("ko"), QStringLiteral("한국어")},
      {QStringLiteral("zh-TW"), QStringLiteral("繁體中文")},
      {QStringLiteral("zh-CN"), QStringLiteral("简体中文")},
      {QStringLiteral("es"), QStringLiteral("Español")},
      {QStringLiteral("fr"), QStringLiteral("Français")},
      {QStringLiteral("de"), QStringLiteral("Deutsch")},
      {QStringLiteral("ru"), QStringLiteral("Русский")},
      {QStringLiteral("pt"), QStringLiteral("Português")},
      {QStringLiteral("it"), QStringLiteral("Italiano")},
      {QStringLiteral("ar"), QStringLiteral("العربية")},
      {QStringLiteral("he"), QStringLiteral("עברית")},
      {QStringLiteral("el"), QStringLiteral("Ελληνικά")},
  };
}
bool TranslateClient::isSupportedTargetLang(const QString& code) {
  for (const auto& kv : targetLanguages())
    if (kv.first == code) return true;
  return false;
}
QString TranslateClient::targetLangName(const QString& code) {
  for (const auto& kv : targetLanguages())
    if (kv.first == code) return kv.second;
  return code;
}

void TranslateClient::setResponseParser(ResponseParser parser) {
  parser_ = parser ? std::move(parser)
                   : ResponseParser(&TranslateClient::defaultParseResponse);
}

void TranslateClient::failAsync(const QString& message) {
  // 降级也走异步信号：调用方在 translate() 返回后连接/等待的写法不受影响。
  QTimer::singleShot(0, this, [this, message] {
    emit finished(false, QString(), message);
  });
}

void TranslateClient::translate(const QString& text,
                                const QString& targetLang) {
  if (text.trimmed().isEmpty()) {
    failAsync(QStringLiteral("没有可翻译的文本。"));
    return;
  }
  if (targetLang.trimmed().isEmpty()) {
    failAsync(QStringLiteral("未指定目标语言，翻译未进行。"));
    return;
  }
  const bool hasDirect = config_.directBaseUrl.isValid() &&
                         !config_.directBaseUrl.scheme().isEmpty();
  const bool hasKey = !config_.apiKey.trimmed().isEmpty();
  const bool aiReady = hasDirect && (!config_.requiresApiKey || hasKey);
  auto job = std::make_shared<Job>();
  job->text = text;
  job->targetLang = targetLang.trimmed();
  job->timer.start();
  if (aiReady) {
    startLeg(job, Leg::AiDirect);
    return;
  }
  if (config_.allowMachineFallback) {
    // 优雅降级：无密钥/未注入 AI 地址时走无密钥机翻（Google 直连
    // 优先、MyMemory 兜底），不死等、不假装 AI 已配置。
    qCInfo(lcTranslate) << "translate no-key machine route, lang"
                        << job->targetLang << "chars" << text.size()
                        << "hasDirect" << hasDirect << "hasKey" << hasKey;
    startLeg(job, Leg::MachineDirect);
    return;
  }
  qCInfo(lcTranslate) << "translate skipped: api key not configured, lang"
                      << targetLang << "chars" << text.size();
  failAsync(QStringLiteral(
      "翻译密钥未配置，已跳过翻译；请在设置中填写密钥，或改用本地方式。"
      "预览和导出仍是原文。"));
}

void TranslateClient::startLeg(const std::shared_ptr<Job>& job, Leg leg) {
  NetworkWatch::instance().checkBeforeRequest();
  job->netGeneration = NetworkWatch::instance().generation();
  QUrl base;
  QString legLabel;
  switch (leg) {
    case Leg::AiDirect:
      base = config_.directBaseUrl; legLabel = QStringLiteral("直连"); break;
    case Leg::AiFallback:
      base = config_.fallbackBaseUrl;
      legLabel = QStringLiteral("备用线路"); break;
    case Leg::MachineDirect:
      base = config_.machineDirectBaseUrl;
      legLabel = QStringLiteral("无密钥机翻直连"); break;
    case Leg::MachineFallback:
      base = config_.machineFallbackBaseUrl;
      legLabel = QStringLiteral("无密钥机翻兜底"); break;
  }
  BuiltRequest built;
  if (customBuilder_) {
    built = builder_(base, job->text, job->targetLang, config_);
  } else if (leg == Leg::MachineDirect) {
    built = googleBuildRequest(base, job->text, job->targetLang, config_);
  } else if (leg == Leg::MachineFallback) {
    built = myMemoryBuildRequest(base, job->text, job->targetLang, config_);
  } else {
    built = defaultBuildRequest(base, job->text, job->targetLang, config_);
  }
  QNetworkRequest request = built.request;
  request.setTransferTimeout(config_.timeoutMs);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);

  qCInfo(lcTranslate) << "translate leg" << legLabel << "host"
                      << built.request.url().host() << "lang"
                      << job->targetLang << "chars" << job->text.size()
                      << "timeoutMs" << config_.timeoutMs;

  emit legChanged(leg == Leg::AiDirect
                      ? QStringLiteral("ai-direct")
                      : leg == Leg::AiFallback
                            ? QStringLiteral("ai-backup")
                            : leg == Leg::MachineDirect
                                  ? QStringLiteral("machine-direct")
                                  : QStringLiteral("machine-backup"));
  QNetworkReply* reply = built.body.isEmpty()
                             ? nam_->get(request)
                             : nam_->post(request, built.body);
  job->reply = reply;

  // 自有超时兜底：transferTimeout 只在无数据传输时触发，
  // 慢速滴流响应仍可能拖过时限，故再加整腿计时，超时即中止并按
  // 网络错误处理（可走备用线路）。
  auto timedOut = std::make_shared<bool>(false);
  QTimer* timer = new QTimer(reply);
  timer->setSingleShot(true);
  connect(timer, &QTimer::timeout, reply, [reply, timedOut] {
    *timedOut = true;
    reply->abort();
  });
  timer->start(config_.timeoutMs);

  connect(reply, &QNetworkReply::finished, this,
          [this, job, reply, leg, timedOut] {
            onReplyFinished(job, reply, leg, *timedOut);
          });
}

void TranslateClient::onReplyFinished(const std::shared_ptr<Job>& job,
                                      QNetworkReply* reply, Leg leg,
                                      bool timedOut) {
  reply->deleteLater();
  if (job->reply == reply) job->reply = nullptr;
  if (job->cancelled ||
      reply->property("lyricTranslateCancelled").toBool()) {
    return;
  }

  const int status =
      reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  const QNetworkReply::NetworkError netError = reply->error();
  const qint64 elapsed = job->timer.elapsed();
  const bool isFallbackLeg =
      leg == Leg::AiFallback || leg == Leg::MachineFallback;
  // 下一腿：AI 直连失败且备用线路基址已注入（默认空）才走备用线路；
  // 无密钥机翻直连失败走 MyMemory 兜底。明确拒绝在下方先行拦截。
  const bool hasFallback =
      (leg == Leg::AiDirect && config_.fallbackBaseUrl.isValid() &&
       !config_.fallbackBaseUrl.scheme().isEmpty() &&
       config_.fallbackBaseUrl != config_.directBaseUrl) ||
      leg == Leg::MachineDirect;

  qCInfo(lcTranslate) << "translate leg" << int(leg) << "done"
                      << "status" << status << "netError" << int(netError)
                      << "timedOut" << timedOut << "elapsedMs" << elapsed;

  // 提供方明确拒绝：立即失败，不走备用线路（换线路也治不好密钥问题）。
  if (status == 401 || status == 403) {
    emit finished(false, QString(),
                  QStringLiteral("翻译密钥无效或无权限（HTTP %1），"
                                 "请检查对应提供方的密钥；已按规则不改走"
                                 "备用线路，预览和导出仍是原文。")
                      .arg(status));
    return;
  }

  // 网络错误 / 超时 / 服务端 5xx：可走备用线路。
  // 注：Qt 对 4xx/5xx 也置 netError，故网络错误只在无 HTTP 状态或
  // 状态 <400（如 200 后连接被断）时算可回退，4xx 明确拒绝不回退。
  const bool retryable =
      timedOut || status >= 500 ||
      (netError != QNetworkReply::NoError && status < 400);
  // 在途时网络已切换（开/关 VPN）：旧线路失败不算数，先在新
  // 环境同腿重试一次，再谈备用线路/失败结论。
  if (retryable && status < 500 && !job->retriedAfterNetChange &&
      NetworkWatch::instance().generation() != job->netGeneration) {
    job->retriedAfterNetChange = true;
    qCInfo(lcTranslate) << "network changed mid-translate, retrying leg";
    startLeg(job, leg);
    return;
  }
  if (retryable) {
    if (hasFallback) {
      qCInfo(lcTranslate) << "translate direct failed, switching to fallback";
      startLeg(job, leg == Leg::MachineDirect ? Leg::MachineFallback
                                              : Leg::AiFallback);
      return;
    }
    QString reason;
    if (timedOut) {
      reason = QStringLiteral("请求超时");
    } else if (status >= 500) {
      reason = QStringLiteral("服务端返回 HTTP %1").arg(status);
    } else {
      reason = QStringLiteral("网络连接失败");
    }
    emit finished(false, QString(),
                  isFallbackLeg
                      ? QStringLiteral("翻译失败：直连与备用线路均未成功（%1），"
                                       "请检查网络后再试；预览和导出仍是原文。")
                            .arg(reason)
                      : QStringLiteral("翻译失败：%1，且未配置备用线路，"
                                       "请检查网络后再试；预览和导出仍是原文。")
                            .arg(reason));
    return;
  }

  // 其余非 2xx（4xx 等明确拒绝）：立即失败，不回退。
  if (status < 200 || status >= 300) {
    emit finished(false, QString(),
                  QStringLiteral("翻译接口拒绝请求（HTTP %1），已跳过翻译；"
                                 "预览和导出仍是原文。")
                      .arg(status));
    return;
  }

  QString translated;
  QString parseError;
  if (!parser_(reply->readAll(), &translated, &parseError) ||
      translated.trimmed().isEmpty()) {
    emit finished(false, QString(),
                  parseError.isEmpty()
                      ? QStringLiteral("翻译结果为空或无法解析，已跳过翻译；"
                                       "预览和导出仍是原文。")
                      : parseError);
    return;
  }
  emit finished(true, translated, QString());
}

void TranslateClient::cancelAll() {
  // 在途回复逐个中止；Job::cancelled 保证中止后不再发 finished。
  // Job 只被回复的 finished 闭包持有，此处经 nam_ 的子对象枚举回复，
  // 并用属性标记取消（闭包里再查标记）。
  for (QNetworkReply* reply : nam_->findChildren<QNetworkReply*>()) {
    reply->setProperty("lyricTranslateCancelled", true);
    reply->abort();
  }
}

// 默认请求形状：OpenAI 兼容 chat/completions（Electron 版 8/9 家 AI
// 提供方同款，见文件头）。baseUrl 已以 /chat/completions 结尾则原样用，
// 否则补该路径。备用线路一腿复用同一形状 POST 到 fallbackBaseUrl，
// 待与备用线路服务端对齐（Electron 现有备用线路只有 GET /fetch 抓取，
// 未核实其是否支持此 POST；对齐前接线方勿假设线上可用）。
TranslateClient::BuiltRequest TranslateClient::defaultBuildRequest(
    const QUrl& baseUrl, const QString& text, const QString& targetLang,
    const Config& config) {
  const bool anthropic =
      config.authStyle == QStringLiteral("anthropic");
  QUrl url = baseUrl;
  QString path = url.path();
  while (path.endsWith(QLatin1Char('/'))) path.chop(1);
  if (anthropic) {
    if (!path.endsWith(QStringLiteral("/messages")))
      path += QStringLiteral("/v1/messages");
  } else if (!path.endsWith(QStringLiteral("/chat/completions"))) {
    path += QStringLiteral("/chat/completions");
  }
  url.setPath(path);

  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::ContentTypeHeader,
                    QStringLiteral("application/json"));
  if (!config.apiKey.trimmed().isEmpty()) {
    if (anthropic) {
      // Claude：x-api-key + anthropic-version（Electron aiChatText 口径）
      request.setRawHeader("x-api-key", config.apiKey.trimmed().toUtf8());
      request.setRawHeader("anthropic-version", "2023-06-01");
    } else {
      request.setRawHeader("Authorization",
                           QByteArrayLiteral("Bearer ") +
                               config.apiKey.trimmed().toUtf8());
    }
  }

  // 系统提示词照 Electron 版 aiTranslateText 原文（逐行对应、只出译文）。
  const QString systemPrompt =
      QStringLiteral(
          "You are a lyric translator. Translate the given lyrics into %1. "
          "Keep the exact line count and line order: output one translated "
          "line per input line, no explanations, no numbering, no extra "
          "lines.")
          .arg(langNameFor(targetLang));
  const QJsonObject body =
      anthropic
          ? QJsonObject{
                {QStringLiteral("model"), config.model},
                {QStringLiteral("system"), systemPrompt},
                {QStringLiteral("messages"),
                 QJsonArray{QJsonObject{
                     {QStringLiteral("role"), QStringLiteral("user")},
                     {QStringLiteral("content"), text}}}},
                {QStringLiteral("max_tokens"), 4096},
            }
          : QJsonObject{
                {QStringLiteral("model"), config.model},
                {QStringLiteral("messages"),
                 QJsonArray{
                     QJsonObject{{QStringLiteral("role"),
                                  QStringLiteral("system")},
                                 {QStringLiteral("content"), systemPrompt}},
                     QJsonObject{{QStringLiteral("role"),
                                  QStringLiteral("user")},
                                 {QStringLiteral("content"), text}},
                 }},
                {QStringLiteral("temperature"), 0},
                {QStringLiteral("max_tokens"), 4096},
            };
  return {request, QJsonDocument(body).toJson(QJsonDocument::Compact)};
}

// 无密钥机翻直连：Google gtx GET（Electron googleTranslate 形状，
// index.html 约 17388 行）：client=gtx&sl=auto&tl=<目标>&dt=t&q=<文本>。
// baseUrl 空用官方地址；注入基址（离线假服务端）时补路径。GET 无 body，
// 不带密钥头（无密钥线路，密钥绝不发往机翻端点）。
TranslateClient::BuiltRequest TranslateClient::googleBuildRequest(
    const QUrl& baseUrl, const QString& text, const QString& targetLang,
    const Config& /*config*/) {
  QUrl url = baseUrl.isValid() && !baseUrl.scheme().isEmpty()
                 ? baseUrl
                 : QUrl(QStringLiteral(
                       "https://translate.googleapis.com/translate_a/single"));
  QString path = url.path();
  while (path.endsWith(QLatin1Char('/'))) path.chop(1);
  if (!path.endsWith(QStringLiteral("/translate_a/single"))) {
    path += QStringLiteral("/translate_a/single");
  }
  url.setPath(path);
  QUrlQuery query;
  query.addQueryItem(QStringLiteral("client"), QStringLiteral("gtx"));
  query.addQueryItem(QStringLiteral("sl"), QStringLiteral("auto"));
  query.addQueryItem(QStringLiteral("tl"), targetLang);
  query.addQueryItem(QStringLiteral("dt"), QStringLiteral("t"));
  query.addQueryItem(QStringLiteral("q"), text);
  url.setQuery(query);
  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("ProPagesTool"));
  return {request, QByteArray()};
}

// 无密钥机翻兜底：MyMemory GET（Electron mymemoryTranslate 形状，
// index.html 约 17410 行）：q=<文本>&langpair=<源>|<目标>。源语言
// MyMemory 不接受 auto，按歌词以中文为主取 zh-CN（目标为简体时
// 反取 en）；真实接口联调未验，见 CHANGELOG 未验项。
TranslateClient::BuiltRequest TranslateClient::myMemoryBuildRequest(
    const QUrl& baseUrl, const QString& text, const QString& targetLang,
    const Config& /*config*/) {
  QUrl url = baseUrl.isValid() && !baseUrl.scheme().isEmpty()
                 ? baseUrl
                 : QUrl(QStringLiteral("https://api.mymemory.translated.net/get"));
  QString path = url.path();
  while (path.endsWith(QLatin1Char('/'))) path.chop(1);
  if (!path.endsWith(QStringLiteral("/get"))) path += QStringLiteral("/get");
  url.setPath(path);
  const QString source = targetLang == QStringLiteral("zh-CN")
                             ? QStringLiteral("en")
                             : QStringLiteral("zh-CN");
  QUrlQuery query;
  query.addQueryItem(QStringLiteral("q"), text);
  query.addQueryItem(QStringLiteral("langpair"),
                     source + QLatin1Char('|') + targetLang);
  url.setQuery(query);
  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("ProPagesTool"));
  return {request, QByteArray()};
}

// 默认响应解析：依次兼容已核实的四种形状——
//   1. OpenAI 兼容：choices[0].message.content（字符串或 [{text}] 数组）
//   2. Claude：content[].text 拼接
//   3. MyMemory：responseData.translatedText（或顶层 translatedText）
//   4. Google 机翻：顶层数组 d[0] 各段 [0] 拼接
bool TranslateClient::defaultParseResponse(const QByteArray& body,
                                           QString* outTranslated,
                                           QString* outError) {
  auto fail = [outError](const QString& msg) {
    if (outError) *outError = msg;
    return false;
  };
  QJsonParseError parseErr;
  const QJsonDocument doc = QJsonDocument::fromJson(body, &parseErr);
  if (doc.isNull()) {
    return fail(QStringLiteral("翻译结果无法解析，已跳过翻译；"
                               "预览和导出仍是原文。"));
  }

  QString out;
  if (doc.isObject()) {
    const QJsonObject root = doc.object();
    const QJsonArray choices = root.value(QStringLiteral("choices")).toArray();
    if (!choices.isEmpty()) {
      const QJsonValue content = choices.first()
                                     .toObject()
                                     .value(QStringLiteral("message"))
                                     .toObject()
                                     .value(QStringLiteral("content"));
      if (content.isString()) {
        out = content.toString();
      } else if (content.isArray()) {
        for (const QJsonValue& part : content.toArray()) {
          if (part.isString()) {
            out += part.toString();
          } else {
            out += part.toObject().value(QStringLiteral("text")).toString();
          }
        }
      }
    }
    if (out.isEmpty()) {  // Claude 形状
      for (const QJsonValue& part :
           root.value(QStringLiteral("content")).toArray()) {
        out += part.toObject().value(QStringLiteral("text")).toString();
      }
    }
    if (out.isEmpty()) {  // MyMemory 形状
      // MyMemory 配额/拒绝常以 HTTP 200 + responseStatus>=400 返回，
      // 不能把错误文案当译文填入。
      const QJsonValue rs = root.value(QStringLiteral("responseStatus"));
      const int rsCode = rs.isString() ? rs.toString().toInt()
                                       : static_cast<int>(rs.toDouble());
      if (rsCode >= 400) {
        return fail(QStringLiteral("翻译接口拒绝请求（状态 %1），已跳过翻译；"
                                   "预览和导出仍是原文。")
                        .arg(rsCode));
      }
      out = root.value(QStringLiteral("responseData"))
                .toObject()
                .value(QStringLiteral("translatedText"))
                .toString();
      if (out.isEmpty()) {
        out = root.value(QStringLiteral("translatedText")).toString();
      }
    }
  } else if (doc.isArray()) {  // Google 机翻形状
    const QJsonArray segments = doc.array().first().toArray();
    for (const QJsonValue& seg : segments) {
      out += seg.toArray().first().toString();
    }
  }

  out = out.trimmed();
  if (out.isEmpty()) {
    return fail(QStringLiteral("翻译结果为空，已跳过翻译；"
                               "预览和导出仍是原文。"));
  }
  if (outTranslated) *outTranslated = out;
  return true;
}

QVector<TranslateClient::AiProvider> TranslateClient::aiProviders() {
  // 照 Electron AI_PROVIDERS + AI_PROVIDER_ORDER（index.html L19609 起）；
  // 模型列表为当时口径，界面允许自定义模型名覆盖。
  auto mk = [](const char* id, const char* name, const char* endpoint,
               const char* auth, const char* storageKey,
               std::initializer_list<const char*> models) {
    AiProvider p;
    p.id = QString::fromUtf8(id); p.name = QString::fromUtf8(name);
    p.endpoint = QString::fromUtf8(endpoint);
    p.authStyle = QString::fromUtf8(auth);
    p.storageKey = QString::fromUtf8(storageKey);
    for (const char* m : models) p.models << QString::fromUtf8(m);
    return p;
  };
  return {
      mk("gemini", "Gemini",
         "https://generativelanguage.googleapis.com/v1beta/openai/chat/completions",
         "bearer", "lyricCloudToken",
         {"gemini-3.5-flash-lite", "gemini-3.8-flash", "gemini-3.6-flash",
          "gemini-2.5-flash", "gemini-2.5-flash-lite", "gemini-2.5-pro"}),
      mk("zhipu", "智谱",
         "https://open.bigmodel.cn/api/paas/v4/chat/completions", "bearer",
         "lyricCloudToken.zhipu", {"glm-4.6v-flash", "glm-4v-flash"}),
      mk("qwen", "通义",
         "https://dashscope.aliyuncs.com/compatible-mode/v1/chat/completions",
         "bearer", "lyricCloudToken.qwen",
         {"qwen3-vl-plus", "qwen-vl-plus"}),
      mk("siliconflow", "硅基流动",
         "https://api.siliconflow.cn/v1/chat/completions", "bearer",
         "lyricCloudToken.siliconflow", {"THUDM/GLM-4.1V-9B-Thinking"}),
      mk("deepseek", "DeepSeek",
         "https://api.deepseek.com/v1/chat/completions", "bearer",
         "lyricCloudToken.deepseek", {"deepseek-chat", "deepseek-reasoner"}),
      mk("kimi", "Kimi", "https://api.moonshot.cn/v1/chat/completions",
         "bearer", "lyricCloudToken.kimi",
         {"moonshot-v1-8k", "moonshot-v1-32k", "moonshot-v1-128k"}),
      mk("doubao", "豆包",
         "https://ark.cn-beijing.volces.com/api/v3/chat/completions",
         "bearer", "lyricCloudToken.doubao",
         {"doubao-seed-1-6", "doubao-1-5-pro-32k"}),
      mk("openai", "OpenAI", "https://api.openai.com/v1/chat/completions",
         "bearer", "lyricCloudToken.openai", {"gpt-4o-mini", "gpt-4o"}),
      mk("claude", "Claude", "https://api.anthropic.com/v1/messages",
         "anthropic", "lyricCloudToken.claude",
         {"claude-haiku-4-5", "claude-sonnet-4-5"}),
  };
}
const TranslateClient::AiProvider* TranslateClient::aiProviderById(
    const QString& id) {
  static const QVector<AiProvider> providers = aiProviders();
  for (const auto& p : providers)
    if (p.id == id) return &p;
  return nullptr;
}
