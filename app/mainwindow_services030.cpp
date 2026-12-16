// 0.3.0 服务批：GitHub 歌库同步 / 中央共享歌库 / 更新自动下载 /
// 反馈回执列表 / OCR 语言包。网络口径：直连优先、网络错误/超时/5xx
// 才走备用线路（注入点默认空，生产路由未定案不写死）、401/403 明确
// 拒绝不回退。密钥/PAT 只存本地 QSettings 独立键、不回显、不进日志。
#include "mainwindow_internal.hpp"
#include <QComboBox>
#include <QCoreApplication>
#include <algorithm>
#include <memory>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include "lyriccore/import.hpp"
#include "lyriccore/library_ops.hpp"
#include "search_client.hpp"

namespace {
QString stripSlash(QString s) {
  while (s.endsWith(QLatin1Char('/'))) s.chop(1);
  return s;
}
QString settingsDirOf(const QString& dir) {
  return dir.isEmpty()
             ? QStandardPaths::writableLocation(
                   QStandardPaths::AppDataLocation)
             : dir;
}
}  // namespace

MainWindow::SyncHttpResult MainWindow::syncHttp(
    const QString& method, const QString& url, const QByteArray& body,
    const QString& bearerToken,
    const std::map<QString, QString>& extraHeaders) {
  SyncHttpResult out;
  if (!updateNam_) updateNam_ = new QNetworkAccessManager(this);
  QNetworkRequest request{QUrl(url)};
  request.setRawHeader("Accept", "application/vnd.github+json");
  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("ProPagesTool/") + appVersion());
  if (!body.isEmpty())
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/json"));
  if (!bearerToken.trimmed().isEmpty())
    request.setRawHeader("Authorization",
                         QByteArrayLiteral("Bearer ") +
                             bearerToken.trimmed().toUtf8());
  for (const auto& [k, v] : extraHeaders)
    request.setRawHeader(k.toUtf8(), v.toUtf8());
  request.setTransferTimeout(30000);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  QNetworkReply* reply = nullptr;
  if (method == QStringLiteral("PUT")) reply = updateNam_->put(request, body);
  else if (method == QStringLiteral("POST"))
    reply = updateNam_->post(request, body);
  else reply = updateNam_->get(request);
  bool timedOut = false;
  QTimer watchdog;
  watchdog.setSingleShot(true);
  connect(&watchdog, &QTimer::timeout, reply, [&] {
    timedOut = true;
    reply->abort();
  });
  watchdog.start(30000);
  QEventLoop loop;
  connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  loop.exec();
  watchdog.stop();
  out.status =
      reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  out.timeout = timedOut;
  out.networkError = !timedOut &&
                     reply->error() != QNetworkReply::NoError &&
                     out.status < 400;
  out.body = timedOut ? QByteArray() : reply->readAll();
  reply->deleteLater();
  return out;
}

QString MainWindow::githubApiBase() const {
  if (!ghApiBase_.trimmed().isEmpty()) return stripSlash(ghApiBase_.trimmed());
  const QString env =
      qEnvironmentVariable("LYRICTOOL_GITHUB_API_BASE").trimmed();
  if (!env.isEmpty()) return stripSlash(env);
  return QStringLiteral("https://api.github.com");
}

MainWindow::SyncHttpResult MainWindow::githubApi(const QString& method,
                                                 const QString& path,
                                                 const QByteArray& body) {
  SyncHttpResult r = syncHttp(method, githubApiBase() + path, body, ghPat_);
  const bool retryable = r.networkError || r.timeout || r.status >= 500;
  const QString backup = stripSlash(ghBackupApiBase_.trimmed());
  if (retryable && !backup.isEmpty() && r.status != 401 && r.status != 403)
    r = syncHttp(method, backup + path, body, ghPat_);
  return r;
}

void MainWindow::setGithubSyncConfig(const QString& owner,
                                     const QString& repo, const QString& pat,
                                     const QString& apiBase,
                                     const QString& backupApiBase) {
  ghOwner_ = owner.trimmed();
  ghRepo_ = repo.trimmed();
  if (!pat.isEmpty()) ghPat_ = pat;
  ghApiBase_ = apiBase;
  ghBackupApiBase_ = backupApiBase;
}

