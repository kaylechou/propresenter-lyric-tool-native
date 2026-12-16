// 动态文案 + i18n 收尾测试（见 UI_ALIGN.md §6）。
// 336 条模板逐条一例：样本变量标记 \001V<i>\002，期望五语由 Electron
// 原函数 fixb2Translate / trilnagTranslateToast / trilnagTranslateLive
// 在生成期算出（tools/gen/gen_i18n_dynamic.js），此处逐格比对。
#include <cstdio>
#include <set>
#include <string>
#include <vector>
#include "lyriccore/i18n.hpp"
#include "lyriccore/i18n_dynamic.hpp"
#include "lyriccore/ui_theme.hpp"
using namespace lyriccore;
static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { \
  std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)
#define CHECK_EQ(a, b) do { ++checks; if (!((a) == (b))) { \
  std::printf("FAIL %s:%d [%s] != [%s]\n", __FILE__, __LINE__, \
              std::string(a).c_str(), std::string(b).c_str()); ++failures; } } while (0)

struct DynCase {
  int index;     // 样本来源模板下标
  int hitIndex;  // 期望命中下标（TRILANG 样本被 FIXB2 先命中时不同）
  const char* input;
  const char* expected[5];  // zh-CN/zh-TW/en/ja/ko
};
#include "i18n_dynamic_cases.inc"

