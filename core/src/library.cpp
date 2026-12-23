#include "lyriccore/library.hpp"
#include "lyriccore/utf8.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <limits>
#include <random>
#include <set>
#include <unordered_map>
#include <unordered_set>
namespace lyriccore {
namespace {

// 小写键：ASCII + 全角拉丁 + Latin-1 + 希腊/西里尔大写段。
// JS toLowerCase 是全 Unicode，此处覆盖常见范围，其余原样（已知差异）。
std::string lowerKey(const std::string& s) {
  auto cps = decodeUtf8(s);
  for (auto& cp : cps) {
    if (cp >= 'A' && cp <= 'Z') cp += 32;
    else if (cp >= 0xFF21 && cp <= 0xFF3A) cp += 32;          // Ａ-Ｚ
    else if (cp >= 0x00C0 && cp <= 0x00DE && cp != 0x00D7) cp += 32;
    else if (cp >= 0x0391 && cp <= 0x03A1) cp += 32;          // Α-Ρ
    else if (cp >= 0x03A3 && cp <= 0x03AB) cp += 32;          // Σ-Ϋ（Σ→σ，非词尾 ς）
    else if (cp >= 0x0410 && cp <= 0x042F) cp += 32;          // А-Я
  }
  return encodeUtf8(cps);
}

// JS Number(x)：缺失（nullptr）→NaN；null→0；bool→1/0；字符串按 JS 规则
// 解析（空串→0、0x/0b/0o、Infinity）；数组 []→0、[x]→Number(x)、其余 NaN；
// 对象→NaN。
double jsNumber(const JsonValue* v) {
  const double nan = std::numeric_limits<double>::quiet_NaN();
  if (!v) return nan;
  switch (v->type) {
    case JsonValue::Type::Null: return 0;
    case JsonValue::Type::Bool: return v->boolValue ? 1 : 0;
    case JsonValue::Type::Number: return v->numberValue;
    case JsonValue::Type::Array:
      if (v->arrayValue.empty()) return 0;
      if (v->arrayValue.size() == 1) return jsNumber(&v->arrayValue[0]);
      return nan;
    case JsonValue::Type::Object: return nan;
    case JsonValue::Type::String: break;
  }
  std::string s = trim(v->stringValue);
  if (s.empty()) return 0;
  if (s == "Infinity" || s == "+Infinity")
    return std::numeric_limits<double>::infinity();
  if (s == "-Infinity") return -std::numeric_limits<double>::infinity();
  // 0x/0b/0o 整数（JS Number 接受，不带符号）
  if (s.size() > 2 && s[0] == '0' &&
      (s[1] == 'x' || s[1] == 'X' || s[1] == 'b' || s[1] == 'B' ||
       s[1] == 'o' || s[1] == 'O')) {
    int base = (s[1] == 'x' || s[1] == 'X') ? 16
               : (s[1] == 'b' || s[1] == 'B') ? 2 : 8;
    double acc = 0;
    for (size_t i = 2; i < s.size(); ++i) {
      char c = s[i];
      int d = (c >= '0' && c <= '9') ? c - '0'
              : (c >= 'a' && c <= 'f') ? c - 'a' + 10
              : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
      if (d < 0 || d >= base) return nan;
      acc = acc * base + d;
    }
    return acc;
  }
  char* end = nullptr;
  double d = std::strtod(s.c_str(), &end);
  if (end != s.c_str() + s.size()) return nan;
  // strtod 接受 inf/nan/十六进制浮点，JS Number 不接受，一律判 NaN
  for (char c : s)
    if ((c >= 'a' && c <= 'z' && c != 'e') ||
        (c >= 'A' && c <= 'Z' && c != 'E'))
      return nan;
  return d;
}

// JS String(x || "")：缺失/null/false/0/NaN/"" → ""；标量转字符串；
// 数组/对象此处返回 ""（JS 会得 "a,b"/"[object Object]"，已知差异，
// 歌库字段不应出现此类值）。
std::string jsStringTruthy(const JsonValue* v) {
  if (!v) return "";
  switch (v->type) {
    case JsonValue::Type::Null: return "";
    case JsonValue::Type::Bool: return v->boolValue ? "true" : "";
    case JsonValue::Type::Number:
      return (v->numberValue == 0 || std::isnan(v->numberValue))
                 ? "" : formatJsNumber(v->numberValue);
    case JsonValue::Type::String: return v->stringValue;
    case JsonValue::Type::Array:
    case JsonValue::Type::Object: return "";
  }
  return "";
}
// JS String(x)，null/缺失→""（歌词口径）：false→"false"，其余同上。
std::string jsStringLyrics(const JsonValue* v) {
  if (!v || v->isNull()) return "";
  if (v->isBool()) return v->boolValue ? "true" : "false";
  if (v->isNumber()) return formatJsNumber(v->numberValue);
  if (v->isString()) return v->stringValue;
  return "";
}

std::string base36(unsigned long long n) {
  static const char* kDigits = "0123456789abcdefghijklmnopqrstuvwxyz";
  if (n == 0) return "0";
  std::string out;
  while (n) { out += kDigits[n % 36]; n /= 36; }
  std::reverse(out.begin(), out.end());
  return out;
}
// Electron 形态 id："cat"/"song" + Date.now().toString(36) + 随机 6 位 36 进制。
std::string defaultId(const std::string& prefix) {
  // thread_local rng：mt19937_64 非线程安全，共享静态实例并发调用是
  // 数据竞争；每线程独立播种。counter 用 atomic 保跨线程唯一性增量。
  thread_local std::mt19937_64 rng(
      std::random_device{}() ^
      static_cast<unsigned long long>(
          std::chrono::steady_clock::now().time_since_epoch().count()));
  static std::atomic<unsigned long long> counter{0};
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch())
                .count();
  unsigned long long r =
      rng() + counter.fetch_add(1, std::memory_order_relaxed) *
                  2654435761ull;
  std::string rand6 = base36(r % 2176782336ull);  // 36^6
  if (rand6.size() < 6) rand6 = std::string(6 - rand6.size(), '0') + rand6;
  return prefix + base36(static_cast<unsigned long long>(ms)) + rand6;
}
// id 生成器：注入回调优先；空/冲突重试，最终加后缀保唯一。
struct IdMaker {
  IdGen gen;
  std::string prefix;
  std::unordered_set<std::string> seen;
  IdMaker(IdGen g, std::string p, std::unordered_set<std::string> s = {})
      : gen(std::move(g)), prefix(std::move(p)), seen(std::move(s)) {}
  std::string next() {
    std::string cand;
    for (int attempt = 0; attempt < 16; ++attempt) {
      cand = gen ? trim(gen()) : "";
      if (cand.empty()) cand = defaultId(prefix);
      if (!seen.count(cand)) { seen.insert(cand); return cand; }
    }
    for (int n = 2;; ++n) {
      std::string c = cand + "-" + std::to_string(n);
      if (!seen.count(c)) { seen.insert(c); return c; }
    }
  }
};

void collectIds(const std::vector<CategoryNode>& tree,
                std::unordered_set<std::string>& out) {
  for (const auto& n : tree) {
    if (!trim(n.id).empty()) out.insert(trim(n.id));
    collectIds(n.children, out);
  }
}
// 分类名→id：精确名与小写名各一张表，DFS 首个命中为准。
struct NameMaps {
  std::unordered_map<std::string, std::string> exact;
  std::unordered_map<std::string, std::string> lower;
  void add(const CategoryNode& n) {
    if (!exact.count(n.name)) exact[n.name] = n.id;
    std::string lk = lowerKey(n.name);
    if (!lower.count(lk)) lower[lk] = n.id;
  }
  void build(const std::vector<CategoryNode>& tree) {
    for (const auto& n : tree) { add(n); build(n.children); }
  }
  // 命中返回 id，否则空串（id 本身恒非空，空串即未命中）。
  std::string lookup(const std::string& name) const {
    auto it = exact.find(name);
    if (it != exact.end()) return it->second;
    auto it2 = lower.find(lowerKey(name));
    return it2 != lower.end() ? it2->second : "";
  }
};

std::string nowIsoUtc() {
  auto now = std::chrono::system_clock::now();
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                now.time_since_epoch()).count();
  std::time_t t = static_cast<std::time_t>(ms / 1000);
  std::tm tm{};
#if defined(_WIN32)
  gmtime_s(&tm, &t);
#else
  gmtime_r(&t, &tm);
#endif
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ",
                tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
                tm.tm_min, tm.tm_sec, static_cast<int>(ms % 1000));
  return buf;
}

