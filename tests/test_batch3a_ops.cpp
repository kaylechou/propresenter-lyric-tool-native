// 批3-A 长操作真后台/取消令牌/实时反馈回归（离线慢服务端，无外网）：
// 取消结算中性、按钮禁用防重入、真实分母进度、导出 .part 不残留、
// 翻译/更新检查/GitHub 同步/OCR 包下载均可取消且不假报成功。
#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QPushButton>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <cstdio>
#include "../app/mainwindow.hpp"

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { \
  std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)

namespace {
// 慢服务端：收到请求后 delayMs 才回 200 {}；客户端取消 abort 后
// socket 断开，迟到响应写不出去。记录请求路径。
struct SlowServer {
  QTcpServer server;
  int delayMs = 4000;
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
          requests << head.split(QLatin1Char(' ')).value(1);
          delete buf;
          QTimer::singleShot(delayMs, sock, [sock] {
            if (sock->state() != QAbstractSocket::ConnectedState) return;
            const QByteArray body = "{}";
            sock->write("HTTP/1.1 200 X\r\nContent-Type: application/json\r\n"
                        "Content-Length: " +
                        QByteArray::number(body.size()) +
                        "\r\nConnection: close\r\n\r\n" + body);
            sock->disconnectFromHost();
          });
        });
      }
    });
    return server.listen(QHostAddress::LocalHost, 0);
  }
  QString base() const {
    return QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
  }
};
void clickCancelLater(MainWindow& win, int ms = 250) {
  QTimer::singleShot(ms, &win, [&win] {
    auto* b = win.findChild<QPushButton*>(QStringLiteral("opCancelBtn"));
    if (b && !b->isHidden()) b->click();  // 窗未 show 时 isVisible 恒假
  });
}
const char* kLyrics =
    "主歌\n如鹿切慕溪水\n我心切慕祢\n副歌\n祢是我心所爱\n我渴慕来敬拜祢";
}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QTemporaryDir tmp;
  CHECK(tmp.isValid());
  SlowServer slow;
  CHECK(slow.listen());
  const QString base = slow.base();

  // 1) 管线真后台 + 真实步数分母；导出成功无 .part 残留
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w1"));
    win.setTitleArtist(QStringLiteral("如鹿切慕溪水"),
                       QStringLiteral("赞美之泉"));
    win.setInputText(QString::fromUtf8(kLyrics));
    CHECK(win.runPipeline());
    CHECK(win.pageCount() > 0);
    CHECK(win.opProgressTotal() == 3);  // 清理/解析/分页三步真实分母
    CHECK(win.lastOpOutcome() == QStringLiteral("ok"));
    CHECK(!win.opRunning());
    const QString proPath = tmp.path() + QStringLiteral("/song.pro");
    CHECK(win.exportProTo(proPath));
    CHECK(QFileInfo(proPath).size() > 0);
    CHECK(!QFile::exists(proPath + QStringLiteral(".part")));
    const QString txtPath = tmp.path() + QStringLiteral("/song.txt");
    CHECK(win.exportTxtTo(txtPath));
    CHECK(!QFile::exists(txtPath + QStringLiteral(".part")));
    auto* cancelBtn =
        win.findChild<QPushButton*>(QStringLiteral("opCancelBtn"));
    CHECK(cancelBtn != nullptr);
    CHECK(cancelBtn && !cancelBtn->isVisible());  // 空闲不显取消钮
    CHECK(!win.requestOpCancel());                // 无操作取消无操作
  }

  // 2) GitHub 同步推送可取消：慢服务端 + 状态栏取消，中性结算
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w2"));
    win.setGithubSyncConfig(QStringLiteral("me"), QStringLiteral("lib"),
                            QStringLiteral("pat-test"), base);
    win.setTitleArtist(QStringLiteral("如鹿切慕溪水"),
                       QStringLiteral("赞美之泉"));
    win.setInputText(QString::fromUtf8(kLyrics));
    CHECK(win.saveCurrentToLibrary());
    QElapsedTimer timer;
    timer.start();
    clickCancelLater(win);
    CHECK(!win.githubSyncPush());
    CHECK(timer.elapsed() < 3000);  // 取消即停，不等慢服务端
    CHECK(win.lastOpCancelled());
    CHECK(win.lastOpOutcome() == QStringLiteral("cancelled"));
    CHECK(win.githubSyncStatus().contains(QStringLiteral("取消")));
    CHECK(!win.opRunning());
  }

  // 3) 翻译可取消：按钮禁用防重入，取消后恢复且不覆盖译文区
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w3"));
    win.setTitleArtist(QStringLiteral("如鹿切慕溪水"), QString());
    win.setInputText(QString::fromUtf8(kLyrics));
    CHECK(win.runPipeline());
    win.setTranslateMachineEndpoints(base, base);  // 慢机翻直连
    CHECK(win.translateCurrent());
    auto* btn = win.findChild<QPushButton*>(QStringLiteral("translateBtn"));
    CHECK(btn && !btn->isEnabled());       // 进行中禁用防重入
    CHECK(win.opRunning());
    CHECK(win.opCancellable());
    CHECK(!win.translateCurrent());        // 重入拒绝
    QElapsedTimer timer;
    timer.start();
    CHECK(win.requestOpCancel());
    CHECK(timer.elapsed() < 2000);
    CHECK(btn && btn->isEnabled());        // 取消后恢复
    CHECK(win.lastOpOutcome() == QStringLiteral("cancelled"));
    CHECK(win.translateStatus().contains(QStringLiteral("取消")));
    QTest::qWait(400);  // 迟到 finished 不得覆盖取消结算
    CHECK(win.lastOpOutcome() == QStringLiteral("cancelled"));
    CHECK(!win.opRunning());
  }

  // 4) 更新检查可取消：不换腿、不报失败
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w4"));
    win.setUpdateApiBases(base, base);
    win.checkForUpdates();
    CHECK(win.updateCheckInFlight());
    CHECK(win.opCancellable());
    QTest::qWait(200);
    CHECK(win.requestOpCancel());
    for (int i = 0; i < 50 && win.updateCheckInFlight(); ++i)
      QTest::qWait(50);
    CHECK(!win.updateCheckInFlight());
    CHECK(win.lastOpOutcome() == QStringLiteral("cancelled"));
    CHECK(win.statusText().contains(QStringLiteral("取消")));
    CHECK(!win.opRunning());
  }

  // 5) OCR 语言包下载可取消：不落盘冒充已安装
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w5"));
    win.setOcrPackBaseUrl(base);
    clickCancelLater(win);
    QElapsedTimer timer;
    timer.start();
    CHECK(!win.downloadOcrPack(QStringLiteral("chi_tra")));
    CHECK(timer.elapsed() < 3000);
    CHECK(win.lastOpOutcome() == QStringLiteral("cancelled"));
    CHECK(!win.ocrPackInstalled(QStringLiteral("chi_tra")));
    CHECK(!win.opRunning());
  }

  // 6) 反馈列表刷新可取消
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w6"));
    win.setUpdateApiBases(base, QString());
    clickCancelLater(win);
    CHECK(!win.refreshFeedbackIssues());
    CHECK(win.lastOpOutcome() == QStringLiteral("cancelled"));
    CHECK(!win.opRunning());
  }

  // 7) 搜索停止中性结算（不报红失败）：慢 transport 阶段边界停
  {
    MainWindow win;
    win.setSettingsDir(tmp.path() + QStringLiteral("/w7"));
    lyriccore::SearchClient::Config cfg;
    cfg.engines.push_back({"Bing", "https://example.invalid/s", "", true});
    cfg.engines.push_back({"Baidu", "https://example.invalid/s2", "", true});
    win.setSearchConfig(cfg);
    int calls = 0;
    win.setSearchTransport(
        [&win, &calls](const lyriccore::SearchTransportRequest&) {
          ++calls;
          if (calls == 1) win.requestSearchStop();
          lyriccore::SearchTransportResponse r;
          r.statusCode = 200;
          return r;
        });
    win.runSearch(QStringLiteral("如鹿切慕溪水"), QString());
    CHECK(win.lastOpOutcome() == QStringLiteral("cancelled") ||
          win.lastOpOutcome() == QStringLiteral("ok"));
    CHECK(!win.opRunning());
    CHECK(!win.opProgressVisible());
  }

  std::printf("batch3a_ops: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
