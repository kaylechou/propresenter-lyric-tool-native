#include "ui_style.hpp"
#include <QColor>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <map>

// 界面外壳样式生成（批2-D 精修）：5 界面主题色值逐值对齐 Electron
// （core 数据不动），本层只做三件事——
// 1) 液态玻璃质感：半透明浮层（卡片/分组/菜单/下拉/页签）+ 高光边
//    + 圆角 + 渐变选中胶囊，透出 GlassBackdrop 的真模糊背景层；
// 2) 对比度 AA：弱化字与选中胶囊/小胶囊/主按钮底色在渲染层沿原
//    色相加深/提亮到 WCAG AA 正文 4.5:1（渐变逐停点验，审计 G33
//    活力粉青胶囊 3.14/青端 2.43、冰蓝/玻璃弱化字 4.47/4.31）；
// 3) 深色液态玻璃档（审计 B29/G34）：数据在本层，见 ui_style.hpp。
// 歌词内容区（预览列表/幻灯）恒 slideBg/slideInk 纯色，不带玻璃。
// 勾选对勾/单选圆点图在静态库 qrc 里，全局初始化防链接器丢弃
// （Q_INIT_RESOURCE 必须在全局作用域，命名空间内符号名对不上）。
static void initUiIcons() { Q_INIT_RESOURCE(ui_icons); }
namespace uistyle {
namespace {
QString rgba(const QColor& c, double alpha) {
  return QStringLiteral("rgba(%1,%2,%3,%4)")
      .arg(c.red()).arg(c.green()).arg(c.blue())
      .arg(QString::number(alpha, 'f', 3));
}
QColor qcolorOf(const lyriccore::UiColor& c) {
  QColor col(QString::fromUtf8(c.hex));
  return col.isValid() ? col : QColor(Qt::black);
}
// 半透明色按 under 合成后的不透明色（对比度实算口径）。
QColor composite(const QColor& fg, double alpha, const QColor& under) {
  const double a = std::clamp(alpha, 0.0, 1.0);
  return QColor::fromRgbF(fg.redF() * a + under.redF() * (1 - a),
                          fg.greenF() * a + under.greenF() * (1 - a),
                          fg.blueF() * a + under.blueF() * (1 - a));
}
double relLuminance(const QColor& c) {
  auto lin = [](double v) {
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) +
         0.0722 * lin(c.blueF());
}
double contrastOf(const QColor& a, const QColor& b) {
  const double la = relLuminance(a), lb = relLuminance(b);
  return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}
QColor mixToward(const QColor& c, const QColor& target, double t) {
  return QColor::fromRgbF(c.redF() + (target.redF() - c.redF()) * t,
                          c.greenF() + (target.greenF() - c.greenF()) * t,
                          c.blueF() + (target.blueF() - c.blueF()) * t);
}
// 把底色沿原色相推离字色（浅字加深、深字提亮）直到对比度达标；
// 已达标原样返回。alpha 保留（半透明胶囊按合成色验、只改 rgb）。
QColor adjustBgForContrast(const QColor& bg, double alpha,
                           const QColor& fg, const QColor& under,
                           double target = 4.55) {
  if (contrastOf(fg, composite(bg, alpha, under)) >= target) return bg;
  const QColor dir = relLuminance(fg) > relLuminance(composite(bg, alpha, under))
                         ? QColor(Qt::black)
                         : QColor(Qt::white);
  for (double t = 0.02; t <= 0.9; t += 0.02) {
    const QColor cand = mixToward(bg, dir, t);
    if (contrastOf(fg, composite(cand, alpha, under)) >= target) return cand;
  }
  return mixToward(bg, dir, 0.9);
}
// 把字色推离底色直到达标（弱化字加深/提亮一档，色相不变）。
QColor adjustFgForContrast(const QColor& fg, const QColor& bg,
                           double target = 4.55) {
  if (contrastOf(fg, bg) >= target) return fg;
  const QColor dir = relLuminance(bg) > relLuminance(fg) ? QColor(Qt::black)
                                                          : QColor(Qt::white);
  for (double t = 0.02; t <= 0.9; t += 0.02) {
    const QColor cand = mixToward(fg, dir, t);
    if (contrastOf(cand, bg) >= target) return cand;
  }
  return mixToward(fg, dir, 0.9);
}

struct GradientStop {
  QColor color;
  double alpha = 1.0;
  double pos = 0.0;
};
bool parseCssGradient(const QString& css, double* deg,
                      std::vector<GradientStop>* stops) {
  static const QRegularExpression re(
      QStringLiteral(R"(linear-gradient\(\s*([0-9.]+)deg\s*,(.+)\))"));
  const auto m = re.match(css.trimmed());
  if (!m.hasMatch()) return false;
  *deg = m.captured(1).toDouble();
  stops->clear();
  static const QRegularExpression stopRe(QStringLiteral(
      R"((#[0-9a-fA-F]{3,8}|rgba?\([^)]*\))\s*([0-9.]+)?%?)"));
  auto it = stopRe.globalMatch(m.captured(2));
  int idx = 0;
  while (it.hasNext()) {
    const auto sm = it.next();
    const QString raw = sm.captured(1);
    QColor col;
    double alpha = 1.0;
    if (raw.startsWith('#')) {
      col = QColor(raw);
    } else {
      static const QRegularExpression rgbRe(QStringLiteral(
          R"(rgba?\(\s*([0-9]+)\s*,\s*([0-9]+)\s*,\s*([0-9]+)\s*(?:,\s*([0-9.]+)\s*)?\))"));
      const auto rm = rgbRe.match(raw);
      if (!rm.hasMatch()) continue;
      col = QColor(rm.captured(1).toInt(), rm.captured(2).toInt(),
                   rm.captured(3).toInt());
      if (!rm.captured(4).isEmpty()) alpha = rm.captured(4).toDouble();
    }
    if (!col.isValid()) continue;
    // 位置缺省按序号均分；>100% 的停点（Electron 130%）钳到 1。
    double pos = sm.captured(2).isEmpty() ? (idx == 0 ? 0.0 : 1.0)
                                          : sm.captured(2).toDouble() / 100.0;
    stops->push_back({col, alpha, std::clamp(pos, 0.0, 1.0)});
    ++idx;
  }
  return stops->size() >= 2;
}
QString gradientStopsToQss(double deg,
                           const std::vector<GradientStop>& stops) {
  // CSS 角度：0deg=向上、顺时针；QSS 用起止点坐标（0..1）。
  const double rad = (deg - 90.0) * 3.141592653589793 / 180.0;
  const double dx = std::cos(rad) / 2, dy = std::sin(rad) / 2;
  QStringList parts;
  for (const auto& s : stops)
    parts << QStringLiteral("stop:%1 %2")
                 .arg(QString::number(s.pos, 'f', 3), rgba(s.color, s.alpha));
  return QStringLiteral("qlineargradient(x1:%1,y1:%2,x2:%3,y2:%4,%5)")
      .arg(QString::number(0.5 - dx, 'f', 3), QString::number(0.5 - dy, 'f', 3),
           QString::number(0.5 + dx, 'f', 3), QString::number(0.5 + dy, 'f', 3),
           parts.join(QStringLiteral(",")));
}
// 渐变底 + 字色：逐停点校到 AA 后转 QSS；解析失败返回空串。
QString aaGradientToQss(const QString& css, const QColor& fg,
                        const QColor& under) {
  double deg = 135;
  std::vector<GradientStop> stops;
  if (!parseCssGradient(css, &deg, &stops)) return QString();
  for (auto& s : stops)
    s.color = adjustBgForContrast(s.color, s.alpha, fg, under);
  return gradientStopsToQss(deg, stops);
}
QString aaSolidToQss(const lyriccore::UiColor& bg, const QColor& fg,
                     const QColor& under) {
  const QColor adj =
      adjustBgForContrast(qcolorOf(bg), bg.alpha, fg, under);
  return bg.alpha >= 0.999 ? adj.name() : rgba(adj, bg.alpha);
}
// 选中态底（胶囊/小胶囊/主按钮）：有渐变用渐变（逐停点 AA），
// 否则纯色（AA 校正）；字色恒主题配套色，不改字色保配套关系。
QString aaBgOf(const std::string& gradient, const lyriccore::UiColor& solid,
               const lyriccore::UiColor& fg, const QColor& under) {
  if (!gradient.empty()) {
    const QString q = aaGradientToQss(QString::fromUtf8(gradient),
                                      qcolorOf(fg), under);
    if (!q.isEmpty()) return q;
  }
  return aaSolidToQss(solid, qcolorOf(fg), under);
}
}  // namespace

QString colorToQss(const lyriccore::UiColor& c) {
  const QColor col = qcolorOf(c);
  if (c.alpha >= 0.999) return col.name();
  return rgba(col, c.alpha);
}

QString cssGradientToQss(const QString& css) {
  double deg = 135;
  std::vector<GradientStop> stops;
  if (!parseCssGradient(css, &deg, &stops)) return QString();
  return gradientStopsToQss(deg, stops);
}

double contrastRatio(const lyriccore::UiColor& fg,
                     const lyriccore::UiColor& bg,
                     const lyriccore::UiColor& under) {
  const QColor u = qcolorOf(under);
  return contrastOf(composite(qcolorOf(fg), fg.alpha, u),
                    composite(qcolorOf(bg), bg.alpha, u));
}

bool isDarkTheme(const lyriccore::UiTheme& t) {
  return relLuminance(qcolorOf(t.background)) < 0.2;
}

const lyriccore::UiTheme& darkGlassTheme() {
  using lyriccore::ChromeStyle;
  using lyriccore::UiColor;
  using lyriccore::UiTheme;
  auto c = [](const char* hex, double alpha = 1.0) {
    return UiColor{hex, alpha};
  };
  // 半透明深色浮层（用户参考图口径）：深蓝灰 body 渐变、卡片
  // surface alpha .62 透出真模糊光晕、白高光边、蓝紫渐变选中胶囊
  // 白字逐停点 AA（#2563eb 5.17 / #6d28d9 7.10 实算）。
  static const UiTheme theme = {
      "dark-glass", "深色液态玻璃", c("#0b1220"), c("#182335"),
      c("#22314a"), c("#eef2f8"), c("#a8b6c8"), c("#ffffff", 0.14),
      c("#5ea2ff"), c("#0b1220"), c("#2563eb"), c("#ffffff"),
      c("#2563eb"), c("#ffffff"), c("#1d4ed8"),
      ChromeStyle{true, 24, 0.62, c("#ffffff", 0.38), 1.7, 0.62, 28, 1.8,
                  0.66, 16, 1.6, 0.55, c("#ffffff", 0.12),
                  c("#ffffff", 0.16), c("#ffffff", 0.18)},
      "dark-glass", "Dark Liquid Glass", "ダークリキッドグラス",
      "다크 리퀴드 글라스", c("#7db4ff"), c("#5ea2ff"), c("#f0b429"),
      c("#2e2410"), c("#c3d0e2"), c("#4ade80"), c("#f87171"),
      c("#fbbf24"), c("#7dd3fc"), c("#eef2f8"), c("#0b1220"),
      c("#0a2a5e"), c("#ffffff"), c("#4ade80"), c("#f87171"),
      c("#fbbf24"), c("#0b0b12"), c("#ffffff"), c("#2563eb"),
      c("#ffffff"), "0 12px 32px rgba(0,0,0,.45),0 2px 8px rgba(0,0,0,.35)",
      "linear-gradient(135deg,#2563eb 0%,#6d28d9 100%)",
      "linear-gradient(135deg,#2563eb 0%,#6d28d9 100%)",
      "linear-gradient(135deg,#2563eb 0%,#6d28d9 100%)",
      "linear-gradient(135deg,#1d4ed8 0%,#5b21b6 100%)",
      "linear-gradient(92deg,#7db4ff 0%,#a78bfa 52%,#22d3ee 100%)",
      "linear-gradient(160deg,#0a1120 0%,#111c30 45%,#0c1526 100%)"};
  return theme;
}

const std::vector<lyriccore::UiTheme>& allUiThemes() {
  static const std::vector<lyriccore::UiTheme> themes = [] {
    std::vector<lyriccore::UiTheme> v = lyriccore::builtinUiThemes();
    v.push_back(darkGlassTheme());
    return v;
  }();
  return themes;
}

const lyriccore::UiTheme& resolveUiTheme(const std::string& id) {
  for (const auto& t : allUiThemes())
    if (t.id == id || t.electronKey == id) return t;
  return allUiThemes().front();
}

QString styleSheetForTheme(const lyriccore::UiTheme& t) {
  initUiIcons();
  // 批4集成性能：纯函数按主题 id 缓存生成串（主题切换只剩
  // setStyleSheet 全树 repolish 本身成本，生成段不再重复算
  // 渐变解析/AA 校正）。主题数据为静态表，id 唯一。
  static std::map<std::string, QString> kCache;
  if (auto it = kCache.find(t.id); it != kCache.end()) return it->second;
  const QString built = [&]() -> QString {
  const auto& ch = t.chrome;
  const bool dark = isDarkTheme(t);
  const QColor bg = qcolorOf(t.background);
  const QColor surface = qcolorOf(t.surface);
  const QColor text = qcolorOf(t.text);
  // 卡片合成色（半透明 surface 盖 body 背景）：弱化字 AA 的验算底。
  const QColor cardSolid = composite(surface, ch.cardAlpha, bg);
  // 弱化字双底校正（批4集成对比度实测）：muted 还出现在状态栏/
  // body 背景上，只按卡片合成色校时冰蓝 4.47/玻璃 4.31 压线
  // 不达 AA；对 card 与 bg 两底依次校正取严，全部 >=4.5。
  const QColor mutedAa = adjustFgForContrast(
      adjustFgForContrast(qcolorOf(t.textMuted), cardSolid), bg);
  const QString bodyBg = [&] {
    if (!t.bodyBackground.empty()) {
      const QString q = cssGradientToQss(QString::fromUtf8(t.bodyBackground));
      if (!q.isEmpty()) return q;
    }
    return colorToQss(t.background);
  }();
  const QString cardBg = rgba(surface, ch.cardAlpha);
  // 分组框/页签浮层：比卡片略实一档，仍透模糊层（玻璃层级分明）。
  const QString groupBg =
      rgba(surface, std::min(0.9, ch.cardAlpha + 0.16));
  // 输入/列表/树：半透明但保正文可读（alpha .85 合成后正文 AA 由
  // 主题 text/surface 对比保证，5+1 主题实算均 >9）。
  const QString inputBg = rgba(surface, dark ? 0.78 : 0.86);
  // 菜单/下拉弹出层：近不透明浮层 + 高光边（弹出层下无模糊层，
  // alpha 过低会透出桌面/下层文字，.94 保可读仍有浮层感）。
  const QString popupBg = rgba(surface, 0.94);
  // 对话框为顶层窗：用合成实色（顶层窗半透明在 Win/Mac 表现不一，
  // 会透桌面或变黑），色调与卡片一致 + 高光边框保玻璃观感。
  const QString dialogBg =
      composite(surface, std::max(ch.cardAlpha, 0.92), bg).name();
  const QString cardBorder =
      ch.cardBorder.alpha > 0 ? colorToQss(ch.cardBorder)
                              : colorToQss(t.border);
  const QString btnBorder =
      ch.buttonBorder.alpha > 0 ? colorToQss(ch.buttonBorder)
                                : colorToQss(t.border);
  const QString normalBtnBg = rgba(surface, ch.buttonAlpha);
  const QString hoverBg = rgba(qcolorOf(t.surfaceMuted), 0.94);
  const QString pressedBg = rgba(qcolorOf(t.surfaceMuted), 1.0);
  // 选中胶囊/小胶囊/主按钮：主题配套渐变/纯色，逐停点校 AA。
  const QString capsuleBg =
      aaBgOf(t.capsuleGradient, t.capsuleSelectedBg, t.capsuleSelectedFg, bg);
  const QString pillBg =
      aaBgOf(t.pillGradient, t.pillSelectedBg, t.pillSelectedFg, bg);
  const QString primaryBg =
      aaBgOf(t.buttonGradient, t.buttonBg, t.buttonFg, bg);
  const QString primaryHover = aaBgOf(t.buttonHoverGradient, t.buttonHoverBg,
                                      t.buttonFg, bg);
  // 列表/树选中：accent 底 + onAccent 字（配套），accent 校 AA。
  const QString selectedBg = aaSolidToQss(t.accent, qcolorOf(t.onAccent), bg);
  // 焦点边色同样校 AA（活力粉青原 #f02e7a 对卡片 3.88）。
  const QString accentStrong =
      adjustFgForContrast(qcolorOf(t.accentStrong), cardSolid).name();
  const QString highlight = colorToQss(ch.highlight);
  const QString highlightBottom = colorToQss(ch.highlightBottom);
  // 菜单栏/状态栏不在 GlassBackdrop 之上，半透明会与 palette 白底
  // 合成发灰（深色档真窗实测），用与 body 合成的实色保浮层色调。
  const QString actionbarBg =
      composite(surface, ch.actionbarAlpha, bg).name();
  const QString scrollHandle = rgba(mutedAa, dark ? 0.55 : 0.45);
  const QString scrollHandleHover = rgba(mutedAa, 0.75);

  QString qss = QStringLiteral(
      "QMainWindow{background:@bodyBg@;color:@text@}"
      // 基底透明：各页容器 autoFillBackground 会刷 palette 白底盖住
      // 玻璃层（深色档真窗实测导航/页栈整片白），透明基底让
      // GlassBackdrop 与卡片半透明层透出；具体控件规则在后覆盖。
      "QWidget{color:@text@;background:transparent}"
      "QDialog{background:@dialogBg@;color:@text@;"
      "border:1px solid @cardBorder@}"
      "QMessageBox{background:@dialogBg@;color:@text@}"
      // 界面外壳卡片层（液态玻璃：半透明 surface + 高光上边/下边）
      "QStackedWidget{background:@cardBg@;border:1px solid @cardBorder@;"
      "border-top:1px solid @highlight@;"
      "border-bottom:1px solid @highlightBottom@;border-radius:14px}"
      // 分组框浮层（同卡片玻璃语言，略实一档）
      "QGroupBox{background:@groupBg@;border:1px solid @cardBorder@;"
      "border-top:1px solid @highlight@;border-radius:12px;"
      "margin-top:10px;padding:10px 8px 8px 8px;font-weight:bold}"
      "QGroupBox::title{subcontrol-origin:margin;left:10px;"
      "padding:0 4px;color:@text@}"
      // 页签：未选半透明、选中用胶囊配套渐变
      "QTabWidget::pane{background:@groupBg@;border:1px solid @cardBorder@;"
      "border-radius:12px}"
      "QTabBar::tab{background:@normalBtnBg@;color:@text@;"
      "border:1px solid @btnBorder@;border-bottom:none;"
      "border-top-left-radius:10px;border-top-right-radius:10px;"
      "padding:6px 14px;margin-right:4px}"
      "QTabBar::tab:selected{background:@capsuleBg@;color:@capsuleFg@;"
      "border-color:transparent;font-weight:bold}"
      "QTabBar::tab:hover:!selected{background:@hoverBg@}"
      // 模块胶囊 .modtab（未选半透明浮层，选中主题配套渐变 AA）
      "QPushButton[class=\"modtab\"]{background:@normalBtnBg@;color:@text@;"
      "border:1px solid @btnBorder@;border-top:1px solid @highlight@;"
      "border-radius:18px;padding:7px 4px}"
      "QPushButton[class=\"modtab\"]:hover{background:@hoverBg@}"
      "QPushButton[class=\"modtab\"]:checked{background:@capsuleBg@;"
      "color:@capsuleFg@;border:1px solid transparent;font-weight:bold}"
      "QPushButton[class=\"modtab\"]:checked:hover{background:@capsuleBg@}"
      // 小胶囊 .pill（开关类，选中配套与模块胶囊可不同，见 UI_ALIGN）
      // 注：小胶囊圆角 12px——半径超过控件半高（~15px）时 Qt 会
      // 整段丢弃圆角变方角（offscreen 实测，改前 16px 即方角）。
      "QCheckBox[class=\"pill\"]{background:@normalBtnBg@;color:@text@;"
      "border:1px solid @btnBorder@;"
      "border-radius:12px;padding:5px 12px;spacing:6px}"
      "QCheckBox[class=\"pill\"]:hover{background:@hoverBg@}"
      "QCheckBox[class=\"pill\"]:checked{background:@pillBg@;color:@pillFg@;"
      "border:1px solid transparent;font-weight:bold}"
      // 主按钮 .btn.primary
      "QPushButton[class=\"primary\"]{background:@primaryBg@;"
      "color:@buttonFg@;border:1px solid transparent;border-radius:10px;"
      "padding:7px 16px;font-weight:bold}"
      "QPushButton[class=\"primary\"]:hover{background:@primaryHover@}"
      "QPushButton[class=\"primary\"]:pressed{background:@primaryHover@}"
      // 非主按钮：surface 半透明浮层 + 高光上边
      "QPushButton{background:@normalBtnBg@;color:@text@;"
      "border:1px solid @btnBorder@;border-top:1px solid @highlight@;"
      "border-radius:10px;padding:6px 12px}"
      "QPushButton:hover{background:@hoverBg@}"
      "QPushButton:pressed{background:@pressedBg@}"
      "QPushButton:checked{background:@capsuleBg@;color:@capsuleFg@;"
      "border:1px solid transparent;font-weight:bold}"
      "QPushButton:focus{border:1px solid @accentStrong@}"
      "QToolButton{background:@normalBtnBg@;color:@text@;"
      "border:1px solid @btnBorder@;border-radius:8px;padding:4px 8px}"
      "QToolButton:hover{background:@hoverBg@}"
      "QToolButton:checked{background:@capsuleBg@;color:@capsuleFg@}"
      // 输入/列表/树（半透明浮层；歌词内容区除外，见下）
      "QLineEdit,QPlainTextEdit,QTextEdit,QComboBox,QSpinBox,"
      "QDoubleSpinBox{background:@inputBg@;color:@text@;"
      "border:1px solid @cardBorder@;border-radius:8px;padding:5px;"
      "placeholder-text-color:@muted@}"
      "QListWidget,QTreeWidget,QTableWidget{background:@inputBg@;"
      "color:@text@;border:1px solid @cardBorder@;border-radius:10px}"
      // 歌词内容区不带玻璃：预览幻灯片纯色（5+1 主题恒深底白字）
      "QListWidget#pagePreview{background:@slideBg@;color:@slideInk@}"
      "QListWidget::item{padding:4px 6px}"
      "QListWidget::item:selected,QTreeWidget::item:selected,"
      "QTableWidget::item:selected{background:@selectedBg@;"
      "color:@onAccent@}"
      "QTreeWidget::item{padding:3px 4px}"
      "QHeaderView::section{background:@hoverBg@;color:@text@;border:none;"
      "padding:5px 8px;font-weight:bold}"
      // 预览放大区：幻灯纯色底（内容区不带玻璃）+ 校验行弱化色
      "QLabel#previewDetail{background:@slideBg@;color:@slideInk@;"
      "border-radius:12px;padding:16px}"
      "QLabel#previewFit{color:@muted@}"
      "QLabel#fontHint{color:@muted@}"
      "QLabel#statusLabel{color:@muted@;padding:2px 6px}"
      "QLabel{color:@text@}"
      // 复选/单选指示（真机 2026-12-21：勾选状态看不清）：
      // 加大到 20px、2px 明显边框；勾选为强调色实底 + 粗白对勾图
      // （此前只换底色无对勾，自定义 indicator 吞掉原生勾），
      // 单选勾选为强调色底 + 白圆点；悬停/焦点边框变强调色。
      "QCheckBox,QRadioButton{spacing:8px;padding:5px 2px;color:@text@}"
      "QCheckBox::indicator,QRadioButton::indicator{width:20px;height:20px;"
      "border:2px solid @muted@;border-radius:5px;"
      "background:@inputBg@}"
      "QRadioButton::indicator{border-radius:10px}"
      "QCheckBox::indicator:hover,QRadioButton::indicator:hover,"
      "QCheckBox::indicator:focus,QRadioButton::indicator:focus{"
      "border:2px solid @accentStrong@}"
      "QCheckBox::indicator:checked{background:@accentStrong@;"
      "border:2px solid @accentStrong@;"
      "image:url(:/ui/check-white.png)}"
      "QRadioButton::indicator:checked{background:@accentStrong@;"
      "border:2px solid @accentStrong@;"
      "image:url(:/ui/dot-white.png)}"
      "QCheckBox::indicator:disabled,QRadioButton::indicator:disabled{"
      "border:2px solid @btnBorder@;background:@hoverBg@}"
      "QCheckBox[class=\"pill\"]::indicator{width:0;height:0;background:transparent;border:none}"
      "QSpinBox::up-button,QDoubleSpinBox::up-button{width:18px}"
      "QSpinBox::down-button,QDoubleSpinBox::down-button{width:18px}"
      "QComboBox::drop-down{border:none;width:22px}"
      // 下拉箭头：主题色三角（drop-down 去边框后默认箭头在浅底不可见）
      "QComboBox::down-arrow{width:0;height:0;"
      "border-left:5px solid transparent;"
      "border-right:5px solid transparent;"
      "border-top:6px solid @muted@}"
      "QComboBox QAbstractItemView{background:@popupBg@;color:@text@;"
      "border:1px solid @cardBorder@;border-radius:10px;padding:4px;"
      "selection-background-color:@selectedBg@;"
      "selection-color:@onAccent@}"
      // 下拉弹出层滚动条（真机 2026-12-21：字体下拉无可见拖拉条）：
      // 比全局细滚动条更宽、轨道有底、滑块用强调色不透明，
      // 长列表（字体数百项）一眼可见可拖；beta.3 真机反馈太细拖不动，14→20px 全局下拉生效。
      "QComboBox QAbstractItemView QScrollBar:vertical{"
      "background:@hoverBg@;width:20px;margin:2px;border-radius:10px}"
      "QComboBox QAbstractItemView QScrollBar::handle:vertical{"
      "background:@accentStrong@;border-radius:8px;min-height:44px}"
      "QComboBox QAbstractItemView QScrollBar::handle:vertical:hover{"
      "background:@scrollHandleHover@}"
      "QComboBox QAbstractItemView QScrollBar::add-line:vertical,"
      "QComboBox QAbstractItemView QScrollBar::sub-line:vertical{"
      "width:0;height:0}"
      "QComboBox QAbstractItemView QScrollBar::add-page:vertical,"
      "QComboBox QAbstractItemView QScrollBar::sub-page:vertical{"
      "background:transparent}"
      "QLineEdit:focus,QPlainTextEdit:focus,QTextEdit:focus,"
      "QComboBox:focus,QSpinBox:focus,QDoubleSpinBox:focus{"
      "border:1px solid @accentStrong@}"
      "QPushButton:disabled,QCheckBox:disabled,QRadioButton:disabled,"
      "QLineEdit:disabled,QComboBox:disabled{color:@muted@}"
      // 菜单/工具栏/状态栏：半透明浮层 + 高光边（底栏同 actionbar）
      "QMenuBar{background:@actionbarBg@;color:@text@;"
      "border-bottom:1px solid @highlightBottom@}"
      "QMenuBar::item{padding:5px 10px;background:transparent;"
      "border-radius:6px}"
      "QMenuBar::item:selected{background:@hoverBg@}"
      "QMenu{background:@popupBg@;color:@text@;"
      "border:1px solid @cardBorder@;border-radius:10px;padding:4px}"
      "QMenu::item{padding:5px 18px;border-radius:6px}"
      "QMenu::item:selected{background:@capsuleBg@;color:@capsuleFg@}"
      "QMenu::item:disabled{color:@muted@}"
      "QMenu::separator{height:1px;background:@cardBorder@;margin:4px 8px}"
      "QToolBar{background:@actionbarBg@;border:none;"
      "border-bottom:1px solid @highlightBottom@;spacing:6px;padding:4px}"
      "QStatusBar{background:@actionbarBg@;color:@text@;"
      "border-top:1px solid @highlight@}"
      "QStatusBar::item{border:none}"
      // 提示浮层：主题 toast 配套色（lpBg/lpInk），圆角高光边
      "QToolTip{background:@lpBg@;color:@lpInk@;"
      "border:1px solid @cardBorder@;border-radius:8px;padding:5px 8px}"
      // 进度条：玻璃轨道 + 主按钮配套渐变填充
      "QProgressBar{background:@hoverBg@;color:@text@;"
      "border:1px solid @cardBorder@;border-radius:7px;"
      "text-align:center;min-height:14px}"
      "QProgressBar::chunk{background:@primaryBg@;border-radius:6px}"
      // 滚动条：细圆角半透明滑块，不抢内容
      "QScrollBar:vertical{background:transparent;width:10px;margin:2px}"
      "QScrollBar:horizontal{background:transparent;height:10px;margin:2px}"
      "QScrollBar::handle:vertical,QScrollBar::handle:horizontal{"
      "background:@scrollHandle@;border-radius:5px;min-height:28px;"
      "min-width:28px}"
      "QScrollBar::handle:hover{background:@scrollHandleHover@}"
      "QScrollBar::add-line,QScrollBar::sub-line{width:0;height:0}"
      "QScrollBar::add-page,QScrollBar::sub-page{background:transparent}"
      "QSplitter::handle{background:@cardBorder@}"
      "QSlider::groove:horizontal{height:6px;border-radius:3px;"
      "background:@hoverBg@}"
      "QSlider::handle:horizontal{width:16px;height:16px;margin:-5px 0;"
      "border-radius:8px;background:@capsuleBg@;"
      "border:1px solid @highlight@}"
      "QCheckBox[class=\"pill\"]{border-radius:12px}");
  const std::pair<const char*, QString> subs[] = {
      {"@bodyBg@", bodyBg},
      {"@text@", text.name()},
      {"@muted@", mutedAa.name()},
      {"@dialogBg@", dialogBg},
      {"@cardBg@", cardBg},
      {"@groupBg@", groupBg},
      {"@inputBg@", inputBg},
      {"@popupBg@", popupBg},
      {"@cardBorder@", cardBorder},
      {"@btnBorder@", btnBorder},
      {"@highlightBottom@", highlightBottom},
      {"@highlight@", highlight},
      {"@normalBtnBg@", normalBtnBg},
      {"@hoverBg@", hoverBg},
      {"@pressedBg@", pressedBg},
      {"@capsuleFg@", colorToQss(t.capsuleSelectedFg)},
      {"@capsuleBg@", capsuleBg},
      {"@pillFg@", colorToQss(t.pillSelectedFg)},
      {"@pillBg@", pillBg},
      {"@buttonFg@", colorToQss(t.buttonFg)},
      {"@primaryHover@", primaryHover},
      {"@primaryBg@", primaryBg},
      {"@selectedBg@", selectedBg},
      {"@onAccent@", colorToQss(t.onAccent)},
      {"@accentStrong@", accentStrong},
      {"@slideBg@", colorToQss(t.slideBg)},
      {"@slideInk@", colorToQss(t.slideInk)},
      {"@actionbarBg@", actionbarBg},
      {"@lpBg@", colorToQss(t.lpBg)},
      {"@lpInk@", colorToQss(t.lpInk)},
      {"@scrollHandleHover@", scrollHandleHover},
      {"@scrollHandle@", scrollHandle},
  };
  for (const auto& [token, value] : subs)
    qss.replace(QLatin1String(token), value);
  return qss;
  }();
  kCache[t.id] = built;
  return built;
}
}  // namespace uistyle

