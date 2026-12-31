#pragma once
#include <QString>
#include <QWidget>
class QLabel;
class QProgressBar;
class QTimer;
// 启动屏（beta.6）：主窗口构造前立即显示，动画转圈+阶段文案+进度条，
// 让用户知道正在启动而不是没打开。构造各段经 MainWindow 进度钩子更新；
// 主窗口 show 后 finish() 关闭。无边框、居中、置顶但不抢焦点。
class StartupSplash : public QWidget {
  Q_OBJECT
 public:
  explicit StartupSplash(const QString& version);
  void setStage(const QString& text, int percent);
  void finish();
 protected:
  void paintEvent(QPaintEvent* e) override;
 private:
  QLabel* stage_ = nullptr;
  QLabel* percent_ = nullptr;
  int percentValue_ = 3;
  QProgressBar* bar_ = nullptr;
  QTimer* timer_ = nullptr;
  int angle_ = 0;
};
