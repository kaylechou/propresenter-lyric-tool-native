// 候选正文提取与 LRCLIB/Musixmatch/中央库候选解析（0.3.0 服务批）。
// 离线纯函数：网络在 app/search_client，core 只解析。口径来源：
// Electron wmLrclibCandidates/wmStreamMusixmatch/wmExtractLyricsFromPage
// 的可离线部分（见 search.hpp 声明注释）。
#include "lyriccore/search.hpp"
#include <algorithm>
#include <cctype>
#include "lyriccore/json.hpp"

namespace lyriccore {
namespace {
std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower((unsigned char)c));
  return s;
}
std::string trim(const std::string& s) {
  size_t b = 0, e = s.size();
  while (b < e && std::isspace((unsigned char)s[b])) ++b;
  while (e > b && std::isspace((unsigned char)s[e - 1])) --e;
  return s.substr(b, e - b);
}
// 删除 <tag ...>...</tag> 整块（大小写不敏感，非贪婪到首个闭合）。
std::string stripBlocks(std::string html, const char* tag) {
  std::string low = lower(html);
  const std::string open = std::string("<") + tag;
  const std::string close = std::string("</") + tag + ">";
  size_t pos = 0;
  while ((pos = low.find(open, pos)) != std::string::npos) {
    size_t end = low.find(close, pos);
    if (end == std::string::npos) break;
    end += close.size();
    html.erase(pos, end - pos);
    low.erase(pos, end - pos);
  }
  return html;
}
bool startsWithTag(const std::string& low, size_t i, const char* tag) {
  const std::string t = std::string("<") + tag;
  if (low.compare(i, t.size(), t) != 0) return false;
  size_t after = i + t.size();
  return after >= low.size() || low[after] == '>' || low[after] == '/' ||
         std::isspace((unsigned char)low[after]);
}
std::string htmlToText(const std::string& html) {
  std::string low = lower(html);
  std::string out;
  for (size_t i = 0; i < html.size();) {
    if (html[i] == '<') {
      size_t gt = html.find('>', i);
      if (gt == std::string::npos) break;
      bool newline = startsWithTag(low, i, "br") || startsWithTag(low, i, "/p") ||
                     startsWithTag(low, i, "/div") || startsWithTag(low, i, "/li") ||
                     startsWithTag(low, i, "/tr") || startsWithTag(low, i, "p") ||
                     startsWithTag(low, i, "div") || startsWithTag(low, i, "li") ||
                     startsWithTag(low, i, "/h1") || startsWithTag(low, i, "/h2") ||
                     startsWithTag(low, i, "/h3") || startsWithTag(low, i, "/h4");
      if (newline) out += '\n';
      i = gt + 1;
    } else {
      out += html[i++];
    }
  }
  return decodeSearchHtmlEntities(out);
}
std::string cleanLines(const std::string& text, bool dropNavJunk) {
  std::string out;
  size_t pos = 0;
  int blankRun = 0;
  while (pos <= text.size()) {
    size_t nl = text.find('\n', pos);
    std::string line = trim(text.substr(
        pos, nl == std::string::npos ? std::string::npos : nl - pos));
    pos = nl == std::string::npos ? text.size() + 1 : nl + 1;
    if (line.empty()) {
      if (!out.empty() && ++blankRun <= 1) out += '\n';
      continue;
    }
    blankRun = 0;
    if (dropNavJunk) {
      const std::string l = lower(line);
      // 导航/页脚杂项行（整行命中才删，不误删歌词行内含词）
      static const char* kJunk[] = {"copyright", "all rights reserved",
                                    "privacy policy", "terms of use",
                                    "cookie", "sign in", "log in"};
      bool junk = false;
      for (const char* j : kJunk)
        if (l == j || l.rfind(std::string(j) + " ", 0) == 0) junk = true;
      if (junk) continue;
    }
    if (!out.empty() && out.back() != '\n') out += '\n';
    out += line;
  }
  return trim(out);
}
std::string jsonStr(const JsonValue& obj, const char* key) {
  const JsonValue* v = obj.find(key);
  return v && v->isString() ? v->stringValue : "";
}
}  // namespace

