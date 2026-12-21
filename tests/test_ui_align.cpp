// 界面主题 + 五语文案对齐测试（Electron 逐值，见 UI_ALIGN.md）。
// 期望值抄自 files/desktop-lyric-tool/app/theme-*.css（27 变量/主题）、
// index.html 基础液态玻璃层与 UI_STRINGS、menu.js、theme-manager.js。
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>
#include "lyriccore/i18n.hpp"
#include "lyriccore/ui_theme.hpp"
using namespace lyriccore;
static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { \
  std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)
#define CHECK_EQ(a, b) do { ++checks; if (!((a) == (b))) { \
  std::printf("FAIL %s:%d [%s] != [%s]\n", __FILE__, __LINE__, \
              std::string(a).c_str(), std::string(b).c_str()); ++failures; } } while (0)
static bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }

int main() {
  // ---- 5 主题：id/electronKey/顺序 + 27 CSS 变量逐值 ---------------------
  CHECK(builtinUiThemes().size() == 5);
  struct Expect { const char* id; const char* ekey; const char* vars[26]; const char* shadow; };
  static const Expect kExpect[5] = {
      {"theme-vibrant", "vibrant", {"#fbfcff", "#ffffff", "#f2f5ff", "#1d2438", "#667085", "#e3e8f5", "#ff4d8d", "#ffffff", "#f02e7a", "#ff4d8d", "#06b6d4", "#e0f7fb", "#475069", "#166534", "#b91c1c", "#92400e", "#c2185b", "#1d2438", "#fbfcff", "#1d2438", "#ffffff", "#16a34a", "#dc2626", "#a33d00", "#0b0b12", "#ffffff"}, "0 1px 2px rgba(30,40,90,.06),0 10px 28px rgba(30,40,90,.08)"},
      {"ice-blue", "ice-blue", {"#eef3f8", "#ffffff", "#e4edf5", "#0f2440", "#5b7190", "#c9d8e8", "#0066ff", "#ffffff", "#0052cc", "#0066ff", "#00b8d9", "#e0f5fa", "#42586f", "#0b7a55", "#b91c1c", "#7a4d00", "#0052cc", "#0f2440", "#eef3f8", "#0a2a5e", "#ffffff", "#0e9f6e", "#dc2626", "#8a5a00", "#0b0b12", "#ffffff"}, "0 1px 2px rgba(0,60,140,.08),0 8px 22px rgba(0,60,140,.08)"},
      {"warm-paper", "warm-paper", {"#f5f1e8", "#fffdf7", "#efe9db", "#262017", "#6f6450", "#ddd3bd", "#a0271e", "#fff8ec", "#8c1f18", "#a0271e", "#a97e14", "#f3e7c3", "#57503f", "#256b3a", "#b3261e", "#7a4a00", "#8c1f18", "#262017", "#f5f1e8", "#262017", "#fff8ec", "#2e7d46", "#b3261e", "#7a4a00", "#0b0b0e", "#ffffff"}, "0 1px 2px rgba(60,45,10,.06),0 8px 24px rgba(60,45,10,.07)"},
      {"violet", "violet", {"#f7f5ff", "#ffffff", "#efeaff", "#2a2140", "#6f6590", "#ddd6f5", "#7c3aed", "#ffffff", "#6d28d9", "#7c3aed", "#d63384", "#fde7f3", "#51486e", "#166534", "#b91c1c", "#7c4a03", "#6d28d9", "#2a2140", "#f7f5ff", "#2a2140", "#ffffff", "#16a34a", "#dc2626", "#7c4a03", "#0b0b12", "#ffffff"}, "0 1px 2px rgba(80,50,160,.07),0 10px 28px rgba(80,50,160,.09)"},
      {"glass", "glass", {"#eef4ff", "#ffffff", "#f2f6ff", "#1e293b", "#64748b", "#dbe4f0", "#3b82f6", "#ffffff", "#2563eb", "#3b82f6", "#a855f7", "#f3e8ff", "#334155", "#166534", "#b91c1c", "#92400e", "#2563eb", "#1e293b", "#ffffff", "#1e293b", "#ffffff", "#16a34a", "#dc2626", "#92400e", "#0b0b12", "#ffffff"}, "0 12px 32px rgba(30,64,175,.14),0 2px 8px rgba(30,64,175,.08)"},
  };
  // vars 顺序：bg surface surface-2 ink muted line accent accent-ink
  // accent-strong blue gold gold-soft st-ink st-ok st-err st-warn st-run
  // lp-bg lp-ink strip-bg strip-ink ok err warn slide-bg slide-ink
  static UiColor UiTheme::* const kFields[26] = {&UiTheme::background, &UiTheme::surface, &UiTheme::surfaceMuted, &UiTheme::text, &UiTheme::textMuted, &UiTheme::border, &UiTheme::accent, &UiTheme::onAccent, &UiTheme::accentStrong, &UiTheme::blue, &UiTheme::gold, &UiTheme::goldSoft, &UiTheme::statusInk, &UiTheme::statusOk, &UiTheme::statusErr, &UiTheme::statusWarn, &UiTheme::statusRun, &UiTheme::lpBg, &UiTheme::lpInk, &UiTheme::stripBg, &UiTheme::stripInk, &UiTheme::ok, &UiTheme::err, &UiTheme::warn, &UiTheme::slideBg, &UiTheme::slideInk};
  for (int i = 0; i < 5; ++i) {
    const UiTheme& t = builtinUiThemes()[i];
    CHECK_EQ(t.id, std::string(kExpect[i].id));
    CHECK_EQ(t.electronKey, std::string(kExpect[i].ekey));
    for (int j = 0; j < 26; ++j) CHECK_EQ((t.*kFields[j]).hex, std::string(kExpect[i].vars[j]));
    CHECK_EQ(t.shadow, std::string(kExpect[i].shadow));
    CHECK(uiThemeById(t.id) == &t);
    CHECK(uiThemeById(t.electronKey) == &t);  // Electron key 别名可查
    CHECK(t.chrome.liquidGlass);              // 基础玻璃层对 5 主题都开
  }
  CHECK_EQ(defaultUiTheme().electronKey, std::string("vibrant"));
  CHECK(uiThemeById("vibrant") == &defaultUiTheme());
  CHECK(uiThemeById("nope") == nullptr);

  // ---- 主题名（theme-manager.js zh/en/ja/ko）----------------------------
  CHECK_EQ(builtinUiThemes()[0].nameZh, std::string("活力粉青"));
  CHECK_EQ(builtinUiThemes()[1].nameZh, std::string("科技冰蓝"));
  CHECK_EQ(builtinUiThemes()[2].nameZh, std::string("经典暖纸"));
  CHECK_EQ(builtinUiThemes()[3].nameZh, std::string("时尚紫罗兰"));
  CHECK_EQ(builtinUiThemes()[4].nameZh, std::string("液态玻璃"));
  CHECK_EQ(builtinUiThemes()[0].nameEn, std::string("Vibrant Pink & Cyan"));
  CHECK_EQ(builtinUiThemes()[4].nameEn, std::string("Liquid Glass"));
  CHECK_EQ(builtinUiThemes()[2].nameJa, std::string("クラシックウォームペーパー"));
  CHECK_EQ(builtinUiThemes()[3].nameKo, std::string("패션 바이올렛"));

  // ---- 胶囊/小胶囊/主按钮配套色 ------------------------------------------
  const UiTheme& vib = builtinUiThemes()[0];
  CHECK_EQ(vib.capsuleSelectedBg.hex, std::string("#ff4d8d"));  // modtab=--blue 纯色
  CHECK(vib.capsuleGradient.empty());
  CHECK_EQ(vib.pillGradient,
           std::string("linear-gradient(135deg,#ff4d8d,#7c5cff 60%,#06b6d4 130%)"));
  CHECK_EQ(vib.buttonGradient,
           std::string("linear-gradient(135deg,#ff4d8d 0%,#7c5cff 55%,#06b6d4 130%)"));
  CHECK_EQ(vib.buttonHoverBg.hex, std::string("#f02e7a"));
  const UiTheme& warm = builtinUiThemes()[2];
  CHECK_EQ(warm.capsuleSelectedBg.hex, std::string("#a0271e"));
  CHECK_EQ(warm.capsuleSelectedFg.hex, std::string("#ffffff"));  // modtab 字 #fff
  CHECK_EQ(warm.pillSelectedBg.hex, std::string("#262017"));     // pill=--ink
  CHECK_EQ(warm.pillSelectedFg.hex, std::string("#f5f1e8"));     // pill 字=--bg
  CHECK_EQ(warm.buttonFg.hex, std::string("#fff8ec"));           // --accent-ink
  CHECK(warm.buttonGradient.empty() && warm.pillGradient.empty());
  const UiTheme& glass = builtinUiThemes()[4];
  CHECK(near(glass.capsuleSelectedBg.alpha, 0.32));
  CHECK_EQ(glass.capsuleSelectedFg.hex, std::string("#1e3a8a"));
  CHECK(near(glass.buttonBg.alpha, 0.30));
  CHECK_EQ(glass.buttonFg.hex, std::string("#1e3a8a"));
  CHECK(near(glass.buttonHoverBg.alpha, 0.45));
  CHECK_EQ(glass.capsuleGradient,
           std::string("linear-gradient(135deg,rgba(59,130,246,.32),rgba(168,85,247,.32))"));
  CHECK_EQ(glass.bodyBackground,
           std::string("linear-gradient(160deg,#eef4ff 0%,#fdf2f8 45%,#ecfeff 100%)"));

  // ---- 液态玻璃 chrome 参数 ----------------------------------------------
  for (int i = 0; i < 4; ++i) {  // 基础层：blur16 saturate1.6 卡片72% 底栏78%
    const ChromeStyle& ch = builtinUiThemes()[i].chrome;
    CHECK(near(ch.blurRadius, 16) && near(ch.saturate, 1.6));
    CHECK(near(ch.cardAlpha, 0.72) && near(ch.opacity, 0.72));
    CHECK(near(ch.actionbarBlur, 16) && near(ch.actionbarAlpha, 0.78));
    CHECK(near(ch.buttonBlur, 0) && near(ch.buttonAlpha, 0.92));
    CHECK(near(ch.highlight.alpha, 0.85) && near(ch.highlightBottom.alpha, 0.55));
    CHECK(near(ch.cardBorder.alpha, 0));  // 边框用 --line
  }
  CHECK(near(glass.chrome.blurRadius, 24) && near(glass.chrome.saturate, 1.8));
  CHECK(near(glass.chrome.actionbarBlur, 28) && near(glass.chrome.actionbarSaturate, 1.9));
  CHECK(near(glass.chrome.actionbarAlpha, 0.62));
  CHECK(near(glass.chrome.buttonBlur, 16) && near(glass.chrome.buttonSaturate, 1.7));
  CHECK(near(glass.chrome.buttonAlpha, 0.66));
  CHECK(near(glass.chrome.cardBorder.alpha, 0.7));
  CHECK(near(glass.chrome.buttonBorder.alpha, 0.75));

  // ---- 五语文案：模块名逐值（UI_STRINGS mod*）-----------------------------
  CHECK(missingUiTexts().empty());
  // Qt 别名键 54 + Electron UI_STRINGS 全量 845（原 key）+ menu.js 未收 39
  // + i18n 收尾补入 482（运行时池 373 + 占位 13 + 界面主题名 5 + 补译 91）
  CHECK(uiTextEntries().size() == 1420);
  auto T = [](const char* k, UiLang l) { return uiText(k, l); };
  CHECK_EQ(T("module.import", UiLang::ZhCN), std::string("导入歌词"));
  CHECK_EQ(T("module.import", UiLang::En), std::string("Import Lyrics"));
  CHECK_EQ(T("module.proof", UiLang::Ko), std::string("가사 교정"));
  CHECK_EQ(T("module.split", UiLang::En), std::string("Paginate"));
  CHECK_EQ(T("module.para", UiLang::Ko), std::string("문단"));
  CHECK_EQ(T("module.extra", UiLang::En), std::string("Translate & Pinyin"));
  CHECK_EQ(T("module.preview", UiLang::ZhCN), std::string("分页预览"));
  CHECK_EQ(T("module.preview", UiLang::Ja), std::string("スライドプレビュー"));
  CHECK_EQ(T("module.library", UiLang::En), std::string("Song Library"));
  CHECK_EQ(T("module.library", UiLang::Ja), std::string("曲ライブラリ"));
  // 菜单（menu.js）与检查更新
  CHECK_EQ(T("menu.file", UiLang::Ja), std::string("ファイル"));
  CHECK_EQ(T("menu.view", UiLang::Ko), std::string("보기"));
  CHECK_EQ(T("button.checkUpdate", UiLang::Ja), std::string("アップデートを確認"));
  CHECK_EQ(T("button.checkUpdate", UiLang::En), std::string("Check for Updates"));
  // 设置：界面语言/备用线路（uiLangLabel/nettestRelay）
  CHECK_EQ(T("settings.language", UiLang::ZhTW), std::string("介面語言"));
  CHECK_EQ(T("settings.backupLine", UiLang::Ja), std::string("予備回線"));
  CHECK_EQ(T("settings.backupLine", UiLang::Ko), std::string("예비 회선"));
  // 补齐条目抽查
  CHECK_EQ(T("import.searchTab", UiLang::ZhCN), std::string("全网搜索"));
  CHECK_EQ(T("proof.smartClean", UiLang::En), std::string("Smart cleanup"));
  CHECK_EQ(T("style.themeBuiltIn", UiLang::Ko), std::string("테마 스타일 (내장)"));
  CHECK_EQ(T("extra.addPinyin", UiLang::Ja), std::string("ピンインを追加"));
  CHECK_EQ(T("button.feedback", UiLang::ZhCN), std::string("反馈"));
  CHECK_EQ(T("settings.theme", UiLang::En), std::string("Theme"));
  // 五语齐全且无未过审叫法
  for (const auto& e : uiTextEntries()) {
    for (UiLang l : allUiLangs())
      // themeSuffix zh 两格有意为空（批4-B G28）
      CHECK(e.key == "themeSuffix" || !uiText(e.key, l).empty());
    CHECK(e.texts[0].find("中转") == std::string::npos);
    CHECK(e.texts[0].find("VPN") == std::string::npos);
  }

  // ---- Electron 全量文案（UI_STRINGS 845 原 key + menu.js 未收 39）----
  {
    std::set<std::string> keys;
    int electronKeys = 0, menuKeys = 0, emptyCells = 0;
    for (const auto& e : uiTextEntries()) {
      CHECK(keys.insert(e.key).second);  // 无重复 key
      if (e.key.find('.') == std::string::npos) ++electronKeys;
      if (e.key.rfind("menu.", 0) == 0) ++menuKeys;
      for (int i = 0; i < 5; ++i)
        if (e.texts[i].empty()) {
          ++emptyCells;
          // 空串仅 themeSuffix 的 zh-CN/zh-TW 两格（Electron 原样）
          CHECK(e.key == "themeSuffix" && i < 2);
        }
    }
    CHECK(electronKeys == 1218);  // 845 初表 + 373 运行时并入池（原 key 无点）
    CHECK(menuKeys == 45);  // 原有 6 + 未收补入 39
    CHECK(emptyCells == 2);
    CHECK(missingUiTexts().empty());
    // themeSuffix：zh 空串保留且不回退 en（批4-B G28）
    CHECK_EQ(T("themeSuffix", UiLang::En), std::string(" Theme"));
    CHECK_EQ(T("themeSuffix", UiLang::ZhCN), std::string(""));
    CHECK_EQ(T("themeSuffix", UiLang::ZhTW), std::string(""));
    CHECK_EQ(T("themeSuffix", UiLang::Ja), std::string(" テーマ"));
    // 各模块抽查（Electron 原 key 逐值）
    CHECK_EQ(T("modXf", UiLang::ZhCN), std::string("翻译·拼音"));
    CHECK_EQ(T("loadPasteAppend", UiLang::Ko),
             std::string("현재 가사에 추가"));
    CHECK_EQ(T("exportFmt", UiLang::Ja), std::string("書き出し形式"));
    CHECK_EQ(T("ssCentralTitle", UiLang::ZhTW), std::string("共享歌庫"));
    CHECK_EQ(T("nettestRelay", UiLang::En), std::string("Backup route"));
    CHECK_EQ(T("uiLangLabel", UiLang::Ko),
             std::string("인터페이스 언어"));
    CHECK_EQ(T("fbkBtn", UiLang::ZhCN), std::string("反馈"));
    CHECK_EQ(T("pvBgPlay", UiLang::Ko), std::string("재생"));
    // 菜单未收 39 条齐全：五语非空，zh-TW 已补繁体（批4-B G26）
    static const char* kMenu39[] = {
        "newClear", "pasteClipboard", "openTextFile", "importSheet",
        "importPro", "exportTxt", "exportPro", "exportPro6",
        "exportProbundle", "copyPaged", "undo", "redo", "cut", "copy",
        "paste", "pasteAndMatchStyle", "del", "selectAll", "quit",
        "loadPaste", "organize", "score", "clean", "toSimplified",
        "toTraditional", "demo", "translateToggle", "pinyinToggle",
        "generate", "theme", "zoomIn", "zoomOut", "zoomReset",
        "fullscreen", "reload", "usage", "feedback", "runlog", "about"};
    CHECK(sizeof(kMenu39) / sizeof(kMenu39[0]) == 39);
    for (const char* k : kMenu39) {
      const std::string key = std::string("menu.") + k;
      CHECK(keys.count(key) == 1);
      for (UiLang l : allUiLangs()) CHECK(uiText(key, l) != key);
      CHECK(!T(key.c_str(), UiLang::ZhTW).empty());
    }
    CHECK_EQ(T("menu.exportPro", UiLang::ZhCN),
             std::string("导出 .pro（ProPresenter 7）"));
    // zh-TW 列实值繁体（批4集成收口：防列错位/回退简体回归，
    // 此前唯一失败 ui_align 即 zh-TW 列问题）
    CHECK_EQ(T("menu.file", UiLang::ZhTW), std::string("檔案"));
    CHECK_EQ(T("menu.edit", UiLang::ZhTW), std::string("編輯"));
    CHECK_EQ(T("menu.exportPro", UiLang::ZhTW),
             std::string("匯出 .pro（ProPresenter 7）"));
    CHECK_EQ(T("menu.about", UiLang::En),
             std::string("About Pro Pages tool"));
    CHECK_EQ(T("menu.quit", UiLang::Ja), std::string("終了"));
  }

  std::printf("%s ui_align: %d checks, %d failures\n",
              failures ? "FAIL" : "PASS", checks, failures);
  return failures ? 1 : 0;
}
