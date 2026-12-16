#pragma once
#include <array>
#include <string>
#include <vector>
namespace lyriccore {
// 界面五语（ELECTRON_RULES.md：设置键 tqUiLang，非法/未存回退 zh-CN）。
// core 只存文案数据与回退逻辑；app 层负责把文案绑到控件，不在此渲染。
inline constexpr const char* kUiLangSettingKey = "tqUiLang";

enum class UiLang { ZhCN, ZhTW, En, Ja, Ko };

// 五语固定顺序：zh-CN / zh-TW / en / ja / ko（文案表每行按此序）。
const std::array<UiLang, 5>& allUiLangs();
// 语言代码（与 Electron tqUiLang 存值一致）。
std::string uiLangCode(UiLang lang);
// 是否为五语之一的合法代码（精确匹配，大小写敏感，同 Electron 校验）。
bool isValidUiLangCode(const std::string& code);
// 解析设置值：合法代码对应语言；非法/空回退 zh-CN。
UiLang parseUiLang(const std::string& code);

// 一条文案：key + 五语文本（顺序同 allUiLangs）。空串表示该语缺译。
struct UiTextEntry {
  std::string key;
  std::array<std::string, 5> texts;
};

// 内置文案键表（1420 条）：Qt 别名键 54 条（9 模块名、菜单、常用按钮、
// 设置项与模块入口）+ Electron UI_STRINGS 全量 845 条（原 key）+
// menu.js 未收 39 条（menu. 前缀，zh-TW 用 zh-CN 值，Electron 无繁体）+
// i18n 收尾补入 482 条（运行时并入池 TRILANG/TITLEPAGE/NETPOLL 373 +
// 占位文 placeholder. 13 + 界面主题名 uiTheme. 5 + 静态/属性补译 91，
// 数据在 i18n_extra_data.inc，见 UI_ALIGN.md §6）。
// 动态拼句文案（无 key）见 i18n_dynamic.hpp。
// 唯一空串为 themeSuffix 的 zh 两格（有意，见 i18n.cpp 回退说明）。
// 对齐背景见 UI_ALIGN.md。中文用过审叫法（备用线路 / 网络工具）。
const std::vector<UiTextEntry>& uiTextEntries();
// 全部文案键（顺序同 uiTextEntries）。
std::vector<std::string> uiTextKeys();

// 查文案，缺译回退链复刻 Electron uiT：请求语言 -> en -> zh-CN ->
// key 本身（便于发现漏键）。
// entries 可注入自定义表（测试缺译回退用）；缺省用内置表。
std::string uiText(const std::string& key, UiLang lang);
std::string uiTextIn(const std::vector<UiTextEntry>& entries,
                     const std::string& key, UiLang lang);
// 完整性自检：返回缺译的 "key@langCode" 列表；内置表应为空。
std::vector<std::string> missingUiTexts(
    const std::vector<UiTextEntry>& entries = uiTextEntries());
}  // namespace lyriccore
