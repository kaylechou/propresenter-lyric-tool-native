// 翻译网络层骨架实现。接口形状来源与待对齐项见 translate_client.hpp 文件头。
// 日志纪律：只记线路（直连/备用线路）、主机名、状态码、耗时、文本长度、
// 目标语言；不记歌词/译文正文，不记密钥，不记完整 URL（可能带查询参数）。
#include "translate_client.hpp"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>

Q_LOGGING_CATEGORY(lcTranslate, "lyric.translate")

namespace {

// 语言名表：照 Electron 版 AI_LANG_NAMES（index.html 约 19626 行）。
QString langNameFor(const QString& code) {
  static const QHash<QString, QString> kNames = {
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
  return kNames.value(code, code);
}

QString legName(bool useFallback) {
  return useFallback ? QStringLiteral("备用线路") : QStringLiteral("直连");
}

}  // namespace

struct TranslateClient::Job {
  QString text;
  QString targetLang;
  QElapsedTimer timer;
  QNetworkReply* reply = nullptr;  // 当前腿的回复（取消用）
  bool cancelled = false;
};

TranslateClient::TranslateClient(QObject* parent)
    : QObject(parent),
      nam_(new QNetworkAccessManager(this)),
      builder_(&TranslateClient::defaultBuildRequest),
      parser_(&TranslateClient::defaultParseResponse) {}

TranslateClient::~TranslateClient() = default;

void TranslateClient::setRequestBuilder(RequestBuilder builder) {
  builder_ = builder ? std::move(builder)
                     : RequestBuilder(&TranslateClient::defaultBuildRequest);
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
  if (!config_.directBaseUrl.isValid() ||
      config_.directBaseUrl.scheme().isEmpty()) {
    failAsync(QStringLiteral(
        "翻译接口未配置（缺少直连地址），已跳过翻译，预览和导出仍是原文。"));
    return;
  }
  if (config_.requiresApiKey && config_.apiKey.trimmed().isEmpty()) {
    // 优雅降级：不发请求、不死等。Electron 版无密钥时改走机器翻译，
    // 本骨架只报未配置，由调用方决定降级方式。
    qCInfo(lcTranslate) << "translate skipped: api key not configured, lang"
                        << targetLang << "chars" << text.size();
    failAsync(QStringLiteral(
        "翻译密钥未配置，已跳过翻译；请在设置中填写密钥，或改用本地方式。"
        "预览和导出仍是原文。"));
    return;
  }
  auto job = std::make_shared<Job>();
  job->text = text;
  job->targetLang = targetLang;
  job->timer.start();
  startLeg(job, /*useFallback=*/false);
}

void TranslateClient::startLeg(const std::shared_ptr<Job>& job,
                               bool useFallback) {
  const QUrl base =
      useFallback ? config_.fallbackBaseUrl : config_.directBaseUrl;
  BuiltRequest built = builder_(base, job->text, job->targetLang, config_);
  QNetworkRequest request = built.request;
  request.setTransferTimeout(config_.timeoutMs);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);

  qCInfo(lcTranslate) << "translate leg" << legName(useFallback) << "host"
                      << base.host() << "lang" << job->targetLang << "chars"
                      << job->text.size() << "timeoutMs" << config_.timeoutMs;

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
          [this, job, reply, useFallback, timedOut] {
            onReplyFinished(job, reply, useFallback, *timedOut);
          });
}

void TranslateClient::onReplyFinished(const std::shared_ptr<Job>& job,
                                      QNetworkReply* reply, bool useFallback,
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
  const bool hasFallback = !useFallback && config_.fallbackBaseUrl.isValid() &&
                           !config_.fallbackBaseUrl.scheme().isEmpty() &&
                           config_.fallbackBaseUrl != config_.directBaseUrl;

  qCInfo(lcTranslate) << "translate leg" << legName(useFallback) << "done"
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
  if (retryable) {
    if (hasFallback) {
      qCInfo(lcTranslate) << "translate direct failed, switching to fallback";
      startLeg(job, /*useFallback=*/true);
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
                  useFallback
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
  QUrl url = baseUrl;
  QString path = url.path();
  while (path.endsWith(QLatin1Char('/'))) path.chop(1);
  if (!path.endsWith(QStringLiteral("/chat/completions"))) {
    path += QStringLiteral("/chat/completions");
  }
  url.setPath(path);

  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::ContentTypeHeader,
                    QStringLiteral("application/json"));
  if (!config.apiKey.trimmed().isEmpty()) {
    request.setRawHeader("Authorization",
                         QByteArrayLiteral("Bearer ") +
                             config.apiKey.trimmed().toUtf8());
  }

  // 系统提示词照 Electron 版 aiTranslateText 原文（逐行对应、只出译文）。
  const QString systemPrompt =
      QStringLiteral(
          "You are a lyric translator. Translate the given lyrics into %1. "
          "Keep the exact line count and line order: output one translated "
          "line per input line, no explanations, no numbering, no extra "
          "lines.")
          .arg(langNameFor(targetLang));
  const QJsonObject body{
      {QStringLiteral("model"), config.model},
      {QStringLiteral("messages"),
       QJsonArray{
           QJsonObject{{QStringLiteral("role"), QStringLiteral("system")},
                       {QStringLiteral("content"), systemPrompt}},
           QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                       {QStringLiteral("content"), text}},
       }},
      {QStringLiteral("temperature"), 0},
      {QStringLiteral("max_tokens"), 4096},
  };
  return {request, QJsonDocument(body).toJson(QJsonDocument::Compact)};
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
