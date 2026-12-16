#include "lyriccore/json.hpp"
#include "lyriccore/utf8.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>
namespace lyriccore {
namespace {
// ---- JSON 解析 ------------------------------------------------------------
struct JsonParser {
  const std::string& s;
  size_t pos = 0;
  std::string error;
  explicit JsonParser(const std::string& text) : s(text) {}
  bool fail(const std::string& msg) {
    error = "JSON 解析失败（位置 " + std::to_string(pos) + "）：" + msg;
    return false;
  }
  void skipWs() {
    while (pos < s.size() &&
           (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\n' || s[pos] == '\r'))
      ++pos;
  }
  bool consume(char c) {
    if (pos < s.size() && s[pos] == c) { ++pos; return true; }
    return false;
  }
  bool parseLiteral(const char* lit, JsonValue v, JsonValue& out) {
    size_t n = std::char_traits<char>::length(lit);
    if (s.compare(pos, n, lit) != 0) return fail("无效字面量");
    pos += n;
    out = std::move(v);
    return true;
  }
  bool parseHex4(unsigned& cp) {
    if (pos + 4 > s.size()) return fail("\\u 转义不完整");
    cp = 0;
    for (int i = 0; i < 4; ++i) {
      char c = s[pos++];
      cp <<= 4;
      if (c >= '0' && c <= '9') cp += c - '0';
      else if (c >= 'a' && c <= 'f') cp += c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') cp += c - 'A' + 10;
      else return fail("\\u 转义含非十六进制字符");
    }
    return true;
  }
  bool parseString(std::string& out) {
    if (!consume('"')) return fail("应为字符串");
    out.clear();
    while (true) {
      if (pos >= s.size()) return fail("字符串未闭合");
      unsigned char c = static_cast<unsigned char>(s[pos++]);
      if (c == '"') return true;
      if (c < 0x20) return fail("字符串含未转义控制字符");
      if (c != '\\') { out += static_cast<char>(c); continue; }
      if (pos >= s.size()) return fail("转义未闭合");
      char e = s[pos++];
      switch (e) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          unsigned cp = 0;
          if (!parseHex4(cp)) return false;
          if (cp >= 0xD800 && cp <= 0xDBFF) {  // 高代理：尝试配低代理
            size_t save = pos;
            unsigned lo = 0;
            if (pos + 1 < s.size() && s[pos] == '\\' && s[pos + 1] == 'u') {
              pos += 2;
              if (!parseHex4(lo)) return false;
              if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
              } else {  // 孤立高代理 + 另一个转义：前者替换，后者照常处理
                out += encodeUtf8(0xFFFD);
                cp = (lo >= 0xD800 && lo <= 0xDFFF) ? 0xFFFD : lo;
              }
            } else {
              pos = save;
              cp = 0xFFFD;  // 孤立代理对无对应字符
            }
          } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
            cp = 0xFFFD;
          }
          out += encodeUtf8(cp);
          break;
        }
        default: return fail("无效转义");
      }
    }
  }
  bool parseNumber(JsonValue& out) {
    size_t start = pos;
    consume('-');
    if (pos >= s.size()) return fail("数字不完整");
    if (s[pos] == '0') ++pos;
    else if (s[pos] >= '1' && s[pos] <= '9')
      while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') ++pos;
    else return fail("数字无效");
    if (pos < s.size() && s[pos] == '.') {
      ++pos;
      if (pos >= s.size() || s[pos] < '0' || s[pos] > '9')
        return fail("数字小数部分无效");
      while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') ++pos;
    }
    if (pos < s.size() && (s[pos] == 'e' || s[pos] == 'E')) {
      ++pos;
      if (pos < s.size() && (s[pos] == '+' || s[pos] == '-')) ++pos;
      if (pos >= s.size() || s[pos] < '0' || s[pos] > '9')
        return fail("数字指数部分无效");
      while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') ++pos;
    }
    out.type = JsonValue::Type::Number;
    out.numberRaw = s.substr(start, pos - start);
    out.numberValue = std::strtod(out.numberRaw.c_str(), nullptr);
    return true;
  }
  bool parseValue(JsonValue& out, int depth) {
    if (depth > 512) return fail("嵌套过深");
    skipWs();
    if (pos >= s.size()) return fail("意外结束");
    char c = s[pos];
    if (c == '{') {
      ++pos;
      out = JsonValue::makeObject();
      skipWs();
      if (consume('}')) return true;
      while (true) {
        skipWs();
        std::string key;
        if (!parseString(key)) return false;
        skipWs();
        if (!consume(':')) return fail("对象应为 key: value");
        JsonValue val;
        if (!parseValue(val, depth + 1)) return false;
        out.set(key, std::move(val));  // 重复 key：后值覆盖、位置取首个
        skipWs();
        if (consume('}')) return true;
        if (!consume(',')) return fail("对象成员间应为逗号");
      }
    }
    if (c == '[') {
      ++pos;
      out = JsonValue::makeArray();
      skipWs();
      if (consume(']')) return true;
      while (true) {
        JsonValue val;
        if (!parseValue(val, depth + 1)) return false;
        out.arrayValue.push_back(std::move(val));
        skipWs();
        if (consume(']')) return true;
        if (!consume(',')) return fail("数组元素间应为逗号");
      }
    }
    if (c == '"') {
      std::string str;
      if (!parseString(str)) return false;
      out = JsonValue(std::move(str));
      return true;
    }
    if (c == 't') return parseLiteral("true", JsonValue(true), out);
    if (c == 'f') return parseLiteral("false", JsonValue(false), out);
    if (c == 'n') return parseLiteral("null", JsonValue(nullptr), out);
    if (c == '-' || (c >= '0' && c <= '9')) return parseNumber(out);
    return fail("无效值");
  }
};

