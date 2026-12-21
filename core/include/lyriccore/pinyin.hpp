#pragma once
#include <string>
#include <vector>
namespace lyriccore {
// 逐字带音调拼音（铁律）：与汉字一一对应；非汉字原样返回空拼音。
// 词表：GB2312+Big5 汉字 + 敬拜/圣经繁体字（15440 字），pypinyin 首读音生成（tools/gen_pinyin_table.py），
// 多音字靠 override 表与变调规则修正（祢 nǐ、乐歌 yuè gē、一/不变调）。
struct CharPinyin { std::string ch; std::string py; };  // py 空 = 非汉字/无读音
// 逐字一一对应是必须；带音调可选（2026-12-16 用户更正），默认带调。
struct PinyinOptions { bool withTone = true; };
std::vector<CharPinyin> pinyinPerChar(const std::string& line, PinyinOptions opt = {});
std::string pinyinLine(const std::string& line, PinyinOptions opt = {});  // 空格分隔整行拼音
// 表外汉字清单（审计 F32）：是汉字但字表无读音的字（去重保序），
// 供界面提示「这些字没有拼音」；标点/英文不算缺字。空=全覆盖。
std::vector<std::string> pinyinMissingChars(const std::string& line);
}
