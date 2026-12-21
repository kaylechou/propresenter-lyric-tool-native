#include "lyriccore/theme.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace lyriccore {
namespace {
const ThemeStyle kBuiltinThemes[] = {
#include "theme_data.inc"
};
std::string stripSpaces(const std::string& s) {
  std::string o;
  for (char c : s) if (c != ' ') o += c;
  return o;
}
}  // namespace

Rgb hexToRgb(const std::string& hex) {
  unsigned r = 255, g = 255, b = 255;
  if (hex.size() != 7 || hex[0] != '#' ||
      std::sscanf(hex.c_str() + 1, "%2x%2x%2x", &r, &g, &b) != 3)
    return Rgb{1, 1, 1};
  return Rgb{r / 255.0, g / 255.0, b / 255.0};
}
std::string rgbToHex(Rgb c) {
  auto ch = [](double v) {
    long n = std::lround(std::clamp(v, 0.0, 1.0) * 255.0);
    return static_cast<unsigned>(n);
  };
  char buf[8];
  std::snprintf(buf, sizeof(buf), "%02X%02X%02X", ch(c.r), ch(c.g), ch(c.b));
  return buf;
}

Rgb ThemeStyle::color() const { return hexToRgb(colorHex); }
Rgb ThemeStyle::strokeColor() const { return hexToRgb(strokeColorHex); }
TextShadow ThemeStyle::textShadow() const {
  return TextShadow{shadow.angle, shadow.offset, shadow.radius,
                    shadow.opacity, hexToRgb(shadow.colorHex)};
}

const std::vector<ThemeStyle>& builtinThemes() {
  static const std::vector<ThemeStyle> themes(
      std::begin(kBuiltinThemes), std::end(kBuiltinThemes));
  return themes;
}
const ThemeStyle* themeById(const std::string& id) {
  for (const auto& t : builtinThemes())
    if (t.id == id) return &t;
  return nullptr;
}

double themeMainPt(const ThemeStyle& theme) {
  double s = theme.size;
  while (std::lround(s * 92.0 / 120.0) < 36 ||
         std::lround(s * 50.0 / 120.0) < 24)
    s += 1.0;
  return s;
}

void applyTheme(const ThemeStyle& theme, ProOptions& opt) {
  opt.fontName = stripSpaces(theme.fontFamily);
  opt.fontFamily = theme.fontFamily;
  opt.color = theme.color();
  opt.gradient = theme.gradient;  // 全歌渐变同步；主题无渐变则清残留
  opt.strokeColor = theme.strokeColor();
  opt.strokeWidthAt720 =
      theme.size > 0 ? 100.0 * theme.strokeWidth / theme.size : 0.0;
  opt.bold = theme.bold;
  opt.italic = theme.italic;
  opt.align = theme.align;
  opt.lineHeight = theme.lineHeight;
  if (theme.hasShadow) opt.shadow = theme.textShadow();
  else opt.shadow.reset();
}
void applyTheme(const ThemeStyle& theme, PptxOptions& opt) {
  opt.fontName = theme.fontFamily;
  opt.color = theme.color();
  opt.gradient = theme.gradient;  // 与 .pro 同口径（C路审计：此前 pptx 漏渐变）
  opt.strokeColor = theme.strokeColor();
  opt.strokeWidthPt =
      theme.size > 0 ? 63.0 * theme.strokeWidth / theme.size : 0.0;
  opt.bold = theme.bold;
  opt.italic = theme.italic;
  opt.align = theme.align;
  opt.lineHeight = theme.lineHeight;
  if (theme.hasShadow) opt.shadow = theme.textShadow();
  else opt.shadow.reset();
}
}  // namespace lyriccore
