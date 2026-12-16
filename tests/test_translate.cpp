// 翻译网络层离线测试（Qt Test + 本地 QTcpServer 假服务端，无外网）：
// AI 直连成功、直连网络失败/5xx/超时走备用线路、401/403 与其余 4xx
// 不回退、无密钥走 Google gtx→MyMemory 机翻线路（[translate]
// 2026-12-16）、目标语言集、默认响应解析兼容已核实的四种形状。
// 真实接口联调未验（假回复只验线路口径与请求/响应形状）。
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QTimer>

#include "../app/translate_client.hpp"

namespace {

// 假服务端：按预设状态码/响应体回话，可模拟断连与慢响应；
// 记录命中次数与最后一次请求原文（断言请求形状用）。
class FakeServer : public QObject {
 public:
  enum class Mode { Respond, DropConnection };
  Mode mode = Mode::Respond;
  int status = 200;
  QByteArray body;
  int delayMs = 0;
  int hits = 0;
  QByteArray lastRequest;

  FakeServer() {
    connect(&server_, &QTcpServer::newConnection, this, [this] {
      while (QTcpSocket* socket = server_.nextPendingConnection()) {
        ++hits;
        if (mode == Mode::DropConnection) {
          socket->abort();
          socket->deleteLater();
          continue;
        }
        auto* buffer = new QByteArray;
        connect(socket, &QTcpSocket::readyRead, this,
                [this, socket, buffer] {
                  *buffer += socket->readAll();
                  if (!requestComplete(*buffer)) return;
                  lastRequest = *buffer;
                  auto respond = [this, socket] {
                    if (socket->state() == QAbstractSocket::ConnectedState) {
                      socket->write(httpResponse(status, body));
                      socket->flush();
                      socket->disconnectFromHost();
                    }
                  };
                  if (delayMs > 0) {
                    QTimer::singleShot(delayMs, socket, respond);
                  } else {
                    respond();
                  }
                });
        connect(socket, &QTcpSocket::disconnected, socket,
                [socket, buffer] {
                  delete buffer;
                  socket->deleteLater();
                });
      }
    });
  }

  bool listen() { return server_.listen(QHostAddress::LocalHost, 0); }
  QUrl baseUrl() const {
    return QUrl(QStringLiteral("http://127.0.0.1:%1/v1")
                    .arg(server_.serverPort()));
  }
  void resetCounters() {
    hits = 0;
    lastRequest.clear();
  }

 private:
  static bool requestComplete(const QByteArray& data) {
    const int headerEnd = data.indexOf("\r\n\r\n");
    if (headerEnd < 0) return false;
    int contentLength = 0;
    for (const QByteArray& line : data.left(headerEnd).split('\n')) {
      if (line.toLower().startsWith("content-length:")) {
        contentLength = line.mid(15).trimmed().toInt();
      }
    }
    return data.size() - (headerEnd + 4) >= contentLength;
  }
  static QByteArray httpResponse(int status, const QByteArray& body) {
    QByteArray out = "HTTP/1.1 " + QByteArray::number(status) +
                     " X\r\nContent-Type: application/json\r\n"
                     "Content-Length: " +
                     QByteArray::number(body.size()) +
                     "\r\nConnection: close\r\n\r\n";
    out += body;
    return out;
  }
  QTcpServer server_;
};

QByteArray openAiBody(const QString& text) {
  return QJsonDocument(QJsonObject{
             {QStringLiteral("choices"),
              QJsonArray{QJsonObject{
                  {QStringLiteral("message"),
                   QJsonObject{{QStringLiteral("role"),
                                QStringLiteral("assistant")},
                               {QStringLiteral("content"), text}}}}}}})
      .toJson(QJsonDocument::Compact);
}

struct Fixture {
  FakeServer direct;
  FakeServer fallback;
  TranslateClient client;
  Fixture() {
    direct.body = openAiBody(QStringLiteral("direct-result"));
    fallback.body = openAiBody(QStringLiteral("fallback-result"));
    TranslateClient::Config cfg;
    cfg.directBaseUrl = direct.baseUrl();
    cfg.fallbackBaseUrl = fallback.baseUrl();
    cfg.apiKey = QStringLiteral("test-key-123");
    cfg.model = QStringLiteral("test-model");
    cfg.timeoutMs = 2000;
    client.setConfig(cfg);
  }
  bool listenAll() { return direct.listen() && fallback.listen(); }
  // listen 后端口才定，须回填配置
  void refreshUrls() {
    client.setDirectBaseUrl(direct.baseUrl());
    client.setFallbackBaseUrl(fallback.baseUrl());
  }
};

}  // namespace

