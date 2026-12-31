#include "startup_splash.hpp"
#include <QApplication>
#include <QGuiApplication>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QProgressBar>
#include <QScreen>
#include <QTimer>
#include <QtMath>
#include <QVBoxLayout>

StartupSplash::StartupSplash(const QString& version)
    : QWidget(nullptr, Qt::SplashScreen | Qt::FramelessWindowHint |
                           Qt::WindowStaysOnTopHint) {
  setObjectName(QStringLiteral("startupSplash"));
  setAttribute(Qt::WA_ShowWithoutActivating);
  setFixedSize(420, 340);
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(36, 30, 36, 26);
  layout->setSpacing(10);
  auto* icon = new QLabel(this);
  icon->setObjectName(QStringLiteral("splashIcon"));
  icon->setAlignment(Qt::AlignCenter);
  icon->setPixmap(QPixmap(QStringLiteral(":/icons/app-128.png"))
                      .scaled(96, 96, Qt::KeepAspectRatio,
                              Qt::SmoothTransformation));
  layout->addWidget(icon);
  auto* title = new QLabel(QStringLiteral("Pro Pages tool"), this);
  title->setAlignment(Qt::AlignCenter);
  { QFont f = title->font(); f.setPointSize(18); f.setBold(true);
    title->setFont(f); }
  layout->addWidget(title);
  auto* ver = new QLabel(version, this);
  ver->setAlignment(Qt::AlignCenter);
  ver->setStyleSheet(QStringLiteral("color:#5a7a86"));
  layout->addWidget(ver);
  layout->addSpacing(26);  // 转圈动画绘制区（paintEvent）
  stage_ = new QLabel(QStringLiteral("正在启动…"), this);
  stage_->setObjectName(QStringLiteral("splashStage"));
  stage_->setAlignment(Qt::AlignCenter);
  layout->addWidget(stage_);
  percent_ = new QLabel(QStringLiteral("3%"), this);
  percent_->setObjectName(QStringLiteral("splashPercent"));
  percent_->setAlignment(Qt::AlignCenter);
  { QFont f = percent_->font(); f.setPointSize(16); f.setBold(true);
    percent_->setFont(f); }
  percent_->setStyleSheet(QStringLiteral("color:#1b9aaa"));
  layout->addWidget(percent_);
  bar_ = new QProgressBar(this);
  bar_->setObjectName(QStringLiteral("splashProgress"));
  bar_->setRange(0, 100);
  bar_->setValue(3);
  bar_->setTextVisible(false);
  bar_->setFixedHeight(6);
  bar_->setStyleSheet(QStringLiteral(
      "QProgressBar{background:#dceef2;border:none;border-radius:3px}"
      "QProgressBar::chunk{background:#1b9aaa;border-radius:3px}"));
  layout->addWidget(bar_);
  setStyleSheet(QStringLiteral(
      "StartupSplash{background:#f2fafc;border:1px solid #bfe3ea;"
      "border-radius:14px} QLabel{color:#14424e;background:transparent}"));
  if (auto* scr = QGuiApplication::primaryScreen()) {
    const QRect g = scr->availableGeometry();
    move(g.center() - QPoint(width() / 2, height() / 2));
  }
  timer_ = new QTimer(this);
  connect(timer_, &QTimer::timeout, this, [this] {
    angle_ = (angle_ + 12) % 360;
    update();
  });
  timer_->start(33);  // ~30fps 转圈；构造阻塞时靠阶段更新 processEvents 推进
}
void StartupSplash::setStage(const QString& text, int percent) {
  if (stage_) stage_->setText(text);
  percentValue_ = qMax(percentValue_, qBound(0, percent, 100));
  if (percent_) percent_->setText(QStringLiteral("%1%").arg(percentValue_));
  if (bar_) bar_->setValue(percentValue_);
  angle_ = (angle_ + 24) % 360;
  update();
  // 构造在主线程同步进行：主动泵一帧，让动画/文案真正上屏
  QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
}
void StartupSplash::finish() {
  setStage(QStringLiteral("启动完成"), 100);
  if (timer_) timer_->stop();
  close();
  deleteLater();
}
void StartupSplash::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(0xf2, 0xfa, 0xfc));
  p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 14, 14);
  // 转圈：12 个圆点尾迹（金色音符色呼应图标）
  const QPointF c(width() / 2.0, height() - 142);
  for (int i = 0; i < 12; ++i) {
    const double a = (angle_ - i * 30) * 3.14159265 / 180.0;
    const int alpha = 255 - i * 18;
    p.setBrush(QColor(0x1b, 0x9a, 0xaa, qMax(30, alpha)));
    p.drawEllipse(c + QPointF(16 * qCos(a), 16 * qSin(a)), 3.2, 3.2);
  }
}
