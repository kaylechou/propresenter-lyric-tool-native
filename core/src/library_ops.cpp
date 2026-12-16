#include "lyriccore/library_ops.hpp"
#include "lyriccore/utf8.hpp"
#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <unordered_map>
#include <utility>
namespace lyriccore {
namespace {
#include "s2t_table.inc"
#include "opencc_data.inc"
// 简繁转换与 Electron wmToTrad/wmToSimp 同序（index.html L5412 起）：
//   1) 短语层：WM_S2T_PHRASES（717 条，2-4 字）最长优先单遍，命中整段
//      发出不再过单字表；未命中退 WM_ST_PAIRS 单字表；转繁裸「干」守卫
//      不转（只在短语里分乾/幹/干）。转简短语表为反向表（首写胜）。
//   2) OpenCC 层（cn<->tw 台湾口径，非香港）：转繁 =
//      [STCharacters+STPhrases] 后 [TWVariants]；转简 =
//      [TWVariantsRev+TWVariantsRevPhrases] 后 [TSCharacters+TSPhrases]；
//      每段最长匹配单遍，后载词表覆盖先载（opencc-js Trie 语义）。
//   3) 合并 wmMergeConvert：短语层改过的位置保短语结果，未改位置取
//      OpenCC 补齐（请/诞等字表缺字由此来），裸「干」保原字；
//      两边与原文码点数不一致时退回短语层结果。
// 搜索变体（searchVariants）与转简/转繁按钮同走 toTraditional/toSimplified。
using Cps = std::vector<char32_t>;
struct Dict {
  std::unordered_map<std::string, std::string> map;
  std::unordered_map<char32_t, int> starterMax;  // 首字 -> 最长键长（码点）
};
void dictAdd(Dict& d, const std::string& key, const std::string& val,
             bool firstWins) {
  if (firstWins && d.map.count(key)) return;
  d.map[key] = val;
  Cps kc = decodeUtf8(key);
  if (!kc.empty()) {
    int& m = d.starterMax[kc[0]];
    m = std::max(m, static_cast<int>(kc.size()));
  }
}
void dictLoad(Dict& d, const char* data, bool reverse = false,
              bool firstWins = false) {
  std::string s(data);
  size_t pos = 0;
  while (pos < s.size()) {
    size_t bar = s.find('|', pos);
    std::string e = s.substr(pos, bar == std::string::npos
                                       ? std::string::npos
                                       : bar - pos);
    size_t sp = e.find(' ');
    if (sp != std::string::npos)
      dictAdd(d, reverse ? e.substr(sp + 1) : e.substr(0, sp),
              reverse ? e.substr(0, sp) : e.substr(sp + 1), firstWins);
    if (bar == std::string::npos) break;
    pos = bar + 1;
  }
}
struct Tables {
  std::unordered_map<char32_t, char32_t> charS2t, charT2s;
  Dict phraseS2t, phraseT2s;
  Dict ocS2tStage1, ocS2tStage2, ocT2sStage1, ocT2sStage2;
  Tables() {
    for (auto& p : kS2tPairs) {
      Cps a = decodeUtf8(p.first), b = decodeUtf8(p.second);
      if (!a.empty() && !b.empty()) charS2t[a[0]] = b[0];
    }
    for (auto& p : kT2sPairs) {
      Cps a = decodeUtf8(p.first), b = decodeUtf8(p.second);
      if (!a.empty() && !b.empty()) charT2s[a[0]] = b[0];
    }
    dictLoad(phraseS2t, kWmS2tPhrases);
    dictLoad(phraseT2s, kWmS2tPhrases, /*reverse=*/true, /*firstWins=*/true);
    dictLoad(ocS2tStage1, kOcSTCharacters);
    dictLoad(ocS2tStage1, kOcSTPhrases);
    dictLoad(ocS2tStage2, kOcTWVariants);
    dictLoad(ocT2sStage1, kOcTWVariantsRev);
    dictLoad(ocT2sStage1, kOcTWVariantsRevPhrases);
    dictLoad(ocT2sStage2, kOcTSCharacters);
    dictLoad(ocT2sStage2, kOcTSPhrases);
  }
};
const Tables& tables() {
  static const Tables t;
  return t;
}
// 最长匹配单遍（opencc-js Trie.convert）；minLen=2 时为短语层口径。
Cps dictConvert(const Cps& in, const Dict& d, int minLen,
                const std::unordered_map<char32_t, char32_t>* charMap,
                bool guardDry) {
  Cps out;
  size_t i = 0;
  while (i < in.size()) {
    int maxL = 0;
    auto sit = d.starterMax.find(in[i]);
    if (sit != d.starterMax.end()) maxL = sit->second;
    bool hit = false;
    for (int len = std::min(maxL, static_cast<int>(in.size() - i));
         len >= minLen; --len) {
      auto it = d.map.find(encodeUtf8(
          Cps(in.begin() + i, in.begin() + i + len)));
      if (it != d.map.end()) {
        Cps v = decodeUtf8(it->second);
        out.insert(out.end(), v.begin(), v.end());
        i += static_cast<size_t>(len);
        hit = true;
        break;
      }
    }
    if (hit) continue;
    char32_t cp = in[i++];
    if (guardDry && cp == U'干') { out.push_back(cp); continue; }
    if (charMap) {
      auto it = charMap->find(cp);
      if (it != charMap->end()) cp = it->second;
    }
    out.push_back(cp);
  }
  return out;
}
std::string convert(const std::string& text, bool toTrad) {
  const Tables& t = tables();
  Cps in = decodeUtf8(text);
  // 祢守卫（用户 2026-12-16 决定，覆盖 Electron 口径）：祢繁简一致，
  // 转繁不变成禰、转简也不变。转换前把祢掩成未占用的私用区码点，
  // 短语/OpenCC 两层都碰不到，转换后还原；邻字照常转换。
  // （Electron OpenCC 层会把祢转禰，此为有意差异，见 ARCHITECTURE §8。）
  char32_t mask = 0;
  for (char32_t cp : in) {
    if (cp != U'祢') continue;
    if (!mask) {
      mask = 0xE000;
      while (std::find(in.begin(), in.end(), mask) != in.end()) ++mask;
    }
    break;
  }
  if (mask)
    for (char32_t& cp : in)
      if (cp == U'祢') cp = mask;
  auto unmask = [&](std::string out) {
    if (!mask) return out;
    Cps cps = decodeUtf8(out);
    for (char32_t& cp : cps)
      if (cp == mask) cp = U'祢';
    return encodeUtf8(cps);
  };
  Cps phrase = dictConvert(in, toTrad ? t.phraseS2t : t.phraseT2s, 2,
                           toTrad ? &t.charS2t : &t.charT2s, toTrad);
  Cps oc = dictConvert(in, toTrad ? t.ocS2tStage1 : t.ocT2sStage1, 1,
                       nullptr, false);
  oc = dictConvert(oc, toTrad ? t.ocS2tStage2 : t.ocT2sStage2, 1, nullptr,
                   false);
  if (phrase.size() != in.size() || oc.size() != in.size())
    return unmask(encodeUtf8(phrase));
  Cps out;
  for (size_t i = 0; i < in.size(); ++i) {
    if (phrase[i] != in[i]) out.push_back(phrase[i]);
    else if (toTrad && in[i] == U'干') out.push_back(in[i]);
    else out.push_back(oc[i]);
  }
  return unmask(encodeUtf8(out));
}
std::string lowerAscii(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower((unsigned char)c));
  return s;
}
bool contains(const std::string& hay, const std::string& needle) {
  return !needle.empty() && hay.find(needle) != std::string::npos;
}
void flattenRec(const std::vector<CategoryNode>& tree, const std::string& prefix,
                std::vector<FlatCategory>& out) {
  for (const auto& n : tree) {
    std::string path = prefix.empty() ? n.name : prefix + " / " + n.name;
    out.push_back({n.id, n.name, path});
    flattenRec(n.children, path, out);
  }
}
const CategoryNode* findNode(const std::vector<CategoryNode>& tree,
                             const std::string& id) {
  for (const auto& n : tree) {
    if (n.id == id) return &n;
    if (auto* r = findNode(n.children, id)) return r;
  }
  return nullptr;
}
void subtreeIds(const CategoryNode& n, std::set<std::string>& out) {
  out.insert(n.id);
  for (const auto& c : n.children) subtreeIds(c, out);
}
}  // namespace

