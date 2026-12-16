#include "lyriccore/font_names.hpp"
#include <algorithm>
#include <cctype>
#include <map>
namespace lyriccore {
namespace {
std::string lower(std::string s) {
  for (char& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}
const std::map<std::string, std::string>& displayMap() {
  static const std::map<std::string, std::string> m = {
    {"microsoft yahei", "微软雅黑"}, {"microsoft yahei ui", "微软雅黑 UI"},
    {"microsoft yahei light", "微软雅黑 Light"},
    {"microsoft jhenghei", "微软正黑体"}, {"microsoft jhenghei ui", "微软正黑体 UI"},
    {"simsun", "宋体"}, {"nsimsun", "新宋体"}, {"simsun-extb", "宋体-ExtB"},
    {"simhei", "黑体"}, {"kaiti", "楷体"}, {"fangsong", "仿宋"},
    {"dengxian", "等线"}, {"dengxian light", "等线 Light"},
    {"mingliu", "细明体"}, {"pmingliu", "新细明体"},
    {"mingliu-extb", "细明体-ExtB"}, {"dfkai-sb", "标楷体"},
    {"kaiti_gb2312", "楷体_GB2312"}, {"fangsong_gb2312", "仿宋_GB2312"},
    {"simli", "隶书"}, {"lishu", "隶书"}, {"simyou", "幼圆"}, {"youyuan", "幼圆"},
    {"stxihei", "华文细黑"}, {"stzhongsong", "华文中宋"}, {"stfangsong", "华文仿宋"},
    {"stkaiti", "华文楷体"}, {"stsong", "华文宋体"}, {"stxinwei", "华文新魏"},
    {"stliti", "华文隶书"}, {"stxingka", "华文行楷"}, {"sthupo", "华文琥珀"},
    {"stcaiyun", "华文彩云"}, {"sthup", "华文琥珀"},
    {"fzyaoti", "方正姚体"}, {"fzshuti", "方正舒体"},
    {"source han sans sc", "思源黑体"}, {"source han sans cn", "思源黑体"},
    {"source han serif sc", "思源宋体"}, {"source han serif cn", "思源宋体"},
    {"noto sans cjk sc", "思源黑体"}, {"noto serif cjk sc", "思源宋体"},
    {"noto sans sc", "思源黑体"}, {"noto serif sc", "思源宋体"},
    {"pingfang sc", "苹方-简"}, {"pingfang tc", "苹方-繁"}, {"pingfang hk", "苹方-港"},
    {"songti sc", "宋体-简"}, {"songti tc", "宋体-繁"},
    {"heiti sc", "黑体-简"}, {"heiti tc", "黑体-繁"},
    {"kaiti sc", "楷体-简"}, {"kaiti tc", "楷体-繁"},
    {"hiragino sans gb", "冬青黑体简体中文"},
    {"lantinghei sc", "兰亭黑-简"}, {"lantinghei tc", "兰亭黑-繁"},
    {"microsoft himalaya", "Microsoft Himalaya"},
    {"malgun gothic", "Malgun Gothic（韩文）"},
    {"yu gothic", "游ゴシック（日文）"}, {"meiryo", "メイリオ（日文）"},
    {"ms gothic", "MS ゴシック（日文）"}, {"ms mincho", "MS 明朝（日文）"},
  };
  return m;
}
const std::vector<std::string>& priority() {
  static const std::vector<std::string> p = {
    "Microsoft YaHei", "Microsoft YaHei UI", "SimSun", "NSimSun", "SimHei",
    "KaiTi", "FangSong", "DengXian", "Microsoft JhengHei", "MingLiU",
    "PMingLiU", "DFKai-SB", "PingFang SC", "Songti SC", "Heiti SC",
    "Kaiti SC", "Source Han Sans SC", "Source Han Serif SC",
    "Arial", "Times New Roman", "Calibri", "Georgia"};
  return p;
}
}  // namespace
std::string fontDisplayName(const std::string& family) {
  auto it = displayMap().find(lower(family));
  return it == displayMap().end() ? family : it->second;
}
std::string fontFamilyFromDisplay(const std::string& text) {
  for (const auto& kv : displayMap())
    if (kv.second == text) {
      // 还原规范大小写：优先表里有则用表内写法
      for (const auto& p : priority())
        if (lower(p) == kv.first) return p;
      return kv.first;
    }
  return text;
}
bool isUsableFontFamily(const std::string& family) {
  if (family.empty() || family[0] == '@') return false;  // @竖排变体
  std::string f = lower(family);
  // standard 07_57 一类非字体条目
  if (f.rfind("standard", 0) == 0) return false;
  static const char* kSymbol[] = {
      "wingdings", "webdings", "symbol", "marlett", "mt extra",
      "bookshelf symbol", "ms reference specialty", "ms outlook",
      "segoe mdl2 assets", "segoe fluent icons", "hololens mdl2 assets",
      "mv boli", "outlook", "zapfdingbats", "dingbats"};
  for (const char* s : kSymbol)
    if (f == s || f.rfind(std::string(s) + " ", 0) == 0) return false;
  return true;
}
std::vector<std::string> sortFontFamilies(std::vector<std::string> families) {
  std::vector<std::string> out;
  for (auto& f : families)
    if (isUsableFontFamily(f) &&
        std::find(out.begin(), out.end(), f) == out.end())
      out.push_back(f);
  auto rank = [](const std::string& f) {
    const auto& p = priority();
    for (size_t i = 0; i < p.size(); ++i)
      if (lower(p[i]) == lower(f)) return (int)i;
    return 1000;
  };
  std::sort(out.begin(), out.end(), [&](const std::string& a, const std::string& b) {
    int ra = rank(a), rb = rank(b);
    if (ra != rb) return ra < rb;
    return lower(fontDisplayName(a)) < lower(fontDisplayName(b));
  });
  return out;
}
}  // namespace lyriccore
