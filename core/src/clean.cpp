// clean.cpp — Electron 版歌词清理/校对规则移植（ELECTRON_RULES.md §1）。
// 源：files/desktop-lyric-tool/app/index.html，行号见各函数注释。
// 与 JS 的已知差异：字符串长度按 Unicode 码点计（JS 按 UTF-16 code unit，
// 星平面字符如 emoji 会差 1）；大小写不敏感匹配只折 ASCII/拉丁-1/希腊/西里尔
// 大写字母（JS /i 的完整 Unicode 折叠未全量复制）；正则均手写等价判定。
#include "lyriccore/clean.hpp"
#include "lyriccore/utf8.hpp"
#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <utility>

namespace lyriccore {
namespace {

using U = std::vector<char32_t>;
// 性能（2026-12-16 profile）：decodeUtf8 无 reserve 逐字 push_back 触发
// vector 反复重分配（占 CPU 约 29%），encodeUtf8(cp) 每字造临时 string。
// 本地等价实现：decode 先 reserve 字节数（码点数上界）一次分配，
// 无效字节 -> U+FFFD 的口径与 utf8.cpp 逐字一致；encode 先算精确长度。
U toU(const std::string& s) {
  U out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size();) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) { out.push_back(c); i += 1; }
    else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
      out.push_back(((c & 0x1F) << 6) | (s[i + 1] & 0x3F)); i += 2;
    } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
      out.push_back(((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F)); i += 3;
    } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
      out.push_back(((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) |
                    ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F)); i += 4;
    } else { out.push_back(0xFFFD); i += 1; }
  }
  return out;
}
void appendCp(std::string& o, char32_t cp) {
  if (cp < 0x80) o += static_cast<char>(cp);
  else if (cp < 0x800) { o += char(0xC0 | (cp >> 6)); o += char(0x80 | (cp & 0x3F)); }
  else if (cp < 0x10000) {
    o += char(0xE0 | (cp >> 12)); o += char(0x80 | ((cp >> 6) & 0x3F));
    o += char(0x80 | (cp & 0x3F));
  } else {
    o += char(0xF0 | (cp >> 18)); o += char(0x80 | ((cp >> 12) & 0x3F));
    o += char(0x80 | ((cp >> 6) & 0x3F)); o += char(0x80 | (cp & 0x3F));
  }
}
std::string toS(const U& u) {
  size_t n = 0;
  for (char32_t cp : u) n += cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
  std::string o;
  o.reserve(n);
  for (char32_t cp : u) appendCp(o, cp);
  return o;
}
// 严格 UTF-8（规范编码）判定：快路径 substr 与 decode->encode 往返等价的前提。
// 非规范（无效字节/过长编码/代理项）一律走旧 decode 路径，行为不变。
bool isCanonicalUtf8(const std::string& s) {
  for (size_t i = 0; i < s.size();) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) { ++i; continue; }
    auto cont = [&](size_t k) {
      return i + k < s.size() &&
             (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80;
    };
    if (c >= 0xC2 && c <= 0xDF) {
      if (!cont(1)) return false;
      i += 2;
    } else if (c >= 0xE0 && c <= 0xEF) {
      if (!cont(1) || !cont(2)) return false;
      unsigned char c1 = static_cast<unsigned char>(s[i + 1]);
      if (c == 0xE0 && c1 < 0xA0) return false;        // 过长
      if (c == 0xED && c1 > 0x9F) return false;        // 代理项
      i += 3;
    } else if (c >= 0xF0 && c <= 0xF4) {
      if (!cont(1) || !cont(2) || !cont(3)) return false;
      unsigned char c1 = static_cast<unsigned char>(s[i + 1]);
      if (c == 0xF0 && c1 < 0x90) return false;        // 过长
      if (c == 0xF4 && c1 > 0x8F) return false;        // > U+10FFFF
      i += 4;
    } else return false;
  }
  return true;
}
U subU(const U& u, size_t b, size_t e) {  // [b,e)
  if (b > u.size()) b = u.size();
  if (e > u.size()) e = u.size();
  if (e < b) e = b;
  return U(u.begin() + b, u.begin() + e);
}

// JS \s / trim 的空白集
bool isJsSpace(char32_t c) {
  return c == ' ' || c == '\t' || c == '\n' || c == 0x0B || c == 0x0C || c == '\r' ||
         c == 0x00A0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 ||
         c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000 || c == 0xFEFF;
}
U trimU(const U& u) {
  size_t b = 0, e = u.size();
  while (b < e && isJsSpace(u[b])) ++b;
  while (e > b && isJsSpace(u[e - 1])) --e;
  return subU(u, b, e);
}
// trim 快路径：规范 UTF-8 只扫两端码点、substr 切片，免整行 decode/encode；
// 非规范输入走旧路径（decode 归一化口径不变）。
std::string trimJs(const std::string& s) {
  if (!isCanonicalUtf8(s)) return toS(trimU(toU(s)));
  auto cpAt = [&](size_t i, size_t* len) -> char32_t {
    unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) { *len = 1; return c; }
    if (c < 0xE0) { *len = 2; return ((c & 0x1F) << 6) | (s[i + 1] & 0x3F); }
    if (c < 0xF0) {
      *len = 3;
      return ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
    }
    *len = 4;
    return ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) |
           ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F);
  };
  size_t b = 0, e = s.size();
  while (b < e) {
    size_t len = 0;
    if (!isJsSpace(cpAt(b, &len))) break;
    b += len;
  }
  while (e > b) {
    size_t i = e - 1;
    while (i > b && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) --i;
    size_t len = 0;
    if (!isJsSpace(cpAt(i, &len))) break;
    e = i;
  }
  if (b == 0 && e == s.size()) return s;
  return s.substr(b, e - b);
}
bool isDigit(char32_t c) { return c >= '0' && c <= '9'; }
bool isLatin(char32_t c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool isHan3400(char32_t c) { return c >= 0x3400 && c <= 0x9FFF; }  // §1.1/1.2 口径
bool isCjk(char32_t c) { return c >= 0x4E00 && c <= 0x9FFF; }      // [一-鿿] §1.6 口径
bool inSet(char32_t c, const U& set) { return std::find(set.begin(), set.end(), c) != set.end(); }

char32_t lowerCp(char32_t c) {
  if (c >= 'A' && c <= 'Z') return c + 32;
  if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;            // À-Þ
  if ((c >= 0x391 && c <= 0x3A1) || (c >= 0x3A3 && c <= 0x3AB)) return c + 32;  // 希腊
  if (c >= 0x410 && c <= 0x42F) return c + 32;                       // 西里尔
  if (c == 0x130) return 'i';                                        // İ 近似
  if (c == 0x1E9E) return 0xDF;
  return c;
}
U lowerU(const U& u) {
  U o = u;
  for (auto& c : o) c = lowerCp(c);
  return o;
}
// 子串/前缀/后缀匹配（性能 2026-12-16）：旧实现每调用拷贝整行 hay 并
// lowerU 小写化（lowerU 占 CPU 约 21%、startsWith 约 7%），needle 每次
// decode 分配。现改为原地逐码点比较（ci 时两侧现折 lowerCp，口径不变），
// needle 解到栈缓冲（超长才走 toU 分配）；词表类调用方另用预解码 U 版。
struct NeedleBuf {
  char32_t buf[128];
  U heap;
  const char32_t* p = buf;
  size_t n = 0;
  explicit NeedleBuf(const std::string& s) {
    if (s.size() <= 128) {
      for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) { buf[n++] = c; i += 1; }
        else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
          buf[n++] = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F); i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
          buf[n++] = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F); i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
          buf[n++] = ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) |
                     ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F); i += 4;
        } else { buf[n++] = 0xFFFD; i += 1; }
      }
    } else {
      heap = toU(s);
      p = heap.data();
      n = heap.size();
    }
  }
};
bool eqAt(const U& u, size_t pos, const char32_t* n, size_t nn, bool ci) {
  if (pos > u.size() || nn > u.size() - pos) return false;
  for (size_t k = 0; k < nn; ++k) {
    char32_t a = u[pos + k], b = n[k];
    if (ci) { a = lowerCp(a); b = lowerCp(b); }
    if (a != b) return false;
  }
  return true;
}
int findSubU(const U& hay, const char32_t* n, size_t nn, bool ci) {
  if (nn == 0) return 0;
  if (nn > hay.size()) return -1;
  for (size_t i = 0; i + nn <= hay.size(); ++i)
    if (eqAt(hay, i, n, nn, ci)) return (int)i;
  return -1;
}
bool containsU(const U& hay, const U& n, bool ci = false) {
  return findSubU(hay, n.data(), n.size(), ci) >= 0;
}
bool startsWithAtU(const U& u, size_t pos, const U& n, bool ci = false) {
  return eqAt(u, pos, n.data(), n.size(), ci);
}
// 子串查找（needle 为 UTF-8 字面量）；ci=true 大小写不敏感。返回码点下标或 -1。
int findSub(const U& hay, const std::string& needle, bool ci) {
  NeedleBuf nb(needle);
  return findSubU(hay, nb.p, nb.n, ci);
}
bool contains(const U& hay, const std::string& needle, bool ci = false) {
  return findSub(hay, needle, ci) >= 0;
}
bool startsWith(const U& u, const std::string& p, bool ci = false) {
  NeedleBuf nb(p);
  return eqAt(u, 0, nb.p, nb.n, ci);
}
// startsWith 的偏移版：不复制尾串（逐行首调用时 subU(u,i,size) 是 O(n^2)）。
bool startsWithAt(const U& u, size_t pos, const std::string& p,
                  bool ci = false) {
  NeedleBuf nb(p);
  return eqAt(u, pos, nb.p, nb.n, ci);
}
std::vector<std::string> splitWs(const std::string& s) {  // JS split(/\s+/) 后滤空
  std::vector<std::string> out;
  U cur;
  for (char32_t c : toU(s)) {
    if (isJsSpace(c)) {
      if (!cur.empty()) { out.push_back(toS(cur)); cur.clear(); }
    } else cur.push_back(c);
  }
  if (!cur.empty()) out.push_back(toS(cur));
  return out;
}
std::vector<std::string> splitWsU(const U& u) {
  std::vector<std::string> out;
  size_t b = 0;
  for (size_t i = 0; i <= u.size(); ++i) {
    if (i == u.size() || isJsSpace(u[i])) {
      if (i > b) out.push_back(toS(subU(u, b, i)));
      b = i + 1;
    }
  }
  return out;
}
std::string joinStr(const std::vector<std::string>& v, const std::string& sep) {
  std::string o;
  size_t total = 0;
  for (auto& x : v) total += x.size() + sep.size();
  o.reserve(total);
  for (size_t i = 0; i < v.size(); ++i) { if (i) o += sep; o += v[i]; }
  return o;
}
// JS replace(/ +/g," ")：只折半角空格串
std::string collapseSpaces(const std::string& s) {
  std::string o;
  o.reserve(s.size());
  bool prev = false;
  for (char c : s) {
    if (c == ' ' && prev) continue;
    o += c;
    prev = (c == ' ');
  }
  return o;
}
// §1.1-3 逐行空白归一：\t、全角空格 -> 半角，折连续空格，trim
std::string normalizeLineWs(const std::string& raw) {
  // 快路径：无 tab/全角空格/连续半角空格时归一恒等，只剩 trim（免 decode/encode）。
  if (isCanonicalUtf8(raw) && raw.find(char(9)) == std::string::npos &&
      raw.find("　") == std::string::npos &&
      raw.find("  ") == std::string::npos)
    return trimJs(raw);
  U u = toU(raw);
  for (auto& c : u) if (c == '\t' || c == 0x3000) c = ' ';
  return trimJs(collapseSpaces(toS(u)));
}
std::vector<std::string> splitLinesNorm(const std::string& text) {
  // 切片版：按 \r\n? / \n 位置 substr，免逐字节 append（语义同旧逐字版）。
  std::vector<std::string> out;
  size_t b = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (c == char(13) || c == char(10)) {
      out.push_back(text.substr(b, i - b));
      if (c == char(13) && i + 1 < text.size() && text[i + 1] == char(10)) ++i;
      b = i + 1;
    }
  }
  out.push_back(text.substr(b));
  return out;
}
// JS replace(/\n{3,}/g,"\n\n").replace(/^\n+|\n+$/g,"")
std::string collapseNewlinesTrim(const std::string& s) {
  std::string o;
  o.reserve(s.size());
  int run = 0;
  for (char c : s) {
    if (c == '\n') { if (++run <= 2) o += c; }
    else { run = 0; o += c; }
  }
  size_t b = o.find_first_not_of('\n');
  if (b == std::string::npos) return "";
  size_t e = o.find_last_not_of('\n');
  return o.substr(b, e - b + 1);
}
// JS 三条去空格规则（§1.1-9）：A 类字符 + 单空格 + B 类字符（lookahead）-> 去空格，逐条顺序执行。
// hanLo/hanHi 决定汉字范围：cleanLyrics/applyPunctSetting 用 3400-9fff，stripInlineNoise 用 一-鿿。
std::string fixHanSpaces(const std::string& s, char32_t hanLo) {
  // 无半角空格时三条规则恒等（规范 UTF-8 前提，免整串 decode/encode；
  // stripInlineNoise 逐行调用时多数行无空格）。
  if (s.find(' ') == std::string::npos && isCanonicalUtf8(s)) return s;
  auto isHanR = [&](char32_t c) { return c >= hanLo && c <= 0x9FFF; };
  static const U punctAfter = toU("，。；：！？、）】」』");
  static const U punctBefore = toU("，。；：！？、（【「『");
  // 三遍在码点数组上顺序执行（旧版每遍 decode+encode 整串，现只各一次）。
  U cur = toU(s);
  for (int mode = 0; mode < 3; ++mode) {
    U o;
    o.reserve(cur.size());
    for (size_t i = 0; i < cur.size();) {
      bool hit = false;
      if (i + 2 < cur.size() && cur[i + 1] == ' ') {
        if (mode == 0) hit = isHanR(cur[i]) && isHanR(cur[i + 2]);
        if (mode == 1) hit = isHanR(cur[i]) && inSet(cur[i + 2], punctAfter);
        if (mode == 2) hit = inSet(cur[i], punctBefore) && isHanR(cur[i + 2]);
      }
      if (hit) { o.push_back(cur[i]); i += 2; }
      else { o.push_back(cur[i]); ++i; }
    }
    cur = std::move(o);
  }
  return toS(cur);
}
// 无分配逐码点扫描（decode 口径同 toU，含无效字节 -> U+FFFD）。
template <typename F>
void forEachCp(const std::string& s, F&& f) {
  for (size_t i = 0; i < s.size();) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    char32_t cp;
    if (c < 0x80) { cp = c; i += 1; }
    else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
      cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F); i += 2;
    } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
      cp = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F); i += 3;
    } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
      cp = ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) |
           ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F); i += 4;
    } else { cp = 0xFFFD; i += 1; }
    if (!f(cp)) return;
  }
}
int countCpIf(const std::string& s, bool (*pred)(char32_t)) {
  int n = 0;
  forEachCp(s, [&](char32_t c) { if (pred(c)) ++n; return true; });
  return n;
}
int countIfU(const U& u, bool (*pred)(char32_t)) {
  int n = 0;
  for (char32_t c : u) if (pred(c)) ++n;
  return n;
}
bool hasLatinDigit(const std::string& s) {
  bool found = false;
  forEachCp(s, [&](char32_t c) {
    if (isLatin(c) || isDigit(c)) { found = true; return false; }
    return true;
  });
  return found;
}
void noteGarble(std::vector<GarbleHit>* g, const std::string& orig,
                const std::string& removed, const std::string& result) {
  if (g) g->push_back({orig, removed, result});
}

