// 帮助菜单：检查更新 + 意见反馈（[services]，2026-12-16）。
// 更新：默认仓库 kaylechou/propresenter-lyric-tool-native（core
// defaultUpdateConfig），版本来自 CMake PROJECT_VERSION 注入的
// LYRICTOOL_VERSION。网络口径同 translate_client/search：直连优先、
// 仅网络失败/超时/5xx 走备用线路、401/403 明确拒绝不回退；全程异步
// QNetworkAccessManager，UI 不阻塞。备用线路基址注入点：环境变量
// LYRICTOOL_UPDATE_BACKUP_API 优先，其次 QSettings 键
// tqQtUpdateBackupApi（settings.ini），默认空 = 无备用（生产路由
// 未定案前不写死任何备用端点）。
// 反馈：app 内不放 token，不能 POST GitHub Issues API；对话框收集
// 分类/标题/描述后组装预填 URL（core buildGithubIssueUrl），经系统
// 浏览器打开由用户确认提交。联系方式可选填但不进公开 Issue（隐私）。
#include "mainwindow_internal.hpp"
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <memory>

#ifndef LYRICTOOL_VERSION
#define LYRICTOOL_VERSION "0.1.0-dev"  // 无 CMake 注入时的 fallback
#endif

namespace {
QString platformCode() {
#if defined(Q_OS_WIN)
  return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
  return QStringLiteral("macos");
#else
  return QStringLiteral("linux");
#endif
}
constexpr int kUpdateTimeoutMs = 15000;  // 同 translate_client 机翻口径
}  // namespace

QString MainWindow::appVersion() const {
  return QStringLiteral(LYRICTOOL_VERSION);
}

QString MainWindow::updateBackupApiBase() const {
  const QString env =
      qEnvironmentVariable("LYRICTOOL_UPDATE_BACKUP_API").trimmed();
  if (!env.isEmpty()) return env;
  QString dir = settingsDir_;
  if (dir.isEmpty())
    dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  QSettings st(dir + QStringLiteral("/settings.ini"), QSettings::IniFormat);
  return st.value(QStringLiteral("tqQtUpdateBackupApi")).toString().trimmed();
}

void MainWindow::checkForUpdates() {
  if (updateInFlight_) return;  // 防连点重复发请求
  lyriccore::UpdateConfig cfg = lyriccore::defaultUpdateConfig(
      appVersion().toStdString(), platformCode().toStdString(),
      updateBackupBase_.trimmed().isEmpty()
          ? updateBackupApiBase().toStdString()
          : updateBackupBase_.trimmed().toStdString());
  if (!updateDirectBase_.trimmed().isEmpty())
    cfg.directApiBase = updateDirectBase_.trimmed().toStdString();
  updateInFlight_ = true;
  showStatusKey(QStringLiteral("qt.updateChecking"));
  startUpdateLeg(cfg, /*useBackup=*/false);
}

void MainWindow::startUpdateLeg(const lyriccore::UpdateConfig& cfg,
                                bool useBackup) {
  if (!updateNam_) updateNam_ = new QNetworkAccessManager(this);
  QString base = QString::fromUtf8(
      useBackup ? cfg.backupApiBase : cfg.directApiBase);
  while (base.endsWith(QLatin1Char('/'))) base.chop(1);
  const QUrl url(base + QStringLiteral("/repos/") +
                 QString::fromUtf8(cfg.repo) +
                 QStringLiteral("/releases/latest"));
  QNetworkRequest request(url);
  request.setRawHeader("Accept", "application/vnd.github+json");
  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("ProPagesTool/") + appVersion());
  request.setTransferTimeout(kUpdateTimeoutMs);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  QNetworkReply* reply = updateNam_->get(request);
  // 整腿超时兜底（transferTimeout 只管无数据传输，慢速滴流另加计时，
  // 同 translate_client）。
  auto timedOut = std::make_shared<bool>(false);
  QTimer* timer = new QTimer(reply);
  timer->setSingleShot(true);
  connect(timer, &QTimer::timeout, reply, [reply, timedOut] {
    *timedOut = true;
    reply->abort();
  });
  timer->start(kUpdateTimeoutMs);
  connect(reply, &QNetworkReply::finished, this,
          [this, cfg, useBackup, reply, timedOut] {
            reply->deleteLater();
            const int status =
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute)
                    .toInt();
            const QNetworkReply::NetworkError netError = reply->error();
            const QByteArray body = reply->readAll();
            auto fail = [this](const QString& detail) {
              updateInFlight_ = false;
              showStatusKey(QStringLiteral("qt.updateFailed"), {detail});
            };
            // 明确拒绝不回退（换线路治不好权限问题）。
            if (status == 401 || status == 403) {
              fail(QStringLiteral("HTTP %1").arg(status));
              return;
            }
            const bool retryable =
                *timedOut || status >= 500 ||
                (netError != QNetworkReply::NoError && status < 400);
            if (retryable) {
              if (!useBackup && !cfg.backupApiBase.empty()) {
                startUpdateLeg(cfg, /*useBackup=*/true);
                return;
              }
              fail(*timedOut ? QStringLiteral("timeout")
                             : status >= 500
                                   ? QStringLiteral("HTTP %1").arg(status)
                                   : QStringLiteral("network"));
              return;
            }
            if (status != 200) {
              fail(QStringLiteral("HTTP %1").arg(status));
              return;
            }
            const lyriccore::UpdateResult r =
                lyriccore::parseUpdateReleaseJson(body.toStdString(),
                                                  cfg.currentVersion,
                                                  cfg.platform);
            updateInFlight_ = false;
            lastUpdate_ = r;  // 自动下载用（附件+sha256 地址）
            if (!r.ok) {
              showStatusKey(QStringLiteral("qt.updateFailed"),
                            {dynTr(QString::fromUtf8(r.error))});
            } else if (r.updateAvailable) {
              const QString link = !r.releaseUrl.empty()
                                       ? QString::fromUtf8(r.releaseUrl)
                                       : QString::fromUtf8(r.downloadUrl);
              showStatusKey(QStringLiteral("qt.updateAvailable"),
                            {QString::fromUtf8(r.latestVersion), link});
            } else {
              showStatusKey(QStringLiteral("qt.updateLatestVersion"),
                            {QString::fromUtf8(r.latestVersion)});
            }
          });
}