// 歌曲 → JSON 对象（categories 由调用方决定 id 形态或名形态）。
// 字段序 id/title/artist/lyrics/categories/updatedAt/themes/titleStyles/
// titlePage（后两字段清洗后为空则不写）；themes 恒写。
JsonValue songToJson(const LibSong& song,
                     const std::vector<std::string>& categories) {
  JsonValue cats = JsonValue::makeArray();
  for (const auto& c : categories) cats.arrayValue.push_back(JsonValue(c));
  JsonValue themes = JsonValue::makeArray();
  for (const auto& t : cleanThemes(song.themes)) {
    themes.arrayValue.push_back(JsonValue::makeObject({
        {"page", JsonValue(t.page)},
        {"themeId", JsonValue(t.themeId)},
        {"themeName", JsonValue(t.themeName)},
    }));
  }
  JsonValue obj = JsonValue::makeObject({
      {"id", JsonValue(song.id)},
      {"title", JsonValue(song.title)},
      {"artist", JsonValue(song.artist)},
      {"lyrics", JsonValue(song.lyrics)},
      {"categories", std::move(cats)},
      {"updatedAt", JsonValue(song.updatedAt)},
      {"themes", std::move(themes)},
  });
  if (song.titleStyles) {
    if (auto styles = cleanTitleStyles(*song.titleStyles)) {
      JsonValue so = JsonValue::makeObject();
      if (styles->para) so.set("para", *styles->para);
      if (styles->trPara) so.set("trPara", *styles->trPara);
      if (!styles->units.empty()) {
        JsonValue units = JsonValue::makeObject();
        for (const auto& kv : styles->units) units.set(kv.first, kv.second);
        so.set("units", std::move(units));
      }
      obj.set("titleStyles", std::move(so));
    }
  }
  if (song.titlePage) {
    if (auto page = cleanTitlePage(*song.titlePage)) {
      obj.set("titlePage", JsonValue::makeObject({
                               {"trans", JsonValue(page->trans)},
                               {"py", JsonValue(page->py)},
                               {"lang", JsonValue(page->lang)},
                               {"showTr", JsonValue(page->showTr)},
                               {"showPy", JsonValue(page->showPy)},
                           }));
    }
  }
  return obj;
}
JsonValue treeToJson(const std::vector<CategoryNode>& tree) {
  JsonValue arr = JsonValue::makeArray();
  for (const auto& n : tree) {
    arr.arrayValue.push_back(JsonValue::makeObject({
        {"id", JsonValue(n.id)},
        {"name", JsonValue(n.name)},
        {"children", treeToJson(n.children)},
    }));
  }
  return arr;
}
}  // namespace