bool MainWindow::saveGithubSyncSettings(const QString& owner,
                                        const QString& repo,
                                        const QString& pat) {
  if (!lyriccore::validGithubOwnerRepo(owner.trimmed().toStdString(),
                                       repo.trimmed().toStdString())) {
    githubSyncStatus_ = QStringLiteral("GitHub 用户名/仓库名不合法。");
    return false;
  }
  const QString dir = settingsDirOf(settingsDir_);
  QDir().mkpath(dir);
  QSettings st(dir + QStringLiteral("/settings.ini"), QSettings::IniFormat);
  st.setValue(QStringLiteral("ssGhOwner"), owner.trimmed());
  st.setValue(QStringLiteral("ssGhRepo"), repo.trimmed());
  if (!pat.trimmed().isEmpty())
    st.setValue(QStringLiteral("tqQtGhPat"), pat.trimmed());
  st.sync();
  QFile::setPermissions(dir + QStringLiteral("/settings.ini"),
                        QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  ghOwner_ = owner.trimmed();
  ghRepo_ = repo.trimmed();
  if (!pat.trimmed().isEmpty()) ghPat_ = pat.trimmed();
  githubSyncStatus_ = QStringLiteral("GitHub 同步设置已保存（只同步歌库）。");
  showStatus(githubSyncStatus_);
  return st.status() == QSettings::NoError;
}

namespace {
bool loadGithubSettings(MainWindow* self, QString* owner, QString* repo,
                        QString* pat, const QString& settingsDir) {
  (void)self;
  if (!owner->isEmpty() && !repo->isEmpty() && !pat->isEmpty()) return true;
  const QString dir = settingsDirOf(settingsDir);
  QSettings st(dir + QStringLiteral("/settings.ini"), QSettings::IniFormat);
  if (owner->isEmpty())
    *owner = st.value(QStringLiteral("ssGhOwner")).toString().trimmed();
  if (repo->isEmpty())
    *repo = st.value(QStringLiteral("ssGhRepo")).toString().trimmed();
  if (pat->isEmpty())
    *pat = st.value(QStringLiteral("tqQtGhPat")).toString().trimmed();
  return !owner->isEmpty() && !repo->isEmpty() && !pat->isEmpty();
}
}  // namespace

bool MainWindow::githubCreateRepo() {
  if (!loadGithubSettings(this, &ghOwner_, &ghRepo_, &ghPat_, settingsDir_)) {
    githubSyncStatus_ = QStringLiteral("请先填写 GitHub 用户名、仓库名和 PAT。");
    showStatus(githubSyncStatus_);
    return false;
  }
  const auto payload = lyriccore::buildGithubCreateRepoPayload(
      ghRepo_.toStdString(), true);
  SyncHttpResult r = githubApi(
      QStringLiteral("POST"), QStringLiteral("/user/repos"),
      QByteArray::fromStdString(lyriccore::stringifyJson(payload, 0)));
  if (r.status == 201 || r.status == 422) {  // 422=已存在，视为就绪
    githubSyncStatus_ =
        r.status == 201
            ? QStringLiteral("私有仓库已创建：%1/%2").arg(ghOwner_, ghRepo_)
            : QStringLiteral("仓库已存在，可直接同步：%1/%2")
                  .arg(ghOwner_, ghRepo_);
    showStatus(githubSyncStatus_);
    return true;
  }
  githubSyncStatus_ = QStringLiteral("建仓失败（HTTP %1）。").arg(r.status);
  showStatus(githubSyncStatus_);
  return false;
}

QStringList MainWindow::categoryNamesForSong(
    const lyriccore::LibSong& song) const {
  QStringList out;
  for (const auto& e : lyriccore::flattenCategoryTree(library_.categoryTree))
    for (const auto& id : song.categories)
      if (e.id == id) out << QString::fromUtf8(e.name);
  return out;
}

bool MainWindow::githubSyncPush() {
  if (!loadGithubSettings(this, &ghOwner_, &ghRepo_, &ghPat_, settingsDir_)) {
    githubSyncStatus_ = QStringLiteral("请先填写 GitHub 用户名、仓库名和 PAT。");
    showStatus(githubSyncStatus_);
    return false;
  }
  library_ = lyriccore::normalizeLibrary(library_);
  const std::string owner = ghOwner_.toStdString();
  const std::string repo = ghRepo_.toStdString();
  int pushed = 0, skippedEmpty = 0;
  // 远端索引（删除不同步：远端有、本地无的条目保留在索引里）
  std::vector<lyriccore::GithubSyncEntry> remoteEntries;
  {
    SyncHttpResult r = githubApi(
        QStringLiteral("GET"),
        QString::fromUtf8(lyriccore::githubContentsPath(
            owner, repo, "library-index.json")));
    if (r.status == 200) {
      auto f = lyriccore::parseGithubContentsFile(r.body.toStdString());
      if (f.ok) remoteEntries = lyriccore::parseLibraryIndex(f.content);
    } else if (r.status != 404) {
      githubSyncStatus_ =
          QStringLiteral("读取远端索引失败（HTTP %1）。").arg(r.status);
      showStatus(githubSyncStatus_);
      return false;
    }
  }
  for (const auto& song : library_.songs) {
    if (lyriccore::lyricHash(song.lyrics).empty()) {
      ++skippedEmpty;
      continue;
    }
    const std::string path = "songs/" + song.id + ".json";
    SyncHttpResult cur = githubApi(
        QStringLiteral("GET"),
        QString::fromUtf8(
            lyriccore::githubContentsPath(owner, repo, path)));
    std::string sha;
    if (cur.status == 200)
      sha = lyriccore::parseGithubContentsFile(cur.body.toStdString()).sha;
    std::vector<std::string> catNames;
    for (const QString& n : categoryNamesForSong(song))
      catNames.push_back(n.toUtf8().toStdString());
    const std::string content =
        lyriccore::serializeSongSyncFile(song, catNames);
    const auto payload = lyriccore::buildGithubPutFilePayload(
        "sync song " + song.id, content, sha);
    SyncHttpResult put = githubApi(
        QStringLiteral("PUT"),
        QString::fromUtf8(
            lyriccore::githubContentsPath(owner, repo, path)),
        QByteArray::fromStdString(lyriccore::stringifyJson(payload, 0)));
    if (put.status != 200 && put.status != 201) {
      githubSyncStatus_ = QStringLiteral("推送歌曲失败（HTTP %1）：%2")
                              .arg(put.status)
                              .arg(QString::fromUtf8(song.title));
      showStatus(githubSyncStatus_);
      return false;
    }
    ++pushed;
  }
  // 索引：本地条目 + 远端独有条目（删除不同步）
  lyriccore::JsonValue index = lyriccore::buildLibraryIndex(
      library_, QDateTime::currentMSecsSinceEpoch(), "desktop");
  // 修正 categories 为分类名（buildLibraryIndex 写的是 id）
  if (auto* songs = index.find("songs"); songs && songs->isArray()) {
    for (size_t i = 0; i < songs->arrayValue.size() && i < library_.songs.size();
         ++i) {
      std::vector<lyriccore::JsonValue> names;
      for (const QString& n : categoryNamesForSong(library_.songs[i]))
        names.push_back(lyriccore::JsonValue(n.toUtf8().toStdString()));
      songs->arrayValue[i].set(
          "categories", lyriccore::JsonValue::makeArray(names));
    }
    std::vector<std::string> localIds;
    for (const auto& s : library_.songs) localIds.push_back(s.id);
    for (const auto& e : remoteEntries) {
      bool local = false;
      for (const auto& id : localIds) local = local || id == e.id;
      if (local) continue;
      lyriccore::JsonValue entry = lyriccore::JsonValue::makeObject();
      entry.set("id", lyriccore::JsonValue(e.id));
      entry.set("title", lyriccore::JsonValue(e.title));
      entry.set("artist", lyriccore::JsonValue(e.artist));
      entry.set("lyrHash", lyriccore::JsonValue(e.lyrHash));
      std::vector<lyriccore::JsonValue> cats;
      for (const auto& c : e.categories)
        cats.push_back(lyriccore::JsonValue(c));
      entry.set("categories", lyriccore::JsonValue::makeArray(cats));
      entry.set("updatedAt", lyriccore::JsonValue(e.updatedAt));
      songs->arrayValue.push_back(entry);
    }
  }
  SyncHttpResult curIdx = githubApi(
      QStringLiteral("GET"),
      QString::fromUtf8(lyriccore::githubContentsPath(
          owner, repo, "library-index.json")));
  std::string idxSha;
  if (curIdx.status == 200)
    idxSha =
        lyriccore::parseGithubContentsFile(curIdx.body.toStdString()).sha;
  const auto payload = lyriccore::buildGithubPutFilePayload(
      "sync library index", lyriccore::stringifyJson(index, 2), idxSha);
  SyncHttpResult put = githubApi(
      QStringLiteral("PUT"),
      QString::fromUtf8(lyriccore::githubContentsPath(
          owner, repo, "library-index.json")),
      QByteArray::fromStdString(lyriccore::stringifyJson(payload, 0)));
  if (put.status != 200 && put.status != 201) {
    githubSyncStatus_ =
        QStringLiteral("推送索引失败（HTTP %1）。").arg(put.status);
    showStatus(githubSyncStatus_);
    return false;
  }
  githubSyncStatus_ = QStringLiteral("同步推送完成：%1 首%2。")
                          .arg(pushed)
                          .arg(skippedEmpty
                                   ? QStringLiteral("，空歌词跳过 %1 首")
                                         .arg(skippedEmpty)
                                   : QString());
  showStatus(githubSyncStatus_);
  return true;
}

bool MainWindow::githubSyncPull() {
  if (!loadGithubSettings(this, &ghOwner_, &ghRepo_, &ghPat_, settingsDir_)) {
    githubSyncStatus_ = QStringLiteral("请先填写 GitHub 用户名、仓库名和 PAT。");
    showStatus(githubSyncStatus_);
    return false;
  }
  const std::string owner = ghOwner_.toStdString();
  const std::string repo = ghRepo_.toStdString();
  SyncHttpResult idx = githubApi(
      QStringLiteral("GET"),
      QString::fromUtf8(lyriccore::githubContentsPath(
          owner, repo, "library-index.json")));
  if (idx.status == 404) {
    githubSyncStatus_ = QStringLiteral("仓库里还没有歌库索引，先推送一次。");
    showStatus(githubSyncStatus_);
    return false;
  }
  if (idx.status != 200) {
    githubSyncStatus_ =
        QStringLiteral("读取远端索引失败（HTTP %1）。").arg(idx.status);
    showStatus(githubSyncStatus_);
    return false;
  }
  auto idxFile = lyriccore::parseGithubContentsFile(idx.body.toStdString());
  const auto entries = lyriccore::parseLibraryIndex(idxFile.content);
  lyriccore::Library remote;
  for (const auto& e : entries) {
    // 歌词哈希去重：本地已有同歌词不重复拉
    bool dup = false;
    if (!e.lyrHash.empty())
      for (const auto& s : library_.songs)
        if (lyriccore::lyricHash(s.lyrics) == e.lyrHash) dup = true;
    if (dup) continue;
    SyncHttpResult r = githubApi(
        QStringLiteral("GET"),
        QString::fromUtf8(lyriccore::githubContentsPath(
            owner, repo, "songs/" + e.id + ".json")));
    if (r.status != 200) continue;
    auto f = lyriccore::parseGithubContentsFile(r.body.toStdString());
    auto song = lyriccore::parseSongSyncFile(f.content);
    if (song) remote.songs.push_back(*song);
  }
  // 冲突保留双方、删除不同步（core mergeSharedLibrary 口径）
  auto result = lyriccore::mergeSharedLibrary(library_, remote);
  library_ = lyriccore::normalizeLibrary(library_);
  refreshLibraryUi();
  scheduleAutoSave();
  githubSyncStatus_ =
      QStringLiteral("同步拉取完成：新增 %1、冲突保留双方 %2、未变 %3。")
          .arg(result.added)
          .arg(result.conflicts)
          .arg(result.unchanged);
  showStatus(githubSyncStatus_);
  return true;
}

QDialog* MainWindow::createGithubSyncDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("githubSyncDialog"));
  dialog->setWindowTitle(QStringLiteral("GitHub 歌库同步（只歌库）"));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  loadGithubSettings(this, &ghOwner_, &ghRepo_, &ghPat_, settingsDir_);
  auto* note = new QLabel(
      QStringLiteral(
          "手动同步：先建私有仓库，再推送/拉取。只同步歌库（歌曲+分类），"
          "不碰设置；删除不同步，冲突保留双方。PAT 只存本机、不回显。"),
      dialog);
  note->setWordWrap(true);
  layout->addWidget(note);
  auto* ownerEdit = new QLineEdit(ghOwner_, dialog);
  ownerEdit->setObjectName(QStringLiteral("ghOwnerEdit"));
  ownerEdit->setPlaceholderText(QStringLiteral("GitHub 用户名"));
  auto* repoEdit = new QLineEdit(ghRepo_, dialog);
  repoEdit->setObjectName(QStringLiteral("ghRepoEdit"));
  repoEdit->setPlaceholderText(QStringLiteral("仓库名（私有）"));
  auto* patEdit = new QLineEdit(dialog);
  patEdit->setObjectName(QStringLiteral("ghPatEdit"));
  patEdit->setEchoMode(QLineEdit::Password);
  patEdit->setPlaceholderText(
      ghPat_.isEmpty() ? QStringLiteral("PAT（contents 读写）")
                       : QStringLiteral("PAT 已保存，留空不改"));
  layout->addWidget(ownerEdit);
  layout->addWidget(repoEdit);
  layout->addWidget(patEdit);
  auto* status = new QLabel(githubSyncStatus_, dialog);
  status->setObjectName(QStringLiteral("ghSyncStatus"));
  status->setWordWrap(true);
  layout->addWidget(status);
  auto* row = new QHBoxLayout();
  auto mk = [&](const char* name, const QString& label, auto fn) {
    auto* b = new QPushButton(label, dialog);
    b->setObjectName(QLatin1String(name));
    connect(b, &QPushButton::clicked, this, [this, fn, status, ownerEdit,
                                             repoEdit, patEdit] {
      saveGithubSyncSettings(ownerEdit->text(), repoEdit->text(),
                             patEdit->text());
      patEdit->clear();
      fn();
      status->setText(githubSyncStatus_);
    });
    row->addWidget(b);
  };
  mk("ghCreateRepoBtn", QStringLiteral("建仓"),
     [this] { githubCreateRepo(); });
  mk("ghPushBtn", QStringLiteral("推送"), [this] { githubSyncPush(); });
  mk("ghPullBtn", QStringLiteral("拉取"), [this] { githubSyncPull(); });
  auto* closeBtn = new QPushButton(QStringLiteral("关闭"), dialog);
  connect(closeBtn, &QPushButton::clicked, dialog, &QDialog::accept);
  row->addWidget(closeBtn);
  layout->addLayout(row);
  dialog->resize(520, 340);
  return dialog;
}

