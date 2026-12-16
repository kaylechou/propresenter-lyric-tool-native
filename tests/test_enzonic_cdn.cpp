// 任务D（Enzonic 流量提示 + CDN 选线）离线测试：用量解析（服务端
// 汇总/官方 /v1/usage 形状）、80/90/95/100 阈值、本地估算口径、
// 镜像 URL 组装、超额自动切线、镜像下载成功记本地累计、镜像坏包
// （sha 不一致）换普鲁文。全部假服务端，无外网；真实 Enzonic
// /usage-summary 与镜像包未在此验（部署后另验）。
#include <QApplication>
#include <QCryptographicHash>
#include <QDialog>
#include <QFile>
#include <QLabel>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <cstdio>
#include <functional>
#include "../app/mainwindow.hpp"
#include "lyriccore/services.hpp"

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { \
  std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)

namespace {
struct FakeServer {
  QTcpServer server;
  std::function<QPair<int, QByteArray>(const QString&, const QString&,
                                       const QByteArray&, const QString&)>
      handler;
  QStringList requests;
  bool listen() {
    QObject::connect(&server, &QTcpServer::newConnection, [this] {
      while (QTcpSocket* sock = server.nextPendingConnection()) {
        auto* buf = new QByteArray;
        QObject::connect(sock, &QTcpSocket::readyRead, [this, sock, buf] {
          *buf += sock->readAll();
          const int headEnd = buf->indexOf("\r\n\r\n");
          if (headEnd < 0) return;
          const QString head = QString::fromLatin1(buf->left(headEnd));
          int contentLength = 0;
          for (const QString& line : head.split(QStringLiteral("\r\n")))
            if (line.startsWith(QStringLiteral("Content-Length:"),
                                Qt::CaseInsensitive))
              contentLength = line.mid(15).trimmed().toInt();
          if (buf->size() < headEnd + 4 + contentLength) return;
          const QStringList parts = head.split(QLatin1Char(' '));
          const QString method = parts.value(0), path = parts.value(1);
          const QByteArray body = buf->mid(headEnd + 4, contentLength);
          requests << method + QLatin1Char(' ') + path;
          QPair<int, QByteArray> resp{404, "not found"};
          if (handler) resp = handler(method, path, body, head);
          const QByteArray out =
              "HTTP/1.1 " + QByteArray::number(resp.first) +
              " X\r\nContent-Type: application/octet-stream\r\n"
              "Content-Length: " +
              QByteArray::number(resp.second.size()) +
              "\r\nConnection: close\r\n\r\n" + resp.second;
          sock->write(out);
          sock->disconnectFromHost();
          delete buf;
        });
      }
    });
    return server.listen(QHostAddress::LocalHost, 0);
  }
  QString base() const {
    return QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
  }
  int hits(const QString& s) const {
    int n = 0;
    for (const QString& r : requests) if (r.contains(s)) ++n;
    return n;
  }
};
}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  using namespace lyriccore;
  QTemporaryDir tmp;
  CHECK(tmp.isValid());

  // 1) 阈值 80/90/95/100
  CHECK(enzonicUsageAlertLevel(0) == 0);
  CHECK(enzonicUsageAlertLevel(79.9) == 0);
  CHECK(enzonicUsageAlertLevel(80) == 80);
  CHECK(enzonicUsageAlertLevel(91) == 90);
  CHECK(enzonicUsageAlertLevel(95) == 95);
  CHECK(enzonicUsageAlertLevel(100) == 100);
  CHECK(enzonicUsageAlertLevel(140) == 100);

  // 2) 服务端汇总形状解析
  {
    auto u = parseEnzonicUsageJson(
        R"({"used_bytes":135000000000,"limit_bytes":150000000000,)"
        R"("period_end":"2027-01-01T00:00:00Z"})");
    CHECK(u.ok && u.source == "server" && u.alertLevel == 90 &&
          !u.exhausted);
    CHECK(u.periodEnd == "2027-01-01T00:00:00Z");
    auto full = parseEnzonicUsageJson(
        R"({"bandwidth_bytes":151000000000})");
    CHECK(full.ok && full.exhausted && full.alertLevel == 100 &&
          full.limitBytes == kEnzonicMonthlyLimitBytes);
    CHECK(!parseEnzonicUsageJson("{}").ok);
    CHECK(!parseEnzonicUsageJson("not json").ok);
  }
  // 3) 官方 /v1/usage 形状（products.deploy.metrics，GB 单位）
  {
    auto u = parseEnzonicUsageJson(
        R"({"period_start":"2026-12-01T00:00:00Z","products":{"deploy":)"
        R"({"plan":"free","metrics":[)"
        R"({"key":"projects","label":"Projects","used":3,"limit":5,"unit":"count"},)"
        R"({"key":"bandwidth","label":"Bandwidth","used":142.5,"limit":150,)"
        R"("unit":"GB","percent":95,"status":"warning"}]}}})");
    CHECK(u.ok && u.usedBytes == 142500000000LL && u.alertLevel == 95 &&
          !u.exhausted);
    // 无 bandwidth 指标不编造
    CHECK(!parseEnzonicUsageJson(
               R"({"products":{"deploy":{"metrics":[)"
               R"({"key":"projects","used":3,"limit":5}]}}})")
               .ok);
  }
  // 4) 本地估算合并：无服务端 -> 本地口径；本地单独超额 -> 切线
  {
    auto u = mergeEnzonicUsage(EnzonicUsage{}, 120LL * 1000 * 1000 * 1000);
    CHECK(u.ok && u.source == "local-estimate" && u.alertLevel == 80);
    auto server = parseEnzonicUsageJson(R"({"used_bytes":10000000000})");
    auto m = mergeEnzonicUsage(server, 150LL * 1000 * 1000 * 1000);
    CHECK(m.source == "server" && m.usedBytes == 10000000000LL &&
          m.exhausted);  // 显示服务端、切线取高者
  }
  // 5) 镜像 URL 组装 + 选线顺序/超额跳过
  {
    CHECK(enzonicMirrorUrl("", "a.zip").empty());
    CHECK(enzonicMirrorUrl("off", "a.zip").empty());
    CHECK(enzonicMirrorUrl("https://jksearch-express.enzonic.dev/download",
                           "a.zip") ==
          "https://jksearch-express.enzonic.dev/download");
    CHECK(enzonicMirrorUrl("https://m.example", "a b.zip") ==
          "https://m.example/download/a%20b.zip");
    CHECK(enzonicMirrorUrl("https://m.example/dl/{name}", "a.zip") ==
          "https://m.example/dl/a.zip");
    auto routes = updateDownloadRoutes("https://gh/a.zip",
                                       "https://enz/a.zip",
                                       "https://pl/a.zip",
                                       "https://bk/a.zip", false);
    CHECK(routes.size() == 4 && routes[0].name == "github" &&
          routes[1].name == "enzonic" && routes[2].name == "pluwen" &&
          routes[3].name == "backup");
    auto cut = updateDownloadRoutes("https://gh/a.zip", "https://enz/a.zip",
                                    "https://pl/a.zip", "", true);
    CHECK(cut.size() == 2 && cut[1].name == "pluwen");  // 超额切其它线路
  }

  // 6) 假服务端：用量汇总 + 镜像下载 + 普鲁文兜底
  FakeServer fake;
  CHECK(fake.listen());
  const QString base = fake.base();
  const QByteArray pkgBody = "enzonic-mirror-package-bytes";
  const QString pkgSha = QString::fromLatin1(
      QCryptographicHash::hash(pkgBody, QCryptographicHash::Sha256).toHex());
  double usageUsedGb = 10;   // 服务端汇总已用（GB），用例间调整
  bool mirrorBad = false;    // 镜像回坏包（sha 不一致）
  fake.handler = [&](const QString& method, const QString& path,
                     const QByteArray&, const QString& head)
      -> QPair<int, QByteArray> {
    const QString p = QUrl(path).path();
    if (p == QStringLiteral("/usage-summary"))
      return {200, QStringLiteral("{\"used_bytes\":%1,\"limit_bytes\":"
                                   "150000000000}")
                       .arg(qint64(usageUsedGb * 1e9))
                       .toUtf8()};
    if (p == QStringLiteral("/gh-pkg.zip")) return {500, "boom"};
    if (p == QStringLiteral("/download/pkg.zip"))
      return {200, mirrorBad ? QByteArray("wrong-bytes") : pkgBody};
    if (p == QStringLiteral("/pkg.zip.sha256"))
      return {200, (pkgSha + QStringLiteral("  pkg.zip\n")).toUtf8()};
    if (p == QStringLiteral("/api/shares/S1/token") && method == "POST")
      return {200, "{\"token\":\"t1\"}"};
    if (p == QStringLiteral("/api/shares/S1"))
      return {200, "{\"files\":[{\"id\":\"f9\",\"name\":\"pkg.zip\"}]}"};
    if (p == QStringLiteral("/api/shares/S1/files/f9")) {
      if (!head.contains(QStringLiteral("share_S1_token=t1")))
        return {403, "no cookie"};
      return {200, pkgBody};
    }
    return {404, "not found"};
  };

  // 6a) GitHub 500 -> Enzonic 镜像成功 + 本地累计 + 用量显示服务端口径
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w1"));
    win.setEnzonicMirrorConfig(base);  // 用量端点按源推导 /usage-summary
    const QString dest = tmp.path() + QStringLiteral("/pkg.zip");
    CHECK(win.downloadUpdateFile(base + QStringLiteral("/gh-pkg.zip"),
                                 base + QStringLiteral("/pkg.zip.sha256"),
                                 dest));
    CHECK(win.lastDownloadRoute() == QStringLiteral("enzonic"));
    CHECK(win.enzonicLocalBytes() == pkgBody.size());
    CHECK(fake.hits(QStringLiteral("/usage-summary")) >= 1);
    const QString text = win.enzonicUsageSummaryText(false);
    CHECK(text.contains(QStringLiteral("10.00")) &&
          text.contains(QStringLiteral("150.00")));
    auto* dlg = win.createEnzonicUsageDialog();
    CHECK(dlg && dlg->findChild<QLabel*>(
                     QStringLiteral("enzonicUsageLabel")) != nullptr);
    delete dlg;
  }
  // 6b) 用量 95% 提醒级（仍走镜像，提醒不切线）
  {
    usageUsedGb = 142.5;
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w2"));
    win.setEnzonicMirrorConfig(base);
    auto u = win.enzonicUsage(true);
    CHECK(u.alertLevel == 95 && !u.exhausted);
    CHECK(win.lastEnzonicAlertLevel() == 95);
    CHECK(win.enzonicUsageSummaryText(false)
              .contains(QStringLiteral("95%")));
  }
  // 6c) 用量 >=100%：跳过镜像、自动切普鲁文
  {
    usageUsedGb = 150;
    const int mirrorHitsBefore = fake.hits(QStringLiteral("/download/"));
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w3"));
    win.setEnzonicMirrorConfig(base);
    win.setPluwenConfig(base, QStringLiteral("S1"));
    const QString dest = tmp.path() + QStringLiteral("/pkg2.zip");
    // 附件名须为 pkg.zip（普鲁文按名找、sha 按名解析）：用子目录
    const QString dest2 = tmp.path() + QStringLiteral("/sub/pkg.zip");
    CHECK(win.downloadUpdateFile(base + QStringLiteral("/gh-pkg.zip"),
                                 base + QStringLiteral("/pkg.zip.sha256"),
                                 dest2));
    (void)dest;
    CHECK(win.lastDownloadRoute() == QStringLiteral("pluwen"));
    CHECK(fake.hits(QStringLiteral("/download/")) == mirrorHitsBefore);
    CHECK(win.enzonicUsage(false).exhausted);
  }
  // 6d) 镜像坏包（sha 不一致）-> 换普鲁文，不整单丢弃
  {
    usageUsedGb = 10;
    mirrorBad = true;
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w4"));
    win.setEnzonicMirrorConfig(base);
    win.setPluwenConfig(base, QStringLiteral("S1"));
    const QString dest = tmp.path() + QStringLiteral("/sub2/pkg.zip");
    CHECK(win.downloadUpdateFile(base + QStringLiteral("/gh-pkg.zip"),
                                 base + QStringLiteral("/pkg.zip.sha256"),
                                 dest));
    CHECK(win.lastDownloadRoute() == QStringLiteral("pluwen"));
    mirrorBad = false;
  }
  // 6e) 无服务端汇总（用量端点 404）-> 本地估算口径显示
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w5"));
    win.setEnzonicMirrorConfig(base + QStringLiteral("/download"),
                               base + QStringLiteral("/no-such-usage"));
    win.recordEnzonicLocalBytes(120LL * 1000 * 1000 * 1000);
    auto u = win.enzonicUsage(true);
    CHECK(u.source == "local-estimate" && u.alertLevel == 80);
    CHECK(win.enzonicUsageSummaryText(false)
              .contains(QStringLiteral("120.00")));
  }

  // 6f) 默认镜像基址 + off 关闭（不发请求，只验配置口径）
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w6"));
    CHECK(win.enzonicMirrorConfig() ==
          QStringLiteral("https://jksearch-express.enzonic.dev"));
    CHECK(win.enzonicUsageUrl() ==
          QStringLiteral("https://jksearch-express.enzonic.dev/usage-summary"));
    win.setEnzonicMirrorConfig(QStringLiteral("off"));
    CHECK(enzonicMirrorUrl(win.enzonicMirrorConfig().toStdString(),
                           "pkg.zip")
              .empty());
    CHECK(win.enzonicUsageUrl().isEmpty());
  }

  std::printf("enzonic_cdn: %d checks, %d failures\n", checks, failures);
  if (failures == 0) std::printf("ENZONIC CDN TESTS PASSED\n");
  return failures ? 1 : 0;
}
