#include "lyriccore/utf8.hpp"
namespace lyriccore {
// 严格 UTF-8 校验（RFC 3629）：续字节须为 0x80..0xBF；拒绝过长编码
// （C0/C1、E0 后 <A0、F0 后 <90）、UTF-16 代理区（ED 后 >9F）、
// 超 U+10FFFF（F4 后 >8F、F5..FF）与截断序列。非法处逐字节输出
// U+FFFD 并前进 1 字节（后续合法字节仍可恢复解析），永不崩溃。
// 合法输入与旧版逐码点一致。
std::vector<char32_t> decodeUtf8(const std::string& s) {
  std::vector<char32_t> out;
  auto byteAt = [&](size_t i) {
    return static_cast<unsigned char>(s[i]);
  };
  auto isCont = [&](size_t i) {
    return i < s.size() && (byteAt(i) & 0xC0) == 0x80;
  };
  for (size_t i = 0; i < s.size();) {
    unsigned char c = byteAt(i);
    if (c < 0x80) { out.push_back(c); i += 1; }
    else if (c >= 0xC2 && c <= 0xDF && isCont(i + 1)) {
      out.push_back(((c & 0x1F) << 6) | (byteAt(i + 1) & 0x3F)); i += 2;
    } else if (c >= 0xE0 && c <= 0xEF && isCont(i + 1) && isCont(i + 2) &&
               !(c == 0xE0 && byteAt(i + 1) < 0xA0) &&   // 过长
               !(c == 0xED && byteAt(i + 1) > 0x9F)) {   // 代理区
      out.push_back(((c & 0x0F) << 12) | ((byteAt(i + 1) & 0x3F) << 6) |
                    (byteAt(i + 2) & 0x3F));
      i += 3;
    } else if (c >= 0xF0 && c <= 0xF4 && isCont(i + 1) && isCont(i + 2) &&
               isCont(i + 3) &&
               !(c == 0xF0 && byteAt(i + 1) < 0x90) &&   // 过长
               !(c == 0xF4 && byteAt(i + 1) > 0x8F)) {   // > U+10FFFF
      out.push_back(((c & 0x07) << 18) | ((byteAt(i + 1) & 0x3F) << 12) |
                    ((byteAt(i + 2) & 0x3F) << 6) | (byteAt(i + 3) & 0x3F));
      i += 4;
    } else { out.push_back(0xFFFD); i += 1; }
  }
  return out;
}
std::string encodeUtf8(char32_t cp) {
  // 代理区/超界码点不是合法 Unicode 标量：写 U+FFFD，不产出非法 UTF-8。
  if ((cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) cp = 0xFFFD;
  std::string o;
  if (cp < 0x80) o += static_cast<char>(cp);
  else if (cp < 0x800) { o += char(0xC0 | (cp >> 6)); o += char(0x80 | (cp & 0x3F)); }
  else if (cp < 0x10000) { o += char(0xE0 | (cp >> 12)); o += char(0x80 | ((cp >> 6) & 0x3F)); o += char(0x80 | (cp & 0x3F)); }
  else { o += char(0xF0 | (cp >> 18)); o += char(0x80 | ((cp >> 12) & 0x3F)); o += char(0x80 | ((cp >> 6) & 0x3F)); o += char(0x80 | (cp & 0x3F)); }
  return o;
}
std::string encodeUtf8(const std::vector<char32_t>& cps) {
  std::string o; for (auto cp : cps) o += encodeUtf8(cp); return o;
}
std::string sanitizeUtf8(const std::string& s) {
  std::vector<char32_t> keep;
  for (char32_t cp : decodeUtf8(s)) {
    if (cp == 0) continue;
    if (cp < 0x20 && cp != '\n' && cp != '\t') continue;
    if (cp >= 0x7F && cp <= 0x9F) continue;  // DEL + C1 控制字符
    // XML 1.0 非法字符（.pptx PowerPoint 弹修复，2026-12-31）：
    // U+FFFE/U+FFFF 非字符一律删（各导出共用净化口径）。
    if (cp == 0xFFFE || cp == 0xFFFF) continue;
    keep.push_back(cp);
  }
  return encodeUtf8(keep);
}
size_t charCount(const std::string& s) { return decodeUtf8(s).size(); }
bool isHan(char32_t cp) { return (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0x3400 && cp <= 0x4DBF); }
std::string trim(const std::string& s) {
  auto cps = decodeUtf8(s); size_t b = 0, e = cps.size();
  auto ws = [](char32_t c){ return c==' '||c=='\t'||c=='\r'||c=='\n'||c==0x3000||c==0x00A0; };
  while (b < e && ws(cps[b])) ++b;
  while (e > b && ws(cps[e-1])) --e;
  return encodeUtf8(std::vector<char32_t>(cps.begin()+b, cps.begin()+e));
}
}