bool operator==(const CategoryNode& a, const CategoryNode& b) {
  return a.id == b.id && a.name == b.name && a.children == b.children;
}
bool operator==(const ThemeAssign& a, const ThemeAssign& b) {
  return a.page == b.page && a.themeId == b.themeId &&
         a.themeName == b.themeName;
}
bool operator==(const TitlePage& a, const TitlePage& b) {
  return a.trans == b.trans && a.py == b.py && a.lang == b.lang &&
         a.showTr == b.showTr && a.showPy == b.showPy;
}
bool operator==(const TitleStyles& a, const TitleStyles& b) {
  return a.para == b.para && a.trPara == b.trPara && a.units == b.units;
}
bool operator==(const LibSong& a, const LibSong& b) {
  return a.id == b.id && a.title == b.title && a.artist == b.artist &&
         a.lyrics == b.lyrics && a.categories == b.categories &&
         a.updatedAt == b.updatedAt && a.themes == b.themes &&
         a.titlePage == b.titlePage && a.titleStyles == b.titleStyles;
}
bool operator==(const Library& a, const Library& b) {
  return a.version == b.version && a.categories == b.categories &&
         a.categoryTree == b.categoryTree && a.songs == b.songs;
}

// ---- 清洗 ------------------------------------------------------------------
std::vector<ThemeAssign> cleanThemes(std::vector<ThemeAssign> themes) {
  std::vector<ThemeAssign> out;
  std::set<std::pair<long long, std::string>> seen;
  for (auto& t : themes) {
    t.themeId = trim(t.themeId);
    if (t.themeId.empty() || t.page < 0) continue;
    t.themeName = trim(t.themeName);
    if (t.themeName.empty()) t.themeName = t.themeId;
    if (!seen.insert({t.page, t.themeId}).second) continue;
    out.push_back(std::move(t));
  }
  std::stable_sort(out.begin(), out.end(),
                   [](const ThemeAssign& a, const ThemeAssign& b) {
                     return a.page < b.page;
                   });
  return out;
}
std::vector<ThemeAssign> cleanThemes(const JsonValue& raw) {
  if (!raw.isArray()) return {};
  std::vector<ThemeAssign> list;
  for (const auto& item : raw.arrayValue) {
    if (!item.isObject()) continue;
    double page = jsNumber(item.find("page"));
    // page 有限>=0 取整；超 long long 范围的页号无意义，丢弃该项
    if (!std::isfinite(page) || page < 0 || page > 4.0e18) continue;
    ThemeAssign t;
    t.page = static_cast<long long>(std::floor(page));
    t.themeId = jsStringTruthy(item.find("themeId"));
    t.themeName = jsStringTruthy(item.find("themeName"));
    list.push_back(std::move(t));
  }
  return cleanThemes(std::move(list));
}
std::optional<TitlePage> cleanTitlePage(const TitlePage& page) {
  if (page.trans.empty() && page.py.empty()) return std::nullopt;
  return page;
}
std::optional<TitlePage> cleanTitlePage(const JsonValue& raw) {
  if (!raw.isObject()) return std::nullopt;
  TitlePage p;
  p.trans = jsStringTruthy(raw.find("trans"));
  p.py = jsStringTruthy(raw.find("py"));
  p.lang = jsStringTruthy(raw.find("lang"));
  const JsonValue* showTr = raw.find("showTr");
  const JsonValue* showPy = raw.find("showPy");
  p.showTr = !(showTr && showTr->isBool() && !showTr->boolValue);
  p.showPy = !(showPy && showPy->isBool() && !showPy->boolValue);
  return cleanTitlePage(p);
}
namespace {
const char* const kTitleUnitKeys[] = {"title:0", "title:1", "title:2:tr:0",
                                      "title:3:py"};
}  // namespace
std::optional<TitleStyles> cleanTitleStyles(const TitleStyles& styles) {
  TitleStyles out;
  if (styles.para && styles.para->isObject()) out.para = styles.para;
  if (styles.trPara && styles.trPara->isObject()) out.trPara = styles.trPara;
  for (const char* key : kTitleUnitKeys) {
    for (const auto& kv : styles.units) {
      if (kv.first == key && kv.second.isArray()) {
        out.units.emplace_back(key, kv.second);
        break;
      }
    }
  }
  if (out.empty()) return std::nullopt;
  return out;
}
std::optional<TitleStyles> cleanTitleStyles(const JsonValue& raw) {
  if (!raw.isObject()) return std::nullopt;
  TitleStyles out;
  if (const JsonValue* para = raw.find("para"); para && para->isObject())
    out.para = *para;
  if (const JsonValue* tr = raw.find("trPara"); tr && tr->isObject())
    out.trPara = *tr;
  if (const JsonValue* units = raw.find("units"); units && units->isObject()) {
    for (const char* key : kTitleUnitKeys) {
      if (const JsonValue* v = units->find(key); v && v->isArray())
        out.units.emplace_back(key, *v);
    }
  }
  if (out.empty()) return std::nullopt;
  return out;
}
std::optional<LibSong> cleanSong(const LibSong& song) {
  LibSong out = song;
  out.id = trim(song.id);
  out.title = trim(song.title);
  if (out.id.empty() || out.title.empty()) return std::nullopt;
  out.artist = trim(song.artist);
  // lyrics 不 trim
  std::vector<std::string> cats;
  for (const auto& c : song.categories) {
    std::string t = trim(c);
    if (!t.empty() && std::find(cats.begin(), cats.end(), t) == cats.end())
      cats.push_back(t);
  }
  out.categories = std::move(cats);
  out.updatedAt =
      (std::isfinite(song.updatedAt) && song.updatedAt > 0) ? song.updatedAt : 0;
  out.themes = cleanThemes(song.themes);
  out.titlePage = song.titlePage ? cleanTitlePage(*song.titlePage)
                                 : std::nullopt;
  out.titleStyles = song.titleStyles ? cleanTitleStyles(*song.titleStyles)
                                     : std::nullopt;
  return out;
}
std::optional<LibSong> cleanSong(const JsonValue& raw) {
  if (!raw.isObject()) return std::nullopt;
  LibSong song;
  song.id = trim(jsStringTruthy(raw.find("id")));
  song.title = trim(jsStringTruthy(raw.find("title")));
  if (song.id.empty() || song.title.empty()) return std::nullopt;
  song.artist = trim(jsStringTruthy(raw.find("artist")));
  song.lyrics = jsStringLyrics(raw.find("lyrics"));
  if (const JsonValue* cats = raw.find("categories");
      cats && cats->isArray()) {
    for (const auto& c : cats->arrayValue) {
      std::string t = trim(jsStringTruthy(&c));
      if (!t.empty() &&
          std::find(song.categories.begin(), song.categories.end(), t) ==
              song.categories.end())
        song.categories.push_back(t);
    }
  }
  double updated = jsNumber(raw.find("updatedAt"));
  song.updatedAt = (std::isfinite(updated) && updated > 0) ? updated : 0;
  if (const JsonValue* themes = raw.find("themes"))
    song.themes = cleanThemes(*themes);
  if (const JsonValue* tp = raw.find("titlePage"))
    song.titlePage = cleanTitlePage(*tp);
  if (const JsonValue* ts = raw.find("titleStyles"))
    song.titleStyles = cleanTitleStyles(*ts);
  return song;
}
namespace {
std::vector<CategoryNode> cleanNodes(std::vector<CategoryNode> nodes,
                                     IdMaker& maker) {
  std::vector<CategoryNode> out;
  std::unordered_set<std::string> siblingNames;
  for (auto& n : nodes) {
    std::string name = trim(n.name);
    if (name.empty()) continue;  // 空名整节点（含子树）丢弃
    if (!siblingNames.insert(lowerKey(name)).second) continue;  // 同级同名留首个
    CategoryNode node;
    node.name = name;
    node.id = trim(n.id);
    if (node.id.empty()) node.id = maker.next();
    node.children = cleanNodes(std::move(n.children), maker);
    out.push_back(std::move(node));
  }
  return out;
}
CategoryNode nodeFromJson(const JsonValue& raw) {
  CategoryNode node;
  if (!raw.isObject()) return node;  // 空名，后续清洗丢弃
  node.id = jsStringTruthy(raw.find("id"));
  node.name = jsStringTruthy(raw.find("name"));
  if (const JsonValue* children = raw.find("children");
      children && children->isArray())
    for (const auto& c : children->arrayValue)
      node.children.push_back(nodeFromJson(c));
  return node;
}
}  // namespace
std::vector<CategoryNode> cleanTree(std::vector<CategoryNode> tree,
                                    const IdGen& gen) {
  std::unordered_set<std::string> seen;
  collectIds(tree, seen);
  IdMaker maker(gen, "cat", std::move(seen));
  return cleanNodes(std::move(tree), maker);
}
std::vector<CategoryNode> cleanTree(const JsonValue& raw, const IdGen& gen) {
  if (!raw.isArray()) return {};
  std::vector<CategoryNode> nodes;
  for (const auto& item : raw.arrayValue) nodes.push_back(nodeFromJson(item));
  return cleanTree(std::move(nodes), gen);
}
std::vector<CategoryNode> migrateFlatCategories(
    const std::vector<std::string>& names, const IdGen& gen) {
  std::vector<CategoryNode> nodes;
  for (const auto& name : names) nodes.push_back(CategoryNode{"", name, {}});
  return cleanTree(std::move(nodes), gen);
}
std::vector<std::string> flattenCategories(
    const std::vector<CategoryNode>& tree) {
  std::vector<std::string> out;
  std::function<void(const std::vector<CategoryNode>&)> walk =
      [&](const std::vector<CategoryNode>& nodes) {
        for (const auto& n : nodes) {
          if (std::find(out.begin(), out.end(), n.name) == out.end())
            out.push_back(n.name);
          walk(n.children);
        }
      };
  walk(tree);
  return out;
}