void writeJsonString(std::string& out, const std::string& s) {
  static const char* kHex = "0123456789abcdef";
  out += '"';
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          out += "\\u00";
          out += kHex[c >> 4];
          out += kHex[c & 0xF];
        } else {
          out += static_cast<char>(c);  // UTF-8 字节原样
        }
    }
  }
  out += '"';
}
void writeJson(std::string& out, const JsonValue& v, int indent, int level) {
  switch (v.type) {
    case JsonValue::Type::Null: out += "null"; return;
    case JsonValue::Type::Bool: out += v.boolValue ? "true" : "false"; return;
    case JsonValue::Type::Number:
      if (!std::isfinite(v.numberValue)) { out += "null"; return; }  // 同 JSON.stringify
      out += v.numberRaw.empty() ? formatJsNumber(v.numberValue) : v.numberRaw;
      return;
    case JsonValue::Type::String: writeJsonString(out, v.stringValue); return;
    case JsonValue::Type::Array: {
      if (v.arrayValue.empty()) { out += "[]"; return; }
      out += '[';
      for (size_t i = 0; i < v.arrayValue.size(); ++i) {
        if (i) out += ',';
        if (indent >= 0)
          out += '\n' + std::string(indent * (level + 1), ' ');
        writeJson(out, v.arrayValue[i], indent, level + 1);
      }
      if (indent >= 0) out += '\n' + std::string(indent * level, ' ');
      out += ']';
      return;
    }
    case JsonValue::Type::Object: {
      if (v.objectValue.empty()) { out += "{}"; return; }
      out += '{';
      for (size_t i = 0; i < v.objectValue.size(); ++i) {
        if (i) out += ',';
        if (indent >= 0)
          out += '\n' + std::string(indent * (level + 1), ' ');
        writeJsonString(out, v.objectValue[i].first);
        out += ':';
        if (indent >= 0) out += ' ';
        writeJson(out, v.objectValue[i].second, indent, level + 1);
      }
      if (indent >= 0) out += '\n' + std::string(indent * level, ' ');
      out += '}';
      return;
    }
  }
}

}  // namespace

