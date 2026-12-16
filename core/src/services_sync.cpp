// 更新校验 / GitHub 歌库同步形状 / 反馈列表解析（0.3.0 服务批）。
// 纯组装与解析，网络在 app 层；形状对齐 Electron ssGh*（见 services.hpp）。
#include "lyriccore/services.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>

namespace lyriccore {
namespace {
std::string trim(const std::string& s) {
  size_t b = 0, e = s.size();
  while (b < e && std::isspace((unsigned char)s[b])) ++b;
  while (e > b && std::isspace((unsigned char)s[e - 1])) --e;
  return s.substr(b, e - b);
}
std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower((unsigned char)c));
  return s;
}
std::string jsonStr(const JsonValue& o, const char* k) {
  const JsonValue* v = o.find(k);
  return v && v->isString() ? v->stringValue : "";
}
double jsonNum(const JsonValue& o, const char* k) {
  const JsonValue* v = o.find(k);
  return v && v->isNumber() ? v->numberValue : 0;
}
std::vector<std::string> jsonStrList(const JsonValue& o, const char* k) {
  std::vector<std::string> out;
  const JsonValue* v = o.find(k);
  if (v && v->isArray())
    for (const auto& e : v->arrayValue)
      if (e.isString() && !trim(e.stringValue).empty())
        out.push_back(trim(e.stringValue));
  return out;
}
JsonValue strArray(const std::vector<std::string>& v) {
  std::vector<JsonValue> a;
  for (const auto& s : v) a.push_back(JsonValue(s));
  return JsonValue::makeArray(a);
}
}  // namespace

bool isSha256Hex(const std::string& s) {
  if (s.size() != 64) return false;
  for (char c : s)
    if (!std::isxdigit((unsigned char)c)) return false;
  return true;
}
std::string parseSha256File(const std::string& text,
                            const std::string& assetName) {
  std::string first;
  size_t pos = 0;
  while (pos <= text.size()) {
    size_t nl = text.find('\n', pos);
    std::string line = trim(text.substr(
        pos, nl == std::string::npos ? std::string::npos : nl - pos));
    pos = nl == std::string::npos ? text.size() + 1 : nl + 1;
    if (line.empty()) continue;
    // "<hex>  <name>" / "<hex> *<name>" / 纯 hex
    std::string hex = lower(line.substr(0, line.find_first_of(" \t")));
    if (!isSha256Hex(hex)) continue;
    if (first.empty()) first = hex;
    if (!assetName.empty() &&
        line.find(assetName) != std::string::npos)
      return hex;
    if (assetName.empty()) return hex;
  }
  return first;
}

std::string base64Encode(const std::string& data) {
  static const char* kT =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  size_t i = 0;
  while (i + 3 <= data.size()) {
    uint32_t n = ((uint32_t)(unsigned char)data[i] << 16) |
                 ((uint32_t)(unsigned char)data[i + 1] << 8) |
                 (uint32_t)(unsigned char)data[i + 2];
    out += kT[(n >> 18) & 63]; out += kT[(n >> 12) & 63];
    out += kT[(n >> 6) & 63]; out += kT[n & 63];
    i += 3;
  }
  if (i < data.size()) {
    uint32_t n = (uint32_t)(unsigned char)data[i] << 16;
    bool two = i + 1 < data.size();
    if (two) n |= (uint32_t)(unsigned char)data[i + 1] << 8;
    out += kT[(n >> 18) & 63]; out += kT[(n >> 12) & 63];
    out += two ? kT[(n >> 6) & 63] : '=';
    out += '=';
  }
  return out;
}
std::string base64Decode(const std::string& data) {
  auto val = [](char c) -> int {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
  };
  std::string clean;
  for (char c : data)
    if (!std::isspace((unsigned char)c)) clean += c;
  if (clean.empty() || clean.size() % 4 != 0) return "";
  std::string out;
  for (size_t i = 0; i < clean.size(); i += 4) {
    int pad = 0;
    if (clean[i + 3] == '=') ++pad;
    if (clean[i + 2] == '=') ++pad;
    int v[4];
    for (int k = 0; k < 4; ++k) {
      v[k] = clean[i + k] == '=' ? 0 : val(clean[i + k]);
      if (v[k] < 0) return "";
    }
    uint32_t n = (uint32_t)(v[0] << 18 | v[1] << 12 | v[2] << 6 | v[3]);
    out += static_cast<char>((n >> 16) & 0xFF);
    if (pad < 2) out += static_cast<char>((n >> 8) & 0xFF);
    if (pad < 1) out += static_cast<char>(n & 0xFF);
  }
  return out;
}