// PINYIN_TONE_MAP: Electron L3935 verbatim (30 entries)
const std::pair<char32_t,char32_t> kToneMap[] = {{0x101,'a'}, {0xE1,'a'}, {0x1CE,'a'}, {0xE0,'a'}, {0x113,'e'}, {0xE9,'e'}, {0x11B,'e'}, {0xE8,'e'}, {0xEA,'e'}, {0x12B,'i'}, {0xED,'i'}, {0x1D0,'i'}, {0xEC,'i'}, {0x14D,'o'}, {0xF3,'o'}, {0x1D2,'o'}, {0xF2,'o'}, {0x16B,'u'}, {0xFA,'u'}, {0x1D4,'u'}, {0xF9,'u'}, {0x1D6,'v'}, {0x1D8,'v'}, {0x1DA,'v'}, {0x1DC,'v'}, {0xFC,'v'}, {0x144,'n'}, {0x148,'n'}, {0x1F9,'n'}, {0x1E3F,'m'}};
// PINYIN_SYLLABLES: Electron L3937 verbatim (414 syllables)
const char* kPinyinSyllables[] = {"a", "ai", "an", "ang", "ao", "ba", "bai", "ban", "bang", "bao", "bei", "ben", "beng", "bi", "bian", "biao", "bie", "bin", "bing", "bo", "bu", "ca", "cai", "can", "cang", "cao", "ce", "cen", "ceng", "cha", "chai", "chan", "chang", "chao", "che", "chen", "cheng", "chi", "chong", "chou", "chu", "chua", "chuai", "chuan", "chuang", "chui", "chun", "chuo", "ci", "cong", "cou", "cu", "cuan", "cui", "cun", "cuo", "da", "dai", "dan", "dang", "dao", "de", "dei", "den", "deng", "di", "dia", "dian", "diao", "die", "ding", "diu", "dong", "dou", "du", "duan", "dui", "dun", "duo", "e", "ei", "en", "eng", "er", "fa", "fan", "fang", "fei", "fen", "feng", "fo", "fou", "fu", "ga", "gai", "gan", "gang", "gao", "ge", "gei", "gen", "geng", "gong", "gou", "gu", "gua", "guai", "guan", "guang", "gui", "gun", "guo", "ha", "hai", "han", "hang", "hao", "he", "hei", "hen", "heng", "hong", "hou", "hu", "hua", "huai", "huan", "huang", "hui", "hun", "huo", "ji", "jia", "jian", "jiang", "jiao", "jie", "jin", "jing", "jiong", "jiu", "ju", "juan", "jue", "jun", "ka", "kai", "kan", "kang", "kao", "ke", "ken", "keng", "kong", "kou", "ku", "kua", "kuai", "kuan", "kuang", "kui", "kun", "kuo", "la", "lai", "lan", "lang", "lao", "le", "lei", "leng", "li", "lia", "lian", "liang", "liao", "lie", "lin", "ling", "liu", "long", "lou", "lu", "luan", "lue", "lun", "luo", "lv", "lve", "ma", "mai", "man", "mang", "mao", "me", "mei", "men", "meng", "mi", "mian", "miao", "mie", "min", "ming", "miu", "mo", "mou", "mu", "na", "nai", "nan", "nang", "nao", "ne", "nei", "nen", "neng", "ni", "nian", "niang", "niao", "nie", "nin", "ning", "niu", "nong", "nou", "nu", "nuan", "nue", "nuo", "nv", "nve", "o", "ou", "pa", "pai", "pan", "pang", "pao", "pei", "pen", "peng", "pi", "pian", "piao", "pie", "pin", "ping", "po", "pou", "pu", "qi", "qia", "qian", "qiang", "qiao", "qie", "qin", "qing", "qiong", "qiu", "qu", "quan", "que", "qun", "ran", "rang", "rao", "re", "ren", "reng", "ri", "rong", "rou", "ru", "ruan", "rui", "run", "ruo", "sa", "sai", "san", "sang", "sao", "se", "sen", "seng", "sha", "shai", "shan", "shang", "shao", "she", "shei", "shen", "sheng", "shi", "shou", "shu", "shua", "shuai", "shuan", "shuang", "shui", "shun", "shuo", "si", "song", "sou", "su", "suan", "sui", "sun", "suo", "ta", "tai", "tan", "tang", "tao", "te", "teng", "ti", "tian", "tiao", "tie", "ting", "tong", "tou", "tu", "tuan", "tui", "tun", "tuo", "wa", "wai", "wan", "wang", "wei", "wen", "weng", "wo", "wu", "xi", "xia", "xian", "xiang", "xiao", "xie", "xin", "xing", "xiong", "xiu", "xu", "xuan", "xue", "xun", "ya", "yan", "yang", "yao", "ye", "yi", "yin", "ying", "yo", "yong", "you", "yu", "yuan", "yue", "yun", "za", "zai", "zan", "zang", "zao", "ze", "zei", "zen", "zeng", "zha", "zhai", "zhan", "zhang", "zhao", "zhe", "zhei", "zhen", "zheng", "zhi", "zhong", "zhou", "zhu", "zhua", "zhuai", "zhuan", "zhuang", "zhui", "zhun", "zhuo", "zi", "zong", "zou", "zu", "zuan", "zui", "zun", "zuo", "m", "n", "ng", "hm", "hng"};
// markerClass word lists: Electron L4306-L4312 verbatim, order preserved.
struct MarkerClassWords{const char* cls; std::vector<std::string> words;};
const std::vector<MarkerClassWords> kMarkerClass = {
  {"prechorus", {"pre[-\\s]?chorus", "pré-refrain", "pre-estribillo", "pré-refrão", "プリコーラス", "Bメロ", "프리코러스", "导歌", "预副歌", "前副歌", "副歌预热"}},
  {"chorus", {"chorus", "refrain", "副歌", "サビ", "コーラス", "リフレイン", "후렴", "코러스", "estribillo", "refrão", "ritornello", "припев", "приспів", "refrein", "refren", "refräng", "refreng", "kertosäe", "refrén", "ρεφρέν", "nakarat", "reff", "korus", "điệp khúc", "ฮุก", "اللازمة", "मुखड़ा", "פזמון", "hook"}},
  {"verse", {"verse", "主歌", "バース", "ヴァース", "Aメロ", "벌스", "[0-9]+절", "couplet", "strophe", "estrofa", "estrofe", "verso", "strofa", "куплет", "zwrotka", "vers", "säkeistö", "sloka", "strofă", "verze", "στροφή", "kıta", "bait", "المقطع", "अंतरा", "בית"}},
  {"bridge", {"bridge", "桥段", "^桥$", "ブリッジ", "Cメロ", "브릿지", "pont", "ponte", "puente", "бридж", "brug", "brygga", "γέφυρα", "köprü", "บริดจ์", "גשר"}},
  {"intro", {"intro", "前奏", "イントロ", "인트로", "전주", "giriş", "dạo đầu", "อินโทร"}},
  {"interlude", {"interlude", "间奏", "間奏", "간주", "Zwischenspiel", "interludio", "interlúdio", "проигрыш", "tussenspel", "mellomspill", "gian tấu"}},
  {"outro", {"outro", "tag", "ending", "尾声", "结尾", "尾句", "尾奏", "アウトロ", "아웃트로", "coda", "çıkış", "kết thúc", "เอาท์โทร", "خاتمة", "аутро"}},
};
// markerLang word lists: Electron L4318-L4349 verbatim, order preserved (special vers rule handled in code).
struct MarkerLangWords{const char* lang; std::vector<std::string> words;};
const std::vector<MarkerLangWords> kMarkerLang = {
  {"ja", {"バース", "ヴァース", "Aメロ", "Bメロ", "プリコーラス", "サビ", "コーラス", "リフレイン", "ブリッジ", "Cメロ", "イントロ", "アウトロ", "間奏"}},
  {"ko", {"벌스", "프리코러스", "후렴", "코러스", "브릿지", "인트로", "전주", "간주", "아웃트로", "[0-9]+절"}},
  {"zh", {"主歌", "副歌", "导歌", "桥段", "桥", "尾声", "结尾", "前奏", "间奏"}},
  {"es", {"estrofa", "estribillo", "puente", "pre-estribillo"}},
  {"pt", {"estrofe", "verso", "refrão", "ponte", "pré-refrão", "interlúdio"}},
  {"it", {"strofa", "ritornello", "interludio"}},
  {"ru", {"припев", "куплет", "бридж", "интро", "проигрыш", "аутро"}},
  {"uk", {"приспів"}},
  {"nl", {"refrein", "brug", "tussenspel"}},
  {"pl", {"zwrotka"}},
  {"sv", {"refräng", "brygga", "mellomspill"}},
  {"no", {"refreng"}},
  {"fi", {"säkeistö", "kertosäe"}},
  {"cs", {"sloka", "refrén"}},
  {"ro", {"strofă"}},
  {"hu", {"verze"}},
  {"el", {"στροφή", "ρεφρέν", "γέφυρα"}},
  {"tr", {"kıta", "nakarat", "köprü", "giriş", "çıkış"}},
  {"id", {"reff"}},
  {"ms", {"korus"}},
  {"vi", {"điệp khúc", "dạo đầu", "gian tấu", "kết thúc"}},
  {"th", {"ฮุก", "บริดจ์", "อินโทร", "เอาท์โทร"}},
  {"ar", {"المقطع", "اللازمة", "خاتمة"}},
  {"hi", {"अंतरा", "मुखड़ा"}},
  {"he", {"בית", "פזמון", "גשר"}},
  {"fr", {"pré-refrain", "pont"}},
  {"de", {"Zwischenspiel", "strophe"}},
  {"fr", {"couplet"}},
  {"pl", {"refren"}},
  {"it", {"coda"}},
  {"id", {"bait"}},
  {"sv", {"vers/i.test(t) && !/verse"}},
};
// LABEL_RE word list: Electron L10655 verbatim (113 alternatives; Pre[-\s]?Chorus and [0-9]+절 handled in code).
const char* kLabelWords[] = {"主歌", "副歌", "导歌", "桥段", "桥", "尾声", "结尾", "前奏", "间奏", "序曲", "重复", "Verse", "Chorus", "Bridge", "Pre[-\\s]?Chorus", "Intro", "Outro", "Tag", "Refrain", "間奏", "Interlude", "Hook", "Coda", "バース", "ヴァース", "Aメロ", "Bメロ", "プリコーラス", "サビ", "コーラス", "リフレイン", "ブリッジ", "Cメロ", "イントロ", "アウトロ", "벌스", "프리코러스", "후렴구", "후렴", "코러스", "브릿지", "인트로", "전주", "간주", "아웃트로", "[0-9]+절", "couplet", "Strophe", "estrofa", "estrofe", "verso", "strofa", "куплет", "zwrotka", "vers", "säkeistö", "sloka", "strofă", "verze", "στροφή", "kıta", "bait", "المقطع", "अंतरा", "בית", "pré-refrain", "pre-estribillo", "pré-refrão", "estribillo", "refrão", "ritornello", "припев", "приспів", "refrein", "refren", "refräng", "refreng", "kertosäe", "refrén", "ρεφρέν", "nakarat", "reff", "korus", "điệp khúc", "ฮุก", "اللازمة", "मुखड़ा", "פזמון", "pont", "ponte", "puente", "бридж", "brug", "brygga", "γέφυρα", "köprü", "บริดจ์", "גשר", "giriş", "dạo đầu", "อินโทร", "Zwischenspiel", "interludio", "interlúdio", "проигрыш", "tussenspel", "mellomspill", "gian tấu", "çıkış", "kết thúc", "เอาท์โทร", "خاتمة", "аутро"};
// LABEL_WORDS: Electron L4352-L4381 verbatim.
struct LabelWords{const char* lang; const char* verse; const char* prechorus; const char* chorus; const char* bridge; const char* intro; const char* interlude; const char* outro;};
const LabelWords kLabelWordsTable[] = {
  {"zh", "主歌", "导歌", "副歌", "桥段", "前奏", "间奏", "尾声"},
  {"en", "Verse", "Pre-Chorus", "Chorus", "Bridge", "Intro", "Interlude", "Outro"},
  {"ja", "Aメロ", "Bメロ", "サビ", "Cメロ", "イントロ", "間奏", "アウトロ"},
  {"ko", "벌스", "프리코러스", "후렴", "브릿지", "인트로", "간주", "아웃트로"},
  {"fr", "couplet", "pré-refrain", "refrain", "pont", "intro", "interlude", "outro"},
  {"de", "Strophe", "Pre-Chorus", "Refrain", "Bridge", "Intro", "Zwischenspiel", "Outro"},
  {"es", "estrofa", "pre-estribillo", "estribillo", "puente", "intro", "interludio", "outro"},
  {"pt", "verso", "pré-refrão", "refrão", "ponte", "intro", "interlúdio", "outro"},
  {"it", "strofa", "Pre-Chorus", "ritornello", "ponte", "intro", "interludio", "outro"},
  {"ru", "куплет", "Pre-Chorus", "припев", "бридж", "интро", "проигрыш", "аутро"},
  {"uk", "куплет", "Pre-Chorus", "приспів", "бридж", "Intro", "Interlude", "Outro"},
  {"nl", "couplet", "Pre-Chorus", "refrein", "brug", "intro", "tussenspel", "outro"},
  {"pl", "zwrotka", "Pre-Chorus", "refren", "Bridge", "Intro", "Interlude", "Outro"},
  {"sv", "vers", "Pre-Chorus", "refräng", "brygga", "Intro", "mellomspill", "Outro"},
  {"no", "vers", "Pre-Chorus", "refreng", "brygga", "Intro", "mellomspill", "Outro"},
  {"fi", "säkeistö", "Pre-Chorus", "kertosäe", "Bridge", "Intro", "Interlude", "Outro"},
  {"cs", "sloka", "Pre-Chorus", "refrén", "Bridge", "Intro", "Interlude", "Outro"},
  {"ro", "strofă", "Pre-Chorus", "refren", "Bridge", "Intro", "Interlude", "Outro"},
  {"hu", "verze", "Pre-Chorus", "refrén", "Bridge", "Intro", "Interlude", "Outro"},
  {"el", "στροφή", "Pre-Chorus", "ρεφρέν", "γέφυρα", "Intro", "Interlude", "Outro"},
  {"tr", "kıta", "Pre-Chorus", "nakarat", "köprü", "giriş", "Interlude", "çıkış"},
  {"id", "bait", "Pre-Chorus", "reff", "Bridge", "Intro", "Interlude", "Outro"},
  {"ms", "bait", "Pre-Chorus", "korus", "Bridge", "Intro", "Interlude", "Outro"},
  {"ar", "المقطع", "Pre-Chorus", "اللازمة", "Bridge", "Intro", "Interlude", "خاتمة"},
  {"hi", "अंतरा", "Pre-Chorus", "मुखड़ा", "Bridge", "Intro", "Interlude", "Outro"},
  {"he", "בית", "Pre-Chorus", "פזמון", "גשר", "Intro", "Interlude", "Outro"},
  {"vi", "Verse", "Pre-Chorus", "điệp khúc", "Bridge", "dạo đầu", "gian tấu", "kết thúc"},
  {"th", "Verse", "Pre-Chorus", "ฮุก", "บริดจ์", "อินโทร", "Interlude", "เอาท์โทร"},
};
} // namespace