QDialog* MainWindow::createCentralLibraryDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("centralLibraryDialog"));
  dialog->setWindowTitle(QStringLiteral("中央共享歌库"));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  const QString central = searchNet_
                              ? searchNet_->config().centralBaseUrl
                              : SearchNetClient::centralBaseFromEnvOrSettings(
                                    settingsDir_);
  auto* note = new QLabel(
      central.trimmed().isEmpty()
          ? QStringLiteral(
                "中央共享歌库已在配置中关闭（off）。去掉关闭配置后可在此"
                "按歌名/歌手搜索共享歌词，候选也会进入全网搜索共识池。")
          : QStringLiteral(
                "按歌名/歌手搜索中央共享歌库（默认现有中央库，可配置改），"
                "双击填入。"),
      dialog);
  note->setObjectName(QStringLiteral("centralNote"));
  note->setWordWrap(true);
  layout->addWidget(note);
  auto* titleEdit = new QLineEdit(titleEdit_ ? titleEdit_->text() : QString(),
                                  dialog);
  titleEdit->setObjectName(QStringLiteral("centralTitleEdit"));
  titleEdit->setPlaceholderText(QStringLiteral("歌名"));
  auto* artistEdit =
      new QLineEdit(artistEdit_ ? artistEdit_->text() : QString(), dialog);
  artistEdit->setObjectName(QStringLiteral("centralArtistEdit"));
  artistEdit->setPlaceholderText(QStringLiteral("歌手"));
  layout->addWidget(titleEdit);
  layout->addWidget(artistEdit);
  auto* list = new QListWidget(dialog);
  list->setObjectName(QStringLiteral("centralResults"));
  layout->addWidget(list);
  auto candidates =
      std::make_shared<std::vector<lyriccore::SearchCandidate>>();
  auto* row = new QHBoxLayout();
  auto* searchBtn = new QPushButton(QStringLiteral("搜索"), dialog);
  searchBtn->setObjectName(QStringLiteral("centralSearchBtn"));
  searchBtn->setEnabled(!central.trimmed().isEmpty());
  connect(searchBtn, &QPushButton::clicked, this,
          [this, titleEdit, artistEdit, list, candidates] {
            if (!searchNet_) return;
            lyriccore::SearchQuery q;
            q.title = titleEdit->text().toUtf8().toStdString();
            q.artist = artistEdit->text().toUtf8().toStdString();
            *candidates = searchNet_->fetchExtraSources(q);
            // 只留中央库来源
            candidates->erase(
                std::remove_if(candidates->begin(), candidates->end(),
                               [](const lyriccore::SearchCandidate& c) {
                                 return c.source.find("中央") ==
                                        std::string::npos;
                               }),
                candidates->end());
            list->clear();
            for (const auto& c : *candidates)
              list->addItem(QString::fromUtf8(c.source) +
                            QStringLiteral(" · ") +
                            QString::fromUtf8(c.title));
          });
  connect(list, &QListWidget::itemDoubleClicked, this,
          [this, list, candidates, dialog](QListWidgetItem* item) {
            const int i = list->row(item);
            if (i < 0 || i >= (int)candidates->size()) return;
            input_->setPlainText(
                QString::fromUtf8((*candidates)[(size_t)i].text));
            dialog->accept();
          });
  row->addWidget(searchBtn);
  auto* closeBtn = new QPushButton(QStringLiteral("关闭"), dialog);
  connect(closeBtn, &QPushButton::clicked, dialog, &QDialog::accept);
  row->addWidget(closeBtn);
  layout->addLayout(row);
  dialog->resize(520, 420);
  return dialog;
}

// ---- 更新自动下载 ----
void MainWindow::setUpdateApiBases(const QString& directBase,
                                   const QString& backupBase) {
  updateDirectBase_ = directBase;
  updateBackupBase_ = backupBase;
}
void MainWindow::setPluwenConfig(const QString& base,
                                 const QString& shareId) {
  pluwenBase_ = base;
  pluwenShareId_ = shareId;
}
void MainWindow::setFeedbackWorkerBase(const QString& base) {
  feedbackWorkerBase_ = base;
}

