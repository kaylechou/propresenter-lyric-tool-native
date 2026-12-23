// 帮助菜单：检查更新 + 意见反馈（[services]，2026-12-16）。
// 更新：默认仓库 kaylechou/propresenter-lyric-tool-native（core
// defaultUpdateConfig），版本来自 CMake PROJECT_VERSION 注入的
// LYRICTOOL_VERSION。网络口径同 translate_client/search：直连优先、
// 仅网络失败/超时/5xx 走备用线路、401/403 明确拒绝不回退；全程异步
// QNetworkAccessManager，UI 不阻塞。备用线路基址注入点：环境变量
// LYRICTOOL_UPDATE_BACKUP_API 优先，其次 QSettings 键
// tqQtUpdateBackupApi（settings.ini），默认空 = 无备用（生产路由
// 未定案前不写死任何备用端点）。
// 反馈：主腿 POST 现有反馈 Worker /submit（服务端存 D1、镜像
// GitHub Issues、推送 TG；邮件腿关，不发邮件）。Worker 不通时回退
// Issues 预填页由用户确认提交。联系方式只进私有 Worker，不进
// 公开 Issue。基址可配置：env LYRICTOOL_FEEDBACK_BASE / QSettings
// tqQtFeedbackBase，填 off 只走 Issues。
#include "mainwindow_internal.hpp"
#include <QComboBox>
#include <QDesktopServices>
#include <QHostAddress>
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
#define LYRICTOOL_VERSION "1.2.0-beta.4"  // 无 CMake 注入时的 fallback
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

// 批B：备用更新 API / 反馈 Worker 基址强制 https（反馈含联系方式、
// 更新响应决定下载地址，明文 http 可被中间人篡改/窃听）；仅
// localhost/回环放行 http（本机测试假服务端）。带 userinfo/query/
// fragment 的基址一律拒绝（拼接路径会变形、userinfo 易藏凭据）。
bool isLocalHostName(const QString& host) {
  const QString h = host.trimmed().toLower();
  if (h == QStringLiteral("localhost") ||
      h.endsWith(QStringLiteral(".localhost")))
    return true;
  const QHostAddress addr(h);
  return !addr.isNull() && addr.isLoopback();
}
bool isSecureOrLocalBase(const QString& base) {
  const QUrl url(base.trimmed());
  if (!url.isValid() || url.host().isEmpty() ||
      !url.userName().isEmpty() || !url.password().isEmpty() ||
      url.hasQuery() || url.hasFragment())
    return false;
  if (url.scheme() == QStringLiteral("https")) return true;
  return url.scheme() == QStringLiteral("http") &&
         isLocalHostName(url.host());
}
// 备用基址被拒的提示须活到检查结算（状态栏会被进度帧覆盖）：
// 单次检查在途（updateInFlight_ 防重入）、UI 线程，文件级暂存安全。
QString g_updateBackupRejectedNote;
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
  // 备用更新 API 强制 https（localhost 放行）：不合规的备用基址
  // 直接弃用该腿（绝不发 http 请求），直连照常；提示附在结算
  // 状态里，不静默吞掉用户配置。
  g_updateBackupRejectedNote.clear();
  if (!cfg.backupApiBase.empty() &&
      !isSecureOrLocalBase(QString::fromUtf8(cfg.backupApiBase))) {
    cfg.backupApiBase.clear();
    g_updateBackupRejectedNote = QStringLiteral(
        "（备用更新地址不是 https，已弃用备用线路；请改成 https。）");
    qWarning("update: backup API base rejected (https required)");
  }
  updateInFlight_ = true;
  updateCheckCancelled_ = false;
  updateOpToken_ = beginOpProgress(uiTr(QStringLiteral("qt.updateChecking")));
  updateOpToken_->setAbort([this] {
    if (!updateInFlight_ || updateCheckCancelled_) return;
    updateCheckCancelled_ = true;
    if (updateReply_) updateReply_->abort();  // finished 里按取消结算
  });
  startUpdateLeg(cfg, /*useBackup=*/false);
}

