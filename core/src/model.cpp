#include "lyriccore/model.hpp"
#include "lyriccore/utf8.hpp"
#include <algorithm>
namespace lyriccore {
namespace {
// 段落标记多语言识别（子集；全量规则 Phase 1 对齐 Electron 时补齐并配用例）
const char* kLabels[] = {"主歌","主歌一","主歌二","主歌三","副歌","桥段","桥","前奏","间奏","尾声",
  "Verse","Verse 1","Verse 2","Verse 3","Chorus","Bridge","Pre-Chorus","Intro","Outro","Tag","Ending"};
std::string stripDecor(const std::string& s) {
  std::string t = trim(s);
  // strip surrounding [] 【】 and trailing : ：
  auto cps = decodeUtf8(t);
  auto isOpen = [](char32_t c){ return c=='['||c==0x3010||c=='('||c==0xFF08; };
  auto isClose = [](char32_t c){ return c==']'||c==0x3011||c==')'||c==0xFF09; };
  if (cps.size() >= 2 && isOpen(cps.front()) && isClose(cps.back()))
    cps = std::vector<char32_t>(cps.begin()+1, cps.end()-1);
  while (!cps.empty() && (cps.back()==':'||cps.back()==0xFF1A)) cps.pop_back();
  return trim(encodeUtf8(cps));
}
}
bool isSectionLabel(const std::string& line, std::string* normalized) {
  std::string t = stripDecor(line);
  for (const char* l : kLabels) if (t == l) { if (normalized) *normalized = t; return true; }
  return false;
}
Song parsePlainText(const std::string& text) {
  Song song; Section cur; bool haveCur = false;
  auto flush = [&]{ if (haveCur && (!cur.lines.empty() || !cur.name.empty())) song.sections.push_back(cur); cur = Section{}; haveCur = false; };
  size_t pos = 0;
  while (pos <= text.size()) {
    size_t nl = text.find('\n', pos);
    std::string raw = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
    pos = (nl == std::string::npos) ? text.size() + 1 : nl + 1;
    std::string line = trim(raw);
    if (line.empty()) { flush(); continue; }
    std::string label;
    if (isSectionLabel(line, &label)) { flush(); cur.name = label; haveCur = true; continue; }
    if (!haveCur) { cur = Section{}; haveCur = true; }
    cur.lines.push_back({line});
  }
  flush();
  return song;
}
}
