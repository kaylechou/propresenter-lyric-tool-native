#pragma once
#include <string>
#include <vector>
namespace lyriccore {
// 字体显示名本地化：界面显示中文名，内部/导出仍用英文 family 名
// （ProPresenter/PowerPoint 兼容）。未知字体显示名 = family 原值。
std::string fontDisplayName(const std::string& family);
// 显示名或 family -> family（用户在可编辑下拉里打中文名也能认）。
std::string fontFamilyFromDisplay(const std::string& text);
// 非字体/符号字体条目过滤（standard 07_57、Wingdings、@竖排变体等）。
bool isUsableFontFamily(const std::string& family);
// 过滤 + 中文常用字体置顶 + 其余按显示名排序；返回 family 列表。
std::vector<std::string> sortFontFamilies(std::vector<std::string> families);
}  // namespace lyriccore