std::string toSimplified(const std::string& text) { return convert(text, false); }
std::string toTraditional(const std::string& text) { return convert(text, true); }

std::vector<std::string> searchVariants(const std::string& query) {
  std::vector<std::string> out;
  auto add = [&](std::string v) {
    v = trim(v);
    if (!v.empty() && std::find(out.begin(), out.end(), v) == out.end())
      out.push_back(v);
  };
  add(toSimplified(query));
  add(query);
  add(toTraditional(query));
  return out;
}

std::vector<FlatCategory> flattenCategoryTree(
    const std::vector<CategoryNode>& tree) {
  std::vector<FlatCategory> out;
  flattenRec(tree, "", out);
  return out;
}

std::vector<LibSong> searchSongs(const std::vector<LibSong>& songs,
                                 const std::string& query,
                                 const std::vector<CategoryNode>& tree) {
  if (trim(query).empty()) return songs;
  auto flat = flattenCategoryTree(tree);
  std::vector<std::string> variants;
  for (auto& v : searchVariants(query)) variants.push_back(lowerAscii(v));
  // 分类命中集每变体只算一次（分类本身或其祖先名/路径命中，
  // 对齐 ssSearchSongsUpgraded）：此前逐歌逐变体扫全部扁平分类并重复
  // lowerAscii/findNode/subtreeIds，1200 首约 40ms/次（perf-stability 实测）。
  std::vector<std::set<std::string>> hitCats(variants.size());
  for (size_t vi = 0; vi < variants.size(); ++vi) {
    for (auto& fe : flat) {
      if (!contains(lowerAscii(fe.name), variants[vi]) &&
          !contains(lowerAscii(fe.path), variants[vi])) continue;
      const CategoryNode* node = findNode(tree, fe.id);
      if (node) subtreeIds(*node, hitCats[vi]);
    }
  }
  struct Scored { LibSong song; int score; };
  std::vector<Scored> scored;
  for (const auto& s : songs) {
    std::string title = lowerAscii(s.title), artist = lowerAscii(s.artist),
                lyrics = lowerAscii(s.lyrics);
    int best = 0;
    for (size_t vi = 0; vi < variants.size(); ++vi) {
      const auto& v = variants[vi];
      int pen = static_cast<int>(vi) * 5;
      if (contains(title, v)) best = std::max(best, 100 - pen);
      if (contains(artist, v)) best = std::max(best, 85 - pen);
      bool hit = false;
      for (const auto& c : s.categories)
        if (hitCats[vi].count(c)) { hit = true; break; }
      if (hit) best = std::max(best, 75 - pen);
      if (contains(lyrics, v)) best = std::max(best, 50 - pen);
    }
    if (best > 0) scored.push_back({s, best});
  }
  std::stable_sort(scored.begin(), scored.end(),
                   [](const Scored& a, const Scored& b) {
                     if (a.score != b.score) return a.score > b.score;
                     return a.song.updatedAt > b.song.updatedAt;
                   });
  std::vector<LibSong> out;
  for (auto& x : scored) out.push_back(x.song);
  return out;
}

