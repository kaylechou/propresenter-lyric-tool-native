// 批4集成收口测试：对比度 AA（6 主题渲染 QSS 逐对）+ 编排/时间线
// app 入口往返（高级设置 -> .pro 导出 -> parseProImport）+ 搜索
// failureKind 结构化 + 预览全歌基准 caller（装饰随最长行不跳动）
// + 主题同 id 早退/字体族缓存一致性。
#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFile>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QToolButton>
#include <cmath>
#include <cstdio>
#include "mainwindow.hpp"
#include "ui_style.hpp"
#include "lyriccore/extras040.hpp"
#include "lyriccore/search.hpp"

static int failures = 0;
static int checks = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    ++checks;                                                           \
    if (!(cond)) {                                                      \
      std::printf("FAIL %d %s\n", __LINE__, #cond);                     \
      ++failures;                                                       \
    }                                                                   \
  } while (0)

static double lum(const QColor& c) {
  auto lin = [](double v) {
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) +
         0.0722 * lin(c.blueF());
}
static double contrast(const QColor& a, const QColor& b) {
  return (std::max(lum(a), lum(b)) + 0.05) /
         (std::min(lum(a), lum(b)) + 0.05);
}
static QColor composite(const QColor& fg, double a, const QColor& under) {
  return QColor::fromRgbF(fg.redF() * a + under.redF() * (1 - a),
                          fg.greenF() * a + under.greenF() * (1 - a),
                          fg.blueF() * a + under.blueF() * (1 - a));
}
// QSS 规则 background 全部停点色 + color，返回最差对比度
static double ruleWorstContrast(const QString& qss, const QString& selector,
                                const QColor& under) {
  const int i = qss.indexOf(selector + QStringLiteral("{"));
  if (i < 0) return -1;
  const QString rule = qss.mid(i, qss.indexOf('}', i) - i);
  static const QRegularExpression colorRe(
      QStringLiteral("(#[0-9a-fA-F]{6}|rgba\\([0-9, .]+\\))"));
  const int bgPos = rule.indexOf(QStringLiteral("background:"));
  const int colPos = rule.indexOf(QStringLiteral(";color:"));
  if (bgPos < 0 || colPos < 0) return -1;
  auto parse = [](const QString& s, QColor* c, double* a) {
    if (s.startsWith('#')) { *c = QColor(s); *a = 1.0; return; }
    auto parts = s.mid(5, s.size() - 6).split(',');
    *c = QColor(parts[0].trimmed().toInt(), parts[1].trimmed().toInt(),
                parts[2].trimmed().toInt());
    *a = parts.size() > 3 ? parts[3].trimmed().toDouble() : 1.0;
  };
  QColor fg;
  double fa;
  auto fm = colorRe.match(rule.mid(colPos));
  if (!fm.hasMatch()) return -1;
  parse(fm.captured(1), &fg, &fa);
  double worst = 99;
  auto it = colorRe.globalMatch(rule.mid(bgPos, colPos - bgPos));
  while (it.hasNext()) {
    QColor c;
    double a;
    parse(it.next().captured(1), &c, &a);
    worst = std::min(worst, contrast(fg, composite(c, a, under)));
  }
  return worst;
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QTemporaryDir tmp;
  CHECK(tmp.isValid());

  // ---- 对比度 AA：6 主题关键色对全部 >= 4.5 ----
  for (const auto& t : uistyle::allUiThemes()) {
    const QString qss = uistyle::styleSheetForTheme(t);
    const QColor bg(QString::fromUtf8(t.background.hex));
    const QColor surface(QString::fromUtf8(t.surface.hex));
    const QColor card = composite(surface, t.chrome.cardAlpha, bg);
    const QColor actionbar =
        composite(surface, t.chrome.actionbarAlpha, bg);
    for (const char* sel :
         {"QPushButton[class=\"modtab\"]:checked",
          "QCheckBox[class=\"pill\"]:checked",
          "QPushButton[class=\"primary\"]", "QMenu::item:selected",
          "QTabBar::tab:selected", "QTableWidget::item:selected"}) {
      const double w = ruleWorstContrast(qss, QString::fromUtf8(sel), bg);
      if (w < 4.5)
        std::printf("contrast %s %s worst=%.2f\n", t.id.c_str(), sel, w);
      CHECK(w >= 4.5);
    }
    const int mi = qss.indexOf(QStringLiteral("QLabel#previewFit{color:"));
    CHECK(mi >= 0);
    const QColor muted(qss.mid(mi + 24, 7));
    CHECK(contrast(muted, card) >= 4.5);
    CHECK(contrast(muted, bg) >= 4.5);
    CHECK(contrast(QColor(QString::fromUtf8(t.text.hex)), card) >= 4.5);
    CHECK(contrast(QColor(QString::fromUtf8(t.statusOk.hex)), actionbar) >=
          4.5);
    CHECK(contrast(QColor(QString::fromUtf8(t.statusErr.hex)), actionbar) >=
          4.5);
    const int fi =
        qss.indexOf(QStringLiteral("QPushButton:focus{border:1px solid "));
    CHECK(fi >= 0);
    CHECK(contrast(QColor(qss.mid(fi + 35, 7)), card) >= 4.5);
    // ❓ 字色（明暗两档固定色）对卡片 AA
    const QColor qmark(uistyle::isDarkTheme(t)
                           ? QStringLiteral("#ff9eb8")
                           : QStringLiteral("#c2255c"));
    CHECK(contrast(qmark, card) >= 4.5);
  }

  MainWindow win;
  win.setSettingsDir(tmp.path());
  win.resize(1280, 800);
  win.show();
  QApplication::processEvents();

  // ❓ 按钮随深色档换色
  win.setUiThemeId(QStringLiteral("dark-glass"));
  QApplication::processEvents();
  bool sawDarkQ = false, sawLightQ = false;
  for (auto* b : win.findChildren<QToolButton*>())
    if (b->objectName().startsWith(QStringLiteral("helpTip_")) &&
        b->styleSheet().contains(QStringLiteral("#ff9eb8")))
      sawDarkQ = true;
  CHECK(sawDarkQ);
  win.setUiThemeId(QStringLiteral("theme-vibrant"));
  QApplication::processEvents();
  for (auto* b : win.findChildren<QToolButton*>())
    if (b->objectName().startsWith(QStringLiteral("helpTip_")) &&
        b->styleSheet().contains(QStringLiteral("#c2255c")))
      sawLightQ = true;
  CHECK(sawLightQ);
  // 同主题重复设置不改样式（早退语义：样式串不变）
  const QString sheetBefore = win.styleSheet();
  win.setUiThemeId(QStringLiteral("theme-vibrant"));
  CHECK(win.styleSheet() == sheetBefore);
  // 字体族缓存两次一致且非空
  CHECK(win.systemFontFamilies() == win.systemFontFamilies());
  CHECK(win.systemFontFamilies().size() > 10);

  // ---- 编排/时间线入口往返 ----
  CHECK(win.loadDemoSong());
  QApplication::processEvents();
  QDialog* adv = win.createAdvancedSettingsDialog();
  CHECK(adv != nullptr);
  auto* arrOn = adv->findChild<QCheckBox*>(QStringLiteral("advArrangementOn"));
  auto* arrs = adv->findChild<QPlainTextEdit*>(QStringLiteral("advArrangements"));
  auto* sel = adv->findChild<QLineEdit*>(QStringLiteral("advSelectedArrangement"));
  auto* tlOn = adv->findChild<QCheckBox*>(QStringLiteral("advTimelineOn"));
  auto* tlDur = adv->findChild<QDoubleSpinBox*>(QStringLiteral("advTimelineDuration"));
  auto* tlLoop = adv->findChild<QCheckBox*>(QStringLiteral("advTimelineLoop"));
  auto* cues = adv->findChild<QPlainTextEdit*>(QStringLiteral("advTimelineCues"));
  CHECK(arrOn && arrs && sel && tlOn && tlDur && tlLoop && cues);
  arrOn->setChecked(true);
  arrs->setPlainText(QStringLiteral("主日=歌名,主歌一,副歌\n简短版=歌名,副歌"));
  sel->setText(QStringLiteral("简短版"));
  tlOn->setChecked(true);
  tlDur->setValue(240);
  tlLoop->setChecked(true);
  cues->setPlainText(QStringLiteral("0,1,歌名页\n12.5,2,主歌一\n坏行\n30,99,越界页"));
  auto* ok = adv->findChild<QPushButton*>(QStringLiteral("advOk"));
  CHECK(ok != nullptr);
  ok->click();
  QApplication::processEvents();
  const QString proPath = tmp.path() + QStringLiteral("/arr.pro");
  CHECK(win.exportProTo(proPath));
  QFile f(proPath);
  CHECK(f.open(QIODevice::ReadOnly));
  const QByteArray bytes = f.readAll();
  auto imp = lyriccore::parseProImport(
      std::vector<uint8_t>(bytes.begin(), bytes.end()));
  CHECK(imp.arrangements.size() == 2);
  if (imp.arrangements.size() == 2) {
    CHECK(imp.arrangements[0].name == "主日");
    CHECK(imp.arrangements[1].name == "简短版");
    CHECK(imp.arrangements[1].selected);
  }
  CHECK(imp.selectedArrangementName == "简短版");
  CHECK(imp.timeline.present);
  CHECK(std::abs(imp.timeline.duration - 240) < 0.01);
  CHECK(imp.timeline.loop);
  // 坏行跳过、越界页 core 跳过：只剩 2 个触发点
  CHECK(imp.timeline.cues.size() == 2);
  if (imp.timeline.cues.size() == 2) {
    CHECK(std::abs(imp.timeline.cues[1].triggerTime - 12.5) < 0.01);
    CHECK(imp.timeline.cues[1].pageIndex == 1);
  }
  // 关掉编排/时间线再导出：两字段都不写
  QDialog* adv2 = win.createAdvancedSettingsDialog();
  adv2->findChild<QCheckBox*>(QStringLiteral("advArrangementOn"))
      ->setChecked(false);
  adv2->findChild<QCheckBox*>(QStringLiteral("advTimelineOn"))
      ->setChecked(false);
  adv2->findChild<QPushButton*>(QStringLiteral("advOk"))->click();
  QApplication::processEvents();
  const QString proPath2 = tmp.path() + QStringLiteral("/arr2.pro");
  CHECK(win.exportProTo(proPath2));
  QFile f2(proPath2);
  CHECK(f2.open(QIODevice::ReadOnly));
  const QByteArray bytes2 = f2.readAll();
  auto imp2 = lyriccore::parseProImport(
      std::vector<uint8_t>(bytes2.begin(), bytes2.end()));
  CHECK(imp2.arrangements.empty());
  CHECK(!imp2.timeline.present);

  // ---- 搜索 failureKind 结构化 ----
  using namespace lyriccore;
  auto runKind = [](SearchTransportResponse resp) {
    SearchClient::Config cfg;
    SearchEngineConfig e;
    e.name = "E";
    e.directUrl = "https://example.invalid/";
    cfg.engines = {e};
    SearchClient client(cfg);
    client.setTransport(
        [resp](const SearchTransportRequest&) { return resp; });
    auto out = client.search(SearchQuery{"如鹿切慕溪水", ""});
    return out.engineResults.empty() ? std::string("none")
                                     : out.engineResults[0].failureKind;
  };
  {
    SearchTransportResponse r;
    r.timeout = true;
    CHECK(runKind(r) == "timeout");
    r = SearchTransportResponse{};
    r.networkError = true;
    CHECK(runKind(r) == "network");
    r = SearchTransportResponse{};
    r.statusCode = 499;
    r.error = "已取消";
    CHECK(runKind(r) == "cancelled");
    r = SearchTransportResponse{};
    r.statusCode = 403;
    CHECK(runKind(r) == "rejected");
    r = SearchTransportResponse{};
    r.statusCode = 200;
    CHECK(runKind(r) == "empty");
    r = SearchTransportResponse{};
    r.statusCode = 429;
    CHECK(runKind(r) == "restricted");
  }

  // ---- 预览全歌基准 caller：长行页与短行页装饰同宽 ----
  // 两页歌：第一页长行、第二页短行；装饰四角时短行页画布装饰
  // 应按全歌最长行展开（与只有短行时不同）。用 grab 像素差异
  // 间接验证 caller 已接线（基准未传时两图一致）。
  win.setDecorationKind(3);  // 四角装饰
  win.setTitleArtist(QStringLiteral("基准测试"), QStringLiteral(""));
  win.setInputText(QStringLiteral(
      "主歌一\n如鹿切慕溪水我心切慕祢唯有祢是我心所爱我渴慕来敬拜祢\n\n"
      "副歌\n短行\n"));
  CHECK(win.runPipeline());
  win.gotoModule(7);
  QApplication::processEvents();
  const int pages = win.pageCount();
  CHECK(pages >= 2);
  win.selectPreviewPage(pages - 1);
  QApplication::processEvents();
  const QImage withBasis = win.grab().toImage();
  // 只留短行重跑：装饰按短行自身，图应不同
  win.setInputText(QStringLiteral("副歌\n短行\n"));
  CHECK(win.runPipeline());
  win.gotoModule(7);
  QApplication::processEvents();
  win.selectPreviewPage(win.pageCount() - 1);
  QApplication::processEvents();
  const QImage ownOnly = win.grab().toImage();
  CHECK(withBasis.size() == ownOnly.size());
  int diff = 0;
  for (int y = 0; y < withBasis.height(); y += 4)
    for (int x = 0; x < withBasis.width(); x += 4)
      if (withBasis.pixel(x, y) != ownOnly.pixel(x, y)) ++diff;
  std::printf("preview basis diff samples=%d\n", diff);
  CHECK(diff > 20);

  std::printf("%s batch4_close: %d checks, %d failures\n",
              failures ? "FAIL" : "PASS", checks, failures);
  return failures ? 1 : 0;
}
