#include "lyriccore/utf8.hpp"
namespace lyriccore {
std::vector<char32_t> decodeUtf8(const std::string& s) {
  std::vector<char32_t> out;
  for (size_t i = 0; i < s.size();) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) { out.push_back(c); i += 1; }
    else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
      out.push_back(((c & 0x1F) << 6) | (s[i+1] & 0x3F)); i += 2;
    } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
      out.push_back(((c & 0x0F) << 12) | ((s[i+1] & 0x3F) << 6) | (s[i+2] & 0x3F)); i += 3;
    } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
      out.push_back(((c & 0x07) << 18) | ((s[i+1] & 0x3F) << 12) | ((s[i+2] & 0x3F) << 6) | (s[i+3] & 0x3F)); i += 4;
    } else { out.push_back(0xFFFD); i += 1; }  // invalid byte -> replacement, never crash
  }
  return out;
}
std::string encodeUtf8(char32_t cp) {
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