// ---- Enzonic 备用镜像 + 用量提示（150 GB/月）-----------------------------
void MainWindow::setEnzonicMirrorConfig(const QString& mirrorUrl,
                                        const QString& usageUrl) {
  enzonicMirrorUrl_ = mirrorUrl.trimmed();
  enzonicUsageUrl_ = usageUrl.trimmed();
}
namespace {
QString enzonicConfigValue(const QString& member, const char* envName,
                           const QString& settingsDir,
                           const QString& settingsKey) {
  if (!member.trimmed().isEmpty()) return member.trimmed();
  const QString env = qEnvironmentVariable(envName).trimmed();
  if (!env.isEmpty()) return env;
  QSettings st(settingsDirOf(settingsDir) + QStringLiteral("/settings.ini"),
               QSettings::IniFormat);
  return st.value(settingsKey).toString().trimmed();
}
}  // namespace
QString MainWindow::enzonicMirrorConfig() const {
  const QString configured = enzonicConfigValue(
      enzonicMirrorUrl_, "LYRICTOOL_ENZONIC_MIRROR_URL", settingsDir_,
      QStringLiteral("tqQtEnzonicMirrorUrl"));
  if (!configured.isEmpty()) return configured;  // "off" = 关闭镜像腿
  // 默认备用镜像（2026-12-17 占位路由实测通：/download/<附件名> 带
  // 扩展名可达、/usage-summary 回 local-estimate 形状；1.0.0 三件包
  // 随发版重部署并 sha256 核对）。GitHub 仍为主线路，此腿只兜底。
  return QStringLiteral("https://jksearch-express.enzonic.dev");
}
QString MainWindow::enzonicUsageUrl() const {
  QString url = enzonicConfigValue(
      enzonicUsageUrl_, "LYRICTOOL_ENZONIC_USAGE_URL", settingsDir_,
      QStringLiteral("tqQtEnzonicUsageUrl"));
  if (!url.isEmpty()) return url == QStringLiteral("off") ? QString() : url;
  // 未单配用量端点但配了镜像：按镜像源推导 /usage-summary（服务端可选
  // 配置；404/失败自动回本地估算，不编造服务端数字）。
  const QString mirror = enzonicMirrorConfig();
  const QUrl u(mirror);
  if ((u.scheme() == QStringLiteral("http") ||
       u.scheme() == QStringLiteral("https")) &&
      !u.host().isEmpty())
    return u.scheme() + QStringLiteral("://") + u.authority() +
           QStringLiteral("/usage-summary");
  return QString();
}
qint64 MainWindow::enzonicLocalBytes() const {
  QSettings st(settingsDirOf(settingsDir_) + QStringLiteral("/settings.ini"),
               QSettings::IniFormat);
  const QString month =
      QDate::currentDate().toString(QStringLiteral("yyyy-MM"));
  if (st.value(QStringLiteral("tqQtEnzonicLocalMonth")).toString() != month)
    return 0;  // 自然月重置（本地估算口径）
  return qMax<qint64>(
      0, st.value(QStringLiteral("tqQtEnzonicLocalBytes")).toLongLong());
}
void MainWindow::recordEnzonicLocalBytes(qint64 bytes) {
  if (bytes <= 0) return;
  const qint64 total = enzonicLocalBytes() + bytes;
  QDir().mkpath(settingsDirOf(settingsDir_));
  QSettings st(settingsDirOf(settingsDir_) + QStringLiteral("/settings.ini"),
               QSettings::IniFormat);
  st.setValue(QStringLiteral("tqQtEnzonicLocalMonth"),
              QDate::currentDate().toString(QStringLiteral("yyyy-MM")));
  st.setValue(QStringLiteral("tqQtEnzonicLocalBytes"), total);
  st.sync();
}
lyriccore::EnzonicUsage MainWindow::enzonicUsage(bool refreshServer) {
  if (refreshServer) {
    const QString url = enzonicUsageUrl();
    if (!url.isEmpty()) {
      SyncHttpResult r = syncHttp(QStringLiteral("GET"), url, QByteArray());
      if (r.status >= 200 && r.status < 300) {
        auto parsed =
            lyriccore::parseEnzonicUsageJson(r.body.toStdString());
        if (parsed.ok) enzonicServerUsage_ = parsed;
      }
      // 失败保留上次服务端值（无则本地估算），不拿失败冒充 0 用量。
    }
  }
  lyriccore::EnzonicUsage u = lyriccore::mergeEnzonicUsage(
      enzonicServerUsage_, enzonicLocalBytes());
  lastEnzonicAlert_ = u.alertLevel;
  return u;
}
QString MainWindow::enzonicUsageSummaryText(bool refreshServer) {
  const lyriccore::EnzonicUsage u = enzonicUsage(refreshServer);
  auto gb = [](long long bytes) {
    return QString::number(bytes / 1e9, 'f', 2);
  };
  QString text = uiTr(QStringLiteral("qt.enzonicUsageBody"))
                     .arg(gb(u.usedBytes), gb(u.limitBytes),
                          QString::number(u.percent, 'f', 1));
  text += QLatin1Char('\n') +
          uiTr(u.source == "server"
                   ? QStringLiteral("qt.enzonicUsageServerNote")
                   : QStringLiteral("qt.enzonicUsageLocalNote"));
  if (u.source == "server" && u.localBytes > 0)
    text += QLatin1Char('\n') +
            uiTr(QStringLiteral("qt.enzonicUsageLocalPart"))
                .arg(gb(u.localBytes));
  if (!u.periodEnd.empty())
    text += QLatin1Char('\n') +
            uiTr(QStringLiteral("qt.enzonicUsagePeriod"))
                .arg(QString::fromUtf8(u.periodEnd));
  if (u.exhausted)
    text += QLatin1Char('\n') +
            uiTr(QStringLiteral("qt.enzonicUsageExhausted"));
  else if (u.alertLevel > 0)
    text += QLatin1Char('\n') +
            uiTr(QStringLiteral("qt.enzonicUsageAlert"))
                .arg(u.alertLevel);
  return text;
}
QDialog* MainWindow::createEnzonicUsageDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("enzonicUsageDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.enzonicUsageTitle")));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  auto* label = new QLabel(enzonicUsageSummaryText(true), dialog);
  label->setObjectName(QStringLiteral("enzonicUsageLabel"));
  label->setWordWrap(true);
  layout->addWidget(label);
  auto* row = new QHBoxLayout();
  auto* refreshBtn =
      new QPushButton(uiTr(QStringLiteral("qt.enzonicUsageRefresh")), dialog);
  refreshBtn->setObjectName(QStringLiteral("enzonicUsageRefreshBtn"));
  connect(refreshBtn, &QPushButton::clicked, this,
          [this, label] { label->setText(enzonicUsageSummaryText(true)); });
  row->addWidget(refreshBtn);
  auto* closeBtn =
      new QPushButton(uiTr(QStringLiteral("qt.closeBtn")), dialog);
  closeBtn->setObjectName(QStringLiteral("enzonicUsageCloseBtn"));
  connect(closeBtn, &QPushButton::clicked, dialog, &QDialog::accept);
  row->addWidget(closeBtn);
  layout->addLayout(row);
  dialog->resize(480, 260);
  return dialog;
}