std::string restrictedCandidateKind(const std::string& url) {
  const std::string u = lower(url);
  if (u.find("music.apple.com") != std::string::npos) return "applemusic";
  if (u.find("lyricfind.com") != std::string::npos) return "lyricfind";
  return "";
}

std::string extractLyricsFromHtml(const std::string& html,
                                  const std::string& url) {
  if (trim(html).empty()) return "";
  std::string work = html;
  // Musixmatch：优先歌词容器 lyrics__content__ok（旧版结构）。
  const std::string low0 = lower(work);
  size_t mm = low0.find("lyrics__content__ok");
  if (mm != std::string::npos) {
    size_t start = work.rfind('<', mm);
    if (start != std::string::npos) {
      // 取容器后一段（到下一个大块闭合前尽量多取，靠 cleanLines 收尾）
      std::string seg = work.substr(start, 60000);
      std::string text = cleanLines(htmlToText(seg), false);
      if (!text.empty()) return text;
    }
  }
  (void)url;
  for (const char* tag :
       {"script", "style", "nav", "header", "footer", "aside", "noscript",
        "svg", "form", "button", "select", "textarea"})
    work = stripBlocks(work, tag);
  std::string text = cleanLines(htmlToText(work), true);
  // 审计 S7：整页转文本会把相关歌曲/推荐/评论区带进正文——命中
  // 区段标记行且其前已有 >=4 行时截断其后（标记行本身亦删）。
  {
    static const char* kCut[] = {
        "相关歌曲", "相关推荐", "热门推荐", "猜你喜欢", "网友评论",
        "全部评论", "最新评论", "推荐歌单", "热门歌单", "大家都在听",
        "related songs", "recommended", "comments"};
    std::string kept;
    int keptLines = 0;
    size_t pos = 0;
    bool cut = false;
    while (pos <= text.size()) {
      size_t nl = text.find('\n', pos);
      std::string line = text.substr(
          pos, nl == std::string::npos ? std::string::npos : nl - pos);
      pos = nl == std::string::npos ? text.size() + 1 : nl + 1;
      const std::string t = trim(line);
      if (keptLines >= 4 && !t.empty()) {
        const std::string lt = lower(t);
        for (const char* m : kCut)
          if (lt == m || lt.rfind(std::string(m) + ":", 0) == 0 ||
              lt.rfind(std::string(m) + "：", 0) == 0 ||
              (t.size() <= 24 && t.find(m) != std::string::npos)) {
            cut = true;
            break;
          }
        if (cut) break;
      }
      if (!kept.empty()) kept += '\n';
      kept += line;
      if (!t.empty()) ++keptLines;
    }
    if (cut) text = trim(kept);
  }
  // 歌词行门槛：少于 4 个非空行视为没抓到正文（不拿导航冒充）。
  int lines = 0;
  size_t pos = 0;
  while (pos <= text.size()) {
    size_t nl = text.find('\n', pos);
    if (!trim(text.substr(pos, nl == std::string::npos
                                    ? std::string::npos
                                    : nl - pos))
             .empty())
      ++lines;
    if (nl == std::string::npos) break;
    pos = nl + 1;
  }
  return lines >= 4 ? text : "";
}