void MainWindow::startUpdateLeg(const lyriccore::UpdateConfig& cfg,
                                bool useBackup) {
  if (!updateNam_) {
    updateNam_ = new QNetworkAccessManager(this);
    NetworkWatch::instance().registerManager(updateNam_);
  }
  NetworkWatch::instance().checkBeforeRequest();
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
  updateOpFrame(updateOpToken_,
                uiTr(QStringLiteral("qt.updateChecking")) +
                    (useBackup ? uiTr(QStringLiteral("qt.updateRouteBackupTag")) : QString()));
  QNetworkReply* reply = updateNam_->get(request);
  updateReply_ = reply;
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
            if (updateReply_ == reply) updateReply_ = nullptr;
            reply->deleteLater();
            if (updateCheckCancelled_) {
              // 用户取消：不换备用腿、不报失败，中性结算。
              updateInFlight_ = false;
              showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
              endOpFrame(updateOpToken_, OpOutcome::Cancelled,
                         statusText());
              updateOpToken_.reset();
              return;
            }
            const int status =
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute)
                    .toInt();
            const QNetworkReply::NetworkError netError = reply->error();
            const QByteArray body = reply->readAll();
            auto fail = [this](const QString& detail) {
              updateInFlight_ = false;
              showStatusKey(QStringLiteral("qt.updateFailed"), {detail});
              if (!g_updateBackupRejectedNote.isEmpty())
                showStatus(statusText() + g_updateBackupRejectedNote);
              g_updateBackupRejectedNote.clear();
              endOpFrame(updateOpToken_, OpOutcome::Fail, statusText());
              updateOpToken_.reset();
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
              endOpFrame(updateOpToken_, OpOutcome::Fail, statusText());
              updateOpToken_.reset();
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
            if (!g_updateBackupRejectedNote.isEmpty())
              showStatus(statusText() + g_updateBackupRejectedNote);
            g_updateBackupRejectedNote.clear();
            if (r.ok) {
              endOpFrame(updateOpToken_, OpOutcome::Ok, statusText());
              updateOpToken_.reset();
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
  // 批3-A：提交中对话框内取消按钮（状态栏被模态挡住）+ 阶段行。
  auto* submitStatus = new QLabel(dialog);
  submitStatus->setObjectName(QStringLiteral("feedbackSubmitStatus"));
  submitStatus->setWordWrap(true);
  layout->addWidget(submitStatus);
  auto* opCancelBtn = new QPushButton(
      uiTr(QStringLiteral("button.cancel")), dialog);
  opCancelBtn->setObjectName(QStringLiteral("feedbackOpCancelBtn"));
  opCancelBtn->setVisible(false);
  layout->addWidget(opCancelBtn);
  connect(opCancelBtn, &QPushButton::clicked, this,
          [this] { requestOpCancel(); });
  connect(openBtn, &QPushButton::clicked, dialog,
          [this, dialog, category, title, body, contact, error, openBtn,
           cancelBtn, submitStatus, opCancelBtn] {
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
            // 主腿：反馈 Worker（TG/Issues 镜像由服务端触发，邮件关）
            QString workerBase = feedbackWorkerBase_.trimmed();
            if (workerBase.isEmpty()) {
              workerBase =
                  qEnvironmentVariable("LYRICTOOL_FEEDBACK_BASE").trimmed();
              if (workerBase.isEmpty()) {
                QString dir = settingsDir_;
                if (dir.isEmpty())
                  dir = QStandardPaths::writableLocation(
                      QStandardPaths::AppDataLocation);
                QSettings st(dir + QStringLiteral("/settings.ini"),
                             QSettings::IniFormat);
                workerBase = st.value(QStringLiteral("tqQtFeedbackBase"))
                                 .toString().trimmed();
              }
              if (workerBase.isEmpty())
                workerBase = QString::fromUtf8(
                    lyriccore::defaultFeedbackRoutes().workerBase);
            }
            bool workerRejectedInsecure = false;
            // 反馈 Worker 强制 https（localhost 放行）：含联系方式的
            // 内容绝不明文 http 发出；不合规基址不 POST，提示后
            // 回退 Issues 预填（已填内容不丢，联系方式不进 Issue）。
            if (workerBase.compare(QStringLiteral("off"),
                                   Qt::CaseInsensitive) != 0 &&
                !isSecureOrLocalBase(workerBase)) {
              error->setText(QStringLiteral(
                  "反馈服务地址不是 https，已改走 GitHub Issues 预填"
                  "（联系方式不会带入）。请把反馈地址改成 https。"));
              qWarning(
                  "feedback: worker base rejected (https required)");
              workerBase = QStringLiteral("off");
              workerRejectedInsecure = true;
            }
            if (workerBase.compare(QStringLiteral("off"),
                                   Qt::CaseInsensitive) != 0) {
              // 长操作状态：阶段/用时（状态栏）+ 对话框内阶段行与
              // 取消；提交期间禁用提交/关闭防重入与关窗悬空（L2/L12）。
              const OpToken token = beginOpProgress(
                  uiTr(QStringLiteral("qt.feedbackSubmitting")));
              openBtn->setEnabled(false);
              cancelBtn->setEnabled(false);
              opCancelBtn->setVisible(true);
              submitStatus->setText(
                  uiTr(QStringLiteral("qt.feedbackSubmitting")));
              auto finishSubmitUi = [openBtn, cancelBtn, opCancelBtn] {
                openBtn->setEnabled(true);
                cancelBtn->setEnabled(true);
                opCancelBtn->setVisible(false);
              };
              while (workerBase.endsWith(QLatin1Char('/')))
                workerBase.chop(1);
              const auto payload =
                  lyriccore::buildFeedbackWorkerPayload(form);
              SyncHttpResult r = syncHttp(
                  QStringLiteral("POST"),
                  workerBase + QStringLiteral("/submit"),
                  QByteArray::fromStdString(
                      lyriccore::stringifyJson(payload, -1)));
              finishSubmitUi();
              if (r.cancelled || token->isCancelled()) {
                // 用户取消：不回退 Issues、不丢已填内容。
                submitStatus->setText(
                    uiTr(QStringLiteral("qt.progressCancelled")));
                endOpFrame(token, OpOutcome::Cancelled,
                           uiTr(QStringLiteral("qt.progressCancelled")));
                return;
              }
              const std::string id = (r.status >= 200 && r.status < 300)
                  ? lyriccore::parseFeedbackWorkerId(r.body.toStdString())
                  : "";
              if (!id.empty()) {
                recordFeedbackReceipt(
                    QString::fromUtf8(form.title) +
                        QStringLiteral(" · 编号 ") + QString::fromUtf8(id),
                    true);  // Worker 已提交，回执不写待提交
                showStatus(QStringLiteral(
                    "反馈已提交，编号 %1（TG 推送与 Issues 镜像由服务端触发）。")
                               .arg(QString::fromUtf8(id)));
                endOpFrame(token, OpOutcome::Ok, statusText());
                dialog->accept();
                return;
              }
              // Worker 不通：回退 Issues 预填，不丢用户已填内容。
              submitStatus->setText(
                  uiTr(QStringLiteral("qt.feedbackFallbackIssues")));
              endOpFrame(token, OpOutcome::Fail, submitStatus->text());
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
            if (workerRejectedInsecure)
              showStatus(statusText() + QStringLiteral(
                  "（反馈服务地址不是 https，未向其发送；请改成 https。）"));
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
