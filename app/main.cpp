// Qt Widgets 入口：界面与 core 的连接在 MainWindow（前后端连接层）。
#include <QApplication>
#include <QFileOpenEvent>
#include <QGuiApplication>
#include <QIcon>
#include "mainwindow.hpp"
#include "network_watch.hpp"
#include "startup_splash.hpp"
#include <QTimer>
#include <QDir>
#include <QFileInfo>
#ifdef Q_OS_WIN
#include <windows.h>
#include <shobjidl.h>
#endif
#ifndef LYRICTOOL_VERSION
#define LYRICTOOL_VERSION "1.2.0-beta.8"
#endif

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
  // 窗口/任务栏图标（beta.6 修真机任务栏通用图标）：资源随 mainwindow
  // 静态库链接须 Q_INIT_RESOURCE 显式注册，否则 :/icons 可能未载入、
  // QIcon 为空，Windows 任务栏回退通用图标。兜底链：资源 PNG 全尺寸
  // -> exe 同目录 ProPagesTool.ico（随包安装）-> Mac bundle Resources。
#ifdef Q_OS_WIN
  // 固定 AppUserModelID：任务栏分组/图标不随启动路径漂移，
  // 与快捷方式指向同一应用身份。
  SetCurrentProcessExplicitAppUserModelID(L"JKSPACE.ProPagesTool");
#endif
  Q_INIT_RESOURCE(app_icon);
  QIcon appIcon;
  for (int size : {16, 32, 48, 64, 128, 256, 512})
    appIcon.addFile(QStringLiteral(":/icons/app-%1.png").arg(size));
  if (appIcon.isNull() || appIcon.availableSizes().isEmpty()) {
    const QString dir = QApplication::applicationDirPath();
    for (const QString& cand : {dir + QStringLiteral("/ProPagesTool.ico"),
                                dir + QStringLiteral("/../Resources/app.icns")})
      if (QFileInfo::exists(cand)) { appIcon = QIcon(cand); break; }
  }
  QApplication::setWindowIcon(appIcon);
  // beta.6 启动屏：构造主窗口前立即显示（动画+阶段+进度），
  // 不再让用户对着桌面猜有没有打开。LYRICTOOL_NO_SPLASH=1 可关。
  StartupSplash* splash = nullptr;
  if (qEnvironmentVariableIntValue("LYRICTOOL_NO_SPLASH") == 0) {
    splash = new StartupSplash(QStringLiteral(LYRICTOOL_VERSION));
    splash->setWindowIcon(appIcon);
    splash->show();
    splash->setStage(QStringLiteral("正在启动…"), 5);
    MainWindow::setStartupProgressHook(
        [splash](const QString& text, int pct) { splash->setStage(text, pct); });
  }
  MainWindow win;
  win.setWindowIcon(appIcon);  // 任务栏/Alt-Tab 显式给主窗口，不只靠 app 级继承
  MainWindow::setStartupProgressHook(nullptr);  // 构造完解除（延后重活已排队）
  if (splash) splash->setStage(QStringLiteral("正在载入设置…"), 98);
  app.window = &win;
  win.loadSettingsNow();  // 含画布记录：有记录不弹向导
  win.setAutoSaveEnabled(true);
  win.setExtraSourcesEnabled(true);  // LRCLIB/中央库入共识（真实运行）
  win.show();
  if (splash) splash->finish();
  // beta.6 提速：网络监听不挡首屏，显示后空闲再启。
  QTimer::singleShot(0, &app, [] { NetworkWatch::instance().start(); });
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
