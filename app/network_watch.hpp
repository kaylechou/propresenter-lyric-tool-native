#pragma once
// 网络环境实时适应（beta.3，真机反馈：软件打开时开/关 VPN 不能
// 实时适应）。根源三件套：
//   1) 各 QNetworkAccessManager 长驻，连接池里留着旧线路的
//      keep-alive 连接（旧代理/旧网卡），切换后新请求仍复用；
//   2) 从未启用系统代理配置（QNetworkProxyFactory::
//      setUseSystemConfiguration），VPN 以系统代理模式工作时
//      本工具根本不跟随；
//   3) Qt 的 DNS/主机缓存与旧失败结果无失效机制。
// 本层统一处理：
//   - 启动即启用系统代理（跟随 Windows/macOS 系统设置，与浏览器
//     一致；TUN 模式不经代理、靠接口指纹感知）；
//   - 接口地址 + 系统代理结果 + QNetworkInformation 状态拼指纹，
//     1.5s 轮询（VPN 开关必改其一），变化后防抖 700ms 统一刷新；
//   - 每次发请求前 checkBeforeRequest() 同步核对指纹，轮询没
//     赶上也即时刷新，不等下一拍；
//   - 刷新 = 重读系统代理 + 全部已注册 NAM clearConnectionCache
//     / clearAccessCache（在途请求不中止，只清空闲连接池）；
//   - generation 代号递增，在途请求失败且代号已变时调用方同腿
//     重试一次，不沿用旧网络的失败结论（搜索/翻译已接）。
#include <QObject>
#include <QString>
#include <atomic>

class QNetworkAccessManager;

class NetworkWatch : public QObject {
  Q_OBJECT
 public:
  static NetworkWatch& instance();

  // 启动监听（幂等）：启用系统代理、加载 QNetworkInformation
  // 后端、开始轮询。main() 与各客户端构造时都会调，先到先启。
  void start();
  // 注册 NAM：网络变化时统一清连接池。弱引用，析构自动摘除；
  // 可从任意线程调用（刷新时按 NAM 所属线程投递）。
  void registerManager(QNetworkAccessManager* nam);
  // 发请求前同步核对：指纹变了立即刷新并返回 true。
  bool checkBeforeRequest();
  // 当前网络代号：请求开始时记下，失败时比对是否已切换。
  quint64 generation() const { return generation_.load(); }
  // 立即刷新（防抖到期/手动/测试模拟切换共用）。
  void refreshNow(const QString& reason);
  // 测试钩子：模拟一次网络切换（代号递增+清池+发信号）。
  void simulateChangeForTest() { refreshNow(QStringLiteral("test")); }

 signals:
  void networkChanged(quint64 generation);

 private:
  explicit NetworkWatch(QObject* parent = nullptr);
  QString fingerprint() const;
  void pollOnce();

  std::atomic<quint64> generation_{0};
  bool started_ = false;
  QString lastFingerprint_;
  QString pendingFingerprint_;
};
