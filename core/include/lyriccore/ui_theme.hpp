#pragma once
#include <string>
#include <vector>
namespace lyriccore {
// 界面主题数据（5 个）。色值逐值对齐 Electron 桌面版：
// files/desktop-lyric-tool/app/theme-{vibrant,ice-blue,warm-paper,violet,glass}.css
// 的 body CSS 变量（每主题 27 个变量全收，见 UI_ALIGN.md），叠加
// app/index.html 基础液态玻璃 chrome 层（L790-815）与各主题对
// .modtab/.pill/.btn.primary 的覆盖。主题名对齐 theme-manager.js THEMES
// （zh/en/ja/ko 四语，Electron 无 zh-TW 主题名）。
// 与幻灯片主题样式（theme.hpp 的 .proTheme 样式）是两回事，勿混。
// Qt id 保留既有存值（theme-vibrant 等，已写入用户设置/测试）；
// Electron 主题 key 存 electronKey，uiThemeById 两者都认。
// 液态玻璃只作用于 chrome 样式层（卡片/导航胶囊/按钮等外壳），
// 不进歌词内容区：数据上以 ChromeStyle 单独承载，内容色板不带玻璃参数。
// 注意：Electron 基础层对全部 5 主题都启用液态玻璃 chrome
// （blur 16px saturate(1.6)、卡片 surface 72%），glass 主题再加强
// （blur 24px saturate(1.8) 等）；暖纸不是无玻璃。
struct UiColor {
  std::string hex;    // "#rrggbb"（Electron CSS 原文小写；#fff 展开为 #ffffff）
  double alpha = 1.0; // 0..1
};
struct ChromeStyle {
  bool liquidGlass = false;   // 是否启用液态玻璃（仅 chrome 层）
  double blurRadius = 0;      // 卡片背景模糊半径 px（liquidGlass 时有效）
  double opacity = 1.0;       // 卡片背景不透明度 0..1（= cardAlpha，兼容旧字段）
  UiColor highlight{"#ffffff", 0.85};  // 玻璃上高光边（inset 0 1px 0）
  double saturate = 1.6;               // 卡片 backdrop saturate
  double cardAlpha = 0.72;             // 卡片 surface 混合不透明度
  double actionbarBlur = 16;           // 底栏模糊 px
  double actionbarSaturate = 1.6;
  double actionbarAlpha = 0.78;
  double buttonBlur = 0;               // 非主按钮模糊 px（基础层 0，仅半透明）
  double buttonSaturate = 1.0;
  double buttonAlpha = 0.92;           // 非主按钮 surface 混合不透明度
  UiColor highlightBottom{"#ffffff", 0.55};  // 玻璃下高光边（inset 0 -1px 0）
  // 卡片/按钮边框色；alpha=0 表示用主题 border（--line），glass 主题为半透明白。
  UiColor cardBorder{"#000000", 0.0};
  UiColor buttonBorder{"#000000", 0.0};
};
struct UiTheme {
  std::string id;      // Qt 存值 id（theme-vibrant/ice-blue/warm-paper/violet/glass）
  std::string nameZh;  // 主题名简体（theme-manager.js zh）
  UiColor background;    // --bg
  UiColor surface;       // --surface
  UiColor surfaceMuted;  // --surface-2
  UiColor text;          // --ink
  UiColor textMuted;     // --muted
  UiColor border;        // --line
  UiColor accent;        // --accent
  UiColor onAccent;      // --accent-ink（强调色上的文字）
  // 选中模块胶囊 .modtab[aria-pressed=true]：底色首色（渐变时为渐变首停，
  // 全文见 capsuleGradient；glass 为 rgba(59,130,246,.32) 故 alpha=0.32）。
  UiColor capsuleSelectedBg;
  UiColor capsuleSelectedFg;
  // 主按钮 .btn.primary：底色首色（渐变全文见 buttonGradient）。
  UiColor buttonBg;
  UiColor buttonFg;
  UiColor buttonHoverBg;  // .btn.primary:hover 首色（渐变全文见 buttonHoverGradient）
  ChromeStyle chrome;
  // ---- Electron 对齐扩充（2026-12-16，UI_ALIGN.md）----
  std::string electronKey;  // theme-manager.js key（vibrant/ice-blue/warm-paper/violet/glass）
  std::string nameEn;
  std::string nameJa;
  std::string nameKo;
  UiColor accentStrong;  // --accent-strong
  UiColor blue;          // --blue
  UiColor gold;          // --gold
  UiColor goldSoft;      // --gold-soft
  UiColor statusInk;     // --st-ink
  UiColor statusOk;      // --st-ok
  UiColor statusErr;     // --st-err
  UiColor statusWarn;    // --st-warn
  UiColor statusRun;     // --st-run
  UiColor lpBg;          // --lp-bg（toast/进度条底）
  UiColor lpInk;         // --lp-ink
  UiColor stripBg;       // --strip-bg
  UiColor stripInk;      // --strip-ink
  UiColor ok;            // --ok
  UiColor err;           // --err
  UiColor warn;          // --warn
  UiColor slideBg;       // --slide-bg（预览幻灯片底，非 chrome）
  UiColor slideInk;      // --slide-ink
  // 选中小胶囊 .pill[aria-pressed=true]（与模块胶囊规则不同：活力/紫罗兰
  // 为渐变、暖纸为 --ink 底 --bg 字、glass 为半透明渐变深蓝字）。
  UiColor pillSelectedBg;
  UiColor pillSelectedFg;
  std::string shadow;              // --shadow 原文
  std::string capsuleGradient;     // 空=纯色 capsuleSelectedBg
  std::string pillGradient;        // 空=纯色 pillSelectedBg
  std::string buttonGradient;      // 空=纯色 buttonBg
  std::string buttonHoverGradient; // 空=纯色 buttonHoverBg
  std::string leadTitle;           // .lead h1 渐变原文或纯色；空=基础层默认
  std::string bodyBackground;      // body 背景覆盖（仅 glass 渐变）；空=--bg 纯色
};

// 5 个内置界面主题（顺序同 Electron THEMES：vibrant/ice-blue/warm-paper/violet/glass）。
const std::vector<UiTheme>& builtinUiThemes();
// 按 Qt id 或 Electron key 查主题；找不到返回 nullptr。
const UiTheme* uiThemeById(const std::string& id);
// 默认主题（活力粉青 vibrant）；非法 id 回退到它（同语言非法回退口径）。
const UiTheme& defaultUiTheme();
const UiTheme& uiThemeOrDefault(const std::string& id);
}  // namespace lyriccore
