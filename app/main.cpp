// Qt Widgets 入口：界面与 core 的连接在 MainWindow（前后端连接层）。
#include <QApplication>
#include "mainwindow.hpp"
int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QApplication::setOrganizationName(QStringLiteral("JK SPACE"));
  QApplication::setApplicationName(QStringLiteral("Pro Pages tool"));
  QApplication::setApplicationDisplayName(QStringLiteral("Pro Pages tool"));
  MainWindow win;
  win.loadSettingsNow();  // 含画布记录：有记录不弹向导
  win.show();
  win.maybeShowCanvasSetup();  // 首次使用无画布记录才弹选输出屏幕
  return app.exec();
}
