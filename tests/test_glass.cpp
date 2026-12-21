// 1.0.0 液态玻璃测试：QGraphicsBlurEffect 真模糊 + saturate、
// GlassBackdrop 按主题参数渲染、MainWindow 中央区接入。
#include <QApplication>
#include <QColor>
#include <QImage>
#include <cmath>
#include <cstdio>
#include "mainwindow.hpp"
#include "ui_style.hpp"
#include "lyriccore/ui_theme.hpp"
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)

static double edgeContrast(const QImage& img) {
  // 中线相邻像素最大亮度差：锐边大、模糊后小。
  double m = 0;
  const int y = img.height() / 2;
  for (int x = 1; x < img.width(); ++x) {
    double d = std::abs(QColor(img.pixel(x, y)).lightnessF() -
                        QColor(img.pixel(x - 1, y)).lightnessF());
    m = std::max(m, d);
  }
  return m;
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);

  // 黑白锐边：blur 后边缘对比显著下降，远离边缘处颜色基本保留。
  QImage sharp(120, 60, QImage::Format_ARGB32);
  sharp.fill(Qt::white);
  for (int y = 0; y < 60; ++y)
    for (int x = 0; x < 60; ++x) sharp.setPixel(x, y, qRgb(0, 0, 0));
  CHECK(edgeContrast(sharp) > 0.9);
  QImage blurred = uistyle::blurSaturateImage(sharp, 8, 1.0);
  CHECK(blurred.size() == sharp.size());
  CHECK(edgeContrast(blurred) < 0.25);
  CHECK(QColor(blurred.pixel(5, 30)).lightnessF() < 0.1);
  CHECK(QColor(blurred.pixel(115, 30)).lightnessF() > 0.9);

  // saturate(1.8)：灰粉色饱和度提升；灰阶不受影响；radius=0 不模糊。
  QImage dull(4, 4, QImage::Format_ARGB32);
  dull.fill(QColor::fromHslF(0.95f, 0.3f, 0.6f));
  QImage sat = uistyle::blurSaturateImage(dull, 0, 1.8);
  float h, s, l, a;
  QColor(sat.pixel(0, 0)).getHslF(&h, &s, &l, &a);
  CHECK(s > 0.45f);
  QImage gray(4, 4, QImage::Format_ARGB32);
  gray.fill(QColor(128, 128, 128));
  QImage gray2 = uistyle::blurSaturateImage(gray, 0, 1.8);
  CHECK(QColor(gray2.pixel(0, 0)) == QColor(128, 128, 128));

  // GlassBackdrop：glass 主题参数（blur24/saturate1.8）与渲染非空、
  // 含光晕色彩（非纯色）；切主题参数随之更新。
  uistyle::GlassBackdrop backdrop;
  backdrop.resize(400, 300);
  const auto* glass = lyriccore::uiThemeById("glass");
  CHECK(glass != nullptr);
  backdrop.setGlassTheme(*glass);
  CHECK(backdrop.liquidGlass());
  CHECK(backdrop.blurRadius() == 24);
  CHECK(std::abs(backdrop.saturate() - 1.8) < 1e-9);
  QImage layer = backdrop.renderBackdrop(QSize(400, 300));
  CHECK(!layer.isNull());
  CHECK(QColor(layer.pixel(10, 10)) != QColor(layer.pixel(190, 140)));
  backdrop.show();
  app.processEvents();
  QImage grabbed = backdrop.grab().toImage();
  CHECK(!grabbed.isNull());
  CHECK(QColor(grabbed.pixel(20, 20)).isValid());

  // MainWindow 中央区即 GlassBackdrop，主题切换同步参数。
  MainWindow win;
  auto* central = win.findChild<uistyle::GlassBackdrop*>(
      QStringLiteral("glassBackdrop"));
  CHECK(central != nullptr);
  CHECK(win.centralWidget() == central);
  win.setUiThemeId(QStringLiteral("glass"));
  CHECK(central->blurRadius() == 24);
  win.setUiThemeId(QStringLiteral("warm-paper"));
  CHECK(central->blurRadius() == 16);
  CHECK(win.appVersion() == QStringLiteral("1.2.0-beta.2"));

  std::printf(failures ? "test_glass FAIL %d\n" : "test_glass OK\n", failures);
  return failures ? 1 : 0;
}