// ---------- §1.1-4 简谱行 isNotationLine（L3909-L3920）----------
bool isNotationLine(const std::string& line) {
static const U notation = toU("0123456789.·・'’-_—–=|/\\():：*×#");
int cjk = 0, notn = 0, total = 0;
forEachCp(line, [&](char32_t c) {
if (isJsSpace(c)) return true;
++total;
if (isHan3400(c)) ++cjk;
else if (inSet(c, notation)) ++notn;
return true;
});
if (total == 0) return false;
double n = (double)total;
return (cjk / n) < 0.35 && (notn / n) >= 0.5;
}

// PUNCT_RE（L3921）
namespace {
bool isPunctCp(char32_t c) {
static const U punct = toU("，。、；：？！·・…—–「」『』（）【】《》〈〉“”‘’\"'.,;:!?()[]{}<>\\/|@#$%^&*+=~`_-");
return inSet(c, punct);
}
std::string stripPunct(const std::string& s) { // replace(PUNCT_RE,"").replace(/ +/g," ").trim()
U o;
o.reserve(s.size());
for (char32_t c: toU(s)) if (!isPunctCp(c)) o.push_back(c);
return trimJs(collapseSpaces(toS(o)));
}
} // namespace

// ---------- §1.2 去括号拼音（L3934-L3985）----------
namespace {
bool isPinyinLetter(char32_t c) { // [a-z + 带调字母]，大小写不敏感
if (c >= 'a' && c <= 'z') return true;
if (c >= 'A' && c <= 'Z') return true;
for (auto& kv: kToneMap) if (kv.first == c) return true;
// 带调字母大写形（Ā 等）：JS /i 亦匹配，折小写后再查
char32_t lo = lowerCp(c);
if (lo!= c) for (auto& kv: kToneMap) if (kv.first == lo) return true;
return false;
}
std::string normalizePinyinToken(const std::string& raw) { // L3938
U u = lowerU(toU(raw));
if (!u.empty() && u.back() >= '1' && u.back() <= '5') u.pop_back();
std::string o;
o.reserve(u.size());
for (char32_t c: u) {
char32_t m = c;
for (auto& kv: kToneMap) if (kv.first == c) { m = kv.second; break;}
appendCp(o, m);
}
return o;
}
bool isPinyinSyllable(const std::string& raw) { // L3947
std::string s = trimJs(raw);
U u = toU(s);
if (u.empty() || u.size() > 7) return false;
size_t i = 0;
while (i < u.size() && isPinyinLetter(u[i])) ++i;
if (i == 0) return false;
if (i < u.size()) { // 只允许末尾一个声调数字
if (!(u[i] >= '1' && u[i] <= '5' && i + 1 == u.size())) return false;
}
std::string norm = normalizePinyinToken(s);
for (char c: norm) if (c < 'a' || c > 'z') return false;
static const std::set<std::string> syllables(kPinyinSyllables,
kPinyinSyllables + sizeof(kPinyinSyllables) / sizeof(kPinyinSyllables[0]));
return syllables.count(norm) > 0;
}
} // namespace

bool isPinyinBracketContent(const std::string& raw) { // L3956
std::string s = trimJs(raw);
U u = toU(s);
if (u.empty() || u.size() > 60) return false;
for (char32_t c: u) {
if (isPinyinLetter(c) || isJsSpace(c) || c == '\'' || c == 0x2019 || c == '-' || isDigit(c)) continue;
return false;
}
std::vector<std::string> toks;
U cur;
for (char32_t c: u) {
if (isJsSpace(c) || c == '\'' || c == 0x2019 || c == '-') {
if (!cur.empty()) { toks.push_back(toS(cur)); cur.clear();}
} else cur.push_back(c);
}
if (!cur.empty()) toks.push_back(toS(cur));
if (toks.empty() || toks.size() > 24) return false;
for (auto& t: toks) if (!isPinyinSyllable(t)) return false;
return true;
}

namespace {
std::string stripBracketPinyinFromLine(const std::string& line) { // L3965
// 快路径：无括号时无论是否段落名结果都是原行（规范 UTF-8 前提），
// 免逐行 isLabelLine 扫 113 词 + 整行 decode/encode。
if (line.find('(') == std::string::npos &&
line.find("（") == std::string::npos && isCanonicalUtf8(line))
return line;
if (line.empty() || isLabelLine(line)) return line;
U u = toU(line);
U o;
bool changed = false;
for (size_t i = 0; i < u.size();) {
bool matched = false;
if (isHan3400(u[i])) {
size_t j = i + 1;
while (j < u.size() && isJsSpace(u[j])) ++j;
if (j < u.size() && (u[j] == 0xFF08 || u[j] == '(')) {
size_t k = j + 1;
while (k < u.size() && u[k]!= 0xFF08 && u[k]!= '(' && u[k]!= 0xFF09 && u[k]!= ')') ++k;
if (k < u.size() && (u[k] == 0xFF09 || u[k] == ')')) {
U inner = trimU(subU(u, j + 1, k));
if (inner.size() >= 1 && inner.size() <= 60 && isPinyinBracketContent(toS(inner))) {
o.push_back(u[i]);
i = k + 1;
changed = true;
matched = true;
}
}
}
}
if (!matched) { o.push_back(u[i]); ++i;}
}
std::string out = toS(o);
if (changed) { // 去汉字间残留空格：([3400-9fff])\s+(?=[3400-9fff]) -> $1
U v = toU(out);
U w;
for (size_t i = 0; i < v.size();) {
if (isHan3400(v[i])) {
size_t j = i + 1;
while (j < v.size() && isJsSpace(v[j])) ++j;
if (j > i + 1 && j < v.size() && isHan3400(v[j])) { w.push_back(v[i]); i = j; continue;}
}
w.push_back(v[i]); ++i;
}
out = toS(w);
}
return out;
}
} // namespace

std::string stripBracketPinyinText(const std::string& text, const CleanOptions& opt, bool always) {
if (!always &&!opt.optStripPinyin) return text; // L3983：关时原样（不统一换行）
auto lines = splitLinesNorm(text);
for (auto& l: lines) l = stripBracketPinyinFromLine(l);
return joinStr(lines, "\n");
}

// ---------- §1.8a 整行段落名 LABEL_RE（L10655）----------
namespace {
// 词表预解码（性能 2026-12-16）：旧版逐行对 113 个标签词逐个构造
// std::string + decode + 拷贝前缀小写比较。现词表只解码一次（static），
// 逐行原地比较 + 首码点快速拒绝（多数歌词行首字不在标签首字集）。
// kind: 0 普通词 / 1 Pre[-\s]?Chorus / 2 [0-9]+절 / 3 ^桥$（仅 marker）
struct DecodedWord { U u; int kind; };
DecodedWord decodeWord(const std::string& w) {
if (w == "Pre[-\\s]?Chorus" || w == "pre[-\\s]?chorus") return {U{}, 1};
if (w == "[0-9]+절") return {U{}, 2};
if (w == "^桥$") return {U{}, 3};
return {toU(w), 0};
}
const std::vector<DecodedWord>& labelWordsDecoded() {
static const std::vector<DecodedWord> table = [] {
std::vector<DecodedWord> v;
for (const char* w : kLabelWords) v.push_back(decodeWord(w));
return v;
}();
return table;
}
} // namespace

bool isLabelLine(const std::string& line) {
U u = trimU(toU(line));
size_t i = 0;
if (i < u.size() && (u[i] == 0xFF08 || u[i] == '(' || u[i] == '[' || u[i] == 0x3010)) ++i;
while (i < u.size() && isJsSpace(u[i])) ++i;
if (i >= u.size()) return false;
// 首码点快速拒绝：标签词首字（小写折叠）集合 + 数字（[0-9]+절）
static const std::vector<char32_t> firstCps = [] {
std::vector<char32_t> v;
for (auto& dw : labelWordsDecoded()) {
if (dw.kind == 1) v.push_back('p');
else if (dw.kind == 0 && !dw.u.empty()) v.push_back(lowerCp(dw.u[0]));
}
std::sort(v.begin(), v.end());
v.erase(std::unique(v.begin(), v.end()), v.end());
return v;
}();
if (!isDigit(u[i]) &&
!std::binary_search(firstCps.begin(), firstCps.end(), lowerCp(u[i])))
return false;
static const U nums = toU("一二三四五六七八九十");
static const U kPre = toU("pre");
static const U kChorus = toU("chorus");
static const U kJeol = toU("절");
// 词后须为：\s* [一二三四五六七八九十0-9]* \s* [）)\]】]? \s* [:：]? $
auto tailOk = [&](size_t p) {
while (p < u.size() && isJsSpace(u[p])) ++p;
while (p < u.size() && (inSet(u[p], nums) || isDigit(u[p]))) ++p;
while (p < u.size() && isJsSpace(u[p])) ++p;
if (p < u.size() && (u[p] == 0xFF09 || u[p] == ')' || u[p] == ']' || u[p] == 0x3011)) ++p;
while (p < u.size() && isJsSpace(u[p])) ++p;
if (p < u.size() && (u[p] == ':' || u[p] == 0xFF1A)) ++p;
return p == u.size();
};
for (auto& dw : labelWordsDecoded()) {
if (dw.kind == 1) { // pre + 可选[-/空白] + chorus
if (startsWithAtU(u, i, kPre, true)) {
size_t p = i + 3;
if (p < u.size() && (u[p] == '-' || isJsSpace(u[p]))) ++p;
if (startsWithAtU(u, p, kChorus, true) && tailOk(p + 6)) return true;
}
continue;
}
if (dw.kind == 2) {
size_t p = i;
while (p < u.size() && isDigit(u[p])) ++p;
if (p > i && startsWithAtU(u, p, kJeol) && tailOk(p + 1)) return true;
continue;
}
if (startsWithAtU(u, i, dw.u, true) && tailOk(i + dw.u.size())) return true;
}
return false;
}

// ---------- §1.8b markerClass / markerLang（L4303-L4351，子串匹配）----------
namespace {
// 词表中的特殊模式：pre[-\s]?chorus、^桥$、[0-9]+절；其余为大小写不敏感子串。
// 词表预解码一次（同 labelWordsDecoded 理由），逐行不再 decode 每个词。
bool markerWordHit(const U& t, const DecodedWord& dw) {
static const U kPre = toU("pre");
static const U kChorus = toU("chorus");
static const U kJeol = toU("절");
static const U kBridge = toU("桥");
if (dw.kind == 1) {
for (size_t i = 0; i + 3 <= t.size(); ++i) {
if (!startsWithAtU(t, i, kPre, true)) continue;
size_t p = i + 3;
if (p < t.size() && (t[p] == '-' || isJsSpace(t[p]))) ++p;
if (startsWithAtU(t, p, kChorus, true)) return true;
}
return false;
}
if (dw.kind == 3) return t == kBridge;
if (dw.kind == 2) {
for (size_t i = 0; i < t.size(); ++i) {
if (!isDigit(t[i])) continue;
size_t p = i;
while (p < t.size() && isDigit(t[p])) ++p;
if (startsWithAtU(t, p, kJeol)) return true;
i = p - 1;
}
return false;
}
return containsU(t, dw.u, true);
}
struct DecodedMarkerGroup { const char* name; std::vector<DecodedWord> words; };
template <typename Src>
std::vector<DecodedMarkerGroup> decodeMarkerGroups(const Src& src,
                                                   const char* Src::value_type::*nameField) {
std::vector<DecodedMarkerGroup> out;
for (auto& g : src) {
DecodedMarkerGroup dg{g.*nameField, {}};
for (auto& w : g.words) dg.words.push_back(decodeWord(w));
out.push_back(std::move(dg));
}
return out;
}
} // namespace

std::string markerClass(const std::string& t0) {
std::string t = trimJs(t0);
U u = toU(t);
if (u.empty() || u.size() > 24) return "";
static const std::vector<DecodedMarkerGroup> table =
decodeMarkerGroups(kMarkerClass, &MarkerClassWords::cls);
for (auto& cw : table)
for (auto& w : cw.words)
if (markerWordHit(u, w)) return cw.name;
return "";
}

std::string markerLang(const std::string& t0) {
std::string t = trimJs(t0);
if (t.empty()) return "";
U u = toU(t);
static const std::vector<DecodedMarkerGroup> table =
decodeMarkerGroups(kMarkerLang, &MarkerLangWords::lang);
for (auto& lw : table)
for (auto& w : lw.words)
if (markerWordHit(u, w)) return lw.name;
if (contains(u, "vers", true) && !contains(u, "verse", true)) return "sv"; // L4349
return "en";
}

std::string cleanMarkerText(const std::string& t) { // L4399
U u = trimU(toU(t));
while (!u.empty() && (u.back() == ':' || u.back() == 0xFF1A || isJsSpace(u.back()))) u.pop_back();
return trimJs(toS(u));
}

