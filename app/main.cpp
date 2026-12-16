// Qt Widgets 入口：界面与 core 的连接在 MainWindow（前后端连接层）。
#include <QApplication>
#include "mainwindow.hpp"
int main(int argc, char** argv) {
  QApplication app(argc, argv);
  MainWindow win;
  win.show();
  return app.exec();
}