QDialog* MainWindow::createFeedbackDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("feedbackDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.feedback")));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);

  auto* category = new QComboBox(dialog);
  category->setObjectName(QStringLiteral("feedbackCategory"));
  const struct {
    const char* code;
    const char* key;
  } kCategories[] = {{"bug", "qt.feedbackCatBug"},
                     {"suggestion", "qt.feedbackCatSuggestion"},
                     {"question", "qt.feedbackCatQuestion"},
                     {"other", "qt.feedbackCatOther"}};
  for (const auto& c : kCategories)
    category->addItem(uiTr(QString::fromUtf8(c.key)),
                      QString::fromUtf8(c.code));
  layout->addWidget(category);

  auto* title = new QLineEdit(dialog);
  title->setObjectName(QStringLiteral("feedbackTitle"));
  title->setPlaceholderText(uiTr(QStringLiteral("qt.feedbackTitlePh")));
  layout->addWidget(title);

  auto* body = new QPlainTextEdit(dialog);
  body->setObjectName(QStringLiteral("feedbackBody"));
  body->setPlaceholderText(uiTr(QStringLiteral("qt.feedbackBodyPh")));
  body->setMinimumHeight(140);
  layout->addWidget(body);

  auto* contact = new QLineEdit(dialog);
  contact->setObjectName(QStringLiteral("feedbackContact"));
  contact->setPlaceholderText(uiTr(QStringLiteral("qt.feedbackContactPh")));
  layout->addWidget(contact);

  auto* note = new QLabel(uiTr(QStringLiteral("qt.feedbackContactNote")),
                          dialog);
  note->setObjectName(QStringLiteral("feedbackNote"));
  note->setWordWrap(true);
  layout->addWidget(note);

  auto* error = new QLabel(dialog);
  error->setObjectName(QStringLiteral("feedbackError"));
  error->setWordWrap(true);
  layout->addWidget(error);

  auto* buttons = new QDialogButtonBox(dialog);
  auto* openBtn = buttons->addButton(
      uiTr(QStringLiteral("qt.feedbackOpen")), QDialogButtonBox::AcceptRole);
  openBtn->setObjectName(QStringLiteral("feedbackOpenBtn"));
  auto* cancelBtn = buttons->addButton(uiTr(QStringLiteral("button.cancel")),
                                       QDialogButtonBox::RejectRole);
  cancelBtn->setObjectName(QStringLiteral("feedbackCancelBtn"));
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
  connect(openBtn, &QPushButton::clicked, dialog,
          [this, dialog, category, title, body, contact, error] {
            lyriccore::FeedbackForm form;
            form.category = lyriccore::parseFeedbackCategory(
                category->currentData().toString().toStdString());
            form.title = title->text().toStdString();
            form.body = body->toPlainText().toStdString();
            form.contact = contact->text().toStdString();
            form.appVersion = appVersion().toStdString();
            form.uiLangCode = uiLang_.toStdString();
            form.platform = platformCode().toStdString();
            if (!lyriccore::validateFeedback(form).empty()) {
              // 输入保留在对话框内，不丢用户已填内容。
              error->setText(uiTr(QStringLiteral("qt.feedbackInvalid")));
              return;
            }
            const std::string url = lyriccore::buildGithubIssueUrl(
                lyriccore::defaultUpdateRepo(), form);
            if (url.empty() ||
                !QDesktopServices::openUrl(
                    QUrl(QString::fromUtf8(url)))) {
              error->setText(uiTr(QStringLiteral("qt.feedbackOpenFailed")));
              return;
            }
            recordFeedbackReceipt(QString::fromUtf8(form.title));
            showStatusKey(QStringLiteral("qt.feedbackOpened"));
            dialog->accept();
          });
  dialog->resize(520, 420);
  return dialog;
}

void MainWindow::openFeedbackDialog() {
  QDialog* dialog = createFeedbackDialog();
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->open();  // 非阻塞打开，模态由 setModal 保证
}