bool MainWindow::downloadUpdateFile(const QString& url,
                                    const QString& sha256Url,
                                    const QString& destPath) {
  // 选线顺序：GitHub（主）-> Enzonic 备用镜像（配置才启用，用量
  // >=100% 自动切其它线路）-> 普鲁文（配置分享，未配置跳过）-> 备用
  // 模板。每腿只在网络错误/超时/5xx/校验不一致时换下一腿；401/403
  // 明确拒绝不换线。sha256 先取、逐腿校验：镜像坏包/错包换下一腿，
  // 不整单丢弃（校验文件本身取不到仍按旧口径整单不保存）。
  lastDownloadRoute_.clear();
  const QString assetName = QFileInfo(destPath).fileName();
  auto tryDownload = [this](const QString& u,
                            const std::map<QString, QString>& headers = {}) {
    return syncHttp(QStringLiteral("GET"), u, QByteArray(), QString(),
                    headers);
  };
  auto retryable = [](const SyncHttpResult& r) {
    return (r.networkError || r.timeout || r.status >= 500) &&
           r.status != 401 && r.status != 403;
  };
  // sha256 预取（逐腿校验用）
  bool shaFetchFailed = false, shaMismatchSeen = false;
  QString expectedSha;
  if (!sha256Url.trimmed().isEmpty()) {
    SyncHttpResult sr = tryDownload(sha256Url);
    if (sr.status < 200 || sr.status >= 300) {
      shaFetchFailed = true;
    } else {
      expectedSha = QString::fromUtf8(lyriccore::parseSha256File(
          sr.body.toStdString(), assetName.toStdString()));
      if (expectedSha.isEmpty()) shaFetchFailed = true;
    }
  }
  auto bodyVerified = [&](const QByteArray& body) {
    if (expectedSha.isEmpty()) return true;  // 无校验/取不到：末尾再判
    const QString actual = QString::fromLatin1(
        QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex());
    return actual.compare(expectedSha, Qt::CaseInsensitive) == 0;
  };
  auto normalize = [&](SyncHttpResult& leg) {
    // 2xx 但校验不一致 -> 转可换线失败，继续下一腿
    if (leg.status >= 200 && leg.status < 300 && !leg.body.isEmpty() &&
        !bodyVerified(leg.body)) {
      shaMismatchSeen = true;
      leg = SyncHttpResult{502, QByteArray(), false, false};
      lastDownloadRoute_.clear();
    }
  };
  SyncHttpResult r = tryDownload(url);
  if (r.status >= 200 && r.status < 300 && !r.body.isEmpty())
    lastDownloadRoute_ = QStringLiteral("github");
  normalize(r);
  QString usageNote;
  if (retryable(r)) {
    // Enzonic 备用镜像腿：配置才启用；先查用量（服务端汇总可选，
    // 无则本地估算），>=100% 跳过本腿切普鲁文/备用，80/90/95 提醒
    // 附在结果状态里。
    const std::string mirrorUrl = lyriccore::enzonicMirrorUrl(
        enzonicMirrorConfig().toStdString(), assetName.toStdString(),
        url.toStdString());
    if (!mirrorUrl.empty()) {
      const lyriccore::EnzonicUsage usage = enzonicUsage(true);
      if (usage.exhausted) {
        usageNote = uiTr(QStringLiteral("qt.enzonicUsageExhausted"));
      } else {
        if (usage.alertLevel > 0)
          usageNote = uiTr(QStringLiteral("qt.enzonicUsageAlert"))
                          .arg(usage.alertLevel);
        SyncHttpResult er =
            tryDownload(QString::fromUtf8(mirrorUrl));
        if (er.status >= 200 && er.status < 300 && !er.body.isEmpty()) {
          recordEnzonicLocalBytes(er.body.size());  // 实际流量已发生
          r = er;
          lastDownloadRoute_ = QStringLiteral("enzonic");
          normalize(r);
        } else if (retryable(er)) {
          r = er;
        }
        // 镜像 404 等非可重试失败（如该版未同步镜像）：保留 GitHub
        // 失败结果，继续普鲁文腿，不整单放弃。
      }
    }
  }
  if (retryable(r)) {
    // 普鲁文腿：分享 id 经配置（setter/env/QSettings），默认未配置跳过；
    // Qt 包不与 Electron 包混放同一分享，故不写死 Electron 分享 id。
    lyriccore::PluwenConfig pcfg;
    pcfg.base = pluwenBase_.trimmed().isEmpty()
                    ? pcfg.base
                    : pluwenBase_.trimmed().toStdString();
    pcfg.shareId = pluwenShareId_.trimmed().toStdString();
    if (pcfg.shareId.empty()) {
      pcfg.shareId = qEnvironmentVariable("LYRICTOOL_PLUWEN_SHARE_ID")
                         .trimmed().toStdString();
      const QString envBase =
          qEnvironmentVariable("LYRICTOOL_PLUWEN_BASE").trimmed();
      if (!envBase.isEmpty()) pcfg.base = envBase.toStdString();
    }
    if (pcfg.shareId.empty()) {
      QSettings st(settingsDirOf(settingsDir_) +
                       QStringLiteral("/settings.ini"),
                   QSettings::IniFormat);
      pcfg.shareId = st.value(QStringLiteral("tqQtPluwenShareId"))
                         .toString().trimmed().toStdString();
      const QString cfgBase =
          st.value(QStringLiteral("tqQtPluwenBase")).toString().trimmed();
      if (!cfgBase.isEmpty()) pcfg.base = cfgBase.toStdString();
    }
    if (!pcfg.shareId.empty()) {
      SyncHttpResult tr = syncHttp(
          QStringLiteral("POST"),
          QString::fromUtf8(lyriccore::pluwenTokenUrl(pcfg)),
          QByteArrayLiteral("{\"password\":\"\"}"));
      const std::string token =
          lyriccore::parsePluwenToken(tr.body.toStdString());
      if (!token.empty()) {
        const std::map<QString, QString> cookie{
            {QStringLiteral("Cookie"),
             QString::fromUtf8(
                 lyriccore::pluwenCookieHeader(pcfg, token))}};
        SyncHttpResult sr = syncHttp(
            QStringLiteral("GET"),
            QString::fromUtf8(lyriccore::pluwenShareUrl(pcfg)),
            QByteArray(), QString(), cookie);
        const std::string fileId = lyriccore::parsePluwenFileId(
            sr.body.toStdString(), assetName.toStdString());
        if (!fileId.empty()) {
          SyncHttpResult pr = tryDownload(
              QString::fromUtf8(lyriccore::pluwenFileUrl(pcfg, fileId)),
              cookie);
          if (pr.status >= 200 && pr.status < 300 && !pr.body.isEmpty()) {
            r = pr;
            lastDownloadRoute_ = QStringLiteral("pluwen");
            normalize(r);
          } else if (retryable(pr)) {
            r = pr;
          }
        }
      }
    }
  }
  if (retryable(r)) {
    // 备用线路注入点：env/QSettings tqQtUpdateBackupDownload 模板（%1=原地址）
    QString templ = qEnvironmentVariable("LYRICTOOL_UPDATE_BACKUP_DOWNLOAD")
                        .trimmed();
    if (templ.isEmpty()) {
      QSettings st(settingsDirOf(settingsDir_) +
                       QStringLiteral("/settings.ini"),
                   QSettings::IniFormat);
      templ = st.value(QStringLiteral("tqQtUpdateBackupDownload"))
                  .toString()
                  .trimmed();
    }
    if (!templ.isEmpty()) {
      SyncHttpResult br = tryDownload(templ.arg(
          QString::fromUtf8(QUrl::toPercentEncoding(url))));
      if (br.status >= 200 && br.status < 300 && !br.body.isEmpty()) {
        r = br;
        lastDownloadRoute_ = QStringLiteral("backup");
        normalize(r);
      } else {
        r = br;
      }
    }
  }
  if (r.networkError || r.timeout || r.status < 200 || r.status >= 300 ||
      r.body.isEmpty()) {
    showStatus(shaMismatchSeen
                   ? QStringLiteral("更新包校验不通过（sha256 不一致），"
                                    "各线路均未通过，已丢弃。")
                   : QStringLiteral("更新下载失败（HTTP %1）。")
                         .arg(r.status));
    return false;
  }
  if (shaFetchFailed) {
    showStatus(QStringLiteral("校验文件下载失败，未保存更新包。"));
    return false;
  }
  QDir().mkpath(QFileInfo(destPath).absolutePath());
  QFile f(destPath);
  if (!f.open(QIODevice::WriteOnly) || f.write(r.body) != r.body.size()) {
    showStatus(QStringLiteral("更新包无法写入：%1").arg(destPath));
    return false;
  }
  f.close();
  lastDownloadedUpdate_ = destPath;
  showStatus(QStringLiteral("更新已下载并校验通过（%1 线路）：%2")
                 .arg(lastDownloadRoute_, destPath) +
             (usageNote.isEmpty() ? QString()
                                  : QStringLiteral(" ") + usageNote));
  return true;
}