// ---- 归一化 / 导入 / 导出 ----------------------------------------------------
Library normalizeLibrary(Library lib, const IdGen& gen) {
  lib.version = 2;
  lib.categoryTree = cleanTree(std::move(lib.categoryTree), gen);
  std::vector<LibSong> songs;
  for (const auto& s : lib.songs)
    if (auto cleaned = cleanSong(s)) songs.push_back(std::move(*cleaned));
  lib.songs = std::move(songs);
  // 分类名→id：已是树中 id 保留；是分类名映射；未知名字顶层新建
  std::unordered_set<std::string> ids;
  collectIds(lib.categoryTree, ids);
  NameMaps names;
  names.build(lib.categoryTree);
  IdMaker maker(gen, "cat", ids);
  for (auto& song : lib.songs) {
    std::vector<std::string> mapped;
    for (const auto& ref : song.categories) {
      std::string id;
      if (ids.count(ref)) {
        id = ref;
      } else if (std::string byName = names.lookup(ref); !byName.empty()) {
        id = byName;
      } else {
        CategoryNode node{maker.next(), ref, {}};
        id = node.id;
        ids.insert(id);
        names.add(node);
        lib.categoryTree.push_back(std::move(node));
      }
      if (std::find(mapped.begin(), mapped.end(), id) == mapped.end())
        mapped.push_back(id);
    }
    song.categories = std::move(mapped);
  }
  lib.categories = flattenCategories(lib.categoryTree);
  return lib;
}
namespace {
// raw 建树口径：categoryTree 是数组则清洗，否则由 categories 名表迁移。
std::vector<CategoryNode> treeFromRaw(const JsonValue& raw, const IdGen& gen) {
  if (const JsonValue* tree = raw.find("categoryTree");
      tree && tree->isArray())
    return cleanTree(*tree, gen);
  std::vector<std::string> names;
  if (const JsonValue* cats = raw.find("categories");
      cats && cats->isArray())
    for (const auto& c : cats->arrayValue) names.push_back(jsStringTruthy(&c));
  return migrateFlatCategories(names, gen);
}
}  // namespace
Library normalizeLibrary(const JsonValue& raw, const IdGen& gen) {
  if (!raw.isObject()) return Library{};
  Library lib;
  lib.categoryTree = treeFromRaw(raw, gen);
  if (const JsonValue* songs = raw.find("songs"); songs && songs->isArray())
    for (const auto& s : songs->arrayValue)
      if (auto cleaned = cleanSong(s)) lib.songs.push_back(std::move(*cleaned));
  return normalizeLibrary(std::move(lib), gen);
}
ImportResult parseImport(const std::string& text, const IdGen& gen) {
  ImportResult result;
  std::string error;
  auto parsed = parseJson(text, &error);
  if (!parsed) { result.error = error; return result; }
  if (!parsed->isObject()) {
    result.error = "歌库文件格式无效：顶层须为对象";
    return result;
  }
  const JsonValue* version = parsed->find("version");
  // 无 version 视为 v1 宽容读入（迁移口径，导出恒写 2；Electron
  // libParseImport 对无 version 拒绝，此为 Qt 侧有意放宽，不影响互通）。
  if (version &&
      (!version->isNumber() || !std::isfinite(version->numberValue) ||
       version->numberValue < 1)) {
    result.error = "歌库版本无效";
    return result;
  }
  if (version && version->numberValue > 2) {
    result.error = "歌库版本比本工具新，请升级工具后导入";
    return result;
  }
  const JsonValue* songs = parsed->find("songs");
  if (!songs || !songs->isArray()) {
    result.error = "歌库文件格式无效：songs 须为数组";
    return result;
  }
  Library lib;
  lib.categoryTree = treeFromRaw(*parsed, gen);
  for (const auto& s : songs->arrayValue) {
    if (auto cleaned = cleanSong(s))
      lib.songs.push_back(std::move(*cleaned));
    else
      ++result.invalid;
  }
  result.library = normalizeLibrary(std::move(lib), gen);
  result.ok = true;
  return result;
}
JsonValue defaultForwardNote() {
  return JsonValue::makeObject(
      {{"zh-CN", JsonValue("公开链接一经转发即难以收回。")}});
}
std::string serializeLibrary(const Library& lib,
                             const std::string& exportedAtIso,
                             const JsonValue& forwardNote) {
  JsonValue cats = JsonValue::makeArray();
  for (const auto& c : lib.categories) cats.arrayValue.push_back(JsonValue(c));
  JsonValue songs = JsonValue::makeArray();
  JsonValue manifestSongs = JsonValue::makeArray();
  for (const auto& s : lib.songs) {
    songs.arrayValue.push_back(songToJson(s, s.categories));
    manifestSongs.arrayValue.push_back(JsonValue::makeObject({
        {"title", JsonValue(s.title)},
        {"artist", JsonValue(s.artist)},
        {"updatedAt", JsonValue(s.updatedAt)},
    }));
  }
  JsonValue payload = JsonValue::makeObject({
      {"version", JsonValue(2)},
      {"exportedAt",
       JsonValue(exportedAtIso.empty() ? nowIsoUtc() : exportedAtIso)},
      {"categoryTree", treeToJson(lib.categoryTree)},
      {"categories", std::move(cats)},
      {"songs", std::move(songs)},
      {"shareManifest", JsonValue::makeObject({
                            {"count", JsonValue(static_cast<long long>(
                                          lib.songs.size()))},
                            {"songs", std::move(manifestSongs)},
                            {"forwardNote", forwardNote},
                        })},
  });
  return stringifyJson(payload, 2);
}