// ssLyrHash：正規化（统一换行、逐行 trim、折空行）后 FNV-1a+djb2，
// 按 UTF-16 code unit 迭代与 JS charCodeAt 一致（中文 BMP 一字一元）。
std::string lyricHash(const std::string& lyrics) {
  std::vector<std::string> lines;
  size_t pos = 0;
  std::string norm;
  while (pos <= lyrics.size()) {
    size_t nl = lyrics.find('\n', pos);
    std::string line = trim(lyrics.substr(
        pos, nl == std::string::npos ? std::string::npos : nl - pos));
    pos = nl == std::string::npos ? lyrics.size() + 1 : nl + 1;
    if (line.empty() && (lines.empty() || lines.back().empty())) continue;
    lines.push_back(line);
  }
  while (!lines.empty() && lines.back().empty()) lines.pop_back();
  for (size_t i = 0; i < lines.size(); ++i) {
    if (i) norm += '\n';
    norm += lines[i];
  }
  if (norm.empty()) return "";
  // UTF-8 -> UTF-16 code units
  std::vector<uint16_t> units;
  for (size_t i = 0; i < norm.size();) {
    unsigned char c = norm[i];
    uint32_t cp = c;
    size_t len = 1;
    if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; len = 2; }
    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; len = 3; }
    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; len = 4; }
    for (size_t k = 1; k < len && i + k < norm.size(); ++k)
      cp = (cp << 6) | (norm[i + k] & 0x3F);
    i += len;
    if (cp >= 0x10000) {
      cp -= 0x10000;
      units.push_back((uint16_t)(0xD800 + (cp >> 10)));
      units.push_back((uint16_t)(0xDC00 + (cp & 0x3FF)));
    } else {
      units.push_back((uint16_t)cp);
    }
  }
  uint32_t h1 = 2166136261u, h2 = 5381u;
  for (uint16_t u : units) {
    h1 = (h1 ^ u) * 16777619u;
    h2 = (h2 * 33u) ^ u;
  }
  char buf[17];
  std::snprintf(buf, sizeof(buf), "%08x%08x", h1, h2);
  return buf;
}