bool MainWindow::downloadUpdateTo(const QString& dirPath) {
  if (!lastUpdate_.updateAvailable || lastUpdate_.downloadUrl.empty()) {
    showStatus(QStringLiteral("先检查更新，有新版时再下载。"));
    return false;
  }
  const QString name = lastUpdate_.downloadName.empty()
                           ? QFileInfo(QUrl(QString::fromUtf8(
                                                 lastUpdate_.downloadUrl))
                                           .path())
                                 .fileName()
                           : QString::fromUtf8(lastUpdate_.downloadName);
  return downloadUpdateFile(QString::fromUtf8(lastUpdate_.downloadUrl),
                            QString::fromUtf8(lastUpdate_.sha256Url),
                            QDir(dirPath).filePath(name));
}

// ---- 反馈回执/列表 ----
void MainWindow::recordFeedbackReceipt(const QString& title) {
  const QString dir = settingsDirOf(settingsDir_);
  QDir().mkpath(dir);
  QSettings st(dir + QStringLiteral("/settings.ini"), QSettings::IniFormat);
  QStringList receipts =
      st.value(QStringLiteral("tqQtFeedbackReceipts")).toStringList();
  receipts.prepend(QDateTime::currentDateTime().toString(
                       QStringLiteral("yyyy-MM-dd HH:mm")) +
                   QStringLiteral(" · ") + title.trimmed() +
                   QStringLiteral(" · 待提交（浏览器确认后生效）"));
  while (receipts.size() > 20) receipts.removeLast();
  st.setValue(QStringLiteral("tqQtFeedbackReceipts"), receipts);
  st.sync();
}
QStringList MainWindow::feedbackReceipts() const {
  QSettings st(settingsDirOf(settingsDir_) + QStringLiteral("/settings.ini"),
               QSettings::IniFormat);
  return st.value(QStringLiteral("tqQtFeedbackReceipts")).toStringList();
}
bool MainWindow::refreshFeedbackIssues() {
  const QString base = stripSlash(
      updateDirectBase_.trimmed().isEmpty()
          ? QStringLiteral("https://api.github.com")
          : updateDirectBase_.trimmed());
  const QString path = QStringLiteral("/repos/") +
                       QString::fromUtf8(lyriccore::defaultUpdateRepo()) +
                       QStringLiteral("/issues?state=all&per_page=30");
  SyncHttpResult r = syncHttp(QStringLiteral("GET"), base + path, QByteArray());
  const bool retryable = r.networkError || r.timeout || r.status >= 500;
  const QString backup = stripSlash(updateBackupBase_.trimmed().isEmpty()
                                        ? updateBackupApiBase()
                                        : updateBackupBase_.trimmed());
  if (retryable && !backup.isEmpty() && r.status != 401 && r.status != 403)
    r = syncHttp(QStringLiteral("GET"), backup + path, QByteArray());
  if (r.status < 200 || r.status >= 300) {
    showStatus(QStringLiteral("反馈列表读取失败（HTTP %1）。").arg(r.status));
    return false;
  }
  feedbackIssues_ = lyriccore::parseFeedbackIssues(r.body.toStdString());
  feedbackIssues_.erase(
      std::remove_if(feedbackIssues_.begin(), feedbackIssues_.end(),
                     [](const lyriccore::FeedbackIssue& f) {
                       return f.isPullRequest;
                     }),
      feedbackIssues_.end());
  return true;
}
QDialog* MainWindow::createFeedbackListDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("feedbackListDialog"));
  dialog->setWindowTitle(QStringLiteral("我的反馈 / 回执"));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  auto* list = new QListWidget(dialog);
  list->setObjectName(QStringLiteral("feedbackList"));
  auto fill = [this, list] {
    list->clear();
    for (const QString& r : feedbackReceipts())
      list->addItem(QStringLiteral("本地回执 · ") + r);
    for (const auto& f : feedbackIssues_)
      list->addItem(QStringLiteral("#%1 [%2] %3")
                        .arg(f.number)
                        .arg(QString::fromUtf8(f.state),
                             QString::fromUtf8(f.title)));
    if (list->count() == 0)
      list->addItem(QStringLiteral("暂无反馈记录。点「刷新」查询 Issues 状态。"));
  };
  fill();
  layout->addWidget(list);
  auto* row = new QHBoxLayout();
  auto* refreshBtn = new QPushButton(QStringLiteral("刷新状态"), dialog);
  refreshBtn->setObjectName(QStringLiteral("feedbackRefreshBtn"));
  connect(refreshBtn, &QPushButton::clicked, this, [this, fill] {
    refreshFeedbackIssues();
    fill();
  });
  connect(list, &QListWidget::itemDoubleClicked, this,
          [this, list](QListWidgetItem* item) {
            const int i = list->row(item) - feedbackReceipts().size();
            if (i >= 0 && i < (int)feedbackIssues_.size())
              QDesktopServices::openUrl(QUrl(QString::fromUtf8(
                  feedbackIssues_[(size_t)i].htmlUrl)));
          });
  row->addWidget(refreshBtn);
  auto* closeBtn = new QPushButton(QStringLiteral("关闭"), dialog);
  connect(closeBtn, &QPushButton::clicked, dialog, &QDialog::accept);
  row->addWidget(closeBtn);
  layout->addLayout(row);
  dialog->resize(560, 420);
  return dialog;
}