int main() {
  const auto& pats = dynamicTextPatterns();
  // ---- 表构成：FIXB2 305（初表 296 + TITLEPAGE push 9）+ toast 24 + live 7
  CHECK(pats.size() == 336);
  int bySource[3] = {0, 0, 0};
  for (const auto& p : pats) bySource[static_cast<int>(p.source)]++;
  CHECK(bySource[0] == 305 && bySource[1] == 24 && bySource[2] == 7);
  for (int i = 0; i < 305; ++i) {
    CHECK(pats[i].source == DynamicSource::Fixb2);
    CHECK(pats[i].sourceIndex == i);
  }
  // 五语齐全：段数一致、无缺失
  CHECK(missingDynamicTexts().empty());
  for (const auto& p : pats)
    for (int l = 1; l < 5; ++l)
      CHECK(p.segments[l].size() == p.segments[0].size());

  // ---- 336 条全量：每条至少一例匹配替换，五语逐格比对 Electron 期望 ----
  CHECK(sizeof(kDynCases) / sizeof(kDynCases[0]) == 336);
  std::set<int> covered;
  for (const auto& c : kDynCases) {
    covered.insert(c.index);
    for (int l = 0; l < 5; ++l) {
      auto r = translateDynamic(c.input, allUiLangs()[l]);
      CHECK(r.hit);
      CHECK(r.index == c.hitIndex);
      CHECK_EQ(r.text, std::string(c.expected[l]));
    }
  }
  CHECK(covered.size() == 336);  // 无一条漏测
  // 可选段缺席例（o 表 12 条）
  CHECK(sizeof(kDynOptCases) / sizeof(kDynOptCases[0]) == 12);
  for (const auto& c : kDynOptCases)
    for (int l = 0; l < 5; ++l) {
      auto r = translateDynamic(c.input, allUiLangs()[l]);
      CHECK(r.hit && r.index == c.hitIndex);
      CHECK_EQ(r.text, std::string(c.expected[l]));
    }

  // ---- 语义抽查 ---------------------------------------------------------
  // 未命中原样返回
  auto miss = translateDynamic("这是一句不存在的动态文案XYZ", UiLang::En);
  CHECK(!miss.hit && miss.index == -1);
  CHECK_EQ(miss.text, std::string("这是一句不存在的动态文案XYZ"));
  auto missEmpty = translateDynamic("", UiLang::Ja);
  CHECK(!missEmpty.hit && missEmpty.text.empty());
  // zh-CN 原样返回但报告命中（Electron fixb2Translate 同）
  auto zh = translateDynamic(kDynCases[0].input, UiLang::ZhCN);
  CHECK(zh.hit && zh.index == 0);
  CHECK_EQ(zh.text, std::string(kDynCases[0].input));
  // 变量尾巴：tail 条目末段后变量原样保留；非 tail 条目多尾巴不命中该条
  {
    const auto& p = pats[86];  // t=1 的一条（生成期实测下标）
    CHECK(p.tail);
    std::string in = p.segments[0][0];
    for (std::size_t i = 1; i < p.segments[0].size(); ++i)
      in += "42" + p.segments[0][i];
    auto r = translateDynamic(in + "TAILX", UiLang::En);
    CHECK(r.hit && r.text.size() >= 5 &&
          r.text.compare(r.text.size() - 5, 5, "TAILX") == 0);
  }
  // 调序模板：ja/ko 走 tpl（下标 3 为首个 tpl 条目），en 走平行段
  CHECK(!pats[3].tpl[3].empty() && !pats[3].tpl[4].empty());
  CHECK(pats[3].tpl[2].empty());
  // channel：TRILANG toast 条目在 Status 通道不参与；变量内含后缀文本时
  // FIXB2 首次出现匹配失败、TRILANG 前缀+后缀匹配命中（Electron 同）。
  {
    const std::string in = "已载入「a」b」";
    auto toast = translateDynamic(in, UiLang::En, DynamicChannel::Toast);
    CHECK(toast.hit);
    CHECK(toast.index >= 305);  // 落到 TRILANG_TOASTS
    CHECK_EQ(toast.text, std::string("Loaded: a」b"));
    auto status = translateDynamic(in, UiLang::En, DynamicChannel::Status);
    CHECK(!status.hit);
    CHECK_EQ(status.text, in);
    auto live = translateDynamic(in, UiLang::En, DynamicChannel::Live);
    CHECK(!live.hit);  // toast 条目不进 live 通道
  }
  {
    // live 通道专属条目（翻译返回…已改用本地方式，变量含后缀片段）
    const std::string in = "翻译返回 x，已改用本地方式，已改用本地方式";
    auto live = translateDynamic(in, UiLang::En, DynamicChannel::Live);
    CHECK(live.hit && live.index >= 329);
    CHECK_EQ(live.text,
             std::string("Translation returned x，已改用本地方式. "
                         "Switched to local method."));
  }

  // ---- 文案表收尾：1420 条、五语无缺失 ----------------------------------
  CHECK(uiTextEntries().size() == 1420);
  CHECK(missingUiTexts().empty());
  {
    std::set<std::string> keys;
    for (const auto& e : uiTextEntries()) CHECK(keys.insert(e.key).second);
    // 运行时并入池抽查（TRILANG/GUIDE/TITLEPAGE/NETPOLL 各一）
    CHECK(keys.count("pageTitle") && keys.count("gStep1") &&
          keys.count("tpHint") && keys.count("netpollAutoTitle"));
    CHECK_EQ(uiText("pageTitle", UiLang::ZhCN),
             std::string("Pro Pages tool（歌词分页）"));
    CHECK_EQ(uiText("netpollStateRelay", UiLang::En),
             std::string("Backup route"));
    // 占位文 13
    int placeholders = 0;
    for (const auto& k : keys)
      if (k.rfind("placeholder.", 0) == 0) ++placeholders;
    CHECK(placeholders == 14);  // 13 占位池 + placeholder.shapeWAuto
    CHECK_EQ(uiText("placeholder.pasteBox", UiLang::ZhCN),
             std::string("把现成的歌词粘贴到这里，一行一句，空行分段……"));
    // 静态/属性补译抽查
    CHECK_EQ(uiText("static.notes", UiLang::En), std::string("Notes"));
    CHECK_EQ(uiText("static.shapePolygon", UiLang::Ja),
             std::string("多角形"));
    CHECK_EQ(uiText("aria.repoOwner", UiLang::Ko),
             std::string("저장소 소유자"));
    // 过审叫法：补入条目 zh 不得含未过审词
    for (const auto& e : uiTextEntries()) {
      CHECK(e.texts[0].find("中转") == std::string::npos);
      CHECK(e.texts[0].find("VPN") == std::string::npos);
    }
  }

  // ---- 主题名五语 --------------------------------------------------------
  // 界面主题 5：i18n 表 uiTheme.* 与 ui_theme 数据 zh/en/ja/ko 一致，
  // zh-TW 为补译（Electron 无）。
  for (const auto& t : builtinUiThemes()) {
    const std::string key = "uiTheme." + t.electronKey;
    CHECK_EQ(uiText(key, UiLang::ZhCN), t.nameZh);
    CHECK_EQ(uiText(key, UiLang::En), t.nameEn);
    CHECK_EQ(uiText(key, UiLang::Ja), t.nameJa);
    CHECK_EQ(uiText(key, UiLang::Ko), t.nameKo);
    CHECK(!uiText(key, UiLang::ZhTW).empty());
    CHECK(uiText(key, UiLang::ZhTW) != key);
  }
  CHECK_EQ(uiText("uiTheme.warm-paper", UiLang::ZhTW),
           std::string("經典暖紙"));
  CHECK_EQ(uiText("uiTheme.glass", UiLang::ZhTW), std::string("液態玻璃"));
  // 样式主题 34（tqTheme* 24 + tq17ThemeGen* 10）已在表内、五语齐全
  {
    int styleThemes = 0;
    for (const auto& e : uiTextEntries()) {
      if (e.key.rfind("tqTheme", 0) == 0 ||
          e.key.rfind("tq17ThemeGen", 0) == 0) {
        ++styleThemes;
        for (int l = 0; l < 5; ++l) CHECK(!e.texts[l].empty());
      }
    }
    CHECK(styleThemes == 34);
  }

  std::printf("%s i18n_dynamic: %d checks, %d failures\n",
              failures ? "FAIL" : "PASS", checks, failures);
  return failures ? 1 : 0;
}