bool isBareVerseLabel(const std::string& label) { // L4394
if (label.empty() || markerClass(label)!= "verse") return false;
U u = trimU(toU(label));
if (u.empty()) return true;
char32_t last = u.back();
const U nums = toU("一二三四五六七八九十");
return!(inSet(last, nums) || isDigit(last) || last == toU("절")[0]);
}

std::string inferLabel(const std::string& cls, int verseNo, const std::string& lang) { // L4383
const LabelWords* w = nullptr;
const LabelWords* en = nullptr;
for (auto& e: kLabelWordsTable) {
if (lang == e.lang) w = &e;
if (std::string(e.lang) == "en") en = &e;
}
if (!w) w = en;
auto pick = [&](const LabelWords* t) -> std::string {
if (!t) return "";
if (cls == "verse") return t->verse;
if (cls == "prechorus") return t->prechorus;
if (cls == "chorus") return t->chorus;
if (cls == "bridge") return t->bridge;
if (cls == "intro") return t->intro;
if (cls == "interlude") return t->interlude;
if (cls == "outro") return t->outro;
return "";
};
if (cls == "verse") {
if (!verseNo) return pick(w);
if (lang == "zh") {
static const char* cn[] = {"一","二","三","四","五","六","七","八","九","十"};
return std::string("主歌") + (verseNo >= 1 && verseNo <= 10? cn[verseNo - 1]
: std::to_string(verseNo));
}
if (lang == "en") return "Verse " + std::to_string(verseNo);
if (lang == "ko") return std::to_string(verseNo) + "절";
return pick(w);
}
std::string r = pick(w);
if (r.empty()) r = pick(en);
return r.empty()? cls: r;
}

// ---------- §1.5 和弦识别（L4160-L4182）----------
bool isChordToken(const std::string& tok) {
U u;
for (char32_t c: toU(tok))
if (c!= '(' && c!= ')' && c!= 0xFF08 && c!= 0xFF09 && c!= ',' && c!= 0xFF0C && c!= 0x3001)
u.push_back(c);
if (u.empty()) return false;
// CHORD_TOKEN_RE: ^[A-G][#b♯♭]?(maj|min|m|dim|aug|sus|add)?[0-9]{0,2}(b5|#5|b9|#9|6/9|alt)?(/[A-G][#b♯♭]?[0-9]{0,2})?$
auto parseChord = [&](const U& s) {
size_t i = 0;
if (i >= s.size() || s[i] < 'A' || s[i] > 'G') return false;
++i;
if (i < s.size() && (s[i] == '#' || s[i] == 'b' || s[i] == 0x266F || s[i] == 0x266D)) ++i;
static const char* quals[] = {"maj", "min", "dim", "aug", "sus", "add", "m"};
for (const char* q: quals)
if (startsWithAt(s, i, q)) { i += std::string(q).size(); break;}
int digits = 0;
while (i < s.size() && isDigit(s[i]) && digits < 2) { ++i; ++digits;}
static const char* alts[] = {"b5", "#5", "b9", "#9", "6/9", "alt"};
for (const char* a: alts)
if (startsWithAt(s, i, a)) { i += std::string(a).size(); break;}
if (i < s.size() && s[i] == '/') {
++i;
if (i >= s.size() || s[i] < 'A' || s[i] > 'G') return false;
++i;
if (i < s.size() && (s[i] == '#' || s[i] == 'b' || s[i] == 0x266F || s[i] == 0x266D)) ++i;
int d2 = 0;
while (i < s.size() && isDigit(s[i]) && d2 < 2) { ++i; ++d2;}
}
return i == s.size();
};
if (parseChord(u)) return true;
// OCR 残词 ^[A-G][A-GM][A-G0-9]{0,3}$（ACH/GmA/BD/DA）
if (u.size() >= 2 && u.size() <= 5 && u[0] >= 'A' && u[0] <= 'G' &&
((u[1] >= 'A' && u[1] <= 'G') || u[1] == 'M')) {
bool ok = true;
for (size_t i = 2; i < u.size(); ++i)
if (!((u[i] >= 'A' && u[i] <= 'G') || isDigit(u[i]))) ok = false;
if (ok) return true;
}
return false;
}

bool isChordLine(const std::string& line) { // L4170
// 单次 decode 全程复用（旧版 encode->trim->decode->split 再 decode 共四趟）。
U u = toU(line);
for (auto& c: u)
if (c == '(' || c == ')' || c == 0xFF08 || c == 0xFF09 || c == 0x3010 || c == 0x3011 ||
c == '[' || c == ']')
c = ' ';
U t = trimU(u);
if (t.empty()) return false;
if (countIfU(t, isHan3400) > 2) return false;
auto toks = splitWsU(t);
if (toks.empty()) return false;
int chord = 0;
for (auto& tok: toks) if (isChordToken(tok)) ++chord;
if (toks.size() == 1) return chord == 1 && t.size() <= 7;
return chord >= 2 && (double)chord / (double)toks.size() >= 0.7;
}

// ---------- §1.6 谱头/乱码行（L4183-L4264）----------
int cjkCount(const std::string& s) { return countCpIf(s, isCjk); }

namespace {
// 已 trim 的码点版（isSheetInfoLine 复用其 u，免重复 trim/decode）。
bool gibberishTrimmed(const U& u) {
if (u.empty()) return false;
int cjk = 0, latin = 0, digit = 0, noSpace = 0;
for (char32_t c: u) {
if (isJsSpace(c)) continue;
++noSpace;
if (isCjk(c)) ++cjk;
else if (isLatin(c)) ++latin;
else if (isDigit(c)) ++digit;
}
if (!latin && !digit) return false;
if (cjk == 0) {
if (digit > 0 && latin > 0 && noSpace <= 26) return true;
bool allUpper = u[0] >= 'A' && u[0] <= 'Z';
for (size_t i = 1; i < u.size() && allUpper; ++i)
if (!((u[i] >= 'A' && u[i] <= 'Z') || isDigit(u[i]) || isJsSpace(u[i]))) allUpper = false;
if (allUpper && latin >= 4 && noSpace <= 22) return true;
}
if (cjk <= 2 && latin >= 4 && digit >= 1) return true;
return false;
}
} // namespace

bool isGibberishLine(const std::string& line) { // L4189
return gibberishTrimmed(trimU(toU(line)));
}

namespace {
bool endsWithCredit(const U& u) {
static const U kCi = toU("词");
static const U kQu = toU("曲");
static const U kBianQu = toU("编曲");
static const U kYanChang = toU("演唱");
size_t e = u.size();
while (e > 0 && isJsSpace(u[e - 1])) --e;
auto ends = [&](const U& n) {
return e >= n.size() && eqAt(u, e - n.size(), n.data(), n.size(), false);
};
return ends(kCi) || ends(kQu) || ends(kBianQu) || ends(kYanChang);
}
bool hasYear(const U& u) { // (19|20)[0-9]{2}
for (size_t i = 0; i + 3 < u.size(); ++i)
if (((u[i] == '1' && u[i + 1] == '9') || (u[i] == '2' && u[i + 1] == '0')) &&
isDigit(u[i + 2]) && isDigit(u[i + 3]))
return true;
return false;
}
bool hasBookTitle(const U& u) { // 《[^》]*》
for (size_t i = 0; i < u.size(); ++i) {
if (u[i]!= 0x300A) continue;
for (size_t j = i + 1; j < u.size(); ++j) {
if (u[j] == 0x300B) return true;
}
}
return false;
}
} // namespace

bool isSheetInfoLine(const std::string& line) { // L4204
U u = trimU(toU(line));
if (u.empty()) return false;
// 速度标记 ^[♩♪=\s]*[=＝]\s*[0-9]{2,3}\s*$
{
size_t i = 0;
while (i < u.size() && (u[i] == 0x2669 || u[i] == 0x266A || u[i] == '=' || isJsSpace(u[i]))) ++i;
// 正则回溯：前导类可少吃一个 '=' 留给必填的 [=＝]
for (size_t start = i;; --start) {
size_t p = start;
if (p < u.size() && (u[p] == '=' || u[p] == 0xFF1D)) {
++p;
while (p < u.size() && isJsSpace(u[p])) ++p;
size_t d0 = p;
while (p < u.size() && isDigit(u[p])) ++p;
size_t nd = p - d0;
size_t q = p;
while (q < u.size() && isJsSpace(u[q])) ++q;
if (nd >= 2 && nd <= 3 && q == u.size()) return true;
}
if (start == 0) break;
// 只需回退到最后一个 '=' 处尝试即可，但全回退也无害（行长有限）
if (u[start - 1]!= '=' &&!isJsSpace(u[start - 1]) && u[start - 1]!= 0x2669 && u[start - 1]!= 0x266A) break;
}
}
// 调号 ^1\s*[=＝]\s*[A-G]
if (u.size() >= 2 && u[0] == '1') {
size_t p = 1;
while (p < u.size() && isJsSpace(u[p])) ++p;
if (p < u.size() && (u[p] == '=' || u[p] == 0xFF1D)) {
++p;
while (p < u.size() && isJsSpace(u[p])) ++p;
if (p < u.size() && u[p] >= 'A' && u[p] <= 'G') return true;
}
}
// 单独拍号 ^[0-9]/[0-9]$（去空白后）
{
U ns;
for (char32_t c: u) if (!isJsSpace(c)) ns.push_back(c);
if (ns.size() == 3 && isDigit(ns[0]) && ns[1] == '/' && isDigit(ns[2])) return true;
}
if (endsWithCredit(u) && u.size() <= 24) return true;
// 行首署名 ^(词|曲|编曲|演唱|作词|作曲|制作人?|出品)\s*[:：]
{
static const char* heads[] = {"编曲", "演唱", "作词", "作曲", "制作人", "制作", "出品", "词", "曲"};
for (const char* h: heads) {
if (!startsWith(u, h)) continue;
size_t p = 0;
forEachCp(h, [&](char32_t) { ++p; return true; });
while (p < u.size() && isJsSpace(u[p])) ++p;
if (p < u.size() && (u[p] == ':' || u[p] == 0xFF1A)) return true;
}
}
if (hasBookTitle(u) && u.size() <= 30 &&
!contains(u, "。") &&!contains(u, "！") &&!contains(u, "？"))
return true;
if (contains(u, "原曲") && contains(u, "调")) return true;
if ((contains(u, "原曲") || contains(u, "原唱") || contains(u, "专辑") || contains(u, "出自") ||
contains(u, "收录") || contains(u, "赞美之泉") || contains(u, "赞美之果")) &&
u.size() <= 36)
return true;
if (hasYear(u)) {
bool latin2 = false;
for (size_t i = 0; i + 1 < u.size(); ++i)
if (isLatin(u[i]) && isLatin(u[i + 1])) latin2 = true;
if (latin2 || endsWithCredit(u)) return true;
}
if (contains(u, "原调") && countIfU(u, isCjk) <= 3) return true;
if (gibberishTrimmed(u)) return true;
// 经文出处：含 数字:数字，剥掉引用与标点后剩余 <=3
bool hasRef = false;
for (size_t i = 0; i < u.size() &&!hasRef; ++i) {
if (!isDigit(u[i])) continue;
size_t p = i;
while (p < u.size() && isDigit(u[p])) ++p;
size_t q = p;
while (q < u.size() && isJsSpace(u[q])) ++q;
if (q < u.size() && (u[q] == ':' || u[q] == 0xFF1A)) {
++q;
while (q < u.size() && isJsSpace(u[q])) ++q;
if (q < u.size() && isDigit(u[q])) hasRef = true;
}
i = p - 1;
}
if (hasRef) {
// 删除 [^\s,，、;；:：0-9\-–~～]?\s*[0-9]+\s*[:：]\s*[0-9]+(\s*[-–~～]\s*[0-9]+)?
static const U excl = toU(",，、;；:：-–~～");
auto tryMatch = [&](size_t start, bool withHead, size_t* endOut) {
size_t p = start;
if (withHead) {
if (p >= u.size() || isJsSpace(u[p]) || isDigit(u[p]) || inSet(u[p], excl)) return false;
++p;
}
while (p < u.size() && isJsSpace(u[p])) ++p;
size_t d0 = p;
while (p < u.size() && isDigit(u[p])) ++p;
if (p == d0) return false;
while (p < u.size() && isJsSpace(u[p])) ++p;
if (p >= u.size() || (u[p]!= ':' && u[p]!= 0xFF1A)) return false;
++p;
while (p < u.size() && isJsSpace(u[p])) ++p;
d0 = p;
while (p < u.size() && isDigit(u[p])) ++p;
if (p == d0) return false;
// 可选范围段（贪心，失败则不吃）
size_t q = p;
while (q < u.size() && isJsSpace(u[q])) ++q;
if (q < u.size() && (u[q] == '-' || u[q] == 0x2013 || u[q] == '~' || u[q] == 0xFF5E)) {
++q;
while (q < u.size() && isJsSpace(u[q])) ++q;
size_t e0 = q;
while (q < u.size() && isDigit(u[q])) ++q;
if (q > e0) p = q;
}
*endOut = p;
return true;
};
U rest;
for (size_t i = 0; i < u.size();) {
size_t end = 0;
if (tryMatch(i, true, &end) || tryMatch(i, false, &end)) { i = end; continue;}
rest.push_back(u[i]);
++i;
}
static const U drop = toU("（）()，、,;；");
int remain = 0;
for (char32_t c: rest) if (!isJsSpace(c) &&!inSet(c, drop)) ++remain;
if (remain <= 3) return true;
}
return false;
}

bool isHeaderKeywordLine(const std::string& s) { // L4235
U u = toU(s);
if (contains(u, "原曲") || contains(u, "原唱") || contains(u, "专辑") || contains(u, "出自") ||
contains(u, "收录") || contains(u, "赞美之泉") || contains(u, "赞美之果") ||
hasBookTitle(u) || contains(u, "原调"))
return true;
if (endsWithCredit(u)) return true;
if (hasYear(u) && countIfU(u, isLatin) > 0) return true;
return false;
}

bool isMergedHeaderNumberLine(const std::string& s0) { // L4245
std::string s = trimJs(s0);
U u = toU(s);
size_t p = 0;
while (p < u.size() && isDigit(u[p])) ++p;
if (p < 2 || p > 3) return false;
if (p >= u.size() ||!isHan3400(u[p])) return false;
int n = 0;
for (size_t k = 0; k < p; ++k) n = n * 10 + (int)(u[k] - '0');
if (n < 40 || n > 240) return false;
for (char32_t c: u)
if (c == 0x3002 || c == 0xFF0C || c == 0xFF01 || c == 0xFF1F || c == 0xFF1B || c == 0x3001)
return false;
return true;
}

