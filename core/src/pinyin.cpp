#include "lyriccore/pinyin.hpp"
#include "lyriccore/utf8.hpp"
#include <algorithm>
#include <map>
#include "pinyin_table.inc"
namespace lyriccore {
namespace {
const std::map<char32_t, const char*> kOverride = {
  {0x7962, "n\u01d0"},  // 祢 nǐ（pypinyin 首读音 mí，敬拜用字必须 nǐ）
  {0x7942, "t\u0101"},  // 祂 tā
  // 繁体多音字单字默认（词级见 kWordOverride）：
  {0x9EBC, "me"},        // 麼 me（什麼/怎麼；pypinyin 首读音即 me，锁定防回归）
  {0x9EBD, "me"},        // 麽 me（麼的异体，pypinyin 首读音 mó 必须纠正）
  {0x70BA, "w\u00e8i"},  // 為 wèi（為了/因為/為祢；读 wéi 的詞走词级 override）
  {0x7232, "w\u00e8i"},  // 爲 wèi（為的异体，同上）
  {0x88E1, "l\u01d0"},  // 裡 lǐ（這裡/裡面；pypinyin 首读音即 lǐ，锁定）
  {0x88CF, "l\u01d0"},  // 裏 lǐ（裡的异体，同上）
  {0x6A02, "l\u00e8"},  // 樂 lè（快樂/喜樂默认；讀 yuè 的詞走词级 override）
  {0x8457, "zhe"},       // 著 zhe（看著/跟著等敬拜歌词最常见；著名 zhù 未覆盖，见汇报缺口）
  // 简体多音字单字默认（审计 F33：此前只有繁体形，简体走首读音易错）：
  {0x4E48, "me"},        // 么 me（什么/怎么）
  {0x4E3A, "w\u00e8i"},  // 为 wèi（为了/因为/为祢；读 wéi 走词级）
  {0x91CC, "l\u01d0"},  // 里 lǐ（这里/里面）
  {0x4E50, "l\u00e8"},  // 乐 lè（快乐/喜乐默认；读 yuè 走词级）
  {0x7740, "zhe"},       // 着 zhe（看着/跟着；著名/显著走词级）
};
// 词级 override（多音字按词，繁简并列）：乐歌/樂歌 yuè gē、一宿 yí sù、
// 耶穌 yē sū、成為 chéng wéi、看著 kàn zhe、重生 chóng shēng 等。
const std::map<std::string, std::vector<std::string>> kWordOverride = {
  {"\xe4\xb9\x90\xe6\xad\x8c", {"yu\u00e8", "g\u0113"}},  // 乐歌 yuè gē
  {"\xe4\xb8\x80\xe5\xae\xbf", {"y\u00ed", "s\u00f9"}},  // 一宿 yí sù
  {"\xe6\x9b\xb4\xe6\x96\xb0", {"g\u0113ng", "x\u012bn"}},  // 更新 gēng xīn（首读音 gèng 必须纠正）
  {"\xe6\xa8\x82\xe6\xad\x8c", {"yu\u00e8", "g\u0113"}},  // 樂歌 yuè gē
  {"\xe9\x9f\xb3\xe6\xa8\x82", {"y\u012bn", "yu\u00e8"}},  // 音樂 yīn yuè
  {"\xe6\xa8\x82\xe5\x9c\x98", {"yu\u00e8", "tu\u00e1n"}},  // 樂團 yuè tuán（約書亞樂團）
  {"\xe6\xa8\x82\xe5\x99\xa8", {"yu\u00e8", "q\u00ec"}},  // 樂器 yuè qì
  {"\xe6\x88\x90\xe7\x82\xba", {"ch\u00e9ng", "w\u00e9i"}},  // 成為 chéng wéi
  {"\xe4\xbb\xa5\xe7\x82\xba", {"y\u01d0", "w\u00e9i"}},  // 以為 yǐ wéi
  {"\xe8\xaa\x8d\xe7\x82\xba", {"r\u00e8n", "w\u00e9i"}},  // 認為 rèn wéi
  {"\xe8\xa1\x8c\xe7\x82\xba", {"x\u00edng", "w\u00e9i"}},  // 行為 xíng wéi
  {"\xe8\x80\xb6\xe7\xa9\x8c", {"y\u0113", "s\u016b"}},  // 耶穌 yē sū
  {"\xe8\x80\xb6\xe7\xa8\xa3", {"y\u0113", "s\u016b"}},  // 耶稣 yē sū
  {"\xe8\x80\xb6\xe5\x92\x8c", {"y\u0113", "h\u00e9"}},  // 耶和華 yē hé huá（前二字）
  {"\xe7\x9c\x8b\xe8\x91\x97", {"k\u00e0n", "zhe"}},  // 看著 kàn zhe
  {"\xe8\xb7\x9f\xe8\x91\x97", {"g\u0113n", "zhe"}},  // 跟著 gēn zhe
  {"\xe6\xb4\xbb\xe8\x91\x97", {"hu\u00f3", "zhe"}},  // 活著 huó zhe
  {"\xe5\xb8\xb6\xe8\x91\x97", {"d\u00e0i", "zhe"}},  // 帶著 dài zhe
  {"\xe9\x99\xaa\xe8\x91\x97", {"p\u00e9i", "zhe"}},  // 陪著 péi zhe
  {"\xe9\x87\x8d\xe6\x96\xb0", {"ch\u00f3ng", "x\u012bn"}},  // 重新 chóng xīn
  {"\xe9\x87\x8d\xe7\x94\x9f", {"ch\u00f3ng", "sh\u0113ng"}},  // 重生 chóng shēng
  {"\xe8\x88\x88\xe8\xb5\xb7", {"x\u012bng", "q\u01d0"}},  // 興起 xīng qǐ（首读音 xìng）
  {"\xe6\x87\x89\xe8\xa8\xb1", {"y\u00ecng", "x\u01d4"}},  // 應許 yìng xǔ（首读音 yīng）
  {"\xe5\x9b\x9e\xe6\x87\x89", {"hu\u00ed", "y\u00ecng"}},  // 回應 huí yìng
  {"\xe8\x8b\xa6\xe9\x9b\xa3", {"k\u01d4", "n\u00e0n"}},  // 苦難 kǔ nàn（首读音 nán）
  {"\xe6\x82\xa3\xe9\x9b\xa3", {"hu\u00e0n", "n\u00e0n"}},  // 患難 huàn nàn
  {"\xe4\xb9\xbe\xe6\xb7\xa8", {"g\u0101n", "j\u00ecng"}},  // 乾淨 gān jìng（首读音 qián）
  {"\xe4\xb9\xbe\xe6\xb8\xb4", {"g\u0101n", "k\u011b"}},  // 乾渴 gān kě
  {"\xe8\xa6\xba\xe5\xbe\x97", {"ju\u00e9", "de"}},  // 覺得 jué de
  {"\xe7\x9d\xa1\xe8\xa6\xba", {"shu\u00ec", "ji\u00e0o"}},  // 睡覺 shuì jiào
  {"\xe6\xbc\xab\xe9\x95\xb7", {"m\u00e0n", "ch\u00e1ng"}},  // 漫長 màn cháng（首读音 zhǎng）
  {"\xe8\x91\x97\xe5\x90\x8d", {"zh\u00f9", "m\u00edng"}},  // 著名 zhù míng（著讀 zhù，覆蓋單字默認 zhe）
  {"\xe9\xa1\xaf\xe8\x91\x97", {"xi\u01cen", "zh\u00f9"}},  // 顯著 xiǎn zhù
  {"\xe8\x91\x97\xe4\xbd\x9c", {"zh\u00f9", "zu\u00f2"}},  // 著作 zhù zuò
  {"\xe7\x82\xba\xe5\xaf\xb6", {"w\u00e9i", "b\u01ceo"}},  // 為寶 wéi bǎo（以讚美為寶座；以…為句式，單字默認 wèi 須糾正）
  // 简体词级（审计 F33：与上方繁体逐条对应，简体歌词不再走首读音）：
  {"音乐", {"y\u012bn", "yu\u00e8"}},   // 音乐 yīn yuè
  {"乐团", {"yu\u00e8", "tu\u00e1n"}},  // 乐团 yuè tuán
  {"乐器", {"yu\u00e8", "q\u00ec"}},    // 乐器 yuè qì
  {"成为", {"ch\u00e9ng", "w\u00e9i"}},  // 成为 chéng wéi
  {"以为", {"y\u01d0", "w\u00e9i"}},     // 以为 yǐ wéi
  {"认为", {"r\u00e8n", "w\u00e9i"}},    // 认为 rèn wéi
  {"行为", {"x\u00edng", "w\u00e9i"}},   // 行为 xíng wéi
  {"看着", {"k\u00e0n", "zhe"}},         // 看着 kàn zhe
  {"跟着", {"g\u0113n", "zhe"}},         // 跟着 gēn zhe
  {"活着", {"hu\u00f3", "zhe"}},         // 活着 huó zhe
  {"带着", {"d\u00e0i", "zhe"}},         // 带着 dài zhe
  {"陪着", {"p\u00e9i", "zhe"}},         // 陪着 péi zhe
  {"兴起", {"x\u012bng", "q\u01d0"}},   // 兴起 xīng qǐ
  {"应许", {"y\u00ecng", "x\u01d4"}},   // 应许 yìng xǔ
  {"回应", {"hu\u00ed", "y\u00ecng"}},   // 回应 huí yìng
  {"苦难", {"k\u01d4", "n\u00e0n"}},    // 苦难 kǔ nàn
  {"患难", {"hu\u00e0n", "n\u00e0n"}},  // 患难 huàn nàn
  {"干净", {"g\u0101n", "j\u00ecng"}},  // 干净 gān jìng
  {"干渴", {"g\u0101n", "k\u011b"}},    // 干渴 gān kě
  {"觉得", {"ju\u00e9", "de"}},          // 觉得 jué de
  {"睡觉", {"shu\u00ec", "ji\u00e0o"}}, // 睡觉 shuì jiào
  {"漫长", {"m\u00e0n", "ch\u00e1ng"}}, // 漫长 màn cháng
  {"显著", {"xi\u01cen", "zh\u00f9"}},  // 显著 xiǎn zhù
  {"为宝", {"w\u00e9i", "b\u01ceo"}},   // 为宝 wéi bǎo（以赞美为宝座）
};
std::string lookup(char32_t cp) {
  auto it = kOverride.find(cp);
  if (it != kOverride.end()) return it->second;
  const auto* b = detail::kPinyinTable;
  const auto* e = b + sizeof(detail::kPinyinTable) / sizeof(detail::kPinyinTable[0]);
  auto found = std::lower_bound(b, e, cp, [](const detail::PinyinEntry& a, char32_t v){ return a.ch < v; });
  if (found != e && found->ch == cp) return found->py;
  return "";
}
// 声调判断：带调元音 -> 调号 1..4，轻声 0
int toneOf(const std::string& py) {
  for (char32_t c : decodeUtf8(py)) {
    if (c==0x0101||c==0x0113||c==0x012B||c==0x014D||c==0x016B||c==0x01D6) return 1;
    if (c==0x00E1||c==0x00E9||c==0x00ED||c==0x00F3||c==0x00FA||c==0x01D8) return 2;
    if (c==0x01CE||c==0x011B||c==0x01D0||c==0x01D2||c==0x01D4||c==0x01DA) return 3;
    if (c==0x00E0||c==0x00E8||c==0x00EC||c==0x00F2||c==0x00F9||c==0x01DC) return 4;
  }
  return 0;
}
}
std::string stripTone(const std::string& py) {
  static const std::map<char32_t, const char*> kBase = {
    {0x0101,"a"},{0x00E1,"a"},{0x01CE,"a"},{0x00E0,"a"},
    {0x0113,"e"},{0x00E9,"e"},{0x011B,"e"},{0x00E8,"e"},
    {0x012B,"i"},{0x00ED,"i"},{0x01D0,"i"},{0x00EC,"i"},
    {0x014D,"o"},{0x00F3,"o"},{0x01D2,"o"},{0x00F2,"o"},
    {0x016B,"u"},{0x00FA,"u"},{0x01D4,"u"},{0x00F9,"u"},
    {0x01D6,"\u00fc"},{0x01D8,"\u00fc"},{0x01DA,"\u00fc"},{0x01DC,"\u00fc"}};
  std::string o;
  for (char32_t c : decodeUtf8(py)) {
    auto it = kBase.find(c);
    o += (it != kBase.end()) ? it->second : encodeUtf8(c);
  }
  return o;
}
std::vector<CharPinyin> pinyinPerChar(const std::string& line, PinyinOptions opt) {
  auto cps = decodeUtf8(line);
  std::vector<CharPinyin> out;
  for (char32_t cp : cps) out.push_back({encodeUtf8(cp), isHan(cp) ? lookup(cp) : ""});
  // 词级 override
  for (size_t i = 0; i + 1 < out.size(); ++i) {
    auto it = kWordOverride.find(out[i].ch + out[i+1].ch);
    if (it != kWordOverride.end()) { out[i].py = it->second[0]; out[i+1].py = it->second[1]; }
  }
  // 一/不变调：一 在四声前读 yí、其余 yì（单念/句尾 yī 不处理）；不 在四声前读 bú。
  // 边界（审计 F36）：只看紧邻下一字——跨标点/空格/英文不変调
  // （「一，…」的下一分句四声字与一无关）；序数/数数读 yī 不変调
  // （第一、一月、一二三）。轻声下一字（tone 0）保持原调，如实未处理。
  auto isNumeral = [](const std::string& ch) {
    static const char* kNums[] = {"一", "二", "三", "四", "五",
                                  "六", "七", "八", "九", "十"};
    for (const char* n : kNums) if (ch == n) return true;
    return false;
  };
  for (size_t i = 0; i < out.size(); ++i) {
    bool isYi = out[i].ch == "\xe4\xb8\x80", isBu = out[i].ch == "\xe4\xb8\x8d";
    if (!isYi && !isBu) continue;
    if (i + 1 >= out.size() || out[i + 1].py.empty()) continue;
    if (isYi) {
      if (i > 0 && (out[i - 1].ch == "第" || isNumeral(out[i - 1].ch)))
        continue;
      if (out[i + 1].ch == "月" || isNumeral(out[i + 1].ch)) continue;
    }
    int nextTone = toneOf(out[i + 1].py);
    if (nextTone == 0) continue;
    if (isYi) out[i].py = (nextTone == 4) ? "y\u00ed" : "y\u00ec";
    if (isBu && nextTone == 4) out[i].py = "b\u00fa";
  }
  if (!opt.withTone) for (auto& cp : out) cp.py = stripTone(cp.py);
  return out;
}
std::vector<std::string> pinyinMissingChars(const std::string& line) {
  std::vector<std::string> out;
  for (char32_t cp : decodeUtf8(line)) {
    // 审计 F32：扩展 B 区及以后/兼容汉字 isHan 不认、此前静默空缺
    // 也不进清单——清单口径扩到全部 CJK 统一表意区。
    const bool cjk = isHan(cp) || (cp >= 0x20000 && cp <= 0x2FA1F) ||
                     (cp >= 0xF900 && cp <= 0xFAFF);
    if (!cjk || !lookup(cp).empty()) continue;
    std::string ch = encodeUtf8(cp);
    if (std::find(out.begin(), out.end(), ch) == out.end())
      out.push_back(ch);
  }
  return out;
}
std::string pinyinLine(const std::string& line, PinyinOptions opt) {
  std::string out;
  for (auto& cp : pinyinPerChar(line, opt)) {
    if (cp.py.empty()) continue;
    if (!out.empty()) out += " ";
    out += cp.py;
  }
  return out;
}
}