// ---- 合并 / 保存 -------------------------------------------------------------
MergeByIdResult mergeById(std::vector<LibSong>& dst,
                          const std::vector<LibSong>& src) {
  MergeByIdResult result;
  std::unordered_set<std::string> ids;
  for (const auto& s : dst) ids.insert(s.id);
  for (const auto& s : src) {
    if (ids.count(s.id)) { ++result.skipped; continue; }
    ids.insert(s.id);
    dst.push_back(s);
    ++result.added;
  }
  return result;
}
namespace {
void mergeLevel(std::vector<CategoryNode>& dst,
                const std::vector<CategoryNode>& src, IdMaker& maker,
                std::unordered_set<std::string>& dstIds,
                std::map<std::string, std::string>& idMap) {
  for (const auto& srcNode : src) {
    std::string name = trim(srcNode.name);
    if (name.empty()) continue;
    std::string srcId = trim(srcNode.id);
    size_t found = dst.size();
    for (size_t i = 0; i < dst.size(); ++i)
      if (lowerKey(trim(dst[i].name)) == lowerKey(name)) { found = i; break; }
    if (found < dst.size()) {  // 同级同名合并，递归合并子级
      if (!srcId.empty() && srcId != dst[found].id) idMap[srcId] = dst[found].id;
      mergeLevel(dst[found].children, srcNode.children, maker, dstIds, idMap);
      continue;
    }
    CategoryNode node;
    node.name = name;
    node.id = srcId;
    if (node.id.empty() || dstIds.count(node.id)) {  // 空 id 生成 / id 冲突换新
      std::string fresh = maker.next();
      if (!srcId.empty()) idMap[srcId] = fresh;
      node.id = fresh;
    }
    dstIds.insert(node.id);
    dst.push_back(std::move(node));
    mergeLevel(dst.back().children, srcNode.children, maker, dstIds, idMap);
  }
}
}  // namespace
std::map<std::string, std::string> mergeTree(std::vector<CategoryNode>& dst,
                                             const std::vector<CategoryNode>& src,
                                             const IdGen& gen) {
  std::unordered_set<std::string> dstIds, seen;
  collectIds(dst, dstIds);
  seen = dstIds;
  collectIds(src, seen);  // 生成的新 id 也不与 incoming 既有 id 相撞
  IdMaker maker(gen, "cat", std::move(seen));
  std::map<std::string, std::string> idMap;
  mergeLevel(dst, src, maker, dstIds, idMap);
  return idMap;
}
ImportMergeResult mergeImport(Library& dst, const Library& src,
                              const IdGen& gen) {
  ImportMergeResult result;
  result.idMap = mergeTree(dst.categoryTree, src.categoryTree, gen);
  std::vector<LibSong> incoming = src.songs;
  for (auto& song : incoming)
    for (auto& ref : song.categories) {
      auto it = result.idMap.find(ref);
      if (it != result.idMap.end()) ref = it->second;
    }
  MergeByIdResult merged = mergeById(dst.songs, incoming);
  result.added = merged.added;
  result.skipped = merged.skipped;
  dst = normalizeLibrary(std::move(dst), gen);
  return result;
}
std::string upsertSong(std::vector<LibSong>& songs, const LibSong& draft,
                       const IdGen& gen) {
  std::string title = trim(draft.title);
  if (title.empty()) return "";
  std::string artist = trim(draft.artist);
  for (auto& song : songs) {
    if (lowerKey(trim(song.title)) == lowerKey(title) &&
        lowerKey(trim(song.artist)) == lowerKey(artist)) {
      // 同一首：更新歌词/时间/主题/歌名页，保留 id、categories、原写法
      song.lyrics = draft.lyrics;
      if (std::isfinite(draft.updatedAt) && draft.updatedAt > 0)
        song.updatedAt = draft.updatedAt;
      song.themes = cleanThemes(draft.themes);
      song.titlePage = draft.titlePage ? cleanTitlePage(*draft.titlePage)
                                       : std::nullopt;
      song.titleStyles = draft.titleStyles
                             ? cleanTitleStyles(*draft.titleStyles)
                             : std::nullopt;
      return song.id;
    }
  }
  LibSong song;
  std::unordered_set<std::string> ids;
  for (const auto& s : songs) ids.insert(s.id);
  song.id = trim(draft.id);
  if (song.id.empty() || ids.count(song.id)) {
    IdMaker maker(gen, "song", std::move(ids));
    song.id = maker.next();
  }
  song.title = title;
  song.artist = artist;
  song.lyrics = draft.lyrics;
  song.categories = {};  // 新歌无分类（同 Electron）
  song.updatedAt =
      (std::isfinite(draft.updatedAt) && draft.updatedAt > 0) ? draft.updatedAt : 0;
  song.themes = cleanThemes(draft.themes);
  song.titlePage = draft.titlePage ? cleanTitlePage(*draft.titlePage)
                                   : std::nullopt;
  song.titleStyles = draft.titleStyles ? cleanTitleStyles(*draft.titleStyles)
                                       : std::nullopt;
  songs.push_back(song);
  return song.id;
}