int findLyricAnchor(const std::vector<std::string>& lines) { // L4255
for (size_t i = 0; i < lines.size(); ++i) {
const std::string& s = lines[i];
if (s.empty() || cjkCount(s) < 4) continue;
if (isHeaderKeywordLine(s) || isSheetInfoLine(s) || isChordLine(s) || isNotationLine(s)) continue;
if (isMergedHeaderNumberLine(s)) continue;
return (int)i;
}
return -1;
}

// ---------- §1.7 行内残渣 stripInlineNoise（L4265-L4286）----------
std::string stripInlineNoise(const std::string& line, std::vector<GarbleHit>* garble) {
std::string s = trimJs(line);
if (cjkCount(s) < 3) return s;
static const std::set<std::string> keep = {"GOD", "LORD", "JESUS", "AMEN", "HOLY"};
std::vector<std::string> kept, removed;
for (auto& t: splitWs(s)) {
U u = toU(t);
bool allUpper = u.size() >= 3;
for (char32_t c: u) if (!(c >= 'A' && c <= 'Z')) allUpper = false;
if (allUpper &&!keep.count(t)) { removed.push_back(t); continue;}
// 数字字母混合 token（年份除外）
bool digitThenLatin = false, latinThenDigit = false;
{
size_t i = 0;
while (i < u.size() && isDigit(u[i])) ++i;
if (i >= 1 && i < u.size()) {
bool restLatin = true;
for (size_t j = i; j < u.size(); ++j) if (!isLatin(u[j])) restLatin = false;
digitThenLatin = restLatin;
}
i = 0;
while (i < u.size() && isLatin(u[i])) ++i;
if (i >= 1 && i < u.size()) {
bool restDigit = true;
for (size_t j = i; j < u.size(); ++j) if (!isDigit(u[j])) restDigit = false;
latinThenDigit = restDigit;
}
}
bool isYear = u.size() == 4 && hasYear(u);
if ((digitThenLatin || latinThenDigit) &&!isYear) { removed.push_back(t); continue;}
if (isChordToken(t)) { removed.push_back(t); continue;}
kept.push_back(t);
}
std::string out = trimJs(fixHanSpaces(joinStr(kept, " "), 0x4E00)); // 一-鿿 口径
if (!removed.empty()) noteGarble(garble, s, joinStr(removed, " "), out);
return out;
}

// ---------- §1.3 按标点断句（L4040-L4076）----------
namespace {
// 按标点切分返回码点区间 [b,e)（含标点本身），免每段 toS/trimJs/decode 往返。
std::vector<std::pair<size_t, size_t>> splitRangesAtPunct(const U& u, size_t b,
                                                          size_t e, const U& punct) {
std::vector<std::pair<size_t, size_t>> segs;
size_t cur = b;
for (size_t i = b; i < e; ++i) {
if (inSet(u[i], punct)) { segs.push_back({cur, i + 1}); cur = i + 1; }
}
if (cur < e) segs.push_back({cur, e});
return segs;
}
std::string trimmedRange(const U& u, size_t b, size_t e) {
while (b < e && isJsSpace(u[b])) ++b;
while (e > b && isJsSpace(u[e - 1])) --e;
return toS(subU(u, b, e));
}
} // namespace

std::vector<std::string> splitLongLineByPunct(const std::string& line) {
std::string t = trimJs(line);
if (t.empty() || isLabelLine(t)) return {line};
static const U strong = toU("。；！？");
static const U weakPunct = toU("，、,");
static const U drop = toU("，。；！？、");
U u = toU(line);
std::vector<std::string> out;
for (auto& seg : splitRangesAtPunct(u, 0, u.size(), strong)) {
int coreLen = 0;
for (size_t i = seg.first; i < seg.second; ++i)
if (!isJsSpace(u[i]) && !inSet(u[i], drop)) ++coreLen;
auto weak = splitRangesAtPunct(u, seg.first, seg.second, weakPunct);
if (weak.size() >= 2 && coreLen >= 28) {
for (auto& w : weak) {
std::string tw = trimmedRange(u, w.first, w.second);
if (!tw.empty()) out.push_back(std::move(tw));
}
} else {
std::string ts = trimmedRange(u, seg.first, seg.second);
if (!ts.empty()) out.push_back(std::move(ts));
}
}
return out.empty() ? std::vector<std::string>{line} : out;
}

std::vector<std::string> splitLineByStrongPunct(const std::string& line) {
std::string t = trimJs(line);
if (t.empty() || isLabelLine(t)) return {line};
static const U strong = toU("。；！？");
U u = toU(line);
std::vector<std::string> out;
for (auto& seg : splitRangesAtPunct(u, 0, u.size(), strong)) {
std::string ts = trimmedRange(u, seg.first, seg.second);
if (!ts.empty()) out.push_back(std::move(ts));
}
return out.empty() ? std::vector<std::string>{line} : out;
}

// ---------- §1.8c markerInLine（L4430-L4460）----------
bool looksLyricLine(const std::string& s) {
if (s.empty()) return false;
return!isChordLine(s) &&!isNotationLine(s) &&!isSheetInfoLine(s);
}

MarkerInLine markerInLine(const std::string& line) {
U u = toU(line);
// 1) 括号标记 [）)]{1,20})\s*[】\]）)]，只认第一个成功匹配的括号
for (size_t i = 0; i < u.size(); ++i) {
if (!(u[i] == 0x3010 || u[i] == '[' || u[i] == 0xFF08 || u[i] == '(')) continue;
size_t j = i + 1;
while (j < u.size() &&!(u[j] == ']' || u[j] == 0x3011 || u[j] == 0xFF09 || u[j] == ')')) ++j;
if (j >= u.size()) break; // 无闭括号，后面也不会有完整匹配
U inner = trimU(subU(u, i + 1, j));
if (inner.size() < 1 || inner.size() > 20) continue; // 试下一个开括号
std::string label = toS(inner);
if (!markerClass(label).empty()) {
std::string rest = toS(subU(u, 0, i)) + " " + toS(subU(u, j + 1, u.size()));
return {true, cleanMarkerText(label), trimJs(collapseSpaces(rest))};
}
break; // JS 只取第一个括号匹配，分类为空就不再试后面的括号
}
// 2) 无括号英文关键词混在行中
static const char* kws[] = {"pre-chorus", "pre chorus", "prechorus", "chorus",
"refrain", "verse", "bridge", "intro", "outro"};
int bestPos = -1;
size_t bestKwLen = 0;
std::string bestKw;
for (const char* kw: kws) {
int p = findSub(u, kw, true);
if (p < 0) continue;
if (bestPos < 0 || p < bestPos || (p == bestPos && std::string(kw).size() > bestKw.size())) {
bestPos = p;
bestKwLen = std::string(kw).size(); // kw 全 ASCII，字节数=码点数
bestKw = toS(subU(u, p, p + bestKwLen)); // 保留原文大小写/分隔符
}
}
if (bestPos >= 0 &&!markerClass(bestKw).empty()) {
size_t kwLen = bestKwLen;
U restU = subU(u, 0, bestPos);
U tail = subU(u, bestPos + kwLen, u.size());
restU.insert(restU.end(), ' ');
restU.insert(restU.end(), tail.begin(), tail.end());
for (auto& c: restU)
if (c == 0x3010 || c == '[' || c == 0xFF08 || c == '(' || c == 0xFF09 || c == ')' ||
c == ']' || c == 0x3011)
c = ' ';
std::string restKw = trimJs(collapseSpaces(toS(restU)));
if (restKw.empty() || isChordLine(restKw) || isNotationLine(restKw) || isSheetInfoLine(restKw))
return {true, bestKw, ""};
if (looksLyricLine(restKw)) return {true, bestKw, restKw};
}
// 3) 整行段落名
if (isLabelLine(line)) {
U o;
for (char32_t c: u)
if (!(c == 0x3010 || c == '[' || c == 0xFF08 || c == '(' || c == 0xFF09 || c == ')' ||
c == ']' || c == 0x3011 || c == ':' || c == 0xFF1A))
o.push_back(c);
return {true, trimJs(toS(o)), ""};
}
return {};
}

std::string detectSongLang(const std::string& text) { // L4402
auto lines = splitLinesNorm(text);
for (auto& l: lines) {
auto mk = markerInLine(l);
if (mk.found &&!mk.label.empty()) {
std::string lg = markerLang(mk.label);
if (!lg.empty()) return lg;
}
}
long han = 0, kana = 0, hangul = 0, latin = 0;
for (auto& l: lines)
forEachCp(l, [&](char32_t c) {
if (isHan3400(c)) ++han;
if (c >= 0x3040 && c <= 0x30FF) ++kana;
if ((c >= 0xAC00 && c <= 0xD7AF) || (c >= 0x1100 && c <= 0x11FF)) ++hangul;
if (isLatin(c)) ++latin;
return true;
});
if (han >= kana && han >= hangul && han >= latin) return "zh";
if (kana >= hangul && kana >= latin) return "ja";
if (hangul >= latin) return "ko";
if (latin > 0) return "en";
return "zh";
}

// ---------- §1.10 结构推断（L4287、L4471-L4566、L4856-L4926）----------
int sharedPrefixCount(const std::string& a, const std::string& b) {
static const U drop = toU("，。；：！？、,.!?;:'\"“”‘’（）()");
auto clean = [&](const std::string& s) {
U o;
for (char32_t c: toU(s)) if (!isJsSpace(c) &&!inSet(c, drop)) o.push_back(c);
return o;
};
U x = clean(a), y = clean(b);
size_t n = 0;
while (n < x.size() && n < y.size() && x[n] == y[n]) ++n;
return (int)n;
}

namespace {
int coreLenNoSpace(const std::string& s) {
int n = 0;
for (char32_t c: toU(s)) if (!isJsSpace(c)) ++n;
return n;
}
} // namespace

bool tryPairLines(const std::vector<std::string>& lines,
std::vector<std::string>* first, std::vector<std::string>* second) {
if (lines.size() < 4 || lines.size() % 2!= 0) return false;
for (auto& l: lines) if (coreLenNoSpace(l) < 6) return false;
for (size_t i = 0; i + 1 < lines.size(); i += 2) {
int a = coreLenNoSpace(lines[i]), b = coreLenNoSpace(lines[i + 1]);
if ((double)std::min(a, b) / (double)std::max(a, b) < 0.45) return false;
}
std::vector<std::string> evens, odds;
for (size_t i = 0; i < lines.size(); ++i) (i % 2 == 0? evens: odds).push_back(lines[i]);
auto halfHasRepeat = [](const std::vector<std::string>& half) {
for (size_t x = 0; x < half.size(); ++x)
for (size_t y = x + 1; y < half.size(); ++y)
if (sharedPrefixCount(half[x], half[y]) >= 6) return true;
return false;
};
if (halfHasRepeat(evens) || halfHasRepeat(odds)) return false;
auto avgLen = [](const std::vector<std::string>& arr) {
double t = 0;
for (auto& l: arr) t += coreLenNoSpace(l);
return arr.empty()? 0: t / (double)arr.size();
};
double ae = avgLen(evens), ao = avgLen(odds);
if (!ae ||!ao) return false;
if (std::min(ae, ao) / std::max(ae, ao) < 0.6) return false;
if (first) *first = evens;
if (second) *second = odds;
return true;
}

bool chorusPassOrder(const std::vector<std::string>& lines, std::vector<std::string>* reordered) {
if (lines.size() < 4 || lines.size() % 2!= 0) return false;
if (sharedPrefixCount(lines[0], lines[1]) < 4) return false;
std::vector<std::string> f, s;
if (!tryPairLines(lines, &f, &s)) return false;
std::vector<std::string> r = f;
r.insert(r.end(), s.begin(), s.end());
if (r == lines) return false;
if (reordered) *reordered = r;
return true;
}

bool splitByChorusStart(const std::vector<std::string>& lines,
std::vector<std::string>* head, std::vector<std::string>* tail) {
for (size_t i = 4; i + 1 < lines.size(); ++i) {
size_t tailLen = lines.size() - i;
if (tailLen < 4 || tailLen % 2!= 0) continue;
if (sharedPrefixCount(lines[i], lines[i + 1]) >= 4) {
if (head) *head = std::vector<std::string>(lines.begin(), lines.begin() + i);
if (tail) *tail = std::vector<std::string>(lines.begin() + i, lines.end());
return true;
}
}
return false;
}

ChorusMatch findChorus(const std::vector<std::string>& flat) { // L4856，精确重复
int n = (int)flat.size();
ChorusMatch best;
if (n < 4) return best;
int maxL = std::min(12, n / 2);
for (int L = maxL; L >= 1; --L) {
std::map<std::string, std::vector<int>> seen;
std::vector<std::string> order; // JS Object.keys 插入序（非整数键）
for (int i = 0; i + L <= n; ++i) {
std::string key = joinStr(std::vector<std::string>(flat.begin() + i, flat.begin() + i + L), "\n");
if (!seen.count(key)) order.push_back(key);
seen[key].push_back(i);
}
for (auto& k: order) {
std::vector<int> occ;
int last = -1000000000;
for (int p: seen[k])
if (p >= last) { occ.push_back(p); last = p + L;}
if ((int)occ.size() >= 2 && (L >= 2 || occ.size() >= 3)) {
if (!best.found || occ.size() > best.occ.size() ||
(occ.size() == best.occ.size() && L > best.len))
best = {true, L, occ};
}
}
}
return best;
}

bool labelStructure(const std::vector<std::string>& flat, const std::string& lang,
std::vector<LabeledSection>* out) { // L4883
ChorusMatch ch = findChorus(flat);
if (!ch.found) return false;
std::set<int> isChorusAt(ch.occ.begin(), ch.occ.end());
struct Run { bool chorus; std::vector<std::string> lines; int afterChorus;};
std::vector<Run> runs;
int chorusSeen = 0;
size_t i = 0;
while (i < flat.size()) {
if (isChorusAt.count((int)i)) {
runs.push_back({true, std::vector<std::string>(flat.begin() + i, flat.begin() + i + ch.len), chorusSeen});
i += ch.len;
++chorusSeen;
} else {
size_t j = i;
while (j < flat.size() &&!isChorusAt.count((int)j)) ++j;
runs.push_back({false, std::vector<std::string>(flat.begin() + i, flat.begin() + j), chorusSeen});
i = j;
}
}
std::vector<LabeledSection> sections;
int verseNo = 0, runCount = 0;
for (size_t idx = 0; idx < runs.size(); ++idx) {
auto& r = runs[idx];
if (r.chorus) { sections.push_back({inferLabel("chorus", 0, lang), r.lines}); continue;}
++runCount;
bool isLast = idx == runs.size() - 1;
std::string label;
if (isLast && r.afterChorus >= 1 && idx > 0 && runs[idx - 1].chorus &&
r.lines.size() <= 4 && runCount > 1)
label = inferLabel("outro", 0, lang);
else if (!isLast && r.afterChorus >= 2)
label = inferLabel("bridge", 0, lang);
else
label = inferLabel("verse", ++verseNo, lang);
sections.push_back({label, r.lines});
}
if (out) *out = sections;
return true;
}