// ---- 液态玻璃真模糊层（1.0.0）----
// QSS 无 backdrop-filter：中央区底先把 body 背景真模糊+saturate，
// 界面外壳半透明层盖在其上透出模糊层（见 ui_style.hpp 说明）。
#include <QGraphicsBlurEffect>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QPainter>
#include <QPaintEvent>
#include <QRadialGradient>
#include <QResizeEvent>
#include <algorithm>

namespace uistyle {
namespace {
QImage saturateImage(QImage img, double factor) {
  if (factor <= 0 || qFuzzyCompare(factor, 1.0) || img.isNull()) return img;
  img = img.convertToFormat(QImage::Format_ARGB32);
  for (int y = 0; y < img.height(); ++y) {
    auto* line = reinterpret_cast<QRgb*>(img.scanLine(y));
    for (int x = 0; x < img.width(); ++x) {
      QColor c = QColor::fromRgba(line[x]);
      float h, s, l, a;
      c.getHslF(&h, &s, &l, &a);
      if (h < 0) continue;  // 灰阶无色相，饱和度无意义
      c.setHslF(h, std::clamp(float(s * factor), 0.f, 1.f), l, a);
      line[x] = c.rgba();
    }
  }
  return img;
}
}  // namespace

QImage blurSaturateImage(const QImage& src, double radius, double saturate) {
  if (src.isNull()) return src;
  QImage img = src;
  if (radius > 0) {
    // 边缘复制填充再模糊、裁回原尺寸，避免边缘向透明/黑晕染。
    const int pad = int(std::ceil(radius * 2));
    QImage padded(img.width() + 2 * pad, img.height() + 2 * pad,
                  QImage::Format_ARGB32);
    padded.fill(Qt::transparent);
    {
      QPainter pp(&padded);
      pp.drawImage(pad, pad, img);
      pp.drawImage(QRect(0, pad, pad, img.height()), img,
                   QRect(0, 0, 1, img.height()));
      pp.drawImage(QRect(pad + img.width(), pad, pad, img.height()), img,
                   QRect(img.width() - 1, 0, 1, img.height()));
      pp.drawImage(QRect(pad, 0, img.width(), pad), img,
                   QRect(0, 0, img.width(), 1));
      pp.drawImage(QRect(pad, pad + img.height(), img.width(), pad), img,
                   QRect(0, img.height() - 1, img.width(), 1));
      pp.drawImage(QRect(0, 0, pad, pad), img, QRect(0, 0, 1, 1));
      pp.drawImage(QRect(pad + img.width(), 0, pad, pad), img,
                   QRect(img.width() - 1, 0, 1, 1));
      pp.drawImage(QRect(0, pad + img.height(), pad, pad), img,
                   QRect(0, img.height() - 1, 1, 1));
      pp.drawImage(QRect(pad + img.width(), pad + img.height(), pad, pad),
                   img, QRect(img.width() - 1, img.height() - 1, 1, 1));
    }
    QGraphicsScene scene;
    auto* item = scene.addPixmap(QPixmap::fromImage(padded));
    auto* blur = new QGraphicsBlurEffect;
    blur->setBlurRadius(radius);
    blur->setBlurHints(QGraphicsBlurEffect::QualityHint);
    item->setGraphicsEffect(blur);
    QImage blurred(padded.size(), QImage::Format_ARGB32);
    blurred.fill(Qt::transparent);
    {
      QPainter bp(&blurred);
      scene.render(&bp, QRectF(0, 0, padded.width(), padded.height()),
                   QRectF(0, 0, padded.width(), padded.height()));
    }
    img = blurred.copy(pad, pad, src.width(), src.height());
  }
  return saturateImage(img, saturate);
}

GlassBackdrop::GlassBackdrop(QWidget* parent)
    : QWidget(parent), theme_(lyriccore::defaultUiTheme()) {
  setObjectName(QStringLiteral("glassBackdrop"));
  setAutoFillBackground(false);
}

void GlassBackdrop::setGlassTheme(const lyriccore::UiTheme& t) {
  theme_ = t;
  cache_ = QImage();
  cacheSize_ = QSize();
  update();
}

QImage GlassBackdrop::renderBackdrop(const QSize& size) const {
  if (size.isEmpty()) return QImage();
  // 半分辨率渲染（模糊层放大平滑无可见损失，resize 时不卡）。
  const QSize half(qMax(1, size.width() / 2), qMax(1, size.height() / 2));
  QImage body(half, QImage::Format_ARGB32);
  {
    QPainter p(&body);
    // body 背景：主题渐变（glass 浅渐变/深色档深渐变，通用解析停点，
    // 批2-D 前此处写死 glass 三停、深色档会铺成浅底）/ 其余 --bg 纯色，
    // 与 QSS bodyBg 同源。
    double deg = 160;
    std::vector<GradientStop> stops;
    if (parseCssGradient(QString::fromUtf8(theme_.bodyBackground), &deg,
                         &stops)) {
      const double rad = (deg - 90.0) * 3.141592653589793 / 180.0;
      const double dx = std::cos(rad) / 2, dy = std::sin(rad) / 2;
      QLinearGradient lg((0.5 - dx) * half.width(),
                         (0.5 - dy) * half.height(),
                         (0.5 + dx) * half.width(),
                         (0.5 + dy) * half.height());
      for (const auto& s : stops) {
        QColor col = s.color;
        col.setAlphaF(s.alpha);
        lg.setColorAt(s.pos, col);
      }
      p.fillRect(body.rect(), lg);
    } else {
      p.fillRect(body.rect(),
                 QColor(QString::fromUtf8(theme_.background.hex)));
    }
    if (theme_.chrome.liquidGlass) {
      // 主题色光晕：给模糊层可透出的色彩（Electron body 渐变/光晕的
      // 等效物）；深色档光晕略强（半透明深色浮层要透得出色彩层次），
      // 浅色档 alpha 克制，不抢歌词内容区。
      const bool dark = isDarkTheme(theme_);
      auto glow = [&](double cx, double cy, double r,
                      const lyriccore::UiColor& c, int alpha) {
        QRadialGradient rg(QPointF(cx * half.width(), cy * half.height()),
                           r * qMax(half.width(), half.height()));
        QColor col(QString::fromUtf8(c.hex));
        col.setAlpha(alpha);
        rg.setColorAt(0.0, col);
        col.setAlpha(0);
        rg.setColorAt(1.0, col);
        p.fillRect(body.rect(), rg);
      };
      glow(0.08, 0.0, 0.55, theme_.accent, dark ? 96 : 72);
      glow(0.95, 0.12, 0.5, theme_.blue, dark ? 84 : 60);
      glow(0.85, 1.0, 0.45, theme_.gold, dark ? 56 : 42);
    }
  }
  if (!theme_.chrome.liquidGlass) return body;
  // 半分辨率下半径减半，视觉半径与 界面外壳参数 blurRadius 一致。
  return blurSaturateImage(body, theme_.chrome.blurRadius / 2.0,
                           theme_.chrome.saturate);
}

void GlassBackdrop::paintEvent(QPaintEvent*) {
  QPainter p(this);
  if (cacheSize_ != size() || cache_.isNull()) {
    cache_ = renderBackdrop(size());
    cacheSize_ = size();
  }
  if (!cache_.isNull()) {
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(rect(), cache_);
  }
  if (theme_.chrome.liquidGlass) {
    // 玻璃斜面高光：左上到右下的白色渐隐（液态玻璃的受光面），
    // 深色档更明显、浅色档克制；叠在模糊层之上、子控件之下，
    // 半透明浮层透出时带方向感，不再是均匀平色。
    const bool dark = isDarkTheme(theme_);
    QLinearGradient sheen(0, 0, width() * 0.85, height() * 0.7);
    sheen.setColorAt(0.0, QColor(255, 255, 255, dark ? 26 : 34));
    sheen.setColorAt(0.45, QColor(255, 255, 255, dark ? 8 : 10));
    sheen.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.fillRect(rect(), sheen);
    if (dark) {
      // 深色档底部暗角：浮层投影感（QSS 无 box-shadow 的等效补强）。
      QLinearGradient shade(0, height() * 0.72, 0, height());
      shade.setColorAt(0.0, QColor(0, 0, 0, 0));
      shade.setColorAt(1.0, QColor(0, 0, 0, 44));
      p.fillRect(rect(), shade);
    }
    // 上高光线（inset 0 1px 0 等效）。
    QColor hi(QString::fromUtf8(theme_.chrome.highlight.hex));
    hi.setAlphaF(theme_.chrome.highlight.alpha);
    p.fillRect(QRect(0, 0, width(), 1), hi);
  }
}

void GlassBackdrop::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  cacheSize_ = QSize();  // 失效，下次 paint 按新尺寸重算（半分辨率）
}
}  // namespace uistyle