class TestTranslate : public QObject {
  Q_OBJECT
 private slots:
  void directSuccess() {
    Fixture f;
    QVERIFY(f.listenAll());
    f.refreshUrls();
    QSignalSpy spy(&f.client, &TranslateClient::finished);
    f.client.translate(QStringLiteral("奇异恩典"), QStringLiteral("en"));
    QVERIFY(spy.wait(5000));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toBool(), true);
    QCOMPARE(spy.at(0).at(1).toString(), QStringLiteral("direct-result"));
    QCOMPARE(f.direct.hits, 1);
    QCOMPARE(f.fallback.hits, 0);
    // 请求形状：OpenAI 兼容路径 + Bearer 头 + model/messages 体
    QVERIFY(f.direct.lastRequest.startsWith("POST /v1/chat/completions "));
    // Qt 以小写头名发送，故不分大小写断言
    QVERIFY(f.direct.lastRequest.toLower().contains(
        "authorization: bearer test-key-123"));
    const QByteArray reqBody =
        f.direct.lastRequest.mid(f.direct.lastRequest.indexOf("\r\n\r\n") + 4);
    const QJsonObject json = QJsonDocument::fromJson(reqBody).object();
    QCOMPARE(json.value(QStringLiteral("model")).toString(),
             QStringLiteral("test-model"));
    const QJsonArray messages =
        json.value(QStringLiteral("messages")).toArray();
    QCOMPARE(messages.size(), 2);
    QVERIFY(messages.at(0)
                .toObject()
                .value(QStringLiteral("content"))
                .toString()
                .contains(QStringLiteral("into English")));
    QCOMPARE(messages.at(1)
                 .toObject()
                 .value(QStringLiteral("content"))
                 .toString(),
             QStringLiteral("奇异恩典"));
  }

  void directNetworkFailureUsesFallback() {
    Fixture f;
    f.direct.mode = FakeServer::Mode::DropConnection;
    QVERIFY(f.listenAll());
    f.refreshUrls();
    QSignalSpy spy(&f.client, &TranslateClient::finished);
    f.client.translate(QStringLiteral("奇异恩典"), QStringLiteral("en"));
    QVERIFY(spy.wait(5000));
    QCOMPARE(spy.at(0).at(0).toBool(), true);
    QCOMPARE(spy.at(0).at(1).toString(), QStringLiteral("fallback-result"));
    // Qt 对「连接在收到响应前被断」会内部重试数次，故直连命中 >=1；
    // 要点是最终改走备用线路且只成功一次。
    QVERIFY(f.direct.hits >= 1);
    QCOMPARE(f.fallback.hits, 1);
  }

  void direct5xxUsesFallback() {
    Fixture f;
    f.direct.status = 503;
    f.direct.body = QByteArrayLiteral("{}");
    QVERIFY(f.listenAll());
    f.refreshUrls();
    QSignalSpy spy(&f.client, &TranslateClient::finished);
    f.client.translate(QStringLiteral("奇异恩典"), QStringLiteral("en"));
    QVERIFY(spy.wait(5000));
    QCOMPARE(spy.at(0).at(0).toBool(), true);
    QCOMPARE(spy.at(0).at(1).toString(), QStringLiteral("fallback-result"));
    QCOMPARE(f.fallback.hits, 1);
  }

  void directTimeoutUsesFallback() {
    Fixture f;
    f.direct.delayMs = 3000;  // 直连慢响应，客户端 300ms 超时后走备用线路
    QVERIFY(f.listenAll());
    f.refreshUrls();
    f.client.setTimeoutMs(300);
    QSignalSpy spy(&f.client, &TranslateClient::finished);
    f.client.translate(QStringLiteral("奇异恩典"), QStringLiteral("en"));
    QVERIFY(spy.wait(5000));
    QCOMPARE(spy.at(0).at(0).toBool(), true);
    QCOMPARE(spy.at(0).at(1).toString(), QStringLiteral("fallback-result"));
    QCOMPARE(f.fallback.hits, 1);
  }

  void authRejectedNoFallback() {
    for (int status : {401, 403}) {
      Fixture f;
      f.direct.status = status;
      f.direct.body = QByteArrayLiteral("{}");
      QVERIFY(f.listenAll());
      f.refreshUrls();
      QSignalSpy spy(&f.client, &TranslateClient::finished);
      f.client.translate(QStringLiteral("奇异恩典"), QStringLiteral("en"));
      QVERIFY(spy.wait(5000));
      QCOMPARE(spy.at(0).at(0).toBool(), false);
      QVERIFY(spy.at(0).at(2).toString().contains(QStringLiteral("密钥")));
      QVERIFY(spy.at(0).at(2).toString().contains(QString::number(status)));
      QCOMPARE(f.direct.hits, 1);
      QCOMPARE(f.fallback.hits, 0);  // 明确拒绝不回退
    }
  }

  void noApiKeyDegrades() {
    // 显式禁用无密钥机翻时：无密钥只报未配置、不发请求、不死等。
    Fixture f;
    QVERIFY(f.listenAll());
    f.refreshUrls();
    f.client.setApiKey(QString());
    TranslateClient::Config cfg = f.client.config();
    cfg.allowMachineFallback = false;
    f.client.setConfig(cfg);
    QSignalSpy spy(&f.client, &TranslateClient::finished);
    f.client.translate(QStringLiteral("奇异恩典"), QStringLiteral("en"));
    QVERIFY(spy.wait(5000));  // 优雅降级：有信号、不死等
    QCOMPARE(spy.at(0).at(0).toBool(), false);
    QVERIFY(spy.at(0).at(2).toString().contains(QStringLiteral("未配置")));
    QCOMPARE(f.direct.hits, 0);  // 不发请求
    QCOMPARE(f.fallback.hits, 0);
  }

  void bothLegsFailReportsError() {
    Fixture f;
    f.direct.status = 500;
    f.fallback.status = 502;
    f.direct.body = f.fallback.body = QByteArrayLiteral("{}");
    QVERIFY(f.listenAll());
    f.refreshUrls();
    QSignalSpy spy(&f.client, &TranslateClient::finished);
    f.client.translate(QStringLiteral("奇异恩典"), QStringLiteral("en"));
    QVERIFY(spy.wait(5000));
    QCOMPARE(spy.at(0).at(0).toBool(), false);
    QVERIFY(spy.at(0).at(2).toString().contains(QStringLiteral("备用线路")));
    QCOMPARE(f.direct.hits, 1);
    QCOMPARE(f.fallback.hits, 1);
  }

  void cancelAllSuppressesSignal() {
    Fixture f;
    f.direct.delayMs = 3000;
    QVERIFY(f.listenAll());
    f.refreshUrls();
    QSignalSpy spy(&f.client, &TranslateClient::finished);
    f.client.translate(QStringLiteral("奇异恩典"), QStringLiteral("en"));
    QTest::qWait(100);
    f.client.cancelAll();
    QTest::qWait(300);
    QCOMPARE(spy.count(), 0);
    QCOMPARE(f.fallback.hits, 0);
  }

  void targetLanguageSet() {
    const auto langs = TranslateClient::targetLanguages();
    QCOMPARE(langs.size(), 14);  // Electron AI_LANG_NAMES
    for (const char* code : {"en", "ja", "ko", "zh-TW", "zh-CN", "es",
                             "fr", "de", "ru", "pt", "it", "ar", "he", "el"})
      QVERIFY(TranslateClient::isSupportedTargetLang(
          QString::fromUtf8(code)));
    QVERIFY(!TranslateClient::isSupportedTargetLang(QStringLiteral("xx")));
    QCOMPARE(TranslateClient::targetLangName(QStringLiteral("ja")),
             QStringLiteral("日本語"));
    // 备用线路基址注入点默认空（生产路由未定案不填）
    QVERIFY(TranslateClient::Config{}.fallbackBaseUrl.isEmpty());
  }

  void machineBuildersShape() {
    const TranslateClient::Config cfg;
    const auto g = TranslateClient::googleBuildRequest(
        QUrl(), QStringLiteral("奇异恩典"), QStringLiteral("ja"), cfg);
    QVERIFY(g.body.isEmpty());  // GET
    QCOMPARE(g.request.url().host(),
             QStringLiteral("translate.googleapis.com"));
    QVERIFY(g.request.url().path().endsWith(
        QStringLiteral("/translate_a/single")));
    const QString gq = g.request.url().query();
    QVERIFY(gq.contains(QStringLiteral("client=gtx")));
    QVERIFY(gq.contains(QStringLiteral("sl=auto")));
    QVERIFY(gq.contains(QStringLiteral("tl=ja")));
    QVERIFY(!g.request.hasRawHeader("Authorization"));
    const auto m = TranslateClient::myMemoryBuildRequest(
        QUrl(), QStringLiteral("奇异恩典"), QStringLiteral("ko"), cfg);
    QVERIFY(m.body.isEmpty());
    QCOMPARE(m.request.url().host(),
             QStringLiteral("api.mymemory.translated.net"));
    QVERIFY(m.request.url().query().contains(
        QStringLiteral("langpair=zh-CN%7Cko")));
    QVERIFY(!m.request.hasRawHeader("Authorization"));
  }

  // 无密钥：Google gtx 直连优先（假回复），目标语言进 tl 参数。
  void noKeyMachineDirectSuccess() {
    Fixture f;
    f.direct.body = QByteArrayLiteral(
        R"([[["Amazing grace","奇异恩典"]],null,"zh-CN"])");
    QVERIFY(f.listenAll());
    TranslateClient::Config cfg;
    cfg.machineDirectBaseUrl = f.direct.baseUrl();
    cfg.machineFallbackBaseUrl = f.fallback.baseUrl();
    cfg.timeoutMs = 2000;  // 无 AI 地址、无密钥
    f.client.setConfig(cfg);
    QSignalSpy spy(&f.client, &TranslateClient::finished);
    f.client.translate(QStringLiteral("奇异恩典"), QStringLiteral("ja"));
    QVERIFY(spy.wait(5000));
    QCOMPARE(spy.at(0).at(0).toBool(), true);
    QCOMPARE(spy.at(0).at(1).toString(), QStringLiteral("Amazing grace"));
    QCOMPARE(f.direct.hits, 1);
    QCOMPARE(f.fallback.hits, 0);
    QVERIFY(f.direct.lastRequest.startsWith(
        "GET /v1/translate_a/single?"));
    QVERIFY(f.direct.lastRequest.contains("tl=ja"));
    QVERIFY(!f.direct.lastRequest.toLower().contains("authorization"));
  }

  // 无密钥：Google 5xx/网络失败改走 MyMemory 兜底。
  void noKeyMachineFallbackOn5xxAndNetwork() {
    for (bool drop : {false, true}) {
      Fixture f;
      if (drop) {
        f.direct.mode = FakeServer::Mode::DropConnection;
      } else {
        f.direct.status = 503;
        f.direct.body = QByteArrayLiteral("{}");
      }
      f.fallback.body = QByteArrayLiteral(
          R"({"responseData":{"translatedText":"fallback-machine"},)"
          R"("responseStatus":200})");
      QVERIFY(f.listenAll());
      TranslateClient::Config cfg;
      cfg.machineDirectBaseUrl = f.direct.baseUrl();
      cfg.machineFallbackBaseUrl = f.fallback.baseUrl();
      cfg.timeoutMs = 2000;
      f.client.setConfig(cfg);
      QSignalSpy spy(&f.client, &TranslateClient::finished);
      f.client.translate(QStringLiteral("奇异恩典"), QStringLiteral("en"));
      QVERIFY(spy.wait(5000));
      QCOMPARE(spy.at(0).at(0).toBool(), true);
      QCOMPARE(spy.at(0).at(1).toString(),
               QStringLiteral("fallback-machine"));
      QCOMPARE(f.fallback.hits, 1);
      QVERIFY(f.fallback.lastRequest.startsWith("GET /v1/get?"));
      QVERIFY(f.fallback.lastRequest.contains("langpair=zh-CN%7Cen"));
    }
  }

  // 无密钥机翻 401/403 明确拒绝：不改走兜底。
  void machineAuthRejectedNoFallback() {
    for (int status : {401, 403}) {
      Fixture f;
      f.direct.status = status;
      f.direct.body = QByteArrayLiteral("{}");
      QVERIFY(f.listenAll());
      TranslateClient::Config cfg;
      cfg.machineDirectBaseUrl = f.direct.baseUrl();
      cfg.machineFallbackBaseUrl = f.fallback.baseUrl();
      cfg.timeoutMs = 2000;
      f.client.setConfig(cfg);
      QSignalSpy spy(&f.client, &TranslateClient::finished);
      f.client.translate(QStringLiteral("奇异恩典"), QStringLiteral("en"));
      QVERIFY(spy.wait(5000));
      QCOMPARE(spy.at(0).at(0).toBool(), false);
      QCOMPARE(f.direct.hits, 1);
      QCOMPARE(f.fallback.hits, 0);
    }
  }

  // AI 地址已注入但无密钥：不发 AI 请求，降级无密钥机翻。
  void aiConfiguredNoKeyUsesMachine() {
    Fixture f;
    f.fallback.body = QByteArrayLiteral(
        R"([[["machine-result","x"]],null,"zh-CN"])");
    QVERIFY(f.listenAll());
    f.refreshUrls();  // AI direct/fallback = direct/fallback 假服务端
    f.client.setApiKey(QString());
    TranslateClient::Config cfg = f.client.config();
    cfg.machineDirectBaseUrl = f.fallback.baseUrl();
    cfg.machineFallbackBaseUrl = f.fallback.baseUrl();
    f.client.setConfig(cfg);
    QSignalSpy spy(&f.client, &TranslateClient::finished);
    f.client.translate(QStringLiteral("奇异恩典"), QStringLiteral("en"));
    QVERIFY(spy.wait(5000));
    QCOMPARE(spy.at(0).at(0).toBool(), true);
    QCOMPARE(spy.at(0).at(1).toString(), QStringLiteral("machine-result"));
    QCOMPARE(f.direct.hits, 0);  // AI 直连未发
    QCOMPARE(f.fallback.hits, 1);
  }

  // 其余 4xx（400）明确拒绝：AI 与机翻均不回退。
  void other4xxNoFallback() {
    Fixture f;
    f.direct.status = 400;
    f.direct.body = QByteArrayLiteral("{}");
    QVERIFY(f.listenAll());
    f.refreshUrls();
    QSignalSpy spy(&f.client, &TranslateClient::finished);
    f.client.translate(QStringLiteral("奇异恩典"), QStringLiteral("en"));
    QVERIFY(spy.wait(5000));
    QCOMPARE(spy.at(0).at(0).toBool(), false);
    QCOMPARE(f.direct.hits, 1);
    QCOMPARE(f.fallback.hits, 0);
  }

  // 默认解析兼容 Electron 版已核实的四种响应形状（见 translate_client.hpp）。
  void defaultParserShapes() {
    QString out;
    QString err;
    QVERIFY(TranslateClient::defaultParseResponse(
        openAiBody(QStringLiteral("hello")), &out, &err));
    QCOMPARE(out, QStringLiteral("hello"));
    // OpenAI 数组 content
    QVERIFY(TranslateClient::defaultParseResponse(
        QByteArrayLiteral(
            R"({"choices":[{"message":{"content":[{"text":"hel"},{"text":"lo"}]}}]})"),
        &out, &err));
    QCOMPARE(out, QStringLiteral("hello"));
    // Claude content[].text
    QVERIFY(TranslateClient::defaultParseResponse(
        QByteArrayLiteral(R"({"content":[{"type":"text","text":"hello"}]})"),
        &out, &err));
    QCOMPARE(out, QStringLiteral("hello"));
    // MyMemory responseData.translatedText
    QVERIFY(TranslateClient::defaultParseResponse(
        QByteArrayLiteral(
            R"({"responseData":{"translatedText":"hello"}})"),
        &out, &err));
    QCOMPARE(out, QStringLiteral("hello"));
    // Google 机翻顶层数组分段拼接
    QVERIFY(TranslateClient::defaultParseResponse(
        QByteArrayLiteral(R"([[["hel","x"],["lo","y"]],null,"zh-CN"])"), &out,
        &err));
    QCOMPARE(out, QStringLiteral("hello"));
    // MyMemory HTTP200+responseStatus 403：错误文案不当译文
    QVERIFY(!TranslateClient::defaultParseResponse(
        QByteArrayLiteral(
            R"({"responseData":{"translatedText":"QUERY LENGTH LIMIT"},)"
            R"("responseStatus":"403"})"),
        &out, &err));
    QVERIFY(err.contains(QStringLiteral("403")));
    // 坏响应不崩溃、报中文错误
    QVERIFY(!TranslateClient::defaultParseResponse(
        QByteArrayLiteral("not json"), &out, &err));
    QVERIFY(!err.isEmpty());
  }
};

QTEST_MAIN(TestTranslate)
#include "test_translate.moc"
