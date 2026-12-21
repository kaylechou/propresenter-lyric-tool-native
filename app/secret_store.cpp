// secret_store.cpp — 见 secret_store.hpp 平台口径。
#include "secret_store.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QSysInfo>

#if defined(_WIN32)
#include <windows.h>
#include <wincrypt.h>
#elif defined(__APPLE__)
#include <Security/Security.h>
#endif

namespace secretstore {
namespace {

constexpr const char* kDpapiPrefix = "dpapi1:";
constexpr const char* kKeychainPrefix = "keychain1:";
constexpr const char* kObfPrefix = "obf1:";

// ---- 本机绑定混淆（非 Windows/macOS 的兜底；如实标注非强加密）----
QByteArray obfKeyStream(const QString& account, int length) {
  const QByteArray seed =
      QSysInfo::machineUniqueId() + '|' +
      qEnvironmentVariable("USER").toUtf8() +
      qEnvironmentVariable("USERNAME").toUtf8() +
      QByteArrayLiteral("|ProPagesTool|") + account.toUtf8();
  QByteArray stream;
  quint32 counter = 0;
  while (stream.size() < length) {
    QByteArray block = seed + '|' + QByteArray::number(counter++);
    stream += QCryptographicHash::hash(block, QCryptographicHash::Sha256);
  }
  return stream.left(length);
}

QString obfProtect(const QString& plain, const QString& account) {
  const QByteArray data = plain.toUtf8();
  const QByteArray stream = obfKeyStream(account, data.size());
  QByteArray cipher(data.size(), 0);
  for (int i = 0; i < data.size(); ++i) cipher[i] = data[i] ^ stream[i];
  const QByteArray tag = QCryptographicHash::hash(
                             obfKeyStream(account, 32) + data,
                             QCryptographicHash::Sha256)
                             .left(8);
  return QLatin1String(kObfPrefix) +
         QString::fromLatin1((tag + cipher).toBase64());
}

QString obfUnprotect(const QString& stored, const QString& account) {
  const QByteArray raw = QByteArray::fromBase64(
      stored.mid(qstrlen(kObfPrefix)).toLatin1());
  if (raw.size() < 8) return QString();
  const QByteArray tag = raw.left(8);
  const QByteArray cipher = raw.mid(8);
  const QByteArray stream = obfKeyStream(account, cipher.size());
  QByteArray data(cipher.size(), 0);
  for (int i = 0; i < cipher.size(); ++i) data[i] = cipher[i] ^ stream[i];
  const QByteArray expect = QCryptographicHash::hash(
                                obfKeyStream(account, 32) + data,
                                QCryptographicHash::Sha256)
                                .left(8);
  if (tag != expect) return QString();  // 换机/被改：解不开不硬凑
  return QString::fromUtf8(data);
}

#if defined(_WIN32)
QString dpapiProtect(const QString& plain) {
  const QByteArray data = plain.toUtf8();
  DATA_BLOB in{static_cast<DWORD>(data.size()),
               reinterpret_cast<BYTE*>(const_cast<char*>(data.constData()))};
  DATA_BLOB out{};
  if (!CryptProtectData(&in, L"ProPagesTool", nullptr, nullptr, nullptr, 0,
                        &out))
    return QString();
  const QByteArray cipher(reinterpret_cast<const char*>(out.pbData),
                          static_cast<int>(out.cbData));
  LocalFree(out.pbData);
  return QLatin1String(kDpapiPrefix) +
         QString::fromLatin1(cipher.toBase64());
}

QString dpapiUnprotect(const QString& stored) {
  QByteArray cipher = QByteArray::fromBase64(
      stored.mid(qstrlen(kDpapiPrefix)).toLatin1());
  DATA_BLOB in{static_cast<DWORD>(cipher.size()),
               reinterpret_cast<BYTE*>(cipher.data())};
  DATA_BLOB out{};
  if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, 0, &out))
    return QString();
  const QString plain = QString::fromUtf8(
      reinterpret_cast<const char*>(out.pbData), static_cast<int>(out.cbData));
  LocalFree(out.pbData);
  return plain;
}
#endif

