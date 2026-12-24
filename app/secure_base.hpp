#pragma once
// N3：https 基址校验单一来源（此前 mainwindow_services.cpp 与
// mainwindow_services030.cpp 各持一份同口径副本，易漂移）。
// 强制 https；仅 localhost/回环放行 http（本机测试假服务端）；
// 带 userinfo/query/fragment 的基址一律拒绝。
#include <QHostAddress>
#include <QString>
#include <QUrl>
namespace securebase {
inline bool isLocalHostName(const QString& host) {
  const QString h = host.trimmed().toLower();
  if (h == QStringLiteral("localhost") ||
      h.endsWith(QStringLiteral(".localhost")))
    return true;
  const QHostAddress addr(h);
  return !addr.isNull() && addr.isLoopback();
}
inline bool isSecureOrLocalBase(const QString& base) {
  const QUrl url(base.trimmed());
  if (!url.isValid() || url.host().isEmpty() ||
      !url.userName().isEmpty() || !url.password().isEmpty() ||
      url.hasQuery() || url.hasFragment())
    return false;
  if (url.scheme() == QStringLiteral("https")) return true;
  return url.scheme() == QStringLiteral("http") &&
         isLocalHostName(url.host());
}
inline bool isLocalBase(const QString& base) {
  const QUrl url(base.trimmed());
  return url.isValid() && isLocalHostName(url.host());
}
}  // namespace securebase