JsonValue buildLibraryIndex(const Library& lib, double updatedAtMs,
                            const std::string& lastDevice) {
  std::vector<JsonValue> songs;
  for (const auto& s : lib.songs) {
    JsonValue e = JsonValue::makeObject();
    e.set("id", JsonValue(s.id));
    e.set("title", JsonValue(s.title));
    e.set("artist", JsonValue(s.artist));
    e.set("lyrHash", JsonValue(lyricHash(s.lyrics)));
    e.set("categories", strArray(s.categories));
    e.set("updatedAt", JsonValue(s.updatedAt));
    if (!lastDevice.empty()) e.set("lastDevice", JsonValue(lastDevice));
    songs.push_back(e);
  }
  JsonValue root = JsonValue::makeObject();
  root.set("version", JsonValue(1));
  root.set("updatedAt", JsonValue(updatedAtMs));
  root.set("songs", JsonValue::makeArray(songs));
  return root;
}
std::vector<GithubSyncEntry> parseLibraryIndex(const std::string& json) {
  std::vector<GithubSyncEntry> out;
  std::string err;
  auto root = parseJson(json, &err);
  if (!root || !root->isObject()) return out;
  const JsonValue* songs = root->find("songs");
  if (!songs || !songs->isArray()) return out;
  for (const auto& e : songs->arrayValue) {
    if (!e.isObject() || jsonStr(e, "id").empty()) continue;
    GithubSyncEntry g;
    g.id = jsonStr(e, "id"); g.title = jsonStr(e, "title");
    g.artist = jsonStr(e, "artist"); g.lyrHash = jsonStr(e, "lyrHash");
    g.sha = jsonStr(e, "sha"); g.lastDevice = jsonStr(e, "lastDevice");
    g.categories = jsonStrList(e, "categories");
    g.updatedAt = jsonNum(e, "updatedAt");
    out.push_back(g);
  }
  return out;
}
std::string serializeSongSyncFile(
    const LibSong& song, const std::vector<std::string>& catNames) {
  JsonValue o = JsonValue::makeObject();
  o.set("id", JsonValue(song.id));
  o.set("title", JsonValue(song.title));
  o.set("artist", JsonValue(song.artist));
  o.set("lyrics", JsonValue(song.lyrics));
  o.set("categories", strArray(catNames));
  o.set("updatedAt", JsonValue(song.updatedAt));
  std::vector<JsonValue> themes;
  for (const auto& t : song.themes) {
    JsonValue th = JsonValue::makeObject();
    th.set("page", JsonValue((long long)t.page));
    th.set("themeId", JsonValue(t.themeId));
    th.set("themeName", JsonValue(t.themeName));
    themes.push_back(th);
  }
  o.set("themes", JsonValue::makeArray(themes));
  return stringifyJson(o, 2);
}
std::optional<LibSong> parseSongSyncFile(const std::string& json) {
  std::string err;
  auto root = parseJson(json, &err);
  if (!root || !root->isObject()) return std::nullopt;
  return cleanSong(*root);
}
bool validGithubOwnerRepo(const std::string& owner, const std::string& repo) {
  auto ok = [](const std::string& s) {
    if (trim(s).empty() || s.size() > 100) return false;
    for (char c : s)
      if (!(std::isalnum((unsigned char)c) || c == '-' || c == '_' ||
            c == '.'))
        return false;
    return true;
  };
  return ok(owner) && ok(repo);
}
std::string githubContentsPath(const std::string& owner,
                               const std::string& repo,
                               const std::string& path) {
  return "/repos/" + owner + "/" + repo + "/contents/" + path;
}
JsonValue buildGithubCreateRepoPayload(const std::string& name,
                                       bool isPrivate) {
  JsonValue o = JsonValue::makeObject();
  o.set("name", JsonValue(name));
  o.set("private", JsonValue(isPrivate));
  o.set("auto_init", JsonValue(true));  // 空仓 Contents API 才能写首文件
  o.set("description", JsonValue(std::string("Pro Pages tool 歌库同步（只歌库）")));
  return o;
}
JsonValue buildGithubPutFilePayload(const std::string& message,
                                    const std::string& contentUtf8,
                                    const std::string& sha) {
  JsonValue o = JsonValue::makeObject();
  o.set("message", JsonValue(message));
  o.set("content", JsonValue(base64Encode(contentUtf8)));
  if (!sha.empty()) o.set("sha", JsonValue(sha));
  return o;
}
GithubFile parseGithubContentsFile(const std::string& json) {
  GithubFile f;
  std::string err;
  auto root = parseJson(json, &err);
  if (!root || !root->isObject()) return f;
  f.sha = jsonStr(*root, "sha");
  const std::string content = jsonStr(*root, "content");
  if (content.empty() && f.sha.empty()) return f;
  f.content = base64Decode(content);
  f.ok = !f.sha.empty();
  return f;
}
std::vector<FeedbackIssue> parseFeedbackIssues(const std::string& json) {
  std::vector<FeedbackIssue> out;
  std::string err;
  auto root = parseJson(json, &err);
  if (!root || !root->isArray()) return out;
  for (const auto& e : root->arrayValue) {
    if (!e.isObject()) continue;
    FeedbackIssue f;
    f.number = (long long)jsonNum(e, "number");
    f.title = jsonStr(e, "title");
    f.state = jsonStr(e, "state");
    f.htmlUrl = jsonStr(e, "html_url");
    f.createdAt = jsonStr(e, "created_at");
    f.updatedAt = jsonStr(e, "updated_at");
    f.isPullRequest = e.find("pull_request") != nullptr;
    if (f.number > 0) out.push_back(f);
  }
  return out;
}
}  // namespace lyriccore