#if defined(__APPLE__)
constexpr const char* kKeychainService = "ProPagesTool";

bool keychainStore(const QString& plain, const QString& account) {
  const QByteArray acct = account.toUtf8();
  const QByteArray data = plain.toUtf8();
  // 先删旧项再加（SecItemUpdate 在不同 macOS 版本行为不一，删+加最稳）。
  CFStringRef service = CFStringCreateWithCString(
      nullptr, kKeychainService, kCFStringEncodingUTF8);
  CFStringRef acctRef = CFStringCreateWithCString(
      nullptr, acct.constData(), kCFStringEncodingUTF8);
  const void* delKeys[] = {kSecClass, kSecAttrService, kSecAttrAccount};
  const void* delVals[] = {kSecClassGenericPassword, service, acctRef};
  CFDictionaryRef delQuery = CFDictionaryCreate(
      nullptr, delKeys, delVals, 3, &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks);
  SecItemDelete(delQuery);
  CFRelease(delQuery);
  CFDataRef dataRef = CFDataCreate(
      nullptr, reinterpret_cast<const UInt8*>(data.constData()),
      data.size());
  const void* keys[] = {kSecClass, kSecAttrService, kSecAttrAccount,
                        kSecValueData};
  const void* vals[] = {kSecClassGenericPassword, service, acctRef, dataRef};
  CFDictionaryRef attrs = CFDictionaryCreate(
      nullptr, keys, vals, 4, &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks);
  const OSStatus status = SecItemAdd(attrs, nullptr);
  CFRelease(attrs);
  CFRelease(dataRef);
  CFRelease(acctRef);
  CFRelease(service);
  return status == errSecSuccess;
}

QString keychainLoad(const QString& account) {
  const QByteArray acct = account.toUtf8();
  CFStringRef service = CFStringCreateWithCString(
      nullptr, kKeychainService, kCFStringEncodingUTF8);
  CFStringRef acctRef = CFStringCreateWithCString(
      nullptr, acct.constData(), kCFStringEncodingUTF8);
  const void* keys[] = {kSecClass, kSecAttrService, kSecAttrAccount,
                        kSecReturnData, kSecMatchLimit};
  const void* vals[] = {kSecClassGenericPassword, service, acctRef,
                        kCFBooleanTrue, kSecMatchLimitOne};
  CFDictionaryRef query = CFDictionaryCreate(
      nullptr, keys, vals, 5, &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks);
  CFTypeRef result = nullptr;
  const OSStatus status = SecItemCopyMatching(query, &result);
  CFRelease(query);
  CFRelease(acctRef);
  CFRelease(service);
  if (status != errSecSuccess || !result) return QString();
  CFDataRef dataRef = static_cast<CFDataRef>(result);
  const QString plain = QString::fromUtf8(
      reinterpret_cast<const char*>(CFDataGetBytePtr(dataRef)),
      static_cast<int>(CFDataGetLength(dataRef)));
  CFRelease(result);
  return plain;
}

void keychainErase(const QString& account) {
  const QByteArray acct = account.toUtf8();
  CFStringRef service = CFStringCreateWithCString(
      nullptr, kKeychainService, kCFStringEncodingUTF8);
  CFStringRef acctRef = CFStringCreateWithCString(
      nullptr, acct.constData(), kCFStringEncodingUTF8);
  const void* keys[] = {kSecClass, kSecAttrService, kSecAttrAccount};
  const void* vals[] = {kSecClassGenericPassword, service, acctRef};
  CFDictionaryRef query = CFDictionaryCreate(
      nullptr, keys, vals, 3, &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks);
  SecItemDelete(query);
  CFRelease(query);
  CFRelease(acctRef);
  CFRelease(service);
}
#endif

}  // namespace

