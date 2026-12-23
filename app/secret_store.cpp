// secret_store.cpp — 见 secret_store.hpp 平台口径。
// 批B 安全口径：Windows/macOS 有系统钥匙串（DPAPI/Keychain）时，
// 新写只走钥匙串；钥匙串失败返回空串（调用方提示/返回失败），
// 绝不静默降级成本机混淆 obf1 落盘。旧数据兼容：旧 obf1、旧
// dpapi1（无 entropy）仍可解；新写 dpapi2（带 entropy）/keychain1。
// 无钥匙串平台（Linux 等）obf1 仍为该平台的既定口径（非降级，
// 如实标注混淆非强加密，见 hpp）。
#include "secret_store.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QSysInfo>
#include <QtGlobal>

#if defined(_WIN32)
#include <windows.h>
#include <wincrypt.h>
#elif defined(__APPLE__)
#include <Security/Security.h>
#endif

namespace secretstore {
namespace {

constexpr const char* kDpapiPrefix = "dpapi1:";   // 旧版：无 entropy，只读兼容
constexpr const char* kDpapi2Prefix = "dpapi2:";  // 新写：带 entropy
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
// DPAPI optional entropy：把密文绑定到本应用 + account，同用户下
// 其它程序仅凭 DPAPI（无 entropy）解不开。entropy 本身不是密钥
// （在程序里），作用是绑定用途、防跨应用/跨 account 挪用。
QByteArray dpapiEntropy(const QString& account) {
  return QByteArrayLiteral("ProPagesTool|dpapi-entropy-v1|") +
         account.toUtf8();
}

QString dpapiProtect(const QString& plain, const QString& account) {
  const QByteArray data = plain.toUtf8();
  QByteArray entropy = dpapiEntropy(account);
  DATA_BLOB in{static_cast<DWORD>(data.size()),
               reinterpret_cast<BYTE*>(const_cast<char*>(data.constData()))};
  DATA_BLOB entropyBlob{static_cast<DWORD>(entropy.size()),
                        reinterpret_cast<BYTE*>(entropy.data())};
  DATA_BLOB out{};
  if (!CryptProtectData(&in, L"ProPagesTool", &entropyBlob, nullptr,
                        nullptr, 0, &out))
    return QString();
  const QByteArray cipher(reinterpret_cast<const char*>(out.pbData),
                          static_cast<int>(out.cbData));
  LocalFree(out.pbData);
  return QLatin1String(kDpapi2Prefix) +
         QString::fromLatin1(cipher.toBase64());
}

QString dpapiUnprotect(const QString& stored, const QString& account) {
  // dpapi2 带 entropy 解；旧 dpapi1 无 entropy，只读兼容旧数据
  // （下次保存即以 dpapi2 重写，不再新写无 entropy 密文）。
  const bool withEntropy =
      stored.startsWith(QLatin1String(kDpapi2Prefix));
  const char* prefix = withEntropy ? kDpapi2Prefix : kDpapiPrefix;
  QByteArray cipher =
      QByteArray::fromBase64(stored.mid(qstrlen(prefix)).toLatin1());
  if (cipher.isEmpty()) return QString();
  QByteArray entropy = dpapiEntropy(account);
  DATA_BLOB entropyBlob{static_cast<DWORD>(entropy.size()),
                        reinterpret_cast<BYTE*>(entropy.data())};
  DATA_BLOB in{static_cast<DWORD>(cipher.size()),
               reinterpret_cast<BYTE*>(cipher.data())};
  DATA_BLOB out{};
  if (!CryptUnprotectData(&in, nullptr,
                          withEntropy ? &entropyBlob : nullptr, nullptr,
                          nullptr, 0, &out))
    return QString();
  const QString plain = QString::fromUtf8(
      reinterpret_cast<const char*>(out.pbData), static_cast<int>(out.cbData));
  LocalFree(out.pbData);
  return plain;
}
#endif

#if defined(__APPLE__)
constexpr const char* kKeychainService = "ProPagesTool";

// CF 对象判空释放：CFRelease(nullptr) 会崩，所有 Create 结果先判空，
// 释放一律走这里。旧代码不判空，Create 失败即崩/把空指针塞进字典。
void cfRelease(CFTypeRef ref) {
  if (ref) CFRelease(ref);
}
CFStringRef cfString(const QByteArray& utf8) {
  return CFStringCreateWithCString(nullptr, utf8.constData(),
                                   kCFStringEncodingUTF8);
}

bool keychainStore(const QString& plain, const QString& account) {
  const QByteArray acct = account.toUtf8();
  const QByteArray data = plain.toUtf8();
  CFStringRef service = cfString(QByteArray(kKeychainService));
  CFStringRef acctRef = cfString(acct);
  CFDataRef dataRef = CFDataCreate(
      nullptr, reinterpret_cast<const UInt8*>(data.constData()),
      data.size());
  if (!service || !acctRef || !dataRef) {
    cfRelease(dataRef);
    cfRelease(acctRef);
    cfRelease(service);
    return false;
  }
  // 先删旧项再加（SecItemUpdate 在不同 macOS 版本行为不一，删+加最稳）。
  // 删的查询不带 accessible：旧项（无 accessible 属性）也要删得掉，
  // 否则新写会与旧项并存、读到哪条不确定。
  {
    const void* delKeys[] = {kSecClass, kSecAttrService, kSecAttrAccount};
    const void* delVals[] = {kSecClassGenericPassword, service, acctRef};
    CFDictionaryRef delQuery = CFDictionaryCreate(
        nullptr, delKeys, delVals, 3, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);
    if (delQuery) {
      SecItemDelete(delQuery);
      CFRelease(delQuery);
    }
  }
  // kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly：首次解锁后可用
  // （后台/锁屏后仍可读，不必每次解锁），且不随备份/iCloud 迁移到
  // 其它设备。旧项无此属性仍可读（查询不带 accessible），下次保存
  // 即以新属性重写。
  const void* keys[] = {kSecClass, kSecAttrService, kSecAttrAccount,
                        kSecValueData, kSecAttrAccessible};
  const void* vals[] = {kSecClassGenericPassword, service, acctRef, dataRef,
                        kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly};
  CFDictionaryRef attrs = CFDictionaryCreate(
      nullptr, keys, vals, 5, &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks);
  const OSStatus status = attrs ? SecItemAdd(attrs, nullptr)
                                : errSecAllocate;
  cfRelease(attrs);
  cfRelease(dataRef);
  cfRelease(acctRef);
  cfRelease(service);
  return status == errSecSuccess;
}

QString keychainLoad(const QString& account) {
  const QByteArray acct = account.toUtf8();
  CFStringRef service = cfString(QByteArray(kKeychainService));
  CFStringRef acctRef = cfString(acct);
  if (!service || !acctRef) {
    cfRelease(acctRef);
    cfRelease(service);
    return QString();
  }
  const void* keys[] = {kSecClass, kSecAttrService, kSecAttrAccount,
                        kSecReturnData, kSecMatchLimit};
  const void* vals[] = {kSecClassGenericPassword, service, acctRef,
                        kCFBooleanTrue, kSecMatchLimitOne};
  CFDictionaryRef query = CFDictionaryCreate(
      nullptr, keys, vals, 5, &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks);
  if (!query) {
    cfRelease(acctRef);
    cfRelease(service);
    return QString();
  }
  CFTypeRef result = nullptr;
  const OSStatus status = SecItemCopyMatching(query, &result);
  CFRelease(query);
  cfRelease(acctRef);
  cfRelease(service);
  if (status != errSecSuccess || !result) {
    cfRelease(result);
    return QString();
  }
  if (CFGetTypeID(result) != CFDataGetTypeID()) {
    CFRelease(result);
    return QString();
  }
  CFDataRef dataRef = static_cast<CFDataRef>(result);
  const UInt8* bytes = CFDataGetBytePtr(dataRef);
  const CFIndex length = CFDataGetLength(dataRef);
  const QString plain =
      (bytes && length > 0)
          ? QString::fromUtf8(reinterpret_cast<const char*>(bytes),
                              static_cast<int>(length))
          : QString();
  CFRelease(result);
  return plain;
}

void keychainErase(const QString& account) {
  const QByteArray acct = account.toUtf8();
  CFStringRef service = cfString(QByteArray(kKeychainService));
  CFStringRef acctRef = cfString(acct);
  if (!service || !acctRef) {
    cfRelease(acctRef);
    cfRelease(service);
    return;
  }
  const void* keys[] = {kSecClass, kSecAttrService, kSecAttrAccount};
  const void* vals[] = {kSecClassGenericPassword, service, acctRef};
  CFDictionaryRef query = CFDictionaryCreate(
      nullptr, keys, vals, 3, &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks);
  if (query) {
    SecItemDelete(query);
    CFRelease(query);
  }
  cfRelease(acctRef);
  cfRelease(service);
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
         stored.startsWith(QLatin1String(kDpapi2Prefix)) ||
         stored.startsWith(QLatin1String(kKeychainPrefix)) ||
         stored.startsWith(QLatin1String(kObfPrefix));
}

QString protect(const QString& plain, const QString& account) {
  if (plain.isEmpty()) return QString();
#if defined(_WIN32)
  const QString out = dpapiProtect(plain, account);
  if (!out.isEmpty()) return out;
  // 钥匙串（DPAPI）失败：返回空让调用方提示/失败，绝不静默降级
  // obf1 落盘（旧行为会把密钥以弱混淆写进 ini 且用户无感知）。
  qWarning("secret_store: DPAPI protect failed; secret not stored");
  if (qEnvironmentVariableIsSet("LYRICTOOL_TEST_ALLOW_OBF"))
    return obfProtect(plain, account);  // 仅 CI/测试显式注入，生产无此变量
  return QString();
#elif defined(__APPLE__)
  if (keychainStore(plain, account))
    return QLatin1String(kKeychainPrefix) + account;
  qWarning("secret_store: Keychain store failed; secret not stored");
  if (qEnvironmentVariableIsSet("LYRICTOOL_TEST_ALLOW_OBF"))
    return obfProtect(plain, account);  // 仅 CI 无解锁钥匙串时显式注入
  return QString();
#else
  // 无系统钥匙串平台：obf1 为既定口径（混淆非强加密，见 hpp），
  // 不是钥匙串失败后的降级。
  return obfProtect(plain, account);
#endif
}

QString unprotect(const QString& stored, const QString& account) {
  if (stored.isEmpty()) return QString();
  // 旧 obf1 在所有平台仍可读（兼容已落盘数据）；新写不再产生
  // obf1（Win/Mac），用户下次保存即迁入钥匙串。
  if (stored.startsWith(QLatin1String(kObfPrefix)))
    return obfUnprotect(stored, account);
#if defined(_WIN32)
  if (stored.startsWith(QLatin1String(kDpapiPrefix)) ||
      stored.startsWith(QLatin1String(kDpapi2Prefix)))
    return dpapiUnprotect(stored, account);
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
