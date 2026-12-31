// 画布屏幕首次设置测试（2026-12-16 用户追加）：core 预设/校验/持久化
// 判定 + app 首启向导弹出/选择保存/已有设置不弹/自定义校验 +
// 改画布后.pro 画布与字号缩放（720/1080/4:3 三档）、.pptx 比例、
//.proTheme 画布、装饰不出画布、.txt 不受画布影响、五语文案。
#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTimer>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../app/mainwindow.hpp"
#include "../app/i18n_bind.hpp"
#include "lyriccore/decoration.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/settings.hpp"
#include "lyriccore/theme.hpp"
using namespace lyriccore;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures;}} while (0)
static bool near(double a, double b) { return std::fabs(a - b) < 1e-6;}
static bool containsDouble(const QByteArray& data, double v) {
char pat[8];
std::memcpy(pat, &v, 8);
return data.contains(QByteArray(pat, 8));
}
static QByteArray readFile(const QString& path) {
QFile f(path);
if (!f.open(QIODevice::ReadOnly)) return {};
return f.readAll();
}

int main(int argc, char** argv) {
QApplication app(argc, argv);

// ---- core：预设/校验/解析/缩放 ----
const auto& presets = canvasPresets();
CHECK(presets.size() == 5);
CHECK(presets[0] == (CanvasSize{1280, 720}));
CHECK(presets[1] == (CanvasSize{1920, 1080}));
CHECK(presets[2] == (CanvasSize{2560, 1440}));
CHECK(presets[3] == (CanvasSize{3840, 2160}));
CHECK(presets[4] == (CanvasSize{1024, 768})); // 4:3
CHECK(isValidCanvasSize(320, 240));
CHECK(isValidCanvasSize(7680, 4320));
CHECK(!isValidCanvasSize(319, 720));
CHECK(!isValidCanvasSize(1280, 239));
CHECK(!isValidCanvasSize(7680, 240)); // 宽高比 32:1 误填挡住
CHECK(!isValidCanvasSize(320, 7680)); // 宽高比 1:24 挡住
CHECK(parseCanvasSize("1920x1080") == std::optional<CanvasSize>(CanvasSize{1920, 1080}));
CHECK(parseCanvasSize(" 1024 X 768 ") == std::optional<CanvasSize>(CanvasSize{1024, 768}));
CHECK(!parseCanvasSize("1920*1080"));
CHECK(!parseCanvasSize("abcx1080"));
CHECK(!parseCanvasSize("100x100"));
CHECK(formatCanvasSize(CanvasSize{2560, 1440}) == "2560x1440");
// 字号按高缩放：基准 100@720 -> 150@1080、106.67@768（2026-12-31）
CHECK(near(zhSizeAtCanvas(kBaseZhSizeAt720, 720), 100));
CHECK(near(zhSizeAtCanvas(kBaseZhSizeAt720, 1080), 150));
CHECK(near(zhSizeAtCanvas(kBaseZhSizeAt720, 768), 106.6666667));

// ---- core：KV 持久化判定 + Settings.canvasSize 同步 ----
MemoryKeyValueStore store;
CHECK(needsCanvasSetup(store));
CHECK(!canvasSize(store));
CHECK(setCanvasSize(store, CanvasSize{1920, 1080}));
CHECK(!needsCanvasSetup(store));
CHECK(canvasSize(store) == std::optional<CanvasSize>(CanvasSize{1920, 1080}));
CHECK(store.get(keys::kQtCanvasW) == std::optional<std::string>("1920"));
CHECK(!setCanvasSize(store, CanvasSize{10, 10})); // 非法拒绝不改动
CHECK(canvasSize(store) == std::optional<CanvasSize>(CanvasSize{1920, 1080}));
MemoryKeyValueStore broken;
broken.set(keys::kQtCanvasW, "1920"); // 缺高 = 未设置
CHECK(needsCanvasSetup(broken));
broken.set(keys::kQtCanvasH, "abc"); // 损坏 = 未设置
CHECK(needsCanvasSetup(broken));
Settings settings;
applyCanvasSize(settings, CanvasSize{1024, 768});
CHECK(settings.canvasSize == "1024x768");
CHECK(canvasSizeOf(settings) ==
std::optional<CanvasSize>(CanvasSize{1024, 768}));

// ---- core：装饰三档画布不出画布（长行逼自动缩字号）----
for (const auto& c: {CanvasSize{1280, 720}, CanvasSize{1920, 1080},
CanvasSize{1024, 768}}) {
const double s = canvasScaleH(c.height);
auto m = fitBlock(c.height, 2, kBaseZhSizeAt720 * s, true, true);
CHECK(m.fitsCanvas);
for (auto kind: {DecorationKind::Corners,
DecorationKind::HorizontalLines,
DecorationKind::VerticalLine,
DecorationKind::Frame}) {
auto fit = fitDecorationCentered(
kind, c.width, c.height, (c.height - m.totalHeight) / 2,
m.totalHeight, m.totalHeight, m.zhSize, 20 * m.zhSize * 1.02);
for (const auto& r: fit.geometry.rects) {
const double hw = (r.rotation == 90 || r.isFrame)
? r.length / 2: r.thickness / 2;
const double hh = r.isFrame? fit.geometry.frameH / 2
: (r.rotation == 90? r.thickness / 2
: r.length / 2);
CHECK(r.cx - hw >= -1e-6 && r.cx + hw <= c.width + 1e-6);
CHECK(r.cy - hh >= -1e-6 && r.cy + hh <= c.height + 1e-6);
}
}
}

// ---- app：首启弹出 -> 选预设保存 -> 已有设置不弹 ----
QTemporaryDir dir;
CHECK(dir.isValid());
MainWindow win;
win.setSettingsDir(dir.path());
CHECK(win.loadSettingsNow());
CHECK(win.needsCanvasSetup());
bool wizardPopped = false;
QTimer::singleShot(0, [&] {
auto* dlg = win.findChild<QDialog*>(QStringLiteral("canvasSetupDialog"));
wizardPopped = dlg!= nullptr && dlg->isVisible();
if (!dlg) return;
auto* preset = dlg->findChild<QRadioButton*>(
QStringLiteral("canvasPreset1")); // 1920x1080
CHECK(preset!= nullptr);
if (preset) preset->setChecked(true);
auto* ok = dlg->findChild<QPushButton*>(QStringLiteral("canvasOk"));
CHECK(ok!= nullptr);
if (ok) ok->click();
});
CHECK(win.maybeShowCanvasSetup());
CHECK(wizardPopped);
CHECK(win.canvasConfigured());
CHECK(win.canvasWidth() == 1920 && win.canvasHeight() == 1080);
{
QSettings st(dir.path() + QStringLiteral("/settings.ini"),
QSettings::IniFormat);
CHECK(st.value(QStringLiteral("tqQtCanvasW")).toInt() == 1920);
CHECK(st.value(QStringLiteral("tqQtCanvasH")).toInt() == 1080);
}
// 新窗口读同一设置目录：已有记录不弹向导
MainWindow win2;
win2.setSettingsDir(dir.path());
CHECK(win2.loadSettingsNow());
CHECK(win2.canvasConfigured());
CHECK(win2.canvasWidth() == 1920 && win2.canvasHeight() == 1080);
bool poppedAgain = false;
QTimer::singleShot(0, [&] {
auto* dlg = win2.findChild<QDialog*>(QStringLiteral("canvasSetupDialog"));
poppedAgain = dlg!= nullptr && dlg->isVisible();
if (dlg) dlg->reject();
});
CHECK(win2.maybeShowCanvasSetup());
QApplication::processEvents();
CHECK(!poppedAgain);

// 未设置时 saveSettingsNow 不写画布键（不污染首启判定）
QTemporaryDir dir3;
MainWindow win3;
win3.setSettingsDir(dir3.path());
CHECK(win3.saveSettingsNow());
{
QSettings st(dir3.path() + QStringLiteral("/settings.ini"),
QSettings::IniFormat);
CHECK(!st.contains(QStringLiteral("tqQtCanvasW")));
CHECK(!st.contains(QStringLiteral("tqQtCanvasH")));
}
CHECK(win3.needsCanvasSetup());
CHECK(!win3.setCanvasSize(7680, 240)); // 非法拒绝
CHECK(win3.needsCanvasSetup());

// ---- app：自定义校验（比例不合理不关对话框，改对保存）----
QDialog* dlg = win.createCanvasSetupDialog();
CHECK(dlg!= nullptr);
dlg->show();
auto* custom = dlg->findChild<QRadioButton*>(
QStringLiteral("canvasCustomRadio"));
auto* wSpin = dlg->findChild<QSpinBox*>(QStringLiteral("canvasCustomW"));
auto* hSpin = dlg->findChild<QSpinBox*>(QStringLiteral("canvasCustomH"));
auto* okBtn = dlg->findChild<QPushButton*>(QStringLiteral("canvasOk"));
auto* err = dlg->findChild<QLabel*>(QStringLiteral("canvasError"));
CHECK(custom && wSpin && hSpin && okBtn && err);
custom->setChecked(true);
wSpin->setValue(7680);
hSpin->setValue(240);
okBtn->click();
CHECK(dlg->isVisible()); // 未关
CHECK(err->isVisible());
CHECK(win.canvasWidth() == 1920); // 未改动
wSpin->setValue(1600);
hSpin->setValue(900);
okBtn->click();
CHECK(!dlg->isVisible());
CHECK(win.canvasWidth() == 1600 && win.canvasHeight() == 900);
delete dlg;

// ---- app：改画布后导出尺寸/字号缩放三档 ----
win.setTitleArtist(QStringLiteral("測試歌名"), QStringLiteral("歌手"));
win.setInputText(QStringLiteral("\n祢是真光\n照亮我心\n"));
CHECK(win.runPipeline());
CHECK(win.pageCount() >= 2);
const struct { int w, h; double zh; const char* pptxCy;} kCases[] = {
{1280, 720, 100, "cy=\"6858000\""},
{1920, 1080, 150, "cy=\"6858000\""},
{1024, 768, 106.66666666666667, "cy=\"9144000\""}, // 4:3
};
QString txtFirst;
for (const auto& c: kCases) {
CHECK(win.setCanvasSize(c.w, c.h));
const QString proPath = dir.path() + QStringLiteral("/out.pro");
CHECK(win.exportProTo(proPath));
const QByteArray pro = readFile(proPath);
CHECK(containsDouble(pro, c.w)); //.pro Slide.size 宽
CHECK(containsDouble(pro, c.h)); //.pro Slide.size 高
CHECK(containsDouble(pro, c.zh)); // 歌词字号按高缩放
const QString pptxPath = dir.path() + QStringLiteral("/out.pptx");
CHECK(win.exportPptxTo(pptxPath));
const QByteArray pptx = readFile(pptxPath);
CHECK(pptx.contains("cx=\"12192000\""));
CHECK(pptx.contains(c.pptxCy)); // 幻灯片比例随画布
const QString txtPath = dir.path() + QStringLiteral("/out.txt");
CHECK(win.exportTxtTo(txtPath));
const QString txt = QString::fromUtf8(readFile(txtPath));
if (txtFirst.isEmpty()) txtFirst = txt;
CHECK(txt == txtFirst); //.txt 不涉尺寸，三档一致
}
// 预览整块校验按画布高：1080 高可用 994、720 高可用 662
CHECK(win.setCanvasSize(1920, 1080));
win.selectPreviewPage(1);
CHECK(win.previewFitText().contains(QStringLiteral("994")));
CHECK(win.setCanvasSize(1280, 720));
win.selectPreviewPage(1);
CHECK(win.previewFitText().contains(QStringLiteral("662")));
//.proTheme 画布随设置（各页分别文件，包内 Slide.size 为画布尺寸）
CHECK(win.setCanvasSize(1024, 768));
win.setThemeId(QString::fromUtf8(builtinThemes()[0].id));
QDir themeDir(dir.path() + QStringLiteral("/themes"));
CHECK(themeDir.mkpath(QStringLiteral(".")));
CHECK(win.exportProThemeTo(themeDir.path()));
const QStringList themeFiles = themeDir.entryList(
QStringList{QStringLiteral("*.proTheme")}, QDir::Files);
CHECK(!themeFiles.isEmpty());
if (!themeFiles.isEmpty()) {
const QByteArray themeBytes =
readFile(themeDir.filePath(themeFiles[0]));
CHECK(containsDouble(themeBytes, 1024));
CHECK(containsDouble(themeBytes, 768));
}

// ---- 五语文案：按钮/向导标题/说明不漏 key，说明含实际基准数字 ----
for (const char* code: {"zh-CN", "zh-TW", "en", "ja", "ko"}) {
win.setUiLangCode(QString::fromUtf8(code));
auto* btn = win.findChild<QPushButton*>(
QStringLiteral("canvasSettingsBtn"));
CHECK(btn!= nullptr);
CHECK(!btn->text().isEmpty());
CHECK(!btn->text().contains(QStringLiteral("qt.canvas")));
auto* label = win.findChild<QLabel*>(
QStringLiteral("canvasSizeLabel"));
CHECK(label!= nullptr);
CHECK(label->text().contains(QStringLiteral("1024")));
}
win.setUiLangCode(QStringLiteral("en"));
QDialog* enDlg = win.createCanvasSetupDialog();
CHECK(enDlg->windowTitle().contains(QStringLiteral("Canvas")));
auto* desc = enDlg->findChild<QLabel*>(QStringLiteral("canvasDesc"));
CHECK(desc!= nullptr);
CHECK(desc->text().contains(QStringLiteral("100"))); // 720 高基准默认100
CHECK(desc->text().contains(QStringLiteral("150"))); // 1080 高
delete enDlg;
win.setUiLangCode(QStringLiteral("zh-CN"));

std::printf("canvas tests: %d failures\n", failures);
return failures == 0? 0: 1;
}
