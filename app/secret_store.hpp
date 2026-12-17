#pragma once
// secret_store.hpp — 本机密钥保护（1.1.0 子任务 C：云端 OCR 密钥不落盘明文）。
//
// 平台口径（如实分级，不假装等强）：
//  - Windows：DPAPI（CryptProtectData，当前用户绑定）加密后 base64 存
//    settings.ini，前缀 "dpapi1:"。换用户/换机解不开。
//  - macOS：Keychain Services 通用密码（service=ProPagesTool，
//    account=调用方给的键名）；settings.ini 只存标记 "keychain1:<account>"，
//    密钥本体不进文件。
//  - 其它平台（Linux 等）：本机绑定混淆——SHA-256(机器ID+用户名+应用盐)
//    派生密钥流 XOR + 完整性标签，前缀 "obf1:"。这只是「不明文落盘 +
//    换机失效」，不是强加密；文件仍收紧为仅所有者读写。文案与汇报
//    须按此如实说明，不得称加密保险库。
// 旧版明文值（无前缀）unprotect 时原样返回，调用方负责迁移重存后
// 明文即从文件中消失。
#include <QString>

namespace secretstore {

// plain -> 可落盘字符串（account 区分不同密钥，如云端 OCR 提供方）。
QString protect(const QString& plain, const QString& account);
// 落盘字符串 -> 明文；解不开/标签不符返回空串。无前缀旧明文原样返回。
QString unprotect(const QString& stored, const QString& account);
// 删除该 account 的密钥（macOS 删 Keychain 项；其它平台无事可做，
// 调用方删 settings 键即可）。
void erase(const QString& account);
// stored 是否为本模块的受保护格式（非旧明文）。
bool isProtected(const QString& stored);
// 当前平台保护方式标识："dpapi"/"keychain"/"obfuscated"（UI 如实显示）。
QString backendName();

}  // namespace secretstore