std::vector<LibSong> filterByCategory(const std::vector<LibSong>& songs,
                                      const std::string& catId,
                                      const std::vector<CategoryNode>& tree) {
  std::string c = trim(catId);
  if (c.empty()) return songs;
  std::set<std::string> ids;
  if (auto* node = findNode(tree, c)) subtreeIds(*node, ids);
  else ids.insert(c);
  std::vector<LibSong> out;
  for (const auto& s : songs)
    for (const auto& cat : s.categories)
      if (ids.count(cat)) { out.push_back(s); break; }
  return out;
}

std::string safeFileSegment(const std::string& s) {
  std::string t = trim(s), out;
  const std::string forbidden = "/:*?\"<>|\\";
  for (char32_t cp : decodeUtf8(t)) {
    std::string ch = encodeUtf8(cp);
    if (cp < 32 || (ch.size() == 1 && forbidden.find(ch[0]) != std::string::npos))
      out += "_";
    else out += ch;
  }
  while (!out.empty() && (out.back() == '.' || out.back() == ' '))
    out.pop_back();
  if (out.empty() || out == "." || out == "..") out = "未命名";
  return out;
}

std::vector<std::vector<std::string>> songCategoryPaths(
    const std::vector<CategoryNode>& tree, const LibSong& song) {
  if (song.categories.empty()) return {{}};
  auto flat = flattenCategoryTree(tree);
  std::vector<std::vector<std::string>> out;
  std::set<std::string> seen;
  for (const auto& catId : song.categories) {
    std::vector<std::string> segs;
    for (auto& e : flat) {
      if (e.id != catId) continue;
      size_t pos = 0;
      while (true) {
        size_t p = e.path.find(" / ", pos);
        segs.push_back(safeFileSegment(e.path.substr(
            pos, p == std::string::npos ? std::string::npos : p - pos)));
        if (p == std::string::npos) break;
        pos = p + 3;
      }
      break;
    }
    if (segs.empty()) segs = {safeFileSegment(catId)};
    std::string key;
    for (auto& x : segs) key += x + "/";
    if (!seen.count(key)) { seen.insert(key); out.push_back(segs); }
  }
  return out.empty() ? std::vector<std::vector<std::string>>{{}} : out;
}

std::string folderExtForFormat(const std::string& fmt) {
  if (fmt == "pro") return ".pro";
  if (fmt == "pptx") return ".pptx";
  return ".txt";  // pro6 不做
}

std::vector<FolderPlanFile> libraryFolderPlan(const Library& lib,
                                              const std::string& fmt) {
  std::string ext = folderExtForFormat(fmt);
  std::set<std::string> used;
  std::vector<FolderPlanFile> files;
  for (const auto& song : lib.songs) {
    for (auto& segs : songCategoryPaths(lib.categoryTree, song)) {
      std::string rel;
      for (auto& x : segs) rel += x + "/";
      rel += safeFileSegment(song.title) + ext;
      if (used.count(rel)) {
        size_t dot = rel.rfind('.');
        std::string stem = dot == std::string::npos ? rel : rel.substr(0, dot);
        std::string e = dot == std::string::npos ? "" : rel.substr(dot);
        int n = 2;
        while (used.count(stem + " (" + std::to_string(n) + ")" + e)) ++n;
        rel = stem + " (" + std::to_string(n) + ")" + e;
      }
      used.insert(rel);
      files.push_back({rel, song.id});
    }
  }
  return files;
}
}  // namespace lyriccore