// ---- 全局打磨回补（审计 B31/E03，2026-12-21）----
// 口径见 ui_style.hpp repairControlSizing 注释。只收紧/恢复，不放宽：
// 对未被打磨过的对话框子树调用同样安全（设计上限本就更小者不变，
// 未设上限的 spin/combo 收紧到通用上限，与整窗打磨意图一致）。
#include <QAbstractItemView>
#include <QComboBox>
#include <QFontMetrics>
#include <QDoubleSpinBox>
#include <QLayout>
#include <QMargins>
#include <QPushButton>
#include <QSpinBox>
#include <utility>

namespace uistyle {
namespace {

// 通用宽度上限（整窗打磨原值，改为只收紧不覆盖）。
constexpr int kSpinMaxWidth = 220;
constexpr int kDoubleSpinMaxWidth = 240;
constexpr int kComboMaxWidth = 480;
// 导航胶囊设计最小高 / 色块设计高（打磨统一最小高 34 曾覆盖两者）。
constexpr int kNavMinHeight = 38;
constexpr int kSwatchHeight = 28;

// 各页按 objectName 的设计宽度上限：与各页 setMaximumWidth 同步
// 维护（改页内上限时同步改此表，否则回补会把新上限收紧回旧值）。
// 来源：mainwindow_font/para/preview/split/style/settings.cpp。
constexpr std::pair<const char*, int> kDesignedMaxWidths[] = {
    {"fontCombo", 420},        {"fontSearch", 420},
    {"textColorEdit", 140},    {"zhSizeSpin", 180},
    {"alignCombo", 200},       {"lineHeightSpin", 180},
    {"sectionLineHeight", 160}, {"charFormatLine", 110},
    {"charFormatStart", 110},  {"charFormatEnd", 110},
    {"charFormatScale", 140},  {"labelLangCombo", 200},
    {"nextLineEdit", 320},     {"nextLineSizeSpin", 110},
    {"nextLinePosCombo", 120}, {"previewZoom", 130},
    {"maxCharsSpin", 180},     {"maxLinesSpin", 180},
    {"pageByCombo", 240},      {"paginateModeCombo", 240},
    {"decorationCombo", 220},  {"canvasCustomW", 170},
    {"canvasCustomH", 170},
};

bool isNavCapsule(const QWidget* w) {
  const QString name = w->objectName();
  return name.size() == 4 && name.startsWith(QStringLiteral("nav")) &&
         name.at(3).isDigit();
}
bool isSwatch(const QWidget* w) {
  return w->objectName().endsWith(QStringLiteral("Swatch"));
}
// 嵌套布局带打磨指纹边距：页级/分组级布局父级是 widget，不命中。
bool hasPolishMargins(const QLayout* layout) {
  return qobject_cast<QLayout*>(layout->parent()) != nullptr &&
         layout->contentsMargins() == QMargins(12, 10, 12, 10);
}
void tightenMaxWidth(QWidget* w, int cap) {
  if (w && w->maximumWidth() > cap) w->setMaximumWidth(cap);
}
QString labelOf(const QWidget* w) {
  return w->objectName().isEmpty() ? QStringLiteral("(unnamed)")
                                   : w->objectName();
}

}  // namespace

void repairControlSizing(QWidget* root) {
  if (!root) return;
  // 宽度上限只收紧：通用上限先行，设计上限再收紧（两者皆 qMin 语义）。
  if (auto* sp = qobject_cast<QSpinBox*>(root))
    tightenMaxWidth(sp, kSpinMaxWidth);
  if (auto* sp = qobject_cast<QDoubleSpinBox*>(root))
    tightenMaxWidth(sp, kDoubleSpinMaxWidth);
  if (auto* cb = qobject_cast<QComboBox*>(root))
    tightenMaxWidth(cb, kComboMaxWidth);
  for (auto* sp : root->findChildren<QSpinBox*>())
    tightenMaxWidth(sp, kSpinMaxWidth);
  for (auto* sp : root->findChildren<QDoubleSpinBox*>())
    tightenMaxWidth(sp, kDoubleSpinMaxWidth);
  for (auto* cb : root->findChildren<QComboBox*>())
    tightenMaxWidth(cb, kComboMaxWidth);
  // 下拉弹出层宽度（真机 2026-12-21 beta.2：装饰下拉弹出项全是
  // 「...」）：弹出层默认跟随被布局挤窄的 combo 本体宽，项文本被
  // 省略。按最长项文本给弹出视图设最小宽（+内边距/滚动条余量），
  // 弹出层可宽于本体；语言切换后 retranslateUi 再调本函数重算。
  {
    QList<QComboBox*> combos = root->findChildren<QComboBox*>();
    if (auto* self = qobject_cast<QComboBox*>(root)) combos.prepend(self);
    for (auto* cb : combos) {
      if (!cb->view() || cb->count() == 0) continue;
      const QFontMetrics fm(cb->font());
      int longest = 0;
      for (int i = 0; i < cb->count(); ++i)
        longest = qMax(longest, fm.horizontalAdvance(cb->itemText(i)));
      cb->view()->setMinimumWidth(qBound(180, longest + 64, 520));
    }
  }
  for (const auto& [name, cap] : kDesignedMaxWidths) {
    if (root->objectName() == QLatin1String(name))
      tightenMaxWidth(root, cap);
    tightenMaxWidth(root->findChild<QWidget*>(QLatin1String(name)), cap);
  }
  // 最小高打架回补：导航恢复 38、色块恢复 28、固定高不被撑开。
  QList<QPushButton*> buttons = root->findChildren<QPushButton*>();
  if (auto* b = qobject_cast<QPushButton*>(root)) buttons.prepend(b);
  for (auto* b : buttons) {
    if (isNavCapsule(b)) {
      if (b->minimumHeight() < kNavMinHeight)
        b->setMinimumHeight(kNavMinHeight);
    } else if (isSwatch(b)) {
      b->setMinimumHeight(kSwatchHeight);
      b->setMaximumHeight(kSwatchHeight);
    } else if (b->maximumHeight() < b->minimumHeight()) {
      b->setMinimumHeight(b->maximumHeight());
    }
  }
  // 嵌套布局的打磨边距清零（按钮行/表单行不再层层内缩吃宽度）。
  for (auto* layout : root->findChildren<QLayout*>())
    if (hasPolishMargins(layout)) layout->setContentsMargins(0, 0, 0, 0);
  // Qt 内部布局兜底清零（2026-12-29 字体下拉无拖动条）：整窗
  // 打磨曾给下拉弹出容器/滚动区容器布局设 12/10 边距，滚动条
  // 容器被边距吃光致宽度 0。后建对话框的 combo 同样在此修复。
  for (auto* layout : root->findChildren<QLayout*>()) {
    auto* pw = qobject_cast<QWidget*>(layout->parent());
    if (!pw) continue;
    const QString pn = pw->objectName();
    const QString pc = QString::fromLatin1(pw->metaObject()->className());
    if (pn.startsWith(QStringLiteral("qt_scrollarea_")) ||
        pc == QStringLiteral("QComboBoxPrivateContainer")) {
      layout->setContentsMargins(0, 0, 0, 0);
      layout->setSpacing(0);
    }
  }
}

QStringList controlSizingViolations(const QWidget* root) {
  QStringList violations;
  if (!root) return violations;
  auto checkCap = [&violations](const QWidget* w, int cap,
                                const char* kind) {
    if (w && w->maximumWidth() > cap)
      violations << QStringLiteral("%1 %2 maximumWidth %3 > %4")
                        .arg(QString::fromLatin1(kind), labelOf(w))
                        .arg(w->maximumWidth())
                        .arg(cap);
  };
  for (const auto* sp : root->findChildren<QSpinBox*>())
    checkCap(sp, kSpinMaxWidth, "spin");
  for (const auto* sp : root->findChildren<QDoubleSpinBox*>())
    checkCap(sp, kDoubleSpinMaxWidth, "doubleSpin");
  for (const auto* cb : root->findChildren<QComboBox*>())
    checkCap(cb, kComboMaxWidth, "combo");
  for (const auto& [name, cap] : kDesignedMaxWidths)
    checkCap(root->findChild<QWidget*>(QLatin1String(name)), cap,
             "designed");
  for (const auto* b : root->findChildren<QPushButton*>()) {
    if (isNavCapsule(b) && b->minimumHeight() < kNavMinHeight)
      violations << QStringLiteral("nav %1 minimumHeight %2 < %3")
                        .arg(labelOf(b))
                        .arg(b->minimumHeight())
                        .arg(kNavMinHeight);
    if (isSwatch(b) && (b->minimumHeight() != kSwatchHeight ||
                        b->maximumHeight() != kSwatchHeight))
      violations << QStringLiteral("swatch %1 height %2..%3 != %4")
                        .arg(labelOf(b))
                        .arg(b->minimumHeight())
                        .arg(b->maximumHeight())
                        .arg(kSwatchHeight);
    if (!isNavCapsule(b) && !isSwatch(b) &&
        b->maximumHeight() < b->minimumHeight())
      violations << QStringLiteral("button %1 maximumHeight %2 < "
                                   "minimumHeight %3")
                        .arg(labelOf(b))
                        .arg(b->maximumHeight())
                        .arg(b->minimumHeight());
  }
  for (const auto* layout : root->findChildren<QLayout*>())
    if (hasPolishMargins(layout))
      violations << QStringLiteral("nested layout polish margins (12,10,"
                                   "12,10) not cleared");
  return violations;
}
}  // namespace uistyle
