// 翻译网络层离线测试（Qt Test + 本地 QTcpServer 假服务端，无外网）：
// 直连成功、直连网络失败/5xx/超时走备用线路、401/403 不回退、
// 无密钥降级、默认响应解析兼容已核实的四种形状。
// 接线说明：本文件尚未加入 tests/CMakeLists.txt（由接线方统一加，
// 需链接 app/translate_client.cpp 与 Qt6::Network、Qt6::Test）；
// 本次以临时 CMake 工程手动编译验证，命令见交付汇报。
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
    Fixture f;
    QVERIFY(f.listenAll());
    f.refreshUrls();
    f.client.setApiKey(QString());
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
    // 坏响应不崩溃、报中文错误
    QVERIFY(!TranslateClient::defaultParseResponse(
        QByteArrayLiteral("not json"), &out, &err));
    QVERIFY(!err.isEmpty());
  }
};

QTEST_MAIN(TestTranslate)
#include "test_translate.moc"