bool analyzeUnlabeledSections(const std::vector<std::string>& flat, const std::string& lang,
std::vector<LabeledSection>* out) { // L4534
if (labelStructure(flat, lang, out)) return true;
std::vector<std::string> head, tail;
if (splitByChorusStart(flat, &head, &tail)) {
std::vector<LabeledSection> secs;
std::vector<std::string> f, s;
if (tryPairLines(head, &f, &s)) {
secs.push_back({inferLabel("verse", 1, lang), f});
secs.push_back({inferLabel("verse", 2, lang), s});
} else secs.push_back({inferLabel("verse", 0, lang), head});
std::vector<std::string> ordered;
secs.push_back({inferLabel("chorus", 0, lang),
chorusPassOrder(tail, &ordered)? ordered: tail});
if (out) *out = secs;
return true;
}
std::vector<std::string> f, s;
if (tryPairLines(flat, &f, &s)) {
if (out) *out = {{inferLabel("verse", 1, lang), f}, {inferLabel("verse", 2, lang), s}};
return true;
}
return false;
}

namespace {
std::vector<LabeledSection> processVerseSection(const LabeledSection& sec, const std::string& lang) { // L4552
std::vector<std::string> head, tail;
if (splitByChorusStart(sec.lines, &head, &tail)) {
std::vector<LabeledSection> out;
std::vector<std::string> f, s;
if (tryPairLines(head, &f, &s)) {
out.push_back({inferLabel("verse", 1, lang), f});
out.push_back({inferLabel("verse", 2, lang), s});
} else out.push_back({inferLabel("verse", 0, lang), head});
std::vector<std::string> ordered;
out.push_back({inferLabel("chorus", 0, lang),
chorusPassOrder(tail, &ordered)? ordered: tail});
return out;
}
std::vector<std::string> f, s;
if (tryPairLines(sec.lines, &f, &s))
return {{inferLabel("verse", 1, lang), f}, {inferLabel("verse", 2, lang), s}};
return {{sec.label.empty()? inferLabel("verse", 0, lang): sec.label, sec.lines}};
}
} // namespace

std::string sectionsToText(const std::vector<LabeledSection>& sections) { // L4922
std::vector<std::string> parts;
for (auto& s: sections)
parts.push_back((s.label.empty()? "": s.label + "\n") + joinStr(s.lines, "\n"));
return joinStr(parts, "\n\n");
}

// ---------- §1.4 applyPunctSetting（L3986-L4002）----------
std::string applyPunctSetting(const std::string& text, const CleanOptions& opt) {
  std::string base = stripBracketPinyinText(text, opt);
  if (!opt.optPunct) return base;  // 只做了括号拼音，原样返回
  auto lines = splitLinesNorm(base);
  for (auto& line : lines) {
    std::string t = trimJs(line);
    if (t.empty() || isLabelLine(t)) continue;  // 空行、段落名行原样保留
    line = stripPunct(t);
  }
  std::string res = joinStr(lines, "\n");
  if (opt.optSpaces) res = fixHanSpaces(res, 0x3400);
  return collapseNewlinesTrim(res);
}

// ---------- §1.1 cleanLyrics（L4077-L4155，十一步顺序）----------
std::string cleanLyrics(const std::string& text, const CleanOptions& opt,
                        std::vector<GarbleHit>* garble) {
  std::vector<GarbleHit> hits;
  // 1) 先去括号拼音
  std::string t = stripBracketPinyinText(text, opt);
  // 2) 先按标点断句
  std::vector<std::string> lines;
  for (auto& l : splitLinesNorm(t))
    for (auto& p : splitLongLineByPunct(l)) lines.push_back(std::move(p));
  std::vector<std::string> out;
  out.reserve(lines.size());
  static const U edgeSet = toU("0123456789.·・'’-_—–=|/\\():：*");
  for (auto& raw : lines) {
    // 3) 逐行空白归一
    std::string line = normalizeLineWs(raw);
    // 4) 删简谱数字行
    if (!line.empty() && opt.optNotation && isNotationLine(line)) continue;
    // 5) 删和弦行/谱头行
    bool chordLine = !line.empty() && opt.optChords && isChordLine(line);
    if (chordLine || (!line.empty() && opt.optChords && isSheetInfoLine(line))) {
      if (cjkCount(line) >= 4 && !chordLine && countCpIf(line, isLatin) > 0 &&
          isGibberishLine(line))
        noteGarble(&hits, line, line, "");
      continue;
    }
    // 6) 去行首尾数字符号（默认关）
    if (!line.empty() && opt.optEdges) {
      U u = toU(line);
      size_t b = 0, e = u.size();
      while (b < e && (isJsSpace(u[b]) || inSet(u[b], edgeSet))) ++b;
      while (e > b && (isJsSpace(u[e - 1]) || inSet(u[e - 1], edgeSet))) --e;
      line = trimJs(toS(subU(u, b, e)));
      if (line.empty()) continue;
    }
    // 7) 去除标点（不豁免段落名行）
    if (!line.empty() && opt.optPunct) {
      line = stripPunct(line);
      if (line.empty()) continue;
    }
    out.push_back(line);  // 空行也保留（分段依据）；重复行不删（§1.11）
  }
  // 8) 行内残渣清理（optChords 时）
  if (opt.optChords) {
    for (auto& l : out)
      if (!l.empty() && cjkCount(l) >= 3) l = stripInlineNoise(l, &hits);
    std::vector<std::string> kept;
    kept.reserve(out.size());
    for (auto& l : out) {
      bool drop = false;
      int cjk = l.empty() ? 0 : cjkCount(l);
      if (!l.empty() && cjk <= 2 && !isLabelLine(l) && hasLatinDigit(l)) {
        bool hasNoise = false;
        for (auto& tok : splitWs(l))
          if (isChordToken(tok) || countCpIf(tok, isDigit) > 0) hasNoise = true;
        if (hasNoise) {
          if (cjk > 0) noteGarble(&hits, l, l, "");
          drop = true;
        }
      }
      if (!drop) kept.push_back(std::move(l));
    }
    out = std::move(kept);
    // 谱头清除：锚点之前的谱头/乱码/关键词/短碎行删，段落名行保留
    int anchorIdx = -1;
    for (size_t i = 0; i < out.size(); ++i) {
      const std::string& al = out[i];
      if (al.empty() || isLabelLine(al)) continue;
      if (cjkCount(al) >= 4 && !isHeaderKeywordLine(al) && !isSheetInfoLine(al)) {
        anchorIdx = (int)i;
        break;
      }
    }
    if (anchorIdx > 0) {
      std::vector<std::string> keptOut;
      for (size_t i = 0; i < out.size(); ++i) {
        const std::string& l = out[i];
        if ((int)i < anchorIdx && !l.empty() && !isLabelLine(l) &&
            (isSheetInfoLine(l) || isGibberishLine(l) || isHeaderKeywordLine(l) ||
             (cjkCount(l) <= 2 && hasLatinDigit(l))))
          continue;
        keptOut.push_back(l);
      }
      out = std::move(keptOut);
    }
  }
  std::string res = joinStr(out, "\n");
  // 9) 去汉字间空格
  if (opt.optSpaces) res = fixHanSpaces(res, 0x3400);
  // 10) 空行折叠 + 首尾空行去掉
  res = collapseNewlinesTrim(res);
  // 11) 乱码清单
  if (garble) *garble = hits;
  return res;
}

// ---------- §1.12 字幕解析（L4766-L4963）----------
namespace {
bool isLineTerm(char32_t c) { return c == '\n' || c == '\r' || c == 0x2028 || c == 0x2029; }

// LRC 时间标签 \[[0-9]{1,2}:[0-9]{2}([.:][0-9]{1,3})?\] 在 p 处匹配（JS 回溯口径：
// 分钟先试 2 位再 1 位；小数段贪心 3/2/1 位，失败再试无小数段）。
// 成功填 endOut（] 之后下标）与 secOut（秒），返回 true。
bool matchLrcTagAt(const U& u, size_t p, size_t* endOut, double* secOut) {
  if (p >= u.size() || u[p] != '[') return false;
  for (int mmLen = 2; mmLen >= 1; --mmLen) {
    size_t q = p + 1;
    int mm = 0;
    bool ok = true;
    for (int k = 0; k < mmLen; ++k) {
      if (q >= u.size() || !isDigit(u[q])) { ok = false; break; }
      mm = mm * 10 + (int)(u[q++] - '0');
    }
    if (!ok || q >= u.size() || u[q] != ':') continue;
    ++q;
    int ss = 0;
    for (int k = 0; k < 2; ++k) {
      if (q >= u.size() || !isDigit(u[q])) { ok = false; break; }
      ss = ss * 10 + (int)(u[q++] - '0');
    }
    if (!ok) continue;
    // 带小数段优先（正则可选组贪心）
    if (q < u.size() && (u[q] == '.' || u[q] == ':')) {
      for (int fLen = 3; fLen >= 1; --fLen) {
        size_t r = q + 1;
        int frac = 0;
        bool fok = true;
        for (int k = 0; k < fLen; ++k) {
          if (r >= u.size() || !isDigit(u[r])) { fok = false; break; }
          frac = frac * 10 + (int)(u[r++] - '0');
        }
        if (fok && r < u.size() && u[r] == ']') {
          double div = fLen == 1 ? 10.0 : (fLen == 2 ? 100.0 : 1000.0);
          if (endOut) *endOut = r + 1;
          if (secOut) *secOut = mm * 60 + ss + frac / div;
          return true;
        }
      }
    }
    if (q < u.size() && u[q] == ']') {
      if (endOut) *endOut = q + 1;
      if (secOut) *secOut = mm * 60 + ss;
      return true;
    }
  }
  return false;
}

// /^Dialogue:/m（大小写敏感，同 L4766/L4790 的 ASS 判定）
bool hasDialogueLineStart(const U& u) {
  for (size_t i = 0; i < u.size(); ++i) {
    if (i > 0 && !isLineTerm(u[i - 1])) continue;
    if (startsWithAt(u, i, "Dialogue:")) return true;
  }
  return false;
}

// 按单个 ASCII 分隔符切分，保留空段（JS String.split(",") 口径）
std::vector<std::string> splitKeepEmpty(const std::string& s, char sep) {
  std::vector<std::string> out;
  size_t b = 0;
  for (;;) {
    size_t p = s.find(sep, b);
    if (p == std::string::npos) { out.push_back(s.substr(b)); break; }
    out.push_back(s.substr(b, p - b));
    b = p + 1;
  }
  return out;
}
}  // namespace

bool looksLikeSubtitles(const std::string& text) {  // L4766
  if (text.empty()) return false;
  if (text.find("-->") != std::string::npos) return true;
  U u = toU(text);
  // /^\s*WEBVTT/im 与 /^\s*\[[0-9]{1,2}:[0-9]{2}([.:][0-9]{1,3})?\]/m：
  // 行首后 \s* 可跨行，故逐行首位置跳过全部 JS 空白再试。
  // 空白段内的多个行首跳到同一非空白位置：缓存上次落点避免 O(n^2)
  // （10 万换行曾挂死 >30s，perf-stability fuzz 实测）。
  size_t scannedTo = 0;   // 已确认 [.., scannedTo) 全为空白或已检查落点
  size_t checkedAt = u.size() + 1;
  for (size_t i = 0; i < u.size(); ++i) {
    if (i > 0 && !isLineTerm(u[i - 1])) continue;
    size_t j = i < scannedTo ? scannedTo : i;
    while (j < u.size() && isJsSpace(u[j])) ++j;
    scannedTo = j;
    if (j >= u.size()) break;
    if (j == checkedAt) continue;
    checkedAt = j;
    if (startsWithAt(u, j, "WEBVTT", true)) return true;
    size_t end = 0;
    if (matchLrcTagAt(u, j, &end, nullptr)) return true;
  }
  if (hasDialogueLineStart(u) && contains(u, "[Events]", true)) return true;
  return false;
}

std::optional<double> parseTimecode(const std::string& s) {  // L4774
  U u = toU(s);
  // 先全串找 h:mm:ss[.,]fff，无匹配再找 m:ss[.,]fff（JS 两次 exec 的顺序）。
  for (int pass = 0; pass < 2; ++pass) {
    bool hours = pass == 0;
    for (size_t start = 0; start < u.size(); ++start) {
      if (!isDigit(u[start])) continue;
      for (int aLen = 2; aLen >= 1; --aLen) {
        size_t q = start;
        int a = 0;
        bool ok = true;
        for (int k = 0; k < aLen; ++k) {
          if (q >= u.size() || !isDigit(u[q])) { ok = false; break; }
          a = a * 10 + (int)(u[q++] - '0');
        }
        if (!ok || q >= u.size() || u[q] != ':') continue;
        ++q;
        auto twoDigits = [&](int* v) {
          if (q + 1 >= u.size() || !isDigit(u[q]) || !isDigit(u[q + 1])) return false;
          *v = (int)(u[q] - '0') * 10 + (int)(u[q + 1] - '0');
          q += 2;
          return true;
        };
        int b = 0, c = 0;
        if (!twoDigits(&b)) continue;
        if (hours) {
          if (q >= u.size() || u[q] != ':') continue;
          ++q;
          if (!twoDigits(&c)) continue;
        }
        if (q >= u.size() || (u[q] != '.' && u[q] != ',')) continue;
        ++q;
        int frac = 0, fLen = 0;
        while (q < u.size() && isDigit(u[q]) && fLen < 3) {
          frac = frac * 10 + (int)(u[q++] - '0');
          ++fLen;
        }
        if (fLen == 0) continue;
        double div = fLen == 1 ? 10.0 : (fLen == 2 ? 100.0 : 1000.0);
        return hours ? a * 3600 + b * 60 + c + frac / div
                     : a * 60 + b + frac / div;
      }
    }
  }
  return std::nullopt;
}