QString backendName() {
#if defined(_WIN32)
  return QStringLiteral("dpapi");
#elif defined(__APPLE__)
  return QStringLiteral("keychain");
#else
  return QStringLiteral("obfuscated");
#endif
}

bool isProtected(const QString& stored) {
  return stored.startsWith(QLatin1String(kDpapiPrefix)) ||
         stored.startsWith(QLatin1String(kKeychainPrefix)) ||
         stored.startsWith(QLatin1String(kObfPrefix));
}

QString protect(const QString& plain, const QString& account) {
  if (plain.isEmpty()) return QString();
#if defined(_WIN32)
  const QString out = dpapiProtect(plain);
  if (!out.isEmpty()) return out;
#elif defined(__APPLE__)
  if (keychainStore(plain, account))
    return QLatin1String(kKeychainPrefix) + account;
#endif
  return obfProtect(plain, account);
}

QString unprotect(const QString& stored, const QString& account) {
  if (stored.isEmpty()) return QString();
  if (stored.startsWith(QLatin1String(kObfPrefix)))
    return obfUnprotect(stored, account);
#if defined(_WIN32)
  if (stored.startsWith(QLatin1String(kDpapiPrefix)))
    return dpapiUnprotect(stored);
#elif defined(__APPLE__)
  if (stored.startsWith(QLatin1String(kKeychainPrefix)))
    return keychainLoad(stored.mid(qstrlen(kKeychainPrefix)));
#endif
  if (isProtected(stored)) return QString();  // 其它平台的受保护值解不开
  return stored;  // 旧版明文：原样返回，调用方迁移重存
}

bool storeSecret(const QString& iniPath, const QString& key,
                 const QString& account, const QString& plain) {
  QDir().mkpath(QFileInfo(iniPath).absolutePath());
  QSettings st(iniPath, QSettings::IniFormat);
  if (plain.isEmpty()) {
    st.remove(key);
    st.sync();
    erase(account);
    return st.status() == QSettings::NoError;
  }
  const QString protectedValue = protect(plain, account);
  if (protectedValue.isEmpty() || !isProtected(protectedValue))
    return false;  // 保护失败绝不落明文
  st.setValue(key, protectedValue);
  st.sync();
  if (st.status() != QSettings::NoError) return false;
  // 回读校验：解得回原文才算存好（Keychain/DPAPI 真机失败在此暴露，
  // 不假装已保存）。
  QSettings verify(iniPath, QSettings::IniFormat);
  return unprotect(verify.value(key).toString(), account) == plain;
}

bool migrateSecret(const QString& iniPath, const QString& key,
                   const QString& account) {
  QSettings st(iniPath, QSettings::IniFormat);
  if (!st.contains(key)) return true;
  const QString stored = st.value(key).toString();
  if (stored.isEmpty() || isProtected(stored)) return true;
  // 旧明文：protect 回写同一键。storeSecret 内含回读校验；失败时
  // 它不改原值（protect 失败分支）或写入未校验值——后者须还原，
  // 免得把用户密钥换成解不开的密文。
  if (storeSecret(iniPath, key, account, stored)) return true;
  QSettings restore(iniPath, QSettings::IniFormat);
  if (restore.value(key).toString() != stored) {
    restore.setValue(key, stored);
    restore.sync();
  }
  return false;
}

QString loadSecret(const QString& iniPath, const QString& key,
                   const QString& account) {
  QSettings st(iniPath, QSettings::IniFormat);
  const QString stored = st.value(key).toString();
  if (stored.isEmpty()) return QString();
  if (isProtected(stored)) return unprotect(stored, account);
  // 旧明文：先迁移成功才交出明文；迁移失败保留原文件、返回空，
  // 不让明文在「能用」状态下无限期留存而不被察觉。
  if (!migrateSecret(iniPath, key, account)) return QString();
  return stored;
}

void erase(const QString& account) {
#if defined(__APPLE__)
  keychainErase(account);
#else
  Q_UNUSED(account);
#endif
}

}  // namespace secretstore