// JS Number::toString 近似：整数无小数点、[1e-6,1e21) 用十进制、
// 其外用科学计数（1e+21 / 1e-7），最短往返表示。
std::string formatJsNumber(double v) {
  if (std::isnan(v)) return "NaN";
  if (std::isinf(v)) return v > 0 ? "Infinity" : "-Infinity";
  if (v == 0) return "0";  // 含 -0，同 JS
  char buf[64];
  std::string sci;
  for (int prec = 1; prec <= 17; ++prec) {
    std::snprintf(buf, sizeof(buf), "%.*e", prec - 1, v);
    if (std::strtod(buf, nullptr) == v) { sci = buf; break; }
  }
  if (sci.empty()) { std::snprintf(buf, sizeof(buf), "%.16e", v); sci = buf; }
  // sci 形如 -d.dddde±XX；拆符号、数字串、指数（value = d.ddd × 10^exp）
  bool neg = !sci.empty() && sci[0] == '-';
  size_t epos = sci.find('e');
  int exp = std::atoi(sci.c_str() + epos + 1);
  std::string digits;
  for (size_t i = neg ? 1 : 0; i < epos; ++i)
    if (sci[i] != '.') digits += sci[i];
  while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
  std::string out = neg ? "-" : "";
  if (exp >= -6 && exp < 21) {  // 十进制展开
    if (exp >= static_cast<int>(digits.size()) - 1) {
      out += digits + std::string(exp - static_cast<int>(digits.size()) + 1, '0');
    } else if (exp >= 0) {
      out += digits.substr(0, exp + 1) + "." + digits.substr(exp + 1);
    } else {
      out += "0." + std::string(-exp - 1, '0') + digits;
    }
  } else {  // 科学计数，指数不补零、正指数带 +
    out += digits[0];
    if (digits.size() > 1) out += "." + digits.substr(1);
    out += 'e';
    out += exp >= 0 ? "+" : "-";
    out += std::to_string(exp >= 0 ? exp : -exp);
  }
  return out;
}

// ---- JsonValue -------------------------------------------------------------
JsonValue JsonValue::makeArray(std::vector<JsonValue> v) {
  JsonValue j;
  j.type = Type::Array;
  j.arrayValue = std::move(v);
  return j;
}
JsonValue JsonValue::makeObject(
    std::vector<std::pair<std::string, JsonValue>> v) {
  JsonValue j;
  j.type = Type::Object;
  j.objectValue = std::move(v);
  return j;
}
const JsonValue* JsonValue::find(const std::string& key) const {
  if (!isObject()) return nullptr;
  for (const auto& kv : objectValue)
    if (kv.first == key) return &kv.second;
  return nullptr;
}
JsonValue* JsonValue::find(const std::string& key) {
  if (!isObject()) return nullptr;
  for (auto& kv : objectValue)
    if (kv.first == key) return &kv.second;
  return nullptr;
}
void JsonValue::set(const std::string& key, JsonValue value) {
  if (!isObject()) *this = makeObject();
  for (auto& kv : objectValue)
    if (kv.first == key) { kv.second = std::move(value); return; }
  objectValue.emplace_back(key, std::move(value));
}
bool operator==(const JsonValue& a, const JsonValue& b) {
  if (a.type != b.type) return false;
  switch (a.type) {
    case JsonValue::Type::Null: return true;
    case JsonValue::Type::Bool: return a.boolValue == b.boolValue;
    case JsonValue::Type::Number: return a.numberValue == b.numberValue;
    case JsonValue::Type::String: return a.stringValue == b.stringValue;
    case JsonValue::Type::Array: return a.arrayValue == b.arrayValue;
    case JsonValue::Type::Object: return a.objectValue == b.objectValue;
  }
  return false;
}
bool operator!=(const JsonValue& a, const JsonValue& b) { return !(a == b); }

std::optional<JsonValue> parseJson(const std::string& text, std::string* error) {
  JsonParser p(text);
  // 容忍 UTF-8 BOM（Windows 编辑器存的文件；JS JSON.parse 会拒绝，已知差异）
  if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
      static_cast<unsigned char>(text[1]) == 0xBB &&
      static_cast<unsigned char>(text[2]) == 0xBF)
    p.pos = 3;
  JsonValue out;
  if (!p.parseValue(out, 0)) {
    if (error) *error = p.error;
    return std::nullopt;
  }
  p.skipWs();
  if (p.pos != text.size()) {
    if (error)
      *error = "JSON 解析失败（位置 " + std::to_string(p.pos) + "）：尾部多余内容";
    return std::nullopt;
  }
  return out;
}
std::string stringifyJson(const JsonValue& value, int indent) {
  std::string out;
  writeJson(out, value, indent, 0);
  return out;
}
}  // namespace lyriccore
