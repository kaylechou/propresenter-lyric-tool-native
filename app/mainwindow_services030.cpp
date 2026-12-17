// 0.3.0 服务批：GitHub 歌库同步 / 中央共享歌库 / 更新自动下载 /
// 反馈回执列表 / OCR 语言包。网络口径：直连优先、网络错误/超时/5xx
// 才走备用线路（注入点默认空，生产路由未定案不写死）、401/403 明确
// 拒绝不回退。密钥/PAT 只存本地 QSettings 独立键、不回显、不进日志。
#include "mainwindow_internal.hpp"
#include <QComboBox>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonArray>
#include <QCheckBox>
#include <QCoreApplication>
#include <algorithm>
#include <memory>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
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
#include <QProgressBar>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include "lyriccore/import.hpp"
#include "lyriccore/library_ops.hpp"
#include "search_client.hpp"
#include "secret_store.hpp"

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
  // 下载进度/速度实时反馈（1.1.1）：长操作进行中才更新，避免打扰小请求。
  QElapsedTimer dlTimer;
  dlTimer.start();
  connect(reply, &QNetworkReply::downloadProgress, this,
          [this, &dlTimer](qint64 received, qint64 total) {
            if (!opActive_ || received <= 0) return;
            const double secs = qMax(0.001, dlTimer.elapsed() / 1000.0);
            const double mbps = received / secs / 1e6;
            opSpeedText_ =
                uiTr(QStringLiteral("qt.progressSpeed"))
                    .arg(QString::number(received / 1e6, 'f', 1),
                         total > 0 ? QString::number(total / 1e6, 'f', 1)
                                   : QStringLiteral("?"),
                         QString::number(mbps, 'f', 2));
            if (total > 0 && opProgress_) {
              opProgress_->setRange(0, 100);
              opProgress_->setValue(
                  (int)qMin<qint64>(100, received * 100 / total));
            }
            refreshOpProgressLabel();
          });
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
  for (const auto& pair : reply->rawHeaderPairs())
    out.headers.insert(QString::fromLatin1(pair.first).toLower(),
                       QString::fromLatin1(pair.second));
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
  beginOpProgress(uiTr(QStringLiteral("qt.progressSyncing"))
                      .arg(QStringLiteral("GitHub")));
  OpProgressGuard guard{this, false, QString()};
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
    guard.ok = true;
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
  beginOpProgress(uiTr(QStringLiteral("qt.progressSyncing"))
                      .arg(QStringLiteral("GitHub")));
  OpProgressGuard guard{this, false, QString()};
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
  guard.ok = true;
  return true;
}