std::vector<SearchCandidate> parseLrclibCandidates(
    const std::string& json, const std::string& sourceLabel,
    const std::string& fallbackTitle, const std::string& url) {
  std::vector<SearchCandidate> out;
  std::string err;
  auto root = parseJson(json, &err);
  if (!root) return out;
  std::vector<JsonValue> items;
  if (root->isArray()) {
    items = root->arrayValue;
  } else if (root->isObject()) {
    const JsonValue* r = root->find("results");
    if (r && r->isArray()) items = r->arrayValue;
  }
  std::vector<std::string> seenIds, seenTexts;
  for (const auto& it : items) {
    if (!it.isObject()) continue;
    if (const JsonValue* inst = it.find("instrumental");
        inst && inst->isBool() && inst->boolValue)
      continue;
    std::string text = jsonStr(it, "plainLyrics");
    if (trim(text).empty()) text = jsonStr(it, "lyrics");
    if (trim(text).empty()) continue;
    std::string id;
    if (const JsonValue* v = it.find("id")) {
      if (v->isNumber()) id = std::to_string((long long)v->numberValue);
      else if (v->isString()) id = v->stringValue;
    }
    if (!id.empty() &&
        std::find(seenIds.begin(), seenIds.end(), id) != seenIds.end())
      continue;
    if (std::find(seenTexts.begin(), seenTexts.end(), text) != seenTexts.end())
      continue;
    seenIds.push_back(id);
    seenTexts.push_back(text);
    SearchCandidate c;
    std::string title = jsonStr(it, "trackName");
    if (title.empty()) title = jsonStr(it, "title");
    if (title.empty()) title = fallbackTitle.empty() ? "未命名" : fallbackTitle;
    std::string artist = jsonStr(it, "artistName");
    if (artist.empty()) artist = jsonStr(it, "artist");
    c.title = artist.empty() ? title : title + " · " + artist;
    c.source = sourceLabel;
    c.text = text;
    c.url = jsonStr(it, "sourceUrl");
    if (c.url.empty()) c.url = url;
    c.needsFetch = false;
    out.push_back(c);
    if (out.size() >= 5) break;
  }
  return out;
}

std::vector<SearchCandidate> parseMusixmatchCandidates(
    const std::string& json, const std::string& fallbackTitle,
    const std::string& fallbackArtist) {
  std::vector<SearchCandidate> out;
  std::string err;
  auto root = parseJson(json, &err);
  if (!root || !root->isObject()) return out;
  const JsonValue* msg = root->find("message");
  const JsonValue* body = msg ? msg->find("body") : nullptr;
  const JsonValue* lyrics = body ? body->find("lyrics") : nullptr;
  if (!lyrics) return out;
  std::string text = jsonStr(*lyrics, "lyrics_body");
  // 剥离 Musixmatch 自带版权声明尾段（******* 起）。
  size_t star = text.find("*******");
  if (star != std::string::npos) text = trim(text.substr(0, star));
  if (trim(text).empty()) return out;
  SearchCandidate c;
  c.title = fallbackTitle.empty() ? "未命名" : fallbackTitle;
  if (!fallbackArtist.empty()) c.title += " · " + fallbackArtist;
  c.source = "Musixmatch";
  c.text = text;
  c.needsFetch = false;
  out.push_back(c);
  return out;
}

std::vector<SearchCandidate> parseCentralCandidates(
    const std::string& json, const std::string& sourceLabel) {
  std::vector<SearchCandidate> out;
  std::string err;
  auto root = parseJson(json, &err);
  if (!root) return out;
  std::vector<JsonValue> items;
  if (root->isArray()) {
    items = root->arrayValue;
  } else if (root->isObject()) {
    for (const char* key : {"results", "items", "songs"}) {
      const JsonValue* r = root->find(key);
      if (r && r->isArray()) { items = r->arrayValue; break; }
    }
  }
  for (const auto& it : items) {
    if (!it.isObject()) continue;
    std::string text = jsonStr(it, "lyrics");
    if (trim(text).empty()) text = jsonStr(it, "text");
    if (trim(text).empty()) continue;
    SearchCandidate c;
    std::string title = jsonStr(it, "title");
    if (title.empty()) title = jsonStr(it, "name");
    if (title.empty()) title = "未命名";
    const std::string artist = jsonStr(it, "artist");
    c.title = artist.empty() ? title : title + " · " + artist;
    c.source = sourceLabel;
    c.text = text;
    c.url = jsonStr(it, "url");
    c.needsFetch = false;
    out.push_back(c);
    if (out.size() >= 10) break;
  }
  return out;
}

