// 网络切换实时适应回归（beta.3）：系统代理跟随、代号/信号、
// 在途请求遇网络切换同腿重试一次不沿用旧失败。
#include <QApplication>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <cstdio>
#include <memory>

#include "network_watch.hpp"
#include "search_client.hpp"

static int failures = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond)) {                                                      \
      std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                       \
    }                                                                   \
  } while (0)

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  NetworkWatch& watch = NetworkWatch::instance();
  watch.start();
  // 系统代理必须启用（系统代理型 VPN 开关才可见）。
  CHECK(QNetworkProxyFactory::usesSystemConfiguration());
  // 无变化时请求前核对不误报、不刷代号。
  const quint64 gen0 = watch.generation();
  CHECK(!watch.checkBeforeRequest());
  CHECK(watch.generation() == gen0);
  // 模拟切换：代号递增 + 信号发出。
  bool signalled = false;
  QObject::connect(&watch, &NetworkWatch::networkChanged, &app,
                   [&](quint64) { signalled = true; });
  QNetworkAccessManager nam;
  watch.registerManager(&nam);
  watch.simulateChangeForTest();
  CHECK(signalled);
  CHECK(watch.generation() == gen0 + 1);

  // 在途失败 + 网络已切换 -> 同腿重试成功（LRCLIB 假服务端：
  // 第一次连接直接断开并模拟切换，第二次回正常 JSON）。
  QTcpServer server;
  CHECK(server.listen(QHostAddress::LocalHost, 0));
  int hits = 0;
  QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
    QTcpSocket* sock = server.nextPendingConnection();
    ++hits;
    if (hits == 1) {
      auto drop = [sock, &watch] {
        sock->readAll();
        watch.simulateChangeForTest();  // 在途切换网络
        sock->abort();
        sock->deleteLater();
      };
      QObject::connect(sock, &QTcpSocket::readyRead, sock, drop);
      if (sock->bytesAvailable() > 0) drop();
      return;
    }
    auto done = std::make_shared<bool>(false);
    auto respond = [sock, done] {
      if (*done) return;
      *done = true;
      sock->readAll();
      const QByteArray body =
          "[{\"id\":1,\"trackName\":\"如鹿\",\"artistName\":\"赞美之泉\","
          "\"plainLyrics\":\"如鹿切慕溪水\\n我心切慕你\\n唯有你是我心所爱\\n"
          "我渴慕来敬拜你\"}]";
      sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                  "Content-Length: " +
                  QByteArray::number(body.size()) +
                  "\r\nConnection: close\r\n\r\n" + body);
      sock->flush();
      sock->disconnectFromHost();
    };
    QObject::connect(sock, &QTcpSocket::readyRead, sock, respond);
    if (sock->bytesAvailable() > 0) respond();
  });
  SearchNetClient client;
  SearchNetClient::Config cfg;
  cfg.fallbackBaseUrl.clear();
  cfg.centralBaseUrl.clear();
  cfg.lrclibBaseUrl =
      QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
  cfg.timeoutMs = 5000;
  client.setConfig(cfg);
  lyriccore::SearchQuery q;
  q.title = "如鹿";
  q.artist = "赞美之泉";
  const auto extra = client.fetchExtraSourcesDetailed(q);
  CHECK(hits >= 2);  // 旧失败被重试，而不是直接报网络不通
  CHECK(extra.candidates.size() == 1);
  CHECK(!extra.statuses.empty() &&
        extra.statuses[0].kind == QStringLiteral("ok"));

  if (failures) {
    std::fprintf(stderr, "%d failures\n", failures);
    return 1;
  }
  std::printf("network_watch_tests passed\n");
  return 0;
}