std::string cleanCueText(const std::string& t) {  // L4781
  // 顺序同 JS：删 {...}、删 <...>、\N/\n 转换行、&nbsp; 转空格、trim。
  auto stripDelimited = [](const U& u, char32_t open, char32_t close) {
    U o;
    for (size_t i = 0; i < u.size();) {
      if (u[i] == open) {
        size_t j = i + 1;
        while (j < u.size() && u[j] != close) ++j;
        if (j < u.size()) { i = j + 1; continue; }  // [^close]* 到首个 close
      }
      o.push_back(u[i++]);
    }
    return o;
  };
  U u = stripDelimited(toU(t), '{', '}');
  u = stripDelimited(u, '<', '>');
  U o;
  for (size_t i = 0; i < u.size();) {
    if (u[i] == '\\' && i + 1 < u.size() && (u[i + 1] == 'N' || u[i + 1] == 'n')) {
      o.push_back('\n');
      i += 2;
    } else {
      o.push_back(u[i++]);
    }
  }
  U nbsp = toU("&nbsp;");
  U o2;
  for (size_t i = 0; i < o.size();) {
    if (i + nbsp.size() <= o.size() &&
        std::equal(nbsp.begin(), nbsp.end(), o.begin() + i)) {
      o2.push_back(' ');
      i += nbsp.size();
    } else {
      o2.push_back(o[i++]);
    }
  }
  return trimJs(toS(o2));
}