// ---- 同步/分享形态与去重哈希 ---------------------------------------------------
// ssNormLyrics（Electron index.html L26210-L26224）/ ssLyrHash（L26225-L26237）
// 原文参数：h1 初值 2166136261（=0x811c9dc5），逐 UTF-16 码元 charCodeAt
// （L26231）h1 = imul(h1 ^ c, 16777619)（=0x01000193，FNV-1a，L26232）；
// h2 初值 5381，h2 = (h2 * 33) ^ c（异或、非相加，L26233）；
// 输出 hex(h1) + hex(h2)，各 8 位小写零填充（L26235-L26236）；
// 正规化后为空返回 null（此处 ""，L26227）。
std::string normLyrics(const std::string& lyrics) {
  std::string unified;
  for (size_t i = 0; i < lyrics.size(); ++i) {
    if (lyrics[i] == '\r') {
      unified += '\n';
      if (i + 1 < lyrics.size() && lyrics[i + 1] == '\n') ++i;
    } else {
      unified += lyrics[i];
    }
  }
  // 逐行 JS trim（L26217）：空白集为 JS \s 全集，非 utf8.hpp trim 的子集。
  auto jsTrim = [](const std::string& s) {
    auto cps = decodeUtf8(s);
    auto ws = [](char32_t c) {
      return c == ' ' || c == '\t' || c == '\n' || c == 0x0B || c == 0x0C ||
             c == '\r' || c == 0x00A0 || c == 0x1680 ||
             (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 ||
             c == 0x202F || c == 0x205F || c == 0x3000 || c == 0xFEFF;
    };
    size_t b = 0, e = cps.size();
    while (b < e && ws(cps[b])) ++b;
    while (e > b && ws(cps[e - 1])) --e;
    return encodeUtf8(std::vector<char32_t>(cps.begin() + b, cps.begin() + e));
  };
  std::vector<std::string> lines;
  size_t start = 0;
  while (true) {
    size_t nl = unified.find('\n', start);
    std::string line = jsTrim(unified.substr(
        start, nl == std::string::npos ? std::string::npos : nl - start));
    if (!line.empty() || (!lines.empty() && !lines.back().empty()))
      lines.push_back(line);  // 去首尾空行、连续空行折一
    if (nl == std::string::npos) break;
    start = nl + 1;
  }
  while (!lines.empty() && lines.back().empty()) lines.pop_back();
  std::string out;
  for (size_t i = 0; i < lines.size(); ++i) {
    if (i) out += '\n';
    out += lines[i];
  }
  return out;
}
std::string lyricsHash(const std::string& lyrics) {
  std::string norm = normLyrics(lyrics);
  if (norm.empty()) return "";
  // 按 JS charCodeAt 口径逐 UTF-16 码元（星平面走代理对两码元）：
  // h1 FNV-1a、h2 djb2 异或版，参数出处见 normLyrics 上方注释。
  uint32_t fnv = 2166136261u;  // L26228
  uint32_t djb = 5381u;        // L26229
  auto feed = [&](uint32_t unit) {
    fnv = (fnv ^ unit) * 16777619u;  // L26232 Math.imul(h1 ^ c, 16777619)
    djb = (djb * 33u) ^ unit;        // L26233 ((h2 * 33) ^ c)，异或非相加
  };
  for (char32_t cp : decodeUtf8(norm)) {
    if (cp < 0x10000) {
      feed(cp);
    } else {
      cp -= 0x10000;
      feed(0xD800 + (cp >> 10));
      feed(0xDC00 + (cp & 0x3FF));
    }
  }
  char buf[17];
  std::snprintf(buf, sizeof(buf), "%08x%08x", fnv, djb);
  return buf;
}
JsonValue songFileObj(const LibSong& song,
                      const std::vector<CategoryNode>& tree) {
  std::unordered_map<std::string, std::string> nameById;
  std::function<void(const std::vector<CategoryNode>&)> walk =
      [&](const std::vector<CategoryNode>& nodes) {
        for (const auto& n : nodes) {
          if (!nameById.count(n.id)) nameById[n.id] = n.name;
          walk(n.children);
        }
      };
  walk(tree);
  std::vector<std::string> names;
  for (const auto& id : song.categories) {
    auto it = nameById.find(id);
    if (it != nameById.end() &&
        std::find(names.begin(), names.end(), it->second) == names.end())
      names.push_back(it->second);
  }
  return songToJson(song, names);
}
JsonValue songFileObj(const LibSong& song, const Library& lib) {
  return songFileObj(song, lib.categoryTree);
}
std::optional<LibSong> songFromRemote(const JsonValue& raw,
                                     std::vector<CategoryNode>& tree,
                                     const IdGen& gen) {
  auto song = cleanSong(raw);
  if (!song) return std::nullopt;  // 无效歌曲不触碰分类树
  NameMaps names;
  names.build(tree);
  std::unordered_set<std::string> ids;
  collectIds(tree, ids);
  IdMaker maker(gen, "cat", std::move(ids));
  std::vector<std::string> mapped;
  for (const auto& ref : song->categories) {  // 此处 ref 是分类名
    std::string id = names.lookup(ref);
    if (id.empty()) {  // 未知名字新建顶层分类
      CategoryNode node{maker.next(), ref, {}};
      id = node.id;
      names.add(node);
      tree.push_back(std::move(node));
    }
    if (std::find(mapped.begin(), mapped.end(), id) == mapped.end())
      mapped.push_back(id);
  }
  song->categories = std::move(mapped);
  return song;
}
std::optional<LibSong> songFromRemote(const JsonValue& raw, Library& lib,
                                     const IdGen& gen) {
  auto song = songFromRemote(raw, lib.categoryTree, gen);
  if (song) lib.categories = flattenCategories(lib.categoryTree);
  return song;
}
}  // namespace lyriccore
