#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace lyriccore {
// UTF-8 helpers. All core strings are UTF-8 (std::string). Windows paths/UI
// conversion happens in app/platform layer only (QString::fromUtf8).
std::vector<char32_t> decodeUtf8(const std::string& s);
std::string encodeUtf8(char32_t cp);
std::string encodeUtf8(const std::vector<char32_t>& cps);
size_t charCount(const std::string& s);          // code points, not bytes
bool isHan(char32_t cp);
// 导出净化（beta.7 崩溃排查）：非法 UTF-8 字节->U+FFFD，删 NUL、
// C0/C1 控制字符（保留 \n\t）与 XML 非法 U+FFFE/U+FFFF。
// protobuf string 字段含非法 UTF-8 是
// 解析器崩溃的已知诱因；合法文本逐字节不变。
std::string sanitizeUtf8(const std::string& s);
std::string trim(const std::string& s);          // ASCII + full-width spaces
}
