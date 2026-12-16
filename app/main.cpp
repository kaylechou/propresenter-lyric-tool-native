// Qt Widgets 入口：界面与 core 的连接在 MainWindow（前后端连接层）。
#include <QApplication>
#include <QFileOpenEvent>
#include "mainwindow.hpp"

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
  LyricApplication app(argc, argv);
  QApplication::setOrganizationName(QStringLiteral("JK SPACE"));
  QApplication::setApplicationName(QStringLiteral("Pro Pages tool"));
  QApplication::setApplicationDisplayName(QStringLiteral("Pro Pages tool"));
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
