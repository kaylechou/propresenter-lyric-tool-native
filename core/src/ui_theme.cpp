#include "lyriccore/ui_theme.hpp"
namespace lyriccore {
namespace {
UiColor c(const char* hex, double alpha = 1.0) { return UiColor{hex, alpha}; }
}  // namespace

// 色值由 Electron theme-*.css 的 body 变量逐值抄录（27 变量/主题），
// 胶囊/按钮配套色按 index.html 基础规则 + 各主题覆盖合成，
// chrome 参数按 index.html 基础液态玻璃层（blur16/saturate1.6/卡片72%）
// 与 theme-glass.css 加强层（blur24/saturate1.8/底栏28/1.9/62%）抄录。
// 核对明细见 qt-native/docs/UI_ALIGN.md。
const std::vector<UiTheme>& builtinUiThemes() {
  static const std::vector<UiTheme> themes = {
{"theme-vibrant", "活力粉青", c("#fbfcff"), c("#ffffff"), c("#f2f5ff"), c("#1d2438"), c("#667085"), c("#e3e8f5"), c("#ff4d8d"), c("#ffffff"), c("#ff4d8d"), c("#ffffff"), c("#ff4d8d"), c("#ffffff"), c("#f02e7a"), ChromeStyle{true, 16, 0.72, c("#ffffff", 0.85), 1.6, 0.72, 16, 1.6, 0.78, 0, 1.0, 0.92, c("#ffffff", 0.55), c("#000000", 0), c("#000000", 0)}, "vibrant", "Vibrant Pink & Cyan", "ビビッドピンク＆シアン", "비비드 핑크·시안", c("#f02e7a"), c("#ff4d8d"), c("#06b6d4"), c("#e0f7fb"), c("#475069"), c("#166534"), c("#b91c1c"), c("#92400e"), c("#c2185b"), c("#1d2438"), c("#fbfcff"), c("#1d2438"), c("#ffffff"), c("#16a34a"), c("#dc2626"), c("#a33d00"), c("#0b0b12"), c("#ffffff"), c("#ff4d8d"), c("#ffffff"), "0 1px 2px rgba(30,40,90,.06),0 10px 28px rgba(30,40,90,.08)", "", "linear-gradient(135deg,#ff4d8d,#7c5cff 60%,#06b6d4 130%)", "linear-gradient(135deg,#ff4d8d 0%,#7c5cff 55%,#06b6d4 130%)", "linear-gradient(135deg,#f02e7a 0%,#6d4dff 55%,#00a8c8 130%)", "linear-gradient(92deg,#ff4d8d 0%,#7c5cff 52%,#06b6d4 100%)", ""},
      {"ice-blue", "科技冰蓝", c("#eef3f8"), c("#ffffff"), c("#e4edf5"), c("#0f2440"), c("#5b7190"), c("#c9d8e8"), c("#0066ff"), c("#ffffff"), c("#0066ff"), c("#ffffff"), c("#0066ff"), c("#ffffff"), c("#0052cc"), ChromeStyle{true, 16, 0.72, c("#ffffff", 0.85), 1.6, 0.72, 16, 1.6, 0.78, 0, 1.0, 0.92, c("#ffffff", 0.55), c("#000000", 0), c("#000000", 0)}, "ice-blue", "Tech Ice Blue", "テクノアイスブルー", "테크 아이스 블루", c("#0052cc"), c("#0066ff"), c("#00b8d9"), c("#e0f5fa"), c("#42586f"), c("#0b7a55"), c("#b91c1c"), c("#7a4d00"), c("#0052cc"), c("#0f2440"), c("#eef3f8"), c("#0a2a5e"), c("#ffffff"), c("#0e9f6e"), c("#dc2626"), c("#8a5a00"), c("#0b0b12"), c("#ffffff"), c("#0066ff"), c("#ffffff"), "0 1px 2px rgba(0,60,140,.08),0 8px 22px rgba(0,60,140,.08)", "", "", "", "", "#0a2a5e", ""},
      {"warm-paper", "经典暖纸", c("#f5f1e8"), c("#fffdf7"), c("#efe9db"), c("#262017"), c("#6f6450"), c("#ddd3bd"), c("#a0271e"), c("#fff8ec"), c("#a0271e"), c("#ffffff"), c("#a0271e"), c("#fff8ec"), c("#8c1f18"), ChromeStyle{true, 16, 0.72, c("#ffffff", 0.85), 1.6, 0.72, 16, 1.6, 0.78, 0, 1.0, 0.92, c("#ffffff", 0.55), c("#000000", 0), c("#000000", 0)}, "warm-paper", "Classic Warm Paper", "クラシックウォームペーパー", "클래식 웜 페이퍼", c("#8c1f18"), c("#a0271e"), c("#a97e14"), c("#f3e7c3"), c("#57503f"), c("#256b3a"), c("#b3261e"), c("#7a4a00"), c("#8c1f18"), c("#262017"), c("#f5f1e8"), c("#262017"), c("#fff8ec"), c("#2e7d46"), c("#b3261e"), c("#7a4a00"), c("#0b0b0e"), c("#ffffff"), c("#262017"), c("#f5f1e8"), "0 1px 2px rgba(60,45,10,.06),0 8px 24px rgba(60,45,10,.07)", "", "", "", "", "", ""},
      {"violet", "时尚紫罗兰", c("#f7f5ff"), c("#ffffff"), c("#efeaff"), c("#2a2140"), c("#6f6590"), c("#ddd6f5"), c("#7c3aed"), c("#ffffff"), c("#7c3aed"), c("#ffffff"), c("#7c3aed"), c("#ffffff"), c("#6d28d9"), ChromeStyle{true, 16, 0.72, c("#ffffff", 0.85), 1.6, 0.72, 16, 1.6, 0.78, 0, 1.0, 0.92, c("#ffffff", 0.55), c("#000000", 0), c("#000000", 0)}, "violet", "Fashion Violet", "ファッションバイオレット", "패션 바이올렛", c("#6d28d9"), c("#7c3aed"), c("#d63384"), c("#fde7f3"), c("#51486e"), c("#166534"), c("#b91c1c"), c("#7c4a03"), c("#6d28d9"), c("#2a2140"), c("#f7f5ff"), c("#2a2140"), c("#ffffff"), c("#16a34a"), c("#dc2626"), c("#7c4a03"), c("#0b0b12"), c("#ffffff"), c("#7c3aed"), c("#ffffff"), "0 1px 2px rgba(80,50,160,.07),0 10px 28px rgba(80,50,160,.09)", "", "linear-gradient(135deg,#7c3aed,#d63384 130%)", "linear-gradient(135deg,#7c3aed 0%,#d63384 130%)", "linear-gradient(135deg,#6d28d9 0%,#c2257a 130%)", "linear-gradient(92deg,#7c3aed 0%,#d63384 100%)", ""},
      {"glass", "液态玻璃", c("#eef4ff"), c("#ffffff"), c("#f2f6ff"), c("#1e293b"), c("#64748b"), c("#dbe4f0"), c("#3b82f6"), c("#ffffff"), c("#3b82f6", 0.32), c("#1e3a8a"), c("#3b82f6", 0.3), c("#1e3a8a"), c("#3b82f6", 0.45), ChromeStyle{true, 24, 0.72, c("#ffffff", 0.9), 1.8, 0.72, 28, 1.9, 0.62, 16, 1.7, 0.66, c("#ffffff", 0.5), c("#ffffff", 0.7), c("#ffffff", 0.75)}, "glass", "Liquid Glass", "リキッドガラス", "리퀴드 글래스", c("#2563eb"), c("#3b82f6"), c("#a855f7"), c("#f3e8ff"), c("#334155"), c("#166534"), c("#b91c1c"), c("#92400e"), c("#2563eb"), c("#1e293b"), c("#ffffff"), c("#1e293b"), c("#ffffff"), c("#16a34a"), c("#dc2626"), c("#92400e"), c("#0b0b12"), c("#ffffff"), c("#3b82f6", 0.32), c("#1e3a8a"), "0 12px 32px rgba(30,64,175,.14),0 2px 8px rgba(30,64,175,.08)", "linear-gradient(135deg,rgba(59,130,246,.32),rgba(168,85,247,.32))", "linear-gradient(135deg,rgba(59,130,246,.32),rgba(168,85,247,.32))", "linear-gradient(135deg,rgba(59,130,246,.3),rgba(168,85,247,.3))", "linear-gradient(135deg,rgba(59,130,246,.45),rgba(168,85,247,.45))", "linear-gradient(92deg,#3b82f6 0%,#a855f7 52%,#06b6d4 100%)", "linear-gradient(160deg,#eef4ff 0%,#fdf2f8 45%,#ecfeff 100%)"},
  };
  return themes;
}
const UiTheme* uiThemeById(const std::string& id) {
  for (const auto& t : builtinUiThemes())
    if (t.id == id || t.electronKey == id) return &t;
  return nullptr;
}
const UiTheme& defaultUiTheme() { return builtinUiThemes().front(); }
const UiTheme& uiThemeOrDefault(const std::string& id) {
  const UiTheme* t = uiThemeById(id);
  return t ? *t : defaultUiTheme();
}
}  // namespace lyriccore
