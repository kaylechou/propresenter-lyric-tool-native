// Qt Widgets 入口：界面与 core 的连接在 MainWindow（前后端连接层）。
#include <QApplication>
#include <QFileOpenEvent>
#include <QGuiApplication>
#include <QIcon>
#include "mainwindow.hpp"
#include "network_watch.hpp"

// macOS 双击文件打开走 QFileOpenEvent（文件关联见 Info.plist）。
class LyricApplication : public QApplication {
 public:
  using QApplication::QApplication;
  MainWindow* window = nullptr;
  bool event(QEvent* e) override {
    if (e->type() == QEvent::FileOpen && window) {
      auto* fo = static_cast<QFileOpenEvent*>(e);
      if (!fo->file().isEmpty()) window->openCommandLineFile(fo->file());
      return true;
    }
    return QApplication::event(e);
  }
};

int main(int argc, char** argv) {
  // 高 DPI：Qt6 默认开启高 DPI 缩放；取整策略 PassThrough 避免 125%/150%
  // 缩放下界面发虚/错位（须在 QApplication 构造前设置）。
  QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
      Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
  LyricApplication app(argc, argv);
  QApplication::setOrganizationName(QStringLiteral("JK SPACE"));
  QApplication::setApplicationName(QStringLiteral("Pro Pages tool"));
  QApplication::setApplicationDisplayName(QStringLiteral("Pro Pages tool"));
  // 窗口/任务栏图标：方案B图标全尺寸（资源嵌入，见 app/CMakeLists.txt）。
  QIcon appIcon;
  for (int size : {16, 32, 48, 64, 128, 256, 512})
    appIcon.addFile(QStringLiteral(":/icons/app-%1.png").arg(size));
  QApplication::setWindowIcon(appIcon);
  NetworkWatch::instance().start();  // 系统代理跟随+网络切换监听
  MainWindow win;
  app.window = &win;
  win.loadSettingsNow();  // 含画布记录：有记录不弹向导
  win.setAutoSaveEnabled(true);
  win.setExtraSourcesEnabled(true);  // LRCLIB/中央库入共识（真实运行）
  win.show();
  // 命令行/双击打开文件优先；否则恢复未保存草稿（崩溃恢复）。
  bool opened = false;
  const QStringList args = QApplication::arguments();
  for (int i = 1; i < args.size() && !opened; ++i)
    if (!args[i].startsWith(QLatin1Char('-')))
      opened = win.openCommandLineFile(args[i]);
  if (!opened && win.hasDraft()) win.restoreDraft();
  win.maybeShowCanvasSetup();  // 首次使用无画布记录才弹选输出屏幕
  return app.exec();
}