// ---- OCR 多引擎设置（默认快速 tesseract；Paddle/云端可选）----
// 云端契约：POST <端点>，Authorization: Bearer <密钥>，JSON
// {model, languages, image_base64, mime_type}；响应 JSON 取 text，
// 或 OpenAI 形 choices[0].message.content。直连优先；网络错误/超时/
// 5xx 且配了备用端点（tqQtCloudOcrBackupEndpoint）才走备用，
// 401/403 明确拒绝不回退。图片只在用户手动选云端时才上传。
namespace {
QString ocrSettingsFile(const QString& settingsDir) {
  return settingsDirOf(settingsDir) + QStringLiteral("/settings.ini");
}
QString ocrSetting(const QString& settingsDir, const char* key) {
  QSettings st(ocrSettingsFile(settingsDir), QSettings::IniFormat);
  return st.value(QLatin1String(key)).toString().trimmed();
}
}  // namespace
QString MainWindow::ocrEngineKind() const {
  return QString::fromUtf8(lyriccore::ocrEngineKindName(
      lyriccore::parseOcrEngineKind(
          ocrSetting(settingsDir_, "tqQtOcrEngine").toStdString())));
}
bool MainWindow::hasOcrCloudKey() const {
  return !ocrSetting(settingsDir_, "tqQtCloudOcrApiKey").isEmpty();
}
bool MainWindow::saveOcrEngineSettings(const QString& kind,
                                       const QString& languages,
                                       const QString& paddleExe,
                                       const QString& paddleModelDir,
                                       const QString& cloudEndpoint,
                                       const QString& cloudModel,
                                       const QString& cloudApiKey) {
  const QString dir = settingsDirOf(settingsDir_);
  QDir().mkpath(dir);
  QSettings st(ocrSettingsFile(settingsDir_), QSettings::IniFormat);
  st.setValue(QStringLiteral("tqQtOcrEngine"),
              QString::fromUtf8(lyriccore::ocrEngineKindName(
                  lyriccore::parseOcrEngineKind(kind.toStdString()))));
  st.setValue(QStringLiteral("tqQtOcrLanguages"),
              languages.trimmed().isEmpty()
                  ? QStringLiteral("chi_sim+eng")
                  : languages.trimmed());
  st.setValue(QStringLiteral("tqQtPaddleExe"), paddleExe.trimmed());
  st.setValue(QStringLiteral("tqQtPaddleModelDir"),
              paddleModelDir.trimmed());
  st.setValue(QStringLiteral("tqQtCloudOcrEndpoint"),
              cloudEndpoint.trimmed());
  st.setValue(QStringLiteral("tqQtCloudOcrModel"), cloudModel.trimmed());
  if (!cloudApiKey.trimmed().isEmpty())
    st.setValue(QStringLiteral("tqQtCloudOcrApiKey"),
                cloudApiKey.trimmed());
  st.sync();
  QFile::setPermissions(ocrSettingsFile(settingsDir_),
                        QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  showStatus(QStringLiteral("OCR 引擎设置已保存。"));
  return st.status() == QSettings::NoError;
}
bool MainWindow::clearOcrCloudKey() {
  QSettings st(ocrSettingsFile(settingsDir_), QSettings::IniFormat);
  st.remove(QStringLiteral("tqQtCloudOcrApiKey"));
  st.sync();
  return st.status() == QSettings::NoError;
}
lyriccore::OcrResult MainWindow::cloudOcrTransport(
    const std::string& imagePath,
    const lyriccore::CloudOcrConfig& config) {
  lyriccore::OcrResult r;
  QFile f(QString::fromUtf8(imagePath));
  if (!f.open(QIODevice::ReadOnly)) {
    r.error = "无法读取图片文件：" + imagePath;
    return r;
  }
  const QByteArray bytes = f.readAll();
  const QString suffix = QFileInfo(f).suffix().toLower();
  const QString mime = suffix == QStringLiteral("jpg") ||
                               suffix == QStringLiteral("jpeg")
                           ? QStringLiteral("image/jpeg")
                       : suffix == QStringLiteral("webp")
                           ? QStringLiteral("image/webp")
                           : QStringLiteral("image/png");
  lyriccore::JsonValue payload = lyriccore::JsonValue::makeObject();
  payload.set("model", lyriccore::JsonValue(config.model));
  payload.set("languages", lyriccore::JsonValue(config.languages));
  payload.set("mime_type", lyriccore::JsonValue(mime.toStdString()));
  payload.set("image_base64",
              lyriccore::JsonValue(
                  bytes.toBase64().toStdString()));
  const QByteArray body = QByteArray::fromStdString(
      lyriccore::stringifyJson(payload, -1));
  const QString key = QString::fromUtf8(config.apiKey);
  SyncHttpResult http = syncHttp(
      QStringLiteral("POST"), QString::fromUtf8(config.endpoint), body, key);
  const bool retryable =
      http.networkError || http.timeout || http.status >= 500;
  const QString backup =
      ocrSetting(settingsDir_, "tqQtCloudOcrBackupEndpoint");
  if (retryable && !backup.isEmpty() && http.status != 401 &&
      http.status != 403)
    http = syncHttp(QStringLiteral("POST"), backup, body, key);
  if (http.status == 401 || http.status == 403) {
    r.error = "云端识别密钥无效或无权限（HTTP " +
              std::to_string(http.status) +
              "），已改用本地快速识别。";
    return r;
  }
  if (http.networkError || http.timeout || http.status < 200 ||
      http.status >= 300) {
    r.error = "云端识别请求失败（HTTP " + std::to_string(http.status) +
              "），已改用本地快速识别。";
    return r;
  }
  auto parsed = lyriccore::parseJson(http.body.toStdString());
  std::string text;
  if (parsed) {
    if (const auto* t = parsed->find("text"); t && t->isString())
      text = t->stringValue;
    if (text.empty()) {
      if (const auto* choices = parsed->find("choices");
          choices && choices->isArray() && !choices->arrayValue.empty()) {
        const auto& first = choices->arrayValue.front();
        if (const auto* msg = first.find("message"); msg) {
          if (const auto* c = msg->find("content"); c && c->isString())
            text = c->stringValue;
        }
        if (text.empty()) {
          if (const auto* t = first.find("text"); t && t->isString())
            text = t->stringValue;
        }
      }
    }
  }
  if (QString::fromUtf8(text).trimmed().isEmpty()) {
    r.error = "云端识别没有返回歌词，已改用本地快速识别。";
    return r;
  }
  r.ok = true;
  r.text = text;
  r.engineUsed = "cloud";
  return r;
}
lyriccore::OcrEngineConfig MainWindow::loadOcrEngineConfig() {
  lyriccore::OcrEngineConfig cfg;
  cfg.kind = lyriccore::parseOcrEngineKind(
      ocrSetting(settingsDir_, "tqQtOcrEngine").toStdString());
  const QString langs = ocrSetting(settingsDir_, "tqQtOcrLanguages");
  if (!langs.isEmpty()) cfg.languages = langs.toStdString();
  cfg.paddleExe =
      ocrSetting(settingsDir_, "tqQtPaddleExe").toStdString();
  cfg.paddleModelDir =
      ocrSetting(settingsDir_, "tqQtPaddleModelDir").toStdString();
  cfg.cloud.endpoint =
      ocrSetting(settingsDir_, "tqQtCloudOcrEndpoint").toStdString();
  cfg.cloud.model =
      ocrSetting(settingsDir_, "tqQtCloudOcrModel").toStdString();
  cfg.cloud.apiKey =
      ocrSetting(settingsDir_, "tqQtCloudOcrApiKey").toStdString();
  cfg.cloud.languages = cfg.languages;
  cfg.cloudTransport = [this](const std::string& imagePath,
                              const lyriccore::CloudOcrConfig& c) {
    return cloudOcrTransport(imagePath, c);
  };
  return cfg;
}
QString MainWindow::pdfRendererStatusText() const {
  const auto r = lyriccore::resolvePdfRenderer(
      QCoreApplication::applicationDirPath().toUtf8().toStdString());
  if (!r.usable) return QString::fromUtf8(r.notice);
  return (r.source == lyriccore::OcrEngineSource::Bundled
              ? QStringLiteral("扫描 PDF 渲染工具已随包：")
              : QStringLiteral("扫描 PDF 渲染工具（系统 PATH）：")) +
         QString::fromUtf8(r.exePath);
}
QDialog* MainWindow::createOcrEngineDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("ocrEngineDialog"));
  dialog->setWindowTitle(QStringLiteral("OCR 引擎设置"));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  auto* note = new QLabel(
      QStringLiteral(
          "默认快速识别（tesseract，随包简体中文+英文，本地运行）。"
          "增强识别（PaddleOCR）本地运行，须随包或自备 paddle_ocr "
          "程序与模型；云端识别只在手动选时上传图片。"
          "所选引擎找不到或未配置时自动改用快速识别并提示。"),
      dialog);
  note->setWordWrap(true);
  layout->addWidget(note);
  auto* form = new QFormLayout();
  auto* kindCombo = new QComboBox(dialog);
  kindCombo->setObjectName(QStringLiteral("ocrEngineCombo"));
  kindCombo->addItem(QStringLiteral("快速识别 · tesseract（默认）"),
                     QStringLiteral("tesseract"));
  kindCombo->addItem(QStringLiteral("增强识别 · PaddleOCR（本地）"),
                     QStringLiteral("paddle"));
  kindCombo->addItem(QStringLiteral("云端识别（上传图片）"),
                     QStringLiteral("cloud"));
  kindCombo->setCurrentIndex(
      std::max(0, kindCombo->findData(ocrEngineKind())));
  form->addRow(QStringLiteral("识别引擎"), kindCombo);
  auto* langsEdit = new QLineEdit(dialog);
  langsEdit->setObjectName(QStringLiteral("ocrLanguagesEdit"));
  const QString langs = ocrSetting(settingsDir_, "tqQtOcrLanguages");
  langsEdit->setText(langs.isEmpty() ? QStringLiteral("chi_sim+eng")
                                     : langs);
  langsEdit->setPlaceholderText(
      QStringLiteral("如 chi_sim+eng；其它语言先在「OCR 语言包」下载"));
  form->addRow(QStringLiteral("识别语言"), langsEdit);
  auto* paddleExeEdit = new QLineEdit(dialog);
  paddleExeEdit->setObjectName(QStringLiteral("ocrPaddleExeEdit"));
  paddleExeEdit->setText(ocrSetting(settingsDir_, "tqQtPaddleExe"));
  paddleExeEdit->setPlaceholderText(
      QStringLiteral("留空用随包 ocr/paddle 或 PATH 的 paddle_ocr"));
  form->addRow(QStringLiteral("Paddle 程序"), paddleExeEdit);
  auto* paddleModelEdit = new QLineEdit(dialog);
  paddleModelEdit->setObjectName(QStringLiteral("ocrPaddleModelEdit"));
  paddleModelEdit->setText(
      ocrSetting(settingsDir_, "tqQtPaddleModelDir"));
  paddleModelEdit->setPlaceholderText(
      QStringLiteral("留空用随包 ocr/paddle/models"));
  form->addRow(QStringLiteral("Paddle 模型目录"), paddleModelEdit);
  auto* cloudEndpointEdit = new QLineEdit(dialog);
  cloudEndpointEdit->setObjectName(QStringLiteral("ocrCloudEndpointEdit"));
  cloudEndpointEdit->setText(
      ocrSetting(settingsDir_, "tqQtCloudOcrEndpoint"));
  cloudEndpointEdit->setPlaceholderText(
      QStringLiteral("https://…（POST，Bearer 密钥，JSON 契约见说明）"));
  form->addRow(QStringLiteral("云端端点"), cloudEndpointEdit);
  auto* cloudModelEdit = new QLineEdit(dialog);
  cloudModelEdit->setObjectName(QStringLiteral("ocrCloudModelEdit"));
  cloudModelEdit->setText(ocrSetting(settingsDir_, "tqQtCloudOcrModel"));
  form->addRow(QStringLiteral("云端模型"), cloudModelEdit);
  auto* cloudKeyEdit = new QLineEdit(dialog);
  cloudKeyEdit->setObjectName(QStringLiteral("ocrCloudKeyEdit"));
  cloudKeyEdit->setEchoMode(QLineEdit::Password);
  cloudKeyEdit->setPlaceholderText(
      hasOcrCloudKey() ? QStringLiteral("密钥已保存，留空不改")
                       : QStringLiteral("云端密钥（只存本机，不回显）"));
  form->addRow(QStringLiteral("云端密钥"), cloudKeyEdit);
  layout->addLayout(form);
  auto* status = new QLabel(pdfRendererStatusText(), dialog);
  status->setObjectName(QStringLiteral("ocrPdfRendererStatus"));
  status->setWordWrap(true);
  layout->addWidget(status);
  auto* row = new QHBoxLayout();
  auto* saveBtn = new QPushButton(QStringLiteral("保存"), dialog);
  saveBtn->setObjectName(QStringLiteral("ocrEngineSaveBtn"));
  connect(saveBtn, &QPushButton::clicked, this,
          [this, dialog, kindCombo, langsEdit, paddleExeEdit,
           paddleModelEdit, cloudEndpointEdit, cloudModelEdit,
           cloudKeyEdit] {
            saveOcrEngineSettings(
                kindCombo->currentData().toString(), langsEdit->text(),
                paddleExeEdit->text(), paddleModelEdit->text(),
                cloudEndpointEdit->text(), cloudModelEdit->text(),
                cloudKeyEdit->text());
            cloudKeyEdit->clear();
            dialog->accept();
          });
  row->addWidget(saveBtn);
  auto* clearKeyBtn =
      new QPushButton(QStringLiteral("清除云端密钥"), dialog);
  clearKeyBtn->setObjectName(QStringLiteral("ocrCloudClearKeyBtn"));
  connect(clearKeyBtn, &QPushButton::clicked, this, [this, cloudKeyEdit] {
    clearOcrCloudKey();
    cloudKeyEdit->clear();
    showStatus(QStringLiteral("云端密钥已清除。"));
  });
  row->addWidget(clearKeyBtn);
  auto* closeBtn = new QPushButton(QStringLiteral("关闭"), dialog);
  connect(closeBtn, &QPushButton::clicked, dialog, &QDialog::reject);
  row->addWidget(closeBtn);
  layout->addLayout(row);
  dialog->resize(560, 460);
  return dialog;
}