ParsedSubtitles parseSubtitles(const std::string& text) {  // L4790-L4853
  std::string src = text;
  if (src.size() >= 3 && (unsigned char)src[0] == 0xEF &&
      (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF)
    src = src.substr(3);  // /^\ufeff/
  ParsedSubtitles res;
  auto pushCue = [&](std::optional<double> start, std::optional<double> end,
                     const std::string& rawText) {
    for (auto& l : splitLinesNorm(cleanCueText(rawText))) {
      std::string t = trimJs(l);
      if (!t.empty()) res.cues.push_back({start, end, t});  // 多行 cue 拆多条
    }
  };
  U srcU = toU(src);
  if (hasDialogueLineStart(srcU) && contains(srcU, "[Events]", true)) {
    // ASS / SSA：首个 Format: 行定位列（哪怕它在 [V4+ Styles]，同 JS if(!fmt)）；
    // 只取 Dialogue: 行，不排序。
    std::vector<std::string> fmt;
    bool hasFmt = false;
    for (auto& ln : splitLinesNorm(src)) {
      U u = toU(ln);
      if (startsWith(u, "Format:", true)) {
        if (!hasFmt) {
          hasFmt = true;
          std::string rest = ln.substr(7);
          size_t b = 0;
          U ru = toU(rest);
          while (b < ru.size() && isJsSpace(ru[b])) ++b;  // /^Format:\s*/i
          for (auto& x : splitKeepEmpty(toS(subU(ru, b, ru.size())), ','))
            fmt.push_back(toS(lowerU(toU(trimJs(x)))));
        }
        continue;
      }
      if (!startsWith(u, "Dialogue:", true)) continue;
      std::string rest = ln.substr(9);
      size_t b = 0;
      U ru = toU(rest);
      while (b < ru.size() && isJsSpace(ru[b])) ++b;  // /^Dialogue:\s*/i
      auto parts = splitKeepEmpty(toS(subU(ru, b, ru.size())), ',');
      auto indexOf = [&](const char* name) {
        for (size_t i = 0; i < fmt.size(); ++i)
          if (fmt[i] == name) return (int)i;
        return -1;
      };
      int si = hasFmt ? indexOf("start") : 1;
      int ei = hasFmt ? indexOf("end") : 2;
      int ti = hasFmt ? indexOf("text") : 9;
      if (si < 0) si = 1;
      if (ei < 0) ei = 2;
      if (ti < 0) ti = (int)parts.size() - 1;
      auto partAt = [&](int idx) {
        return (idx >= 0 && idx < (int)parts.size()) ? parts[idx] : std::string();
      };
      std::string cueText;
      if (ti < (int)parts.size())
        cueText = joinStr(std::vector<std::string>(parts.begin() + ti, parts.end()), ",");
      pushCue(parseTimecode(partAt(si)), parseTimecode(partAt(ei)), cueText);
    }
  } else if (src.find("-->") == std::string::npos &&
             [&] {
               for (size_t i = 0; i < srcU.size(); ++i) {
                 size_t end = 0;
                 if (srcU[i] == '[' && matchLrcTagAt(srcU, i, &end, nullptr))
                   return true;
               }
               return false;
             }()) {
    // LRC：[ti:] 歌名（首个非空）、[offset:] 毫秒偏移（只影响其后 cue，同 JS
    // 逐行顺序）、多时间标签每标签一 cue、按 start 排序、end=下一 start/末条+4。
    double offset = 0;
    for (auto& ln : splitLinesNorm(src)) {
      U u = toU(ln);
      // /\[ti:\s*([^\]]*)\]/i
      for (size_t i = 0; i < u.size(); ++i) {
        if (!startsWithAt(u, i, "[ti:", true)) continue;
        size_t q = i + 4;
        while (q < u.size() && isJsSpace(u[q])) ++q;
        size_t r = q;
        while (r < u.size() && u[r] != ']') ++r;
        if (r >= u.size()) continue;
        if (res.title.empty()) res.title = trimJs(toS(subU(u, q, r)));
        break;  // JS exec 只取首个匹配
      }
      // /\[offset:\s*(-?[0-9]+)\]/i
      for (size_t i = 0; i < u.size(); ++i) {
        if (!startsWithAt(u, i, "[offset:", true)) continue;
        size_t q = i + 8;
        while (q < u.size() && isJsSpace(u[q])) ++q;
        bool neg = q < u.size() && u[q] == '-';
        if (neg) ++q;
        size_t d0 = q;
        double v = 0;
        while (q < u.size() && isDigit(u[q])) v = v * 10 + (double)(u[q++] - '0');
        if (q == d0 || q >= u.size() || u[q] != ']') continue;
        offset = (neg ? -v : v) / 1000.0;
        break;
      }
      std::vector<double> tags;
      U rest;
      for (size_t i = 0; i < u.size();) {
        size_t end = 0;
        double sec = 0;
        if (u[i] == '[' && matchLrcTagAt(u, i, &end, &sec)) {
          tags.push_back(sec);
          i = end;
        } else {
          rest.push_back(u[i++]);
        }
      }
      std::string txt = cleanCueText(toS(rest));
      if (tags.empty() || txt.empty()) continue;
      for (double t : tags) pushCue(t + offset, std::nullopt, txt);
    }
    std::stable_sort(res.cues.begin(), res.cues.end(),
                     [](const SubtitleCue& a, const SubtitleCue& b) {
                       return a.start.value_or(0) < b.start.value_or(0);
                     });
    for (size_t i = 0; i < res.cues.size(); ++i)
      res.cues[i].end = (i + 1 < res.cues.size())
                            ? res.cues[i + 1].start
                            : (res.cues[i].start
                                   ? std::optional<double>(*res.cues[i].start + 4)
                                   : std::nullopt);
  } else {
    // SRT / VTT：空行分块（/\n\s*\n/），含 --> 的行是时间轴、其后是歌词，
    // 序号/WEBVTT 头等时间轴之前的行忽略；按 start 排序。
    std::vector<std::vector<std::string>> blocks;
    std::vector<std::string> cur;
    for (auto& ln : splitLinesNorm(src)) {
      if (trimJs(ln).empty()) {
        if (!cur.empty()) { blocks.push_back(cur); cur.clear(); }
      } else {
        cur.push_back(ln);
      }
    }
    if (!cur.empty()) blocks.push_back(cur);
    for (auto& blk : blocks) {
      int tIdx = -1;
      for (size_t i = 0; i < blk.size(); ++i)
        if (blk[i].find("-->") != std::string::npos) { tIdx = (int)i; break; }
      if (tIdx < 0) continue;
      std::vector<std::string> times;
      size_t b = 0;
      for (;;) {
        size_t p = blk[tIdx].find("-->", b);
        if (p == std::string::npos) { times.push_back(blk[tIdx].substr(b)); break; }
        times.push_back(blk[tIdx].substr(b, p - b));
        b = p + 3;
      }
      pushCue(parseTimecode(times[0]),
              parseTimecode(times.size() > 1 ? times[1] : ""),
              joinStr(std::vector<std::string>(blk.begin() + tIdx + 1, blk.end()), "\n"));
    }
    std::stable_sort(res.cues.begin(), res.cues.end(),
                     [](const SubtitleCue& a, const SubtitleCue& b) {
                       return a.start.value_or(0) < b.start.value_or(0);
                     });
  }
  return res;
}

OrganizeCuesResult organizeCues(const std::vector<SubtitleCue>& cues) {  // L4928
  std::vector<std::string> flat;
  for (auto& c : cues) flat.push_back(c.text);
  std::string lang = detectSongLang(joinStr(flat, "\n"));  // setSongLang
  OrganizeCuesResult org;
  org.lineCount = (int)flat.size();
  std::vector<LabeledSection> labeled;
  if (labelStructure(flat, lang, &labeled)) {
    org.sections = labeled;
    for (auto& s : labeled)
      if (markerClass(s.label) == "chorus") ++org.chorusCount;
    return org;
  }
  std::vector<std::string> cur;
  for (size_t i = 0; i < cues.size(); ++i) {
    if (i > 0 && !cur.empty()) {
      const auto& prev = cues[i - 1];
      double gap = (cues[i].start && prev.end) ? *cues[i].start - *prev.end : 0;
      double held = (prev.start && prev.end) ? *prev.end - *prev.start : 0;
      if (gap >= 2.2 || held >= 9) {
        org.sections.push_back({"", cur});
        cur.clear();
      }
    }
    cur.push_back(cues[i].text);
  }
  if (!cur.empty()) org.sections.push_back({"", cur});
  if (org.sections.size() >= 2) {
    for (size_t i = 0; i < org.sections.size(); ++i)
      org.sections[i].label = inferLabel("verse", (int)i + 1, lang);
    org.verseNumbered = true;
  }
  return org;
}

std::string organizeSummary(const OrganizeCuesResult& org) {  // L4956
  if (org.chorusCount)
    return "共 " + std::to_string(org.sections.size()) + " 段，识别出副歌 ×" +
           std::to_string(org.chorusCount) + "，已标出主歌 / 副歌";
  if (org.verseNumbered && org.sections.size() >= 2)
    return "共 " + std::to_string(org.sections.size()) +
           " 段，没找到重复的副歌段落，已依次标为" + org.sections.front().label +
           "至" + org.sections.back().label;
  return "共 " + std::to_string(org.sections.size()) + " 段、" +
         std::to_string(org.lineCount) + " 行（没找到重复的副歌段落）";
}

// ---------- §1.12 organizeLyrics（L4984-L5051）：先判字幕，余走纯文本路径 ----------
OrganizeResult organizeLyrics(const std::string& text, const CleanOptions& opt) {
  std::string lang = detectSongLang(text);  // setSongLang(text)
  if (looksLikeSubtitles(text)) {
    ParsedSubtitles parsed = parseSubtitles(text);
    if (!parsed.cues.empty()) {
      OrganizeCuesResult org = organizeCues(parsed.cues);
      OrganizeResult r;
      r.changed = true;  // JS 返回无 changed/title 字段；title 恒空同 JS
      r.text = applyPunctSetting(sectionsToText(org.sections), opt);
      r.msg = "已整理：去掉时间轴和序号，" + organizeSummary(org);
      return r;
    }
  }
  std::vector<LabeledSection> sectionsIn;
  LabeledSection cur;
  bool curHas = false;
  auto pushSec = [&]() {
    if (!cur.lines.empty() || !cur.label.empty()) sectionsIn.push_back(cur);
    cur = LabeledSection{};
    curHas = false;
  };
  for (auto& raw : splitLinesNorm(text)) {
    std::string line = trimJs(raw);
    if (line.empty()) { pushSec(); continue; }
    if (line.find("-->") != std::string::npos) continue;
    // 行首 LRC 时间标签（可多个）：^(\[[0-9]{1,2}:[0-9]{2}([.:][0-9]{1,3})?\]\s*)+
    for (;;) {
      if (line.empty() || line[0] != '[') break;
      U u = toU(line);
      size_t p = 0;
      auto digits = [&](size_t min, size_t max) {
        size_t n = 0;
        while (p < u.size() && isDigit(u[p]) && n < max) { ++p; ++n; }
        return n >= min;
      };
      bool ok = p < u.size() && u[p] == '[';
      if (ok) { ++p; ok = digits(1, 2); }
      if (ok) ok = p < u.size() && u[p] == ':';
      if (ok) { ++p; ok = digits(2, 2); }
      if (ok && p < u.size() && (u[p] == '.' || u[p] == ':')) { ++p; ok = digits(1, 3); }
      if (ok) ok = p < u.size() && u[p] == ']';
      if (!ok) break;
      ++p;
      while (p < u.size() && isJsSpace(u[p])) ++p;
      line = trimJs(toS(subU(u, p, u.size())));
      if (line.empty()) break;
    }
    if (line.empty()) continue;
    if (isLabelLine(line)) {
      pushSec();
      U u = toU(line);
      size_t b = 0, e = u.size();
      if (b < e && (u[b] == 0xFF08 || u[b] == '(' || u[b] == '[' || u[b] == 0x3010)) {
        ++b;
        while (b < e && isJsSpace(u[b])) ++b;
      }
      // /\s*[）)\]】]\s*[:：]?$/：从尾部剥
      size_t ee = e;
      if (ee > b && (u[ee - 1] == ':' || u[ee - 1] == 0xFF1A)) --ee;
      size_t e2 = ee;
      while (e2 > b && isJsSpace(u[e2 - 1])) --e2;
      if (e2 > b && (u[e2 - 1] == 0xFF09 || u[e2 - 1] == ')' || u[e2 - 1] == ']' || u[e2 - 1] == 0x3011)) {
        ee = e2 - 1;
        while (ee > b && isJsSpace(u[ee - 1])) --ee;
      }
      cur.label = toS(subU(u, b, ee));
      curHas = true;
      continue;
    }
    for (auto& p : splitLongLineByPunct(line))
      if (!trimJs(p).empty()) { cur.lines.push_back(trimJs(p)); curHas = true; }
  }
  (void)curHas;
  pushSec();
  bool hasLabels = false;
  for (auto& s : sectionsIn) if (!s.label.empty()) hasLabels = true;
  OrganizeResult r;
  r.changed = true;
  if (hasLabels) {
    r.text = applyPunctSetting(sectionsToText(sectionsIn), opt);
    r.msg = "已整理：合并了多余空行，共 " + std::to_string(sectionsIn.size()) +
            " 段（原有段落名已保留）";
    return r;
  }
  std::vector<std::string> flat;
  for (auto& s : sectionsIn) flat.insert(flat.end(), s.lines.begin(), s.lines.end());
  std::vector<LabeledSection> labeled;
  if (labelStructure(flat, lang, &labeled)) {
    int cc = 0;
    for (auto& s : labeled) if (markerClass(s.label) == "chorus") ++cc;
    r.text = applyPunctSetting(sectionsToText(labeled), opt);
    r.msg = "已整理：共 " + std::to_string(labeled.size()) + " 段，识别出副歌 ×" +
            std::to_string(cc) + "，已标出主歌 / 副歌";
    return r;
  }
  std::vector<LabeledSection> verseSecs;
  for (auto& s : sectionsIn) if (!s.lines.empty()) verseSecs.push_back(s);
  if (verseSecs.size() >= 2) {
    for (size_t i = 0; i < verseSecs.size(); ++i)
      verseSecs[i].label = inferLabel("verse", (int)i + 1, lang);
    r.text = applyPunctSetting(sectionsToText(verseSecs), opt);
    r.msg = "已整理：共 " + std::to_string(verseSecs.size()) +
            " 段，没找到重复的副歌段落，已按空行分段依次标为" + verseSecs.front().label +
            "至" + verseSecs.back().label;
    return r;
  }
  if (verseSecs.size() == 1) {
    verseSecs[0].label = inferLabel("verse", 1, lang);
    r.text = applyPunctSetting(sectionsToText(verseSecs), opt);
    r.msg = "已整理：共 1 段，没找到重复的副歌段落，已标为" + verseSecs[0].label;
    return r;
  }
  r.text = applyPunctSetting(sectionsToText(sectionsIn), opt);
  r.msg = "已整理：合并了多余空行，共 " + std::to_string(sectionsIn.size()) +
          " 段（没找到重复的副歌段落）";
  return r;
}

// ---------- §1.9 organizeSheetLyrics（L4569-L4763）----------
OrganizeResult organizeSheetLyrics(const std::string& text, const CleanOptions& opt) {
  std::string lang = detectSongLang(text);
  std::vector<GarbleHit> hits;
  std::string title;
  int removed = 0, markerCount = 0, seenContent = 0;
  bool fallbackUsed = false, verseNumbered = false;
  struct Item {
    std::string kind;  // break / marker / line
    std::string label;
    std::string text;
    bool prefixHead = false;
  };
  std::vector<Item> items;
  for (auto& raw : splitLinesNorm(text)) {
    std::string line = normalizeLineWs(raw);
    if (line.empty()) { items.push_back({"break", "", "", false}); continue; }
    ++seenContent;
    // 谱头歌名（前 6 个非空行）：歌名（X调）/ 歌名 [A-G]?原调
    if (title.empty() && seenContent <= 6) {
      U u = toU(line);
      std::string found;
      // ^(.{2,24}?)\s*[（(][^）)]{0,14}调[）)]\s*$
      for (size_t tl = 2; tl <= 24 && tl <= u.size() && found.empty(); ++tl) {
        size_t p = tl;
        while (p < u.size() && isJsSpace(u[p])) ++p;
        if (p >= u.size() || (u[p] != 0xFF08 && u[p] != '(')) continue;
        size_t q = p + 1;
        while (q < u.size() && u[q] != 0xFF09 && u[q] != ')') ++q;
        if (q >= u.size()) continue;
        // inner = [^）)]{0,14}调
        if (q > p + 1 && u[q - 1] == toU("调")[0] && (q - 1) - (p + 1) <= 14) {
          size_t e = q + 1;
          while (e < u.size() && isJsSpace(u[e])) ++e;
          if (e == u.size()) found = toS(subU(u, 0, tl));
        }
      }
      // ^(.{2,24}?)\s+[A-G]?\s*原调\s*$
      for (size_t tl = 2; tl <= 24 && tl <= u.size() && found.empty(); ++tl) {
        size_t p = tl;
        if (p >= u.size() || !isJsSpace(u[p])) continue;
        while (p < u.size() && isJsSpace(u[p])) ++p;
        if (p < u.size() && u[p] >= 'A' && u[p] <= 'G') ++p;
        while (p < u.size() && isJsSpace(u[p])) ++p;
        if (startsWithAt(u, p, "原调")) {
          size_t e = p + 2;
          while (e < u.size() && isJsSpace(u[e])) ++e;
          if (e == u.size()) found = toS(subU(u, 0, tl));
        }
      }
      if (!found.empty()) {
        title = trimJs(found);
        U tu = toU(title);
        if (countIfU(tu, isCjk) > 0) {  // 去掉首个汉字前的前缀
          size_t b = 0;
          while (b < tu.size() && !isCjk(tu[b])) ++b;
          title = toS(subU(tu, b, tu.size()));
        }
        ++removed;
        continue;
      }
    }
    auto mk = markerInLine(line);
    if (mk.found) {
      items.push_back({"marker", mk.label, "", false});
      ++markerCount;
      if (!mk.rest.empty() && looksLyricLine(mk.rest))
        items.push_back({"line", "", stripInlineNoise(mk.rest, &hits), false});
      continue;
    }
    if (isSheetInfoLine(line) || isChordLine(line) || isNotationLine(line)) {
      ++removed;
      if (cjkCount(line) >= 4 && !isChordLine(line) && countCpIf(line, isLatin) > 0 &&
          isGibberishLine(line))
        noteGarble(&hits, line, line, "");
      continue;
    }
    // 短碎行（汉字<=2 且含字母数字）：此处不要求含和弦/数字 token，比 cleanLyrics 更严
    if (cjkCount(line) <= 2 && hasLatinDigit(line)) {
      ++removed;
      if (cjkCount(line) > 0) noteGarble(&hits, line, line, "");
      continue;
    }
    items.push_back({"line", "", stripInlineNoise(line, &hits), false});
  }
  // 并短碎行（L4625-L4661）：核心长<=4 且不以 。！？ 结尾为碎行，只在同段内并
  std::vector<Item> merged;
  auto lastLineIdx = [&]() -> int {
    for (int j = (int)merged.size() - 1; j >= 0; --j) {
      if (merged[j].kind == "line") return j;
      return -1;  // marker/break 拦住
    }
    return -1;
  };
  for (auto& it0 : items) {
    Item it = it0;
    if (it.kind != "line" || it.text.empty()) { merged.push_back(it); continue; }
    int prev = lastLineIdx();
    if (prev >= 0 && merged[prev].prefixHead) {
      if (coreLenNoSpace(it.text) > 4) {
        it.text = merged[prev].text + it.text;
        merged.erase(merged.begin() + prev);
        prev = lastLineIdx();
      } else {
        merged[prev].text += it.text;
        continue;
      }
    }
    U tu = trimU(toU(it.text));
    bool isFrag = coreLenNoSpace(it.text) <= 4 &&
                  !(tu.size() && (tu.back() == 0x3002 || tu.back() == 0xFF01 || tu.back() == 0xFF1F));
    if (isFrag && prev >= 0 && !merged[prev].prefixHead) {
      U pu = trimU(toU(merged[prev].text));
      static const U endPunct = toU("，。；！？、");
      if (!pu.empty() && inSet(pu.back(), endPunct)) {
        merged.push_back({"line", "", it.text, true});  // 暂存为下一行前缀
        continue;
      }
      merged[prev].text += it.text;  // 并回上一行尾
      continue;
    }
    merged.push_back(it);
  }
  items = merged;
  // 谱头整段清除（L4662-L4683）
  std::vector<std::string> lineTexts;
  for (auto& it : items) if (it.kind == "line") lineTexts.push_back(it.text);
  int anchor = findLyricAnchor(lineTexts);
  if (anchor > 0) {
    int anchorPos = -1, li = -1;
    for (size_t k = 0; k < items.size(); ++k) {
      if (items[k].kind == "line") { ++li; if (li == anchor) { anchorPos = (int)k; break; } }
    }
    if (anchorPos >= 0) {
      removed += anchor;
      for (int hi = 0; hi < anchorPos; ++hi) {
        auto& hit = items[hi];
        if (hit.kind == "line" && !hit.text.empty() && cjkCount(hit.text) >= 4 &&
            countCpIf(hit.text, isLatin) > 0 && !isChordLine(hit.text))
          noteGarble(&hits, hit.text, hit.text, "");
      }
      std::vector<Item> headItems;
      if (anchorPos >= 1 && items[anchorPos - 1].kind == "marker")
        headItems.push_back(items[anchorPos - 1]);
      else if (anchorPos >= 2 && items[anchorPos - 1].kind == "break" &&
               items[anchorPos - 2].kind == "marker")
        headItems.push_back(items[anchorPos - 2]);
      headItems.insert(headItems.end(), items.begin() + anchorPos, items.end());
      items = headItems;
    }
  }
  // 组段（L4684-L4706）
  std::vector<LabeledSection> sections;
  LabeledSection curSec;
  bool haveCur = false;
  auto pushSec = [&]() {
    if (haveCur && (!curSec.lines.empty() || !curSec.label.empty())) sections.push_back(curSec);
    curSec = LabeledSection{};
    haveCur = false;
  };
  for (auto& it : items) {
    if (it.kind == "break") { pushSec(); continue; }
    if (it.kind == "marker") { pushSec(); curSec.label = it.label; haveCur = true; continue; }
    if (!haveCur) { curSec = LabeledSection{}; haveCur = true; }
    curSec.lines.push_back(it.text);
  }
  pushSec();
  std::vector<LabeledSection> nonEmpty;
  for (auto& s : sections) if (!s.lines.empty()) nonEmpty.push_back(s);
  sections = nonEmpty;
  std::vector<LabeledSection> mergedSecs;
  for (auto& s : sections) {
    if (s.label.empty() && !mergedSecs.empty() && !mergedSecs.back().label.empty()) {
      mergedSecs.back().lines.insert(mergedSecs.back().lines.end(), s.lines.begin(), s.lines.end());
      continue;
    }
    mergedSecs.push_back(s);
  }
  sections = mergedSecs;
  if (markerCount) {
    bool hasChorusSec = false;
    for (auto& s : sections) if (markerClass(s.label) == "chorus") hasChorusSec = true;
    std::vector<LabeledSection> outSecs;
    for (auto& s : sections) {
      if (markerClass(s.label) == "chorus") {
        std::vector<std::string> ord;
        outSecs.push_back({inferLabel("chorus", 0, lang),
                           chorusPassOrder(s.lines, &ord) ? ord : s.lines});
        continue;
      }
      if (isBareVerseLabel(s.label) || (s.label.empty() && hasChorusSec)) {
        for (auto& ns : processVerseSection(s, lang)) outSecs.push_back(ns);
        continue;
      }
      outSecs.push_back(s);
    }
    sections = outSecs;
    std::vector<size_t> verses;
    for (size_t i = 0; i < sections.size(); ++i)
      if (isBareVerseLabel(sections[i].label)) verses.push_back(i);
    if (verses.size() >= 2)
      for (size_t i = 0; i < verses.size(); ++i)
        sections[verses[i]].label = inferLabel("verse", (int)i + 1, lang);
  } else {
    std::vector<std::string> flat;
    for (auto& s : sections) flat.insert(flat.end(), s.lines.begin(), s.lines.end());
    std::vector<LabeledSection> labeled;
    if (labelStructure(flat, lang, &labeled)) {
      sections = labeled;
      fallbackUsed = true;
    } else if (sections.size() >= 2) {
      for (size_t i = 0; i < sections.size(); ++i)
        sections[i].label = inferLabel("verse", (int)i + 1, lang);
      fallbackUsed = true;
      verseNumbered = true;
    } else {
      std::vector<LabeledSection> analyzed;
      if (analyzeUnlabeledSections(flat, lang, &analyzed)) {
        sections = analyzed;
        fallbackUsed = true;
      }
    }
  }
  // 段内强标点断句收尾
  for (auto& s : sections) {
    std::vector<std::string> ls;
    for (auto& l : s.lines)
      for (auto& p : splitLineByStrongPunct(l)) ls.push_back(p);
    s.lines = ls;
  }
  bool changed = removed > 0 || markerCount > 0 || !title.empty() || fallbackUsed;
  OrganizeResult r;
  if (!changed) {
    r.text = text;
    r.changed = false;
    return r;  // title/msg/garble 皆空（按钮层再单独 applyPunctSetting）
  }
  r.changed = true;
  r.title = title;
  r.garble = hits;
  r.msg = "谱面整理完成：去掉 " + std::to_string(removed) + " 行和弦 / 谱头信息";
  if (markerCount)
    r.msg += "，分成 " + std::to_string(sections.size()) +
             " 段（有上下两行实据时才拆主歌一 / 二，拿不准的保持原顺序）";
  else if (verseNumbered)
    r.msg += "，没找到重复的副歌段落，已按空行分段依次标为" + sections.front().label +
             "至" + sections.back().label;
  else if (fallbackUsed)
    r.msg += "，谱上没标段落，已拆出主歌一 / 主歌二与副歌";
  if (!title.empty()) r.msg += "，歌名已填「" + title + "」";
  if (!hits.empty())
    r.msg += "；另有 " + std::to_string(hits.size()) +
             " 行删过拉丁乱码，已列在歌词框下方，请对照原谱核对";
  r.text = applyPunctSetting(sectionsToText(sections), opt);
  return r;
}

// ---------- 旧接口（原样保留，app 在用；行为不变）----------
bool isChordOnlyLine(const std::string& line) {
  auto cps = decodeUtf8(trim(line));
  if (cps.empty()) return false;
  bool hasChordLetter = false;
  for (char32_t c : cps) {
    if (isHan(c)) return false;
    if (c >= 'A' && c <= 'G') { hasChordLetter = true; continue; }
    if (c=='#'||c=='b'||c=='m'||c=='/'||c==' '||c=='('||c==')'||c=='+'||c=='-'||(c>='0'&&c<='9')) continue;
    // common chord suffix letters
    if (c=='a'||c=='d'||c=='i'||c=='j'||c=='M'||c=='s'||c=='u') continue;
    return false;
  }
  return hasChordLetter;
}
std::string cleanText(const std::string& text) {
  std::string s = text;
  if (s.size() >= 3 && (unsigned char)s[0]==0xEF && (unsigned char)s[1]==0xBB && (unsigned char)s[2]==0xBF) s = s.substr(3);
  std::string out; size_t pos = 0;
  while (pos <= s.size()) {
    size_t nl = s.find('\n', pos);
    std::string raw = s.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
    pos = (nl == std::string::npos) ? s.size() + 1 : nl + 1;
    std::string line = trim(raw);
    // collapse inner runs of spaces/tabs
    std::string collapsed; bool prevSpace = false;
    for (char32_t c : decodeUtf8(line)) {
      bool sp = (c==' '||c=='\t'||c==0x3000);
      if (sp && prevSpace) continue;
      collapsed += sp ? " " : encodeUtf8(c);
      prevSpace = sp;
    }
    if (!collapsed.empty() && isChordOnlyLine(collapsed)) continue;
    out += collapsed;
    out += "\n";
  }
  while (!out.empty() && out.back()=='\n') out.pop_back();
  return out;
}

}  // namespace lyriccore