bool MainWindow::githubSyncPull() {
  beginOpProgress(uiTr(QStringLiteral("qt.progressSyncing"))
                      .arg(QStringLiteral("GitHub")));
  OpProgressGuard guard{this, false, QString()};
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
  guard.ok = true;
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
  // 中央共享歌库（1.1.1 补全）：搜索（元数据）/载入/上传当前歌/
  // 同意/同步状态（已同步/待上传/冲突）/失败原因；Worker 不支持
  // 原地更新、删除、版本、上传者身份，如实标注不假装。
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("centralLibraryDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.centralTitle")));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  const QString central = stripSlash(
      searchNet_ ? searchNet_->config().centralBaseUrl
                 : SearchNetClient::centralBaseFromEnvOrSettings(
                       settingsDir_));
  const bool enabled = !central.trimmed().isEmpty();
  auto* note = new QLabel(
      uiTr(enabled ? QStringLiteral("qt.centralNote")
                   : QStringLiteral("qt.centralOff")),
      dialog);
  note->setObjectName(QStringLiteral("centralNote"));
  note->setWordWrap(true);
  layout->addWidget(note);
  auto* titleEdit = new QLineEdit(titleEdit_ ? titleEdit_->text() : QString(),
                                  dialog);
  titleEdit->setObjectName(QStringLiteral("centralTitleEdit"));
  titleEdit->setPlaceholderText(uiTr(QStringLiteral("qt.songTitle")));
  auto* artistEdit =
      new QLineEdit(artistEdit_ ? artistEdit_->text() : QString(), dialog);
  artistEdit->setObjectName(QStringLiteral("centralArtistEdit"));
  artistEdit->setPlaceholderText(uiTr(QStringLiteral("qt.songArtist")));
  auto* categoryEdit = new QLineEdit(dialog);
  categoryEdit->setObjectName(QStringLiteral("centralCategoryEdit"));
  categoryEdit->setPlaceholderText(uiTr(QStringLiteral("qt.centralCategory")));
  layout->addWidget(titleEdit);
  layout->addWidget(artistEdit);
  layout->addWidget(categoryEdit);
  auto* list = new QListWidget(dialog);
  list->setObjectName(QStringLiteral("centralResults"));
  layout->addWidget(list, 1);
  struct CentralEntry {
    QString id, title, artist, album, language, categories, updatedAt;
  };
  auto entries = std::make_shared<std::vector<CentralEntry>>();
  auto* syncStatus = new QLabel(
      uiTr(QStringLiteral("qt.centralSyncPending")), dialog);
  syncStatus->setObjectName(QStringLiteral("centralSyncStatus"));
  syncStatus->setWordWrap(true);
  layout->addWidget(syncStatus);
  QSettings consentSettings(
      settingsDirOf(settingsDir_) + QStringLiteral("/settings.ini"),
      QSettings::IniFormat);
  auto* consent = new QCheckBox(uiTr(QStringLiteral("qt.centralConsent")),
                                dialog);
  consent->setObjectName(QStringLiteral("centralConsentCheck"));
  consent->setChecked(
      consentSettings.value(QStringLiteral("tqQtCentralConsent")).toBool());
  layout->addWidget(consent);
  auto* unsupported = new QLabel(
      uiTr(QStringLiteral("qt.centralUnsupported")), dialog);
  unsupported->setObjectName(QStringLiteral("centralUnsupportedNote"));
  unsupported->setWordWrap(true);
  layout->addWidget(unsupported);

  auto currentLyrics = [this] {
    return input_ ? input_->toPlainText() : QString();
  };
  auto lyricsHash = [](const QString& title, const QString& artist,
                       const QString& lyrics) {
    return QString::fromLatin1(
        QCryptographicHash::hash(
            (title.trimmed() + QLatin1Char('|') + artist.trimmed() +
             QLatin1Char('|') + lyrics.trimmed())
                .toUtf8(),
            QCryptographicHash::Sha256)
            .toHex());
  };
  auto setSync = [syncStatus](const QString& text, const char* color) {
    syncStatus->setText(text);
    syncStatus->setStyleSheet(
        QStringLiteral("color:%1;font-weight:600").arg(QLatin1String(color)));
  };
  // 已同步初判：本地记录的上次上传哈希与当前内容一致。
  {
    QSettings st(settingsDirOf(settingsDir_) +
                     QStringLiteral("/settings.ini"),
                 QSettings::IniFormat);
    const QString last =
        st.value(QStringLiteral("tqQtCentralLastHash")).toString();
    if (!last.isEmpty() &&
        last == lyricsHash(titleEdit->text(), artistEdit->text(),
                           currentLyrics()))
      setSync(uiTr(QStringLiteral("qt.centralSyncOk")), "#1a7f37");
  }
  auto failText = [this](const SyncHttpResult& r) {
    if (r.timeout || r.networkError)
      return uiTr(QStringLiteral("qt.centralNetFail"));
    if (r.status == 401 || r.status == 403)
      return uiTr(QStringLiteral("qt.centralPermFail")).arg(r.status);
    QString detail;
    const QJsonDocument doc = QJsonDocument::fromJson(r.body);
    if (doc.isObject())
      detail = doc.object().value(QStringLiteral("error")).toString();
    return uiTr(QStringLiteral("qt.centralHttpFail"))
        .arg(r.status)
        .arg(detail);
  };
  auto doSearch = [this, central, titleEdit, artistEdit, categoryEdit, list,
                   entries, setSync, failText]() -> bool {
    beginOpProgress(uiTr(QStringLiteral("qt.centralSearching")));
    const QString q = (titleEdit->text().trimmed() + QLatin1Char(' ') +
                       artistEdit->text().trimmed())
                          .trimmed();
    QString url = central + QStringLiteral("/search?q=") +
                  QString::fromLatin1(QUrl::toPercentEncoding(q));
    if (!categoryEdit->text().trimmed().isEmpty())
      url += QStringLiteral("&cat=") +
             QString::fromLatin1(QUrl::toPercentEncoding(
                 categoryEdit->text().trimmed()));
    SyncHttpResult r = syncHttp(QStringLiteral("GET"), url, QByteArray());
    entries->clear();
    list->clear();
    if (r.status < 200 || r.status >= 300 || r.timeout || r.networkError) {
      const QString msg = failText(r);
      setSync(uiTr(QStringLiteral("qt.centralSyncFailed")).arg(msg),
              "#c0392b");
      endOpProgress(false, msg);
      logger_.log(lyriccore::LogLevel::Error, "central", "search failed status=" +
                                          std::to_string(r.status));
      return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(r.body);
    QJsonArray arr;
    if (doc.isArray()) arr = doc.array();
    if (doc.isObject()) {
      for (const char* k : {"songs", "results", "items", "list"})
        if (doc.object().value(QLatin1String(k)).isArray()) {
          arr = doc.object().value(QLatin1String(k)).toArray();
          break;
        }
    }
    for (const QJsonValue& v : arr) {
      if (!v.isObject()) continue;
      const QJsonObject o = v.toObject();
      CentralEntry e;
      e.id = o.value(QStringLiteral("id")).toVariant().toString();
      if (e.id.isEmpty())
        e.id = o.value(QStringLiteral("songId")).toVariant().toString();
      e.title = o.value(QStringLiteral("title")).toString();
      if (e.title.isEmpty())
        e.title = o.value(QStringLiteral("name")).toString();
      e.artist = o.value(QStringLiteral("artist")).toString();
      if (e.artist.isEmpty())
        e.artist = o.value(QStringLiteral("singer")).toString();
      e.album = o.value(QStringLiteral("album")).toString();
      e.language = o.value(QStringLiteral("language")).toString();
      if (e.language.isEmpty())
        e.language = o.value(QStringLiteral("lang")).toString();
      e.categories = o.value(QStringLiteral("categories")).toString();
      if (e.categories.isEmpty())
        e.categories = o.value(QStringLiteral("category")).toString();
      e.updatedAt = o.value(QStringLiteral("updatedAt")).toString();
      if (e.updatedAt.isEmpty())
        e.updatedAt = o.value(QStringLiteral("updated_at")).toString();
      entries->push_back(e);
      QString line = e.title;
      if (!e.artist.isEmpty()) line += QStringLiteral(" · ") + e.artist;
      if (!e.album.isEmpty()) line += QStringLiteral(" · ") + e.album;
      if (!e.language.isEmpty())
        line += QStringLiteral(" · ") + e.language;
      if (!e.categories.isEmpty())
        line += QStringLiteral(" · ") + e.categories;
      if (!e.updatedAt.isEmpty())
        line += QStringLiteral(" · ") + e.updatedAt;
      list->addItem(line);
    }
    const QString msg = entries->empty()
                            ? uiTr(QStringLiteral("qt.centralNoResults"))
                            : uiTr(QStringLiteral("qt.centralResults"))
                                  .arg((int)entries->size());
    endOpProgress(true, msg);
    logger_.log(lyriccore::LogLevel::Info, "central",
                "search ok count=" + std::to_string(entries->size()));
    return true;
  };
  auto loadSelected = [this, central, list, entries, dialog, setSync,
                       failText] {
    const int i = list->currentRow();
    if (i < 0 || i >= (int)entries->size()) {
      setSync(uiTr(QStringLiteral("qt.centralSelectFirst")), "#c0392b");
      return;
    }
    const CentralEntry& e = (*entries)[(size_t)i];
    beginOpProgress(uiTr(QStringLiteral("qt.centralLoading")));
    SyncHttpResult r = syncHttp(
        QStringLiteral("GET"),
        central + QStringLiteral("/song?id=") +
            QString::fromLatin1(QUrl::toPercentEncoding(e.id)),
        QByteArray());
    if (r.status < 200 || r.status >= 300 || r.timeout || r.networkError) {
      const QString msg = failText(r);
      setSync(uiTr(QStringLiteral("qt.centralSyncFailed")).arg(msg),
              "#c0392b");
      endOpProgress(false, msg);
      return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(r.body);
    QJsonObject o = doc.isObject() ? doc.object() : QJsonObject();
    if (o.value(QStringLiteral("song")).isObject())
      o = o.value(QStringLiteral("song")).toObject();
    QString lyrics = o.value(QStringLiteral("lyrics")).toString();
    if (lyrics.isEmpty())
      lyrics = o.value(QStringLiteral("text")).toString();
    if (titleEdit_ && !e.title.isEmpty()) titleEdit_->setText(e.title);
    if (artistEdit_ && !e.artist.isEmpty()) artistEdit_->setText(e.artist);
    if (input_ && !lyrics.isEmpty()) input_->setPlainText(lyrics);
    endOpProgress(true, uiTr(QStringLiteral("qt.centralResults"))
                            .arg(1));
    logger_.log(lyriccore::LogLevel::Info, "central", "load ok");
    dialog->accept();
  };
  auto doUpload = [this, central, titleEdit, artistEdit, consent, setSync,
                   failText, currentLyrics, lyricsHash, doSearch, entries] {
    const QString title = titleEdit->text().trimmed();
    const QString artist = artistEdit->text().trimmed();
    const QString lyrics = currentLyrics();
    if (!consent->isChecked()) {
      setSync(uiTr(QStringLiteral("qt.centralNeedConsent")), "#c0392b");
      return;
    }
    if (title.isEmpty() || lyrics.trimmed().isEmpty()) {
      setSync(uiTr(QStringLiteral("qt.centralNeedTitleLyrics")),
              "#c0392b");
      return;
    }
    if (lyrics.size() > 20000) {
      setSync(uiTr(QStringLiteral("qt.centralTooLong")), "#c0392b");
      return;
    }
    QSettings st(settingsDirOf(settingsDir_) +
                     QStringLiteral("/settings.ini"),
                 QSettings::IniFormat);
    st.setValue(QStringLiteral("tqQtCentralConsent"), true);
    st.sync();
    // 上传前核对已有条目：相同歌词=已同步；同名不同词=冲突（新增）。
    if (doSearch()) {
      for (const auto& e : *entries) {
        if (e.title.trimmed() != title) continue;
        SyncHttpResult sr = syncHttp(
            QStringLiteral("GET"),
            central + QStringLiteral("/song?id=") +
                QString::fromLatin1(QUrl::toPercentEncoding(e.id)),
            QByteArray());
        if (sr.status < 200 || sr.status >= 300) continue;
        const QJsonDocument doc = QJsonDocument::fromJson(sr.body);
        QJsonObject o = doc.isObject() ? doc.object() : QJsonObject();
        if (o.value(QStringLiteral("song")).isObject())
          o = o.value(QStringLiteral("song")).toObject();
        QString existing = o.value(QStringLiteral("lyrics")).toString();
        if (existing.isEmpty())
          existing = o.value(QStringLiteral("text")).toString();
        if (existing.trimmed() == lyrics.trimmed()) {
          setSync(uiTr(QStringLiteral("qt.centralSyncOk")), "#1a7f37");
          st.setValue(QStringLiteral("tqQtCentralLastHash"),
                      lyricsHash(title, artist, lyrics));
          st.sync();
          showStatus(uiTr(QStringLiteral("qt.centralAlready")));
          return;
        }
        setSync(uiTr(QStringLiteral("qt.centralSyncConflict")),
                "#b7791f");
        break;
      }
    }
    QJsonObject payload;
    payload.insert(QStringLiteral("title"), title);
    payload.insert(QStringLiteral("artist"), artist);
    payload.insert(QStringLiteral("lyrics"), lyrics);
    payload.insert(QStringLiteral("consent"), true);
    const QByteArray body =
        QJsonDocument(payload).toJson(QJsonDocument::Compact);
    if (body.size() > 65536) {
      setSync(uiTr(QStringLiteral("qt.centralTooLong")), "#c0392b");
      return;
    }
    setSync(uiTr(QStringLiteral("qt.centralSyncUploading")), "#1a7f37");
    beginOpProgress(uiTr(QStringLiteral("qt.centralUploading")));
    // 收到 HTTP 响应后不换线路重发，防重复提交；401/403 不回退。
    SyncHttpResult r =
        syncHttp(QStringLiteral("POST"), central + QStringLiteral("/submit"),
                 body);
    const QJsonDocument doc = QJsonDocument::fromJson(r.body);
    const QJsonObject o = doc.isObject() ? doc.object() : QJsonObject();
    const bool duplicate =
        r.status == 409 ||
        o.value(QStringLiteral("exists")).toBool() ||
        o.value(QStringLiteral("duplicate")).toBool() ||
        o.value(QStringLiteral("already")).toBool() ||
        o.value(QStringLiteral("error"))
            .toString()
            .contains(QStringLiteral("already"), Qt::CaseInsensitive) ||
        o.value(QStringLiteral("error"))
            .toString()
            .contains(QStringLiteral("duplic"), Qt::CaseInsensitive);
    if (duplicate) {
      setSync(uiTr(QStringLiteral("qt.centralSyncOk")), "#1a7f37");
      st.setValue(QStringLiteral("tqQtCentralLastHash"),
                  lyricsHash(title, artist, lyrics));
      st.sync();
      endOpProgress(true, uiTr(QStringLiteral("qt.centralAlready")));
      logger_.log(lyriccore::LogLevel::Info, "central", "submit duplicate");
      return;
    }
    if (r.status == 413) {
      const QString msg = uiTr(QStringLiteral("qt.centralTooLong"));
      setSync(uiTr(QStringLiteral("qt.centralSyncFailed")).arg(msg),
              "#c0392b");
      endOpProgress(false, msg);
      return;
    }
    if (r.status < 200 || r.status >= 300 || r.timeout || r.networkError ||
        (o.contains(QStringLiteral("ok")) &&
         !o.value(QStringLiteral("ok")).toBool())) {
      const QString msg = failText(r);
      setSync(uiTr(QStringLiteral("qt.centralSyncFailed")).arg(msg),
              "#c0392b");
      endOpProgress(false, msg);
      logger_.log(lyriccore::LogLevel::Error, "central",
                  "submit failed status=" + std::to_string(r.status));
      return;
    }
    setSync(uiTr(QStringLiteral("qt.centralSyncOk")), "#1a7f37");
    st.setValue(QStringLiteral("tqQtCentralLastHash"),
                lyricsHash(title, artist, lyrics));
    st.sync();
    endOpProgress(true, uiTr(QStringLiteral("qt.centralUploaded")));
    logger_.log(lyriccore::LogLevel::Info, "central", "submit ok");
  };

  auto* row = new QHBoxLayout();
  auto* searchBtn = new QPushButton(
      uiTr(QStringLiteral("qt.centralSearchBtn")), dialog);
  searchBtn->setObjectName(QStringLiteral("centralSearchBtn"));
  searchBtn->setEnabled(enabled);
  connect(searchBtn, &QPushButton::clicked, this,
          [doSearch] { doSearch(); });
  auto* loadBtn =
      new QPushButton(uiTr(QStringLiteral("qt.centralLoadBtn")), dialog);
  loadBtn->setObjectName(QStringLiteral("centralLoadBtn"));
  loadBtn->setEnabled(enabled);
  connect(loadBtn, &QPushButton::clicked, this, loadSelected);
  connect(list, &QListWidget::itemDoubleClicked, this,
          [loadSelected](QListWidgetItem*) { loadSelected(); });
  auto* uploadBtn =
      new QPushButton(uiTr(QStringLiteral("qt.centralUploadBtn")), dialog);
  uploadBtn->setObjectName(QStringLiteral("centralUploadBtn"));
  uploadBtn->setEnabled(enabled);
  connect(uploadBtn, &QPushButton::clicked, this, doUpload);
  auto* closeBtn =
      new QPushButton(uiTr(QStringLiteral("qt.closeBtn")), dialog);
  closeBtn->setObjectName(QStringLiteral("centralCloseBtn"));
  connect(closeBtn, &QPushButton::clicked, dialog, &QDialog::accept);
  row->addWidget(searchBtn);
  row->addWidget(loadBtn);
  row->addWidget(uploadBtn);
  row->addStretch();
  row->addWidget(closeBtn);
  layout->addLayout(row);
  dialog->resize(640, 560);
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
  beginOpProgress(uiTr(QStringLiteral("qt.progressDownloading"))
                      .arg(assetName));
  OpProgressGuard guard{this, false, QString()};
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
  updateOpProgress(uiTr(QStringLiteral("qt.progressDownloadingRoute"))
                       .arg(QStringLiteral("GitHub")));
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
        updateOpProgress(
            uiTr(QStringLiteral("qt.progressDownloadingRoute"))
                .arg(uiTr(QStringLiteral("qt.routeBackup"))));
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
  updateOpProgress(uiTr(QStringLiteral("qt.progressVerifying")), 95, 100);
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
  guard.ok = true;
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
// 云端多提供方（1.1.0 子任务 C）：用户自备 API，预设只填端点/模型，
// 密钥用户自己填。三种请求协议（app 层适配，core CloudOcrConfig
// 尚无 provider/protocol 字段——待 core/import 子任务加字段后由
// loadOcrEngineConfig 透传，UI/设置键不变）：
//  - generic（自定义端点）：POST <端点>，Bearer 密钥，JSON
//    {model, languages, image_base64, mime_type}；响应取 text 或
//    OpenAI 形 choices[0].message.content。
//  - openai（OpenAI 兼容视觉：OpenAI/通义千问/豆包/智谱/硅基流动/
//    Kimi 等）：POST chat/completions，Bearer 密钥，messages 含
//    text + image_url(data:URL)；响应取 choices[0].message.content。
//  - gemini（Google 原生）：POST <端点含 {model}>:generateContent，
//    x-goog-api-key 头，contents/parts/inline_data；响应取
//    candidates[0].content.parts[].text。
// 直连优先；网络错误/超时/5xx 且配了备用端点
// （tqQtCloudOcrBackupEndpoint）才走备用，401/403 明确拒绝不回退。
// 图片只在用户手动选云端时才上传。密钥经 secret_store 保护后落盘
// （Win DPAPI/Mac Keychain/其它本机绑定混淆），不明文、不回显、
// 不进日志；旧版明文键在保存/载入时迁移为受保护格式。
namespace {
QString ocrSettingsFile(const QString& settingsDir) {
  return settingsDirOf(settingsDir) + QStringLiteral("/settings.ini");
}
QString ocrSetting(const QString& settingsDir, const char* key) {
  QSettings st(ocrSettingsFile(settingsDir), QSettings::IniFormat);
  return st.value(QLatin1String(key)).toString().trimmed();
}
QString ocrSettingKey(const QString& settingsDir, const QString& key) {
  QSettings st(ocrSettingsFile(settingsDir), QSettings::IniFormat);
  return st.value(key).toString().trimmed();
}

struct CloudOcrProvider {
  const char* id;
  const char* name;        // 品牌名（custom 走 i18n）
  const char* protocol;    // generic/openai/gemini
  const char* endpoint;    // 预设端点（可改）
  const char* model;       // 预设模型（可改；空=用户填开通的模型）
};
const CloudOcrProvider kCloudOcrProviders[] = {
    {"custom", "", "generic", "", ""},
    {"openai", "OpenAI", "openai",
     "https://api.openai.com/v1/chat/completions", "gpt-4o-mini"},
    {"qwen", "通义千问 Qwen-VL", "openai",
     "https://dashscope.aliyuncs.com/compatible-mode/v1/chat/completions",
     "qwen-vl-max"},
    {"doubao", "豆包 Doubao", "openai",
     "https://ark.cn-beijing.volces.com/api/v3/chat/completions", ""},
    {"zhipu", "智谱 GLM-4V", "openai",
     "https://open.bigmodel.cn/api/paas/v4/chat/completions", "glm-4v-flash"},
    {"siliconflow", "硅基流动 SiliconFlow", "openai",
     "https://api.siliconflow.cn/v1/chat/completions",
     "Qwen/Qwen2.5-VL-72B-Instruct"},
    {"kimi", "Kimi 月之暗面", "openai",
     "https://api.moonshot.cn/v1/chat/completions",
     "moonshot-v1-8k-vision-preview"},
    {"gemini", "Google Gemini", "gemini",
     "https://generativelanguage.googleapis.com/v1beta/models/{model}:"
     "generateContent",
     "gemini-2.0-flash"},
};
const CloudOcrProvider& cloudProviderById(const QString& id) {
  for (const auto& p : kCloudOcrProviders)
    if (id == QLatin1String(p.id)) return p;
  return kCloudOcrProviders[0];  // custom
}
QString cloudKeyAccount(const QString& provider) {
  return QStringLiteral("cloudOcrApiKey.") + provider;
}
// 读某提供方密钥明文（仅内存）：分键受保护值优先，旧兼容键兜底
// （含旧版明文，调用方迁移）。无则空串。
QString readCloudKey(const QString& settingsDir, const QString& provider) {
  const QString stored = ocrSettingKey(
      settingsDir, QStringLiteral("tqQtCloudOcrApiKey.") + provider);
  if (!stored.isEmpty())
    return secretstore::unprotect(stored, cloudKeyAccount(provider));
  const QString legacy = ocrSetting(settingsDir, "tqQtCloudOcrApiKey");
  if (!legacy.isEmpty())
    return secretstore::unprotect(legacy, cloudKeyAccount(provider));
  return QString();
}
bool hasStoredCloudKey(const QString& settingsDir, const QString& provider) {
  return !ocrSettingKey(settingsDir,
                        QStringLiteral("tqQtCloudOcrApiKey.") + provider)
              .isEmpty() ||
         !ocrSetting(settingsDir, "tqQtCloudOcrApiKey").isEmpty();
}
// 端点/模型：分键优先，旧兼容键次之，预设兜底。
QString cloudField(const QString& settingsDir, const QString& provider,
                   const char* field, const char* preset) {
  const QString per = ocrSettingKey(
      settingsDir,
      QStringLiteral("tqQtCloudOcr") + QLatin1String(field) +
          QLatin1Char('.') + provider);
  if (!per.isEmpty()) return per;
  const QString legacy = ocrSetting(
      settingsDir,
      (QStringLiteral("tqQtCloudOcr") + QLatin1String(field))
          .toLatin1()
          .constData());
  if (!legacy.isEmpty() &&
      provider == ocrSetting(settingsDir, "tqQtCloudOcrProvider"))
    return legacy;
  return QString::fromUtf8(preset);
}

const char* kOcrPrompt =
    "识别图片中的歌词文字，只输出歌词本身，不要谱面标记、和弦、"
    "页码或解释。保留原有分行。";

// 按协议组请求体；imageBase64 为图片 base64，mime 如 image/png。
QByteArray cloudOcrBody(const QString& protocol, const QString& model,
                        const QString& languages, const QString& mime,
                        const QByteArray& imageBase64) {
  using lyriccore::JsonValue;
  JsonValue payload = JsonValue::makeObject();
  if (protocol == QStringLiteral("openai")) {
    payload.set("model", JsonValue(model.toStdString()));
    JsonValue textPart = JsonValue::makeObject();
    textPart.set("type", JsonValue("text"));
    textPart.set("text", JsonValue(kOcrPrompt));
    JsonValue urlObj = JsonValue::makeObject();
    urlObj.set("url", JsonValue("data:" + mime.toStdString() + ";base64," +
                                imageBase64.toStdString()));
    JsonValue imagePart = JsonValue::makeObject();
    imagePart.set("type", JsonValue("image_url"));
    imagePart.set("image_url", urlObj);
    JsonValue content = JsonValue::makeArray();
    content.arrayValue.push_back(textPart);
    content.arrayValue.push_back(imagePart);
    JsonValue message = JsonValue::makeObject();
    message.set("role", JsonValue("user"));
    message.set("content", content);
    JsonValue messages = JsonValue::makeArray();
    messages.arrayValue.push_back(message);
    payload.set("messages", messages);
    payload.set("max_tokens", JsonValue(2048));
  } else if (protocol == QStringLiteral("gemini")) {
    JsonValue textPart = JsonValue::makeObject();
    textPart.set("text", JsonValue(kOcrPrompt));
    JsonValue inlineData = JsonValue::makeObject();
    inlineData.set("mime_type", JsonValue(mime.toStdString()));
    inlineData.set("data", JsonValue(imageBase64.toStdString()));
    JsonValue imagePart = JsonValue::makeObject();
    imagePart.set("inline_data", inlineData);
    JsonValue parts = JsonValue::makeArray();
    parts.arrayValue.push_back(textPart);
    parts.arrayValue.push_back(imagePart);
    JsonValue content = JsonValue::makeObject();
    content.set("parts", parts);
    JsonValue contents = JsonValue::makeArray();
    contents.arrayValue.push_back(content);
    payload.set("contents", contents);
  } else {  // generic 通用 JSON 契约
    payload.set("model", JsonValue(model.toStdString()));
    payload.set("languages", JsonValue(languages.toStdString()));
    payload.set("mime_type", JsonValue(mime.toStdString()));
    payload.set("image_base64", JsonValue(imageBase64.toStdString()));
  }
  return QByteArray::fromStdString(lyriccore::stringifyJson(payload, -1));
}

// 从响应 JSON 取识别文本（generic text / OpenAI choices / Gemini
// candidates 三形都认）；取不到返回空串。
QString cloudOcrResponseText(const QByteArray& body) {
  auto parsed = lyriccore::parseJson(body.toStdString());
  if (!parsed) return QString();
  if (const auto* t = parsed->find("text"); t && t->isString())
    return QString::fromUtf8(t->stringValue);
  if (const auto* choices = parsed->find("choices");
      choices && choices->isArray() && !choices->arrayValue.empty()) {
    const auto& first = choices->arrayValue.front();
    if (const auto* msg = first.find("message"); msg)
      if (const auto* c = msg->find("content"); c && c->isString())
        return QString::fromUtf8(c->stringValue);
    if (const auto* t = first.find("text"); t && t->isString())
      return QString::fromUtf8(t->stringValue);
  }
  if (const auto* candidates = parsed->find("candidates");
      candidates && candidates->isArray() && !candidates->arrayValue.empty()) {
    const auto& first = candidates->arrayValue.front();
    if (const auto* content = first.find("content"); content)
      if (const auto* parts = content->find("parts");
          parts && parts->isArray()) {
        QString out;
        for (const auto& part : parts->arrayValue)
          if (const auto* t = part.find("text"); t && t->isString())
            out += QString::fromUtf8(t->stringValue);
        return out;
      }
  }
  return QString();
}

// 服务端错误信息（error.message / message / error 字符串），截断防刷屏。
QString cloudOcrErrorMessage(const QByteArray& body, const QString& apiKey) {
  auto parsed = lyriccore::parseJson(body.toStdString());
  QString msg;
  if (parsed) {
    if (const auto* e = parsed->find("error"); e) {
      if (e->isString())
        msg = QString::fromUtf8(e->stringValue);
      else if (const auto* m = e->find("message"); m && m->isString())
        msg = QString::fromUtf8(m->stringValue);
    }
    if (msg.isEmpty())
      if (const auto* m = parsed->find("message"); m && m->isString())
        msg = QString::fromUtf8(m->stringValue);
  }
  if (!apiKey.isEmpty()) msg.replace(apiKey, QStringLiteral("***"));
  return msg.left(200).trimmed();
}
}  // namespace

QString MainWindow::ocrEngineKind() const {
  return QString::fromUtf8(lyriccore::ocrEngineKindName(
      lyriccore::parseOcrEngineKind(
          ocrSetting(settingsDir_, "tqQtOcrEngine").toStdString())));
}
QString MainWindow::cloudOcrProvider() const {
  const QString id = ocrSetting(settingsDir_, "tqQtCloudOcrProvider");
  return QString::fromUtf8(cloudProviderById(id).id);
}
bool MainWindow::hasOcrCloudKey() const {
  return hasStoredCloudKey(settingsDir_, cloudOcrProvider());
}
bool MainWindow::saveOcrEngineSettings(const QString& kind,
                                       const QString& languages,
                                       const QString& paddleExe,
                                       const QString& paddleModelDir,
                                       const QString& cloudEndpoint,
                                       const QString& cloudModel,
                                       const QString& cloudApiKey,
                                       const QString& cloudProvider) {
  const QString provider =
      QString::fromUtf8(cloudProviderById(
                            cloudProvider.trimmed().isEmpty()
                                ? cloudOcrProvider()
                                : cloudProvider.trimmed())
                            .id);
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
  st.setValue(QStringLiteral("tqQtCloudOcrProvider"), provider);
  // 分键（按提供方）+ 旧兼容键（当前生效值）双写。
  st.setValue(QStringLiteral("tqQtCloudOcrEndpoint.") + provider,
              cloudEndpoint.trimmed());
  st.setValue(QStringLiteral("tqQtCloudOcrModel.") + provider,
              cloudModel.trimmed());
  st.setValue(QStringLiteral("tqQtCloudOcrEndpoint"),
              cloudEndpoint.trimmed());
  st.setValue(QStringLiteral("tqQtCloudOcrModel"), cloudModel.trimmed());
  const QString keyToStore =
      !cloudApiKey.trimmed().isEmpty()
          ? cloudApiKey.trimmed()
          : readCloudKey(settingsDir_, provider);  // 旧明文借此迁移
  if (!keyToStore.isEmpty()) {
    const QString protectedKey =
        secretstore::protect(keyToStore, cloudKeyAccount(provider));
    st.setValue(QStringLiteral("tqQtCloudOcrApiKey.") + provider,
                protectedKey);
    st.setValue(QStringLiteral("tqQtCloudOcrApiKey"), protectedKey);
  }
  st.sync();
  QFile::setPermissions(ocrSettingsFile(settingsDir_),
                        QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  showStatusKey(QStringLiteral("qt.ocrSavedStatus"));
  return st.status() == QSettings::NoError;
}
bool MainWindow::clearOcrCloudKey() {
  const QString provider = cloudOcrProvider();
  QSettings st(ocrSettingsFile(settingsDir_), QSettings::IniFormat);
  st.remove(QStringLiteral("tqQtCloudOcrApiKey.") + provider);
  st.remove(QStringLiteral("tqQtCloudOcrApiKey"));
  st.sync();
  secretstore::erase(cloudKeyAccount(provider));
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
  const QString provider = cloudOcrProvider();
  const QString protocol =
      QString::fromUtf8(cloudProviderById(provider).protocol);
  const QString model = QString::fromUtf8(config.model);
  QString endpoint = QString::fromUtf8(config.endpoint);
  endpoint.replace(QStringLiteral("{model}"), model);
  const QByteArray body = cloudOcrBody(
      protocol, model, QString::fromUtf8(config.languages), mime,
      bytes.toBase64());
  const QString key = QString::fromUtf8(config.apiKey);
  // Gemini 原生用 x-goog-api-key 头，其余 Bearer。
  std::map<QString, QString> headers;
  QString bearer = key;
  if (protocol == QStringLiteral("gemini")) {
    headers[QStringLiteral("x-goog-api-key")] = key;
    bearer.clear();
  }
  SyncHttpResult http = syncHttp(QStringLiteral("POST"), endpoint, body,
                                 bearer, headers);
  const bool retryable =
      http.networkError || http.timeout || http.status >= 500;
  const QString backup =
      ocrSetting(settingsDir_, "tqQtCloudOcrBackupEndpoint");
  if (retryable && !backup.isEmpty() && http.status != 401 &&
      http.status != 403)
    http = syncHttp(QStringLiteral("POST"), backup, body, bearer, headers);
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
  const QString text = cloudOcrResponseText(http.body);
  if (text.trimmed().isEmpty()) {
    r.error = "云端识别没有返回歌词，已改用本地快速识别。";
    return r;
  }
  r.ok = true;
  r.text = text.toUtf8().toStdString();
  r.engineUsed = "cloud";
  return r;
}
MainWindow::CloudOcrTestResult MainWindow::testCloudOcrConnection(
    const QString& providerId, const QString& endpointIn,
    const QString& modelIn, const QString& apiKeyIn) {
  CloudOcrTestResult result;
  const auto& provider = cloudProviderById(providerId.trimmed());
  const QString pid = QString::fromUtf8(provider.id);
  const QString protocol = QString::fromUtf8(provider.protocol);
  const QString endpoint = endpointIn.trimmed();
  const QString model = modelIn.trimmed();
  const QString key = !apiKeyIn.trimmed().isEmpty()
                          ? apiKeyIn.trimmed()
                          : readCloudKey(settingsDir_, pid);
  auto render = [this](const char* keyName, const QStringList& args) {
    QString out = uiTr(QLatin1String(keyName));
    for (int i = 0; i < args.size(); ++i)
      out.replace(QStringLiteral("%") + QString::number(i + 1), args[i]);
    return out;
  };
  if (endpoint.isEmpty()) {
    result.message = render("qt.ocrTestNoEndpoint", {});
    return result;
  }
  if (key.isEmpty()) {
    result.message = render("qt.ocrTestNoKey", {});
    return result;
  }
  // 1x1 透明 PNG 极小测试图：真实请求、极小额度消耗。
  static const QByteArray kTinyPngBase64 =
      "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8Xw8AAwMCAO+ip1sAAAAASUVORK5CYII=";
  const QByteArray body = cloudOcrBody(
      protocol, model, QStringLiteral("chi_sim+eng"),
      QStringLiteral("image/png"), kTinyPngBase64);
  QString url = endpoint;
  url.replace(QStringLiteral("{model}"), model);
  std::map<QString, QString> headers;
  QString bearer = key;
  if (protocol == QStringLiteral("gemini")) {
    headers[QStringLiteral("x-goog-api-key")] = key;
    bearer.clear();
  }
  QElapsedTimer timer;
  timer.start();
  const SyncHttpResult http =
      syncHttp(QStringLiteral("POST"), url, body, bearer, headers);
  result.latencyMs = timer.elapsed();
  result.httpStatus = http.status;
  // 额度信息：响应头限流余量优先，其次 body usage/quota 字段；
  // 都没有就如实说未返回，不编造数字。
  QStringList quotaParts;
  for (const char* h :
       {"x-ratelimit-remaining-requests", "x-ratelimit-limit-requests",
        "x-ratelimit-remaining-tokens", "ratelimit-remaining",
        "x-quota-remaining"}) {
    const QString v = http.headers.value(QLatin1String(h));
    if (!v.isEmpty())
      quotaParts << QStringLiteral("%1=%2").arg(QLatin1String(h), v);
  }
  if (auto parsed = lyriccore::parseJson(http.body.toStdString())) {
    if (const auto* usage = parsed->find("usage"); usage) {
      if (const auto* total = usage->find("total_tokens");
          total && total->isNumber())
        quotaParts << QStringLiteral("total_tokens=%1")
                          .arg(static_cast<qint64>(total->numberValue));
    }
    for (const char* field : {"quota_remaining", "remaining_quota",
                              "remaining", "balance"}) {
      if (const auto* v = parsed->find(field); v && v->isNumber())
        quotaParts << QStringLiteral("%1=%2")
                          .arg(QLatin1String(field))
                          .arg(v->numberValue);
    }
  }
  result.quota =
      quotaParts.isEmpty()
          ? render("qt.ocrTestQuotaUnknown", {})
          : render("qt.ocrTestQuotaInfo", {quotaParts.join(QStringLiteral("，"))});
  const QString serverMsg = cloudOcrErrorMessage(http.body, key);
  const QString detail =
      serverMsg.isEmpty() ? QString() : QStringLiteral("（") + serverMsg +
                                            QStringLiteral("）");
  if (http.networkError || http.timeout || http.status == 0) {
    result.message = render("qt.ocrTestNetwork", {});
  } else if (http.status >= 200 && http.status < 300) {
    result.ok = true;
    const QString text = cloudOcrResponseText(http.body);
    result.message = render(
        "qt.ocrTestOk",
        {QString::number(http.status), QString::number(result.latencyMs),
         text.trimmed().isEmpty() ? render("qt.ocrTestOkNoText", {})
                                  : result.quota});
    if (text.trimmed().isEmpty())
      result.message += QStringLiteral(" ") + result.quota;
  } else if (http.status == 401 || http.status == 403) {
    result.message =
        render("qt.ocrTestKeyBad", {QString::number(http.status), detail});
  } else if (http.status == 404) {
    result.message =
        render("qt.ocrTestNotFound", {QString::number(http.status), detail});
  } else if (http.status == 429) {
    result.message =
        render("qt.ocrTestQuota", {QString::number(http.status), detail});
    result.message += QStringLiteral(" ") + result.quota;
  } else if (http.status >= 500) {
    result.message =
        render("qt.ocrTestServer", {QString::number(http.status), detail});
  } else {
    result.message =
        render("qt.ocrTestHttp", {QString::number(http.status), detail});
  }
  return result;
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
  const QString provider = cloudOcrProvider();
  const auto& preset = cloudProviderById(provider);
  cfg.cloud.endpoint =
      cloudField(settingsDir_, provider, "Endpoint", preset.endpoint)
          .toStdString();
  cfg.cloud.model =
      cloudField(settingsDir_, provider, "Model", preset.model)
          .toStdString();
  cfg.cloud.apiKey =
      readCloudKey(settingsDir_, provider).toStdString();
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
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.ocrEngineTitle")));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  auto* note = new QLabel(uiTr(QStringLiteral("qt.ocrEngineNote")), dialog);
  note->setWordWrap(true);
  layout->addWidget(note);
  auto* form = new QFormLayout();
  auto* kindCombo = new QComboBox(dialog);
  kindCombo->setObjectName(QStringLiteral("ocrEngineCombo"));
  kindCombo->addItem(uiTr(QStringLiteral("qt.ocrEngineFast")),
                     QStringLiteral("tesseract"));
  kindCombo->addItem(uiTr(QStringLiteral("qt.ocrEnginePaddle")),
                     QStringLiteral("paddle"));
  kindCombo->addItem(uiTr(QStringLiteral("qt.ocrEngineCloud")),
                     QStringLiteral("cloud"));
  kindCombo->setCurrentIndex(
      std::max(0, kindCombo->findData(ocrEngineKind())));
  form->addRow(uiTr(QStringLiteral("qt.ocrEngineLabel")), kindCombo);
  auto* langsEdit = new QLineEdit(dialog);
  langsEdit->setObjectName(QStringLiteral("ocrLanguagesEdit"));
  const QString langs = ocrSetting(settingsDir_, "tqQtOcrLanguages");
  langsEdit->setText(langs.isEmpty() ? QStringLiteral("chi_sim+eng")
                                     : langs);
  langsEdit->setPlaceholderText(
      uiTr(QStringLiteral("qt.ocrLanguagesPh")));
  form->addRow(uiTr(QStringLiteral("qt.ocrLanguagesLabel")), langsEdit);
  auto* paddleExeEdit = new QLineEdit(dialog);
  paddleExeEdit->setObjectName(QStringLiteral("ocrPaddleExeEdit"));
  paddleExeEdit->setText(ocrSetting(settingsDir_, "tqQtPaddleExe"));
  paddleExeEdit->setPlaceholderText(
      uiTr(QStringLiteral("qt.ocrPaddleExePh")));
  form->addRow(uiTr(QStringLiteral("qt.ocrPaddleExeLabel")), paddleExeEdit);
  auto* paddleModelEdit = new QLineEdit(dialog);
  paddleModelEdit->setObjectName(QStringLiteral("ocrPaddleModelEdit"));
  paddleModelEdit->setText(
      ocrSetting(settingsDir_, "tqQtPaddleModelDir"));
  paddleModelEdit->setPlaceholderText(
      uiTr(QStringLiteral("qt.ocrPaddleModelPh")));
  form->addRow(uiTr(QStringLiteral("qt.ocrPaddleModelLabel")),
               paddleModelEdit);
  // ---- 云端区：教程 + 提供方/端点/模型/密钥 + 连接测试 ----
  auto* cloudTutorial =
      new QLabel(uiTr(QStringLiteral("qt.ocrCloudTutorial")), dialog);
  cloudTutorial->setObjectName(QStringLiteral("ocrCloudTutorial"));
  cloudTutorial->setWordWrap(true);
  layout->addLayout(form);
  layout->addWidget(cloudTutorial);
  auto* cloudForm = new QFormLayout();
  auto* providerCombo = new QComboBox(dialog);
  providerCombo->setObjectName(QStringLiteral("ocrCloudProviderCombo"));
  for (const auto& p : kCloudOcrProviders) {
    const QString name =
        p.id == std::string("custom")
            ? uiTr(QStringLiteral("qt.ocrCloudCustom"))
            : QString::fromUtf8(p.name);
    providerCombo->addItem(name, QString::fromUtf8(p.id));
  }
  providerCombo->setCurrentIndex(
      std::max(0, providerCombo->findData(cloudOcrProvider())));
  cloudForm->addRow(uiTr(QStringLiteral("qt.ocrCloudProviderLabel")),
                    providerCombo);
  auto* cloudEndpointEdit = new QLineEdit(dialog);
  cloudEndpointEdit->setObjectName(QStringLiteral("ocrCloudEndpointEdit"));
  cloudEndpointEdit->setPlaceholderText(
      uiTr(QStringLiteral("qt.ocrCloudEndpointPh")));
  cloudForm->addRow(uiTr(QStringLiteral("qt.ocrCloudEndpointLabel")),
                    cloudEndpointEdit);
  auto* cloudModelEdit = new QLineEdit(dialog);
  cloudModelEdit->setObjectName(QStringLiteral("ocrCloudModelEdit"));
  cloudModelEdit->setPlaceholderText(
      uiTr(QStringLiteral("qt.ocrCloudModelPh")));
  cloudForm->addRow(uiTr(QStringLiteral("qt.ocrCloudModelLabel")),
                    cloudModelEdit);
  auto* cloudKeyEdit = new QLineEdit(dialog);
  cloudKeyEdit->setObjectName(QStringLiteral("ocrCloudKeyEdit"));
  cloudKeyEdit->setEchoMode(QLineEdit::Password);
  cloudForm->addRow(uiTr(QStringLiteral("qt.ocrCloudKeyLabel")),
                    cloudKeyEdit);
  layout->addLayout(cloudForm);
  // 切换提供方：端点/模型填该提供方已保存值或预设，密钥框清空并按
  // 该提供方有无已保存密钥换占位（不回显）。
  auto fillProvider = [this, providerCombo, cloudEndpointEdit,
                       cloudModelEdit, cloudKeyEdit] {
    const QString pid = providerCombo->currentData().toString();
    const auto& preset = cloudProviderById(pid);
    cloudEndpointEdit->setText(
        cloudField(settingsDir_, pid, "Endpoint", preset.endpoint));
    cloudModelEdit->setText(
        cloudField(settingsDir_, pid, "Model", preset.model));
    cloudKeyEdit->clear();
    cloudKeyEdit->setPlaceholderText(
        hasStoredCloudKey(settingsDir_, pid)
            ? uiTr(QStringLiteral("qt.ocrCloudKeySavedPh"))
            : uiTr(QStringLiteral("qt.ocrCloudKeyPh")));
  };
  fillProvider();
  connect(providerCombo, &QComboBox::currentIndexChanged, dialog,
          [fillProvider](int) { fillProvider(); });
  auto* testStatus =
      new QLabel(uiTr(QStringLiteral("qt.ocrCloudTestIdle")), dialog);
  testStatus->setObjectName(QStringLiteral("ocrCloudTestStatus"));
  testStatus->setWordWrap(true);
  layout->addWidget(testStatus);
  auto* status = new QLabel(pdfRendererStatusText(), dialog);
  status->setObjectName(QStringLiteral("ocrPdfRendererStatus"));
  status->setWordWrap(true);
  layout->addWidget(status);
  auto* row = new QHBoxLayout();
  auto* testBtn = new QPushButton(uiTr(QStringLiteral("qt.ocrCloudTestBtn")),
                                  dialog);
  testBtn->setObjectName(QStringLiteral("ocrCloudTestBtn"));
  connect(testBtn, &QPushButton::clicked, this,
          [this, providerCombo, cloudEndpointEdit, cloudModelEdit,
           cloudKeyEdit, testStatus, testBtn] {
            testBtn->setEnabled(false);
            testStatus->setText(
                uiTr(QStringLiteral("qt.ocrCloudTestRunning")));
            testStatus->repaint();
            const CloudOcrTestResult r = testCloudOcrConnection(
                providerCombo->currentData().toString(),
                cloudEndpointEdit->text(), cloudModelEdit->text(),
                cloudKeyEdit->text());
            testStatus->setText(r.message);
            testBtn->setEnabled(true);
          });
  row->addWidget(testBtn);
  auto* saveBtn = new QPushButton(uiTr(QStringLiteral("qt.ocrSaveBtn")),
                                  dialog);
  saveBtn->setObjectName(QStringLiteral("ocrEngineSaveBtn"));
  connect(saveBtn, &QPushButton::clicked, this,
          [this, dialog, kindCombo, langsEdit, paddleExeEdit,
           paddleModelEdit, providerCombo, cloudEndpointEdit,
           cloudModelEdit, cloudKeyEdit] {
            saveOcrEngineSettings(
                kindCombo->currentData().toString(), langsEdit->text(),
                paddleExeEdit->text(), paddleModelEdit->text(),
                cloudEndpointEdit->text(), cloudModelEdit->text(),
                cloudKeyEdit->text(),
                providerCombo->currentData().toString());
            cloudKeyEdit->clear();
            dialog->accept();
          });
  row->addWidget(saveBtn);
  auto* clearKeyBtn =
      new QPushButton(uiTr(QStringLiteral("qt.ocrClearKeyBtn")), dialog);
  clearKeyBtn->setObjectName(QStringLiteral("ocrCloudClearKeyBtn"));
  connect(clearKeyBtn, &QPushButton::clicked, this,
          [this, providerCombo, cloudKeyEdit, fillProvider] {
            // 先切到所选提供方口径再清（clear 按当前保存的提供方）。
            QSettings st(ocrSettingsFile(settingsDir_),
                         QSettings::IniFormat);
            st.setValue(QStringLiteral("tqQtCloudOcrProvider"),
                        providerCombo->currentData().toString());
            st.sync();
            clearOcrCloudKey();
            cloudKeyEdit->clear();
            fillProvider();
            showStatusKey(QStringLiteral("qt.ocrKeyClearedStatus"));
          });
  row->addWidget(clearKeyBtn);
  auto* closeBtn = new QPushButton(uiTr(QStringLiteral("qt.closeBtn")),
                                   dialog);
  connect(closeBtn, &QPushButton::clicked, dialog, &QDialog::reject);
  row->addWidget(closeBtn);
  layout->addLayout(row);
  dialog->resize(600, 620);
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