std::vector<CentralSongRef> parseCentralSearchList(const std::string& json) {
  std::vector<CentralSongRef> out;
  std::string err;
  auto root = parseJson(json, &err);
  if (!root) return out;
  std::vector<JsonValue> items;
  if (root->isArray()) items = root->arrayValue;
  else if (root->isObject())
    for (const char* key : {"results", "songs", "items", "list"}) {
      const JsonValue* r = root->find(key);
      if (r && r->isArray()) { items = r->arrayValue; break; }
    }
  for (const auto& it : items) {
    if (!it.isObject()) continue;
    CentralSongRef ref;
    if (const JsonValue* v = it.find("id")) {
      if (v->isNumber()) ref.id = std::to_string((long long)v->numberValue);
      else if (v->isString()) ref.id = v->stringValue;
    }
    if (ref.id.empty()) ref.id = jsonStr(it, "songId");
    ref.title = jsonStr(it, "title");
    if (ref.title.empty()) ref.title = jsonStr(it, "name");
    ref.artist = jsonStr(it, "artist");
    if (ref.artist.empty()) ref.artist = jsonStr(it, "singer");
    if (!ref.id.empty() || !ref.title.empty()) out.push_back(ref);
    if (out.size() >= 20) break;
  }
  return out;
}

std::vector<SearchCandidate> parseCentralSong(
    const std::string& json, const std::string& sourceLabel,
    const std::string& fallbackTitle) {
  std::string err;
  auto root = parseJson(json, &err);
  if (!root || !root->isObject()) return {};
  const JsonValue* obj = &*root;
  for (const char* key : {"song", "result", "data", "item"}) {
    const JsonValue* v = root->find(key);
    if (v && v->isObject()) { obj = v; break; }
  }
  std::string text = jsonStr(*obj, "lyrics");
  if (trim(text).empty()) text = jsonStr(*obj, "text");
  if (trim(text).empty() && obj != &*root) {
    text = jsonStr(*root, "lyrics");
    if (trim(text).empty()) text = jsonStr(*root, "text");
  }
  // 错误页文本不冒充歌词（Electron ssCentralIsErrText 口径）。
  const std::string t = trim(text);
  if (t.empty() || t[0] == '<') return {};
  SearchCandidate c;
  std::string title = jsonStr(*obj, "title");
  if (title.empty()) title = jsonStr(*obj, "name");
  if (title.empty()) title = fallbackTitle.empty() ? "未命名" : fallbackTitle;
  const std::string artist = jsonStr(*obj, "artist");
  c.title = artist.empty() ? title : title + " · " + artist;
  c.source = sourceLabel;
  c.text = text;
  c.needsFetch = false;
  return {c};
}

// ---- 登录后抓取（Electron wmTier2Info/wmTier2IsLoginWall 口径）----
std::optional<LoginSourceInfo> loginSourceForUrl(const std::string& url) {
  const std::string u = lower(url);
  auto hostIs = [&u](const char* domain) {
    return u.find(std::string("://") + domain) != std::string::npos ||
           u.find(std::string(".") + domain) != std::string::npos;
  };
  if (hostIs("songselect.ccli.com"))
    return LoginSourceInfo{"ccli", "CCLI SongSelect", "songselect.ccli.com",
                           "https://songselect.ccli.com"};
  if (hostIs("melon.com"))
    return LoginSourceInfo{"melon", "Melon", "melon.com",
                           "https://www.melon.com"};
  if (hostIs("bugs.co.kr"))
    return LoginSourceInfo{"bugs", "Bugs", "music.bugs.co.kr",
                           "https://music.bugs.co.kr"};
  if (hostIs("genie.co.kr"))
    return LoginSourceInfo{"genie", "Genie", "genie.co.kr",
                           "https://www.genie.co.kr"};
  if (hostIs("uta-net.com"))
    return LoginSourceInfo{"utanet", "Uta-Net", "uta-net.com",
                           "https://www.uta-net.com"};
  if (hostIs("music.youtube.com"))
    return LoginSourceInfo{"ytmusic", "YouTube Music", "music.youtube.com",
                           "https://music.youtube.com"};
  return std::nullopt;
}
bool isLoginWallHtml(const std::string& html) {
  const std::string low = lower(html);
  return low.find("type=\"password\"") != std::string::npos ||
         low.find("type='password'") != std::string::npos ||
         low.find("type=password") != std::string::npos;
}
bool shouldOfferLogin(const LoginGateInput& in) {
  if (in.hasText || in.restrictedKind) return false;
  if (!in.directTried || !in.backupTriedOrUnavailable) return false;
  return in.loginWall || in.knownLoginSource || in.statusCode == 401 ||
         in.statusCode == 403;
}
}  // namespace lyriccore