// ---- OCR 语言包 ----
QString MainWindow::ocrTessdataDir() const {
  const QString appDir = QCoreApplication::applicationDirPath();
  const QStringList candidates = {
      appDir + QStringLiteral("/ocr/tessdata"),
      appDir + QStringLiteral("/../Resources/ocr/tessdata"),
      settingsDirOf(settingsDir_) + QStringLiteral("/ocr-tessdata")};
  for (const QString& c : candidates)
    if (QDir(c).exists()) return QDir::cleanPath(c);
  return candidates.last();  // 可写兜底（下载包落这里）
}
bool MainWindow::ocrPackInstalled(const QString& code) const {
  const QString path =
      ocrTessdataDir() + QLatin1Char('/') + code +
      QStringLiteral(".traineddata");
  return QFileInfo(path).size() > 0;
}
bool MainWindow::downloadOcrPack(const QString& code) {
  QString url;
  if (!ocrPackBaseUrl_.trimmed().isEmpty())
    url = stripSlash(ocrPackBaseUrl_.trimmed()) + QLatin1Char('/') + code +
          QStringLiteral(".traineddata");
  else
    url = QString::fromUtf8(lyriccore::ocrPackDownloadUrl(
        code.toStdString()));
  if (url.isEmpty()) {
    showStatus(QStringLiteral("未知 OCR 语言包：%1").arg(code));
    return false;
  }
  SyncHttpResult r = syncHttp(QStringLiteral("GET"), url, QByteArray());
  if (r.networkError || r.timeout || r.status < 200 || r.status >= 300 ||
      r.body.size() < 1024) {
    showStatus(QStringLiteral("OCR 语言包下载失败（HTTP %1）。").arg(r.status));
    return false;
  }
  const QString dir = ocrTessdataDir();
  QDir().mkpath(dir);
  QFile f(dir + QLatin1Char('/') + code + QStringLiteral(".traineddata"));
  if (!f.open(QIODevice::WriteOnly) || f.write(r.body) != r.body.size()) {
    showStatus(QStringLiteral("OCR 语言包无法写入。"));
    return false;
  }
  f.close();
  showStatus(QStringLiteral("OCR 语言包已安装：%1").arg(code));
  return true;
}
QDialog* MainWindow::createOcrPacksDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("ocrPacksDialog"));
  dialog->setWindowTitle(QStringLiteral("OCR 语言包"));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  auto* note = new QLabel(
      QStringLiteral(
          "随包：简体中文+英文。其余 27 包为可选下载包（共 29 包，钉版 tessdata_fast），"
          "下载后自动可用。Mac 版 gif 图片会先转码再识别。"),
      dialog);
  note->setWordWrap(true);
  layout->addWidget(note);
  auto* list = new QListWidget(dialog);
  list->setObjectName(QStringLiteral("ocrPackList"));
  auto fill = [this, list] {
    list->clear();
    for (const auto& pack : lyriccore::ocrLanguagePacks()) {
      const bool installed = ocrPackInstalled(QString::fromUtf8(pack.code));
      auto* item = new QListWidgetItem(
          QStringLiteral("%1（%2）· %3")
              .arg(QString::fromUtf8(pack.nameZh),
                   QString::fromUtf8(pack.code),
                   pack.bundled ? QStringLiteral("随包")
                                : installed ? QStringLiteral("已安装")
                                            : QStringLiteral("未安装，可下载")),
          list);
      item->setData(Qt::UserRole, QString::fromUtf8(pack.code));
    }
  };
  fill();
  layout->addWidget(list);
  auto* row = new QHBoxLayout();
  auto* dlBtn = new QPushButton(QStringLiteral("下载所选语言包"), dialog);
  dlBtn->setObjectName(QStringLiteral("ocrPackDownloadBtn"));
  connect(dlBtn, &QPushButton::clicked, this, [this, list, fill] {
    if (auto* item = list->currentItem())
      downloadOcrPack(item->data(Qt::UserRole).toString());
    fill();
  });
  row->addWidget(dlBtn);
  auto* closeBtn = new QPushButton(QStringLiteral("关闭"), dialog);
  connect(closeBtn, &QPushButton::clicked, dialog, &QDialog::accept);
  row->addWidget(closeBtn);
  layout->addLayout(row);
  dialog->resize(520, 440);
  return dialog;
}
