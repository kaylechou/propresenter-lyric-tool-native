#include "network_watch.hpp"

#include <QCoreApplication>
#include <QLoggingCategory>
#include <QMutex>
#include <QNetworkAccessManager>
#include <QNetworkInformation>
#include <QNetworkInterface>
#include <QNetworkProxy>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <QUrl>

Q_LOGGING_CATEGORY(lcNetWatch, "lyric.netwatch")

namespace {
QMutex& registryMutex() {
  static QMutex m;
  return m;
}
QList<QPointer<QNetworkAccessManager>>& registry() {
  static QList<QPointer<QNetworkAccessManager>> list;
  return list;
}
void clearManager(QNetworkAccessManager* nam) {
  if (!nam) return;
  if (nam->thread() == QThread::currentThread()) {
    nam->clearConnectionCache();
    nam->clearAccessCache();
  } else {
    // NAM 非线程安全：投递到其所属线程清池，不跨线程直调。
    QMetaObject::invokeMethod(
        nam,
        [nam] {
          nam->clearConnectionCache();
          nam->clearAccessCache();
        },
        Qt::QueuedConnection);
  }
}
}  // namespace

NetworkWatch& NetworkWatch::instance() {
  static NetworkWatch* watch = [] {
    auto* w = new NetworkWatch(QCoreApplication::instance());
    return w;
  }();
  return *watch;
}

NetworkWatch::NetworkWatch(QObject* parent) : QObject(parent) {}

QString NetworkWatch::fingerprint() const {
  QStringList parts;
  // 接口与地址：VPN TUN 开关必增删虚拟网卡/地址；Wi-Fi 切换、
  // 插拔网线同理。只取 up+running 的非回环地址，排序去抖。
  QStringList addrs;
  for (const QNetworkInterface& iface : QNetworkInterface::allInterfaces()) {
    const auto flags = iface.flags();
    if (!flags.testFlag(QNetworkInterface::IsUp) ||
        !flags.testFlag(QNetworkInterface::IsRunning) ||
        flags.testFlag(QNetworkInterface::IsLoopBack))
      continue;
    for (const QNetworkAddressEntry& e : iface.addressEntries())
      addrs << iface.name() + QLatin1Char('/') + e.ip().toString();
  }
  addrs.sort();
  parts << addrs.join(QLatin1Char(','));
  // 系统代理结果：VPN 以系统代理模式开关时接口不变、代理变。
  // 用两个代表性目标查（代理规则可按域名分流），只拼类型/主机/
  // 端口，绝不记录代理账号密码。
  for (const char* probe :
       {"https://www.google.com/", "https://cn.bing.com/"}) {
    const QList<QNetworkProxy> proxies =
        QNetworkProxyFactory::systemProxyForQuery(
            QNetworkProxyQuery(QUrl(QString::fromLatin1(probe))));
    QStringList ps;
    for (const QNetworkProxy& p : proxies)
      ps << QStringLiteral("%1://%2:%3")
                .arg(int(p.type()))
                .arg(p.hostName())
                .arg(p.port());
    parts << ps.join(QLatin1Char(','));
  }
  // 环境变量代理（部分网络工具以此注入）。
  for (const char* var : {"http_proxy", "https_proxy", "all_proxy",
                          "HTTP_PROXY", "HTTPS_PROXY", "ALL_PROXY"})
    parts << qEnvironmentVariable(var);
  if (auto* info = QNetworkInformation::instance())
    parts << QString::number(int(info->reachability()))
          << QString::number(int(info->transportMedium()));
  return parts.join(QLatin1Char('|'));
}

void NetworkWatch::start() {
  if (started_) return;
  started_ = true;
  // 跟随系统代理：此前从未启用，系统代理型 VPN 开关对本工具
  // 完全不可见。启用后每次新连接按当前系统设置选代理。
  QNetworkProxyFactory::setUseSystemConfiguration(true);
  QNetworkInformation::loadDefaultBackend();
  if (auto* info = QNetworkInformation::instance()) {
    connect(info, &QNetworkInformation::reachabilityChanged, this,
            [this] { pollOnce(); });
    connect(info, &QNetworkInformation::transportMediumChanged, this,
            [this] { pollOnce(); });
  }
  lastFingerprint_ = fingerprint();
  auto* timer = new QTimer(this);
  timer->setInterval(1500);
  connect(timer, &QTimer::timeout, this, &NetworkWatch::pollOnce);
  timer->start();
  qCInfo(lcNetWatch) << "network watch started, system proxy on";
}

void NetworkWatch::registerManager(QNetworkAccessManager* nam) {
  if (!nam) return;
  start();
  QMutexLocker lock(&registryMutex());
  for (const auto& p : registry())
    if (p == nam) return;
  registry() << QPointer<QNetworkAccessManager>(nam);
}

void NetworkWatch::pollOnce() {
  const QString fp = fingerprint();
  if (fp == lastFingerprint_) {
    pendingFingerprint_.clear();
    return;
  }
  if (fp != pendingFingerprint_) {
    // 刚变化：VPN 开关常连环抖动几拍，防抖 700ms 稳定后再刷，
    // 避免在半切换状态清池又建错连接。
    pendingFingerprint_ = fp;
    QTimer::singleShot(700, this, [this] {
      if (!pendingFingerprint_.isEmpty() &&
          fingerprint() == pendingFingerprint_) {
        lastFingerprint_ = pendingFingerprint_;
        pendingFingerprint_.clear();
        refreshNow(QStringLiteral("interface/proxy changed"));
      }
    });
  }
}

bool NetworkWatch::checkBeforeRequest() {
  start();
  const QString fp = fingerprint();
  if (fp == lastFingerprint_) return false;
  // 请求马上要发：不等防抖，立即按新环境刷新再发。
  lastFingerprint_ = fp;
  pendingFingerprint_.clear();
  refreshNow(QStringLiteral("changed before request"));
  return true;
}

void NetworkWatch::refreshNow(const QString& reason) {
  QNetworkProxyFactory::setUseSystemConfiguration(true);
  QList<QPointer<QNetworkAccessManager>> managers;
  {
    QMutexLocker lock(&registryMutex());
    registry().removeIf(
        [](const QPointer<QNetworkAccessManager>& p) { return p.isNull(); });
    managers = registry();
  }
  for (const auto& p : managers) clearManager(p.data());
  const quint64 gen = generation_.fetch_add(1) + 1;
  qCInfo(lcNetWatch) << "network refreshed" << reason << "generation"
                     << gen << "managers" << managers.size();
  emit networkChanged(gen);
}
