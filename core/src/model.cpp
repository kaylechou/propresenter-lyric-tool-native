#include "lyriccore/model.hpp"
#include "lyriccore/utf8.hpp"
#include <algorithm>
namespace lyriccore {
namespace {
// 段落标记全表（2026-12-16 真机反馈：桥段三/结尾被当歌词、每页全标副歌）。
// 中英常见歌曲结构 + 可选序号（一~九/十/1-9/A/B），带【】[]()（）：: 等写法。
const char* kBaseLabels[] = {
  // 中文
  "副歌预热","预副歌","前副歌","导歌","主歌","副歌","桥段","桥","前奏","序曲",
  "间奏","尾奏","尾声","结尾","尾句","独唱","合唱","说唱","吟唱","呼喊",
  "敬拜段","自由敬拜","敬拜","宣告","回应","即兴","重复","副段","段落",
  "升调","转调","乐器独奏","吉他独奏","钢琴独奏","鼓独奏","人声","齐唱",
  "领唱","和声","朗诵","读经","祷告","祝福",
  // 英文（小写比较）
  "pre-chorus","prechorus","pre chorus","post-chorus","postchorus",
  "verse","chorus","refrain","bridge","intro","interlude","outro","tag",
  "ending","coda","hook","solo","rap","chant","shout","worship","breakdown",
  "build","drop","instrumental","vamp","turnaround","modulation","key change",
  "spontaneous","free worship","declaration","response",
  "aメロ","bメロ","cメロ","サビ","コーラス","ブリッジ","イントロ","アウトロ","間奏",
  "벌스","프리코러스","후렴","후렴구","코러스","브릿지","인트로","전주","간주","아웃트로"};
std::string lowerAscii(std::string s) {
  for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32;
  return s;
}
std::string stripDecor(const std::string& s) {
  std::string t = trim(s);
  auto cps = decodeUtf8(t);
  auto isOpen = [](char32_t c){ return c=='['||c==0x3010||c=='('||c==0xFF08||c=='<'||c==0x300A; };
  auto isClose = [](char32_t c){ return c==']'||c==0x3011||c==')'||c==0xFF09||c=='>'||c==0x300B; };
  if (cps.size() >= 2 && isOpen(cps.front()) && isClose(cps.back()))
    cps = std::vector<char32_t>(cps.begin()+1, cps.end()-1);
  while (!cps.empty() && (cps.back()==':'||cps.back()==0xFF1A||cps.back()==0x3001))
    cps.pop_back();
  return trim(encodeUtf8(cps));
}
// 去掉尾部序号（一~九/十/1-9/A/B/第X段）后剩基名则认；返回规范名=原文去装饰
bool matchLabel(const std::string& t) {
  std::string low = lowerAscii(t);
  for (const char* b : kBaseLabels) {
    std::string base = lowerAscii(b);
    if (low == base) return true;
    if (low.rfind(base, 0) != 0) continue;
    std::string rest = trim(low.substr(base.size()));
    if (rest.empty()) return true;
    // 序号：数字/字母/中文数字，可带 第/段/部分 后缀
    auto cps = decodeUtf8(rest);
    size_t i = 0;
    if (!cps.empty() && cps[0] == 0x7B2C) ++i;  // 第
    bool num = false;
    for (; i < cps.size(); ++i) {
      char32_t c = cps[i];
      bool isNum = (c>='0'&&c<='9') || (c>='a'&&c<='z') ||
        c==0x4E00||c==0x4E8C||c==0x4E09||c==0x56DB||c==0x4E94||c==0x516D||
        c==0x4E03||c==0x516B||c==0x4E5D||c==0x5341;  // 一二三四五六七八九十
      if (isNum) { num = true; continue; }
      if (c==0x6BB5||c==0x90E8||c==0x5206||c==' '||c=='-'||c=='_') continue;  // 段部分
      break;
    }
    if (num && i == cps.size()) return true;
  }
  return false;
}
}
bool isSectionLabel(const std::string& line, std::string* normalized) {
  std::string t = stripDecor(line);
  if (t.empty() || charCount(t) > 16) return false;
  if (matchLabel(t)) { if (normalized) *normalized = t; return true; }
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
