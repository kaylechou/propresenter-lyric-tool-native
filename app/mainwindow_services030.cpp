// 0.3.0 服务批：GitHub 歌库同步 / 更新自动下载 /
// 反馈回执列表 / OCR 语言包。网络口径：直连优先、网络错误/超时/5xx
// 才走备用线路（注入点默认空，生产路由未定案不写死）、401/403 明确
// 拒绝不回退。密钥/PAT 只存本地 QSettings 独立键、不回显、不进日志。
#include "mainwindow_internal.hpp"
#include "secure_base.hpp"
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
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QNetworkRequest>
#include <QPushButton>
#include <QProgressBar>
#include <QSettings>
#include <QStatusBar>
#include <QStandardPaths>
#include <QTimer>
#include <QThread>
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
// 批B：备用更新 API / OCR 语言包基址强制 https（localhost/回环
// 放行，本机测试假服务端）；带 userinfo/query/fragment 的基址
// 一律拒绝。与 mainwindow_services.cpp 同口径（两文件各自持有，
// 不新增头文件）。
using securebase::isSecureOrLocalBase;
using securebase::isLocalBase;
}  // namespace

MainWindow::SyncHttpResult MainWindow::syncHttp(
    const QString& method, const QString& url, const QByteArray& body,
    const QString& bearerToken,
    const std::map<QString, QString>& extraHeaders) {
  SyncHttpResult out;
  // 批3-A：线程安全 + 取消。云端 OCR 在后台线程调用本函数时，
  // 旧实现共用主线程创建的 updateNam_（线程亲和违规，审计 L4）；
  // 现非 UI 线程自建 NAM（本线程事件分发器由 QThread 提供）。
  // 取消：当前 op 令牌 abort 钩子经 queued 投递 abort reply，
  // 结果标 cancelled，调用方不得换腿重试/不得当失败回退。
  const bool onUiThread =
      QThread::currentThread() == QCoreApplication::instance()->thread();
  QNetworkAccessManager localNam;
  QNetworkAccessManager* nam = nullptr;
  if (onUiThread) {
    if (!updateNam_) {
      updateNam_ = new QNetworkAccessManager(this);
      NetworkWatch::instance().registerManager(updateNam_);
    }
    nam = updateNam_;
  } else {
    nam = &localNam;
    NetworkWatch::instance().registerManager(nam);
  }
  NetworkWatch::instance().checkBeforeRequest();
  const OpToken token = currentOpToken();
  if (token && token->isCancelled()) {
    out.cancelled = true;
    return out;
  }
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
  if (method == QStringLiteral("PUT")) reply = nam->put(request, body);
  else if (method == QStringLiteral("POST"))
    reply = nam->post(request, body);
  else reply = nam->get(request);
  if (token) {
    // abort 必须在 reply 所属线程执行：queued 投递，reply 已删时
    // 投递自动失效（QPointer 语义由 invokeMethod 的 context 保证，
    // 此处 context=reply 本身）。
    token->setAbort([reply] {
      QMetaObject::invokeMethod(reply, [reply] { reply->abort(); },
                                Qt::QueuedConnection);
    });
  }
  bool timedOut = false;
  // 下载进度/速度实时反馈：只更新本请求所属 op 帧（嵌套不劫持
  // 外层）；后台线程的进度经 queued 回 UI 线程上屏。
  QElapsedTimer dlTimer;
  dlTimer.start();
  connect(reply, &QNetworkReply::downloadProgress, reply,
          [this, token, &dlTimer](qint64 received, qint64 total) {
            if (!token || received <= 0) return;
            const double secs = qMax(0.001, dlTimer.elapsed() / 1000.0);
            const double mbps = received / secs / 1e6;
            // 文案格式化回 UI 线程做（uiTr 读界面语言状态）。
            auto apply = [this, token, mbps, received, total] {
              const QString speed =
                  uiTr(QStringLiteral("qt.progressSpeed"))
                      .arg(QString::number(received / 1e6, 'f', 1),
                           total > 0 ? QString::number(total / 1e6, 'f', 1)
                                     : QStringLiteral("?"),
                           QString::number(mbps, 'f', 2));
              for (auto& f : opStack_) {
                if (f.token != token) continue;
                f.speed = speed;
                if (total > 0) {
                  f.done = (int)qMin<qint64>(100, received * 100 / total);
                  f.total = 100;
                }
                if (&f == &opStack_.back()) {
                  syncOpMirror();
                  applyOpFrameToUi();
                }
                break;
              }
            };
            if (QThread::currentThread() ==
                QCoreApplication::instance()->thread())
              apply();
            else
              QMetaObject::invokeMethod(this, apply, Qt::QueuedConnection);
          });
  QTimer watchdog;
  watchdog.setSingleShot(true);
  connect(&watchdog, &QTimer::timeout, reply, [&] {
    timedOut = true;
    reply->abort();
  });
  // P0-D：大包传输（OCR 语言包等）有新字节就续期，不被 30s 整腿
  // 截断；小请求仍是 30s 整腿上限，防慢滴流把 API 挂死。
  connect(reply, &QNetworkReply::downloadProgress, &watchdog,
          [&watchdog](qint64 received, qint64) {
            if (received >= 256 * 1024) watchdog.start(30000);
          });
  watchdog.start(30000);
  QEventLoop loop;
  connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  loop.exec();
  watchdog.stop();
  if (token) token->clearAbort();
  out.cancelled = token && token->isCancelled();
  out.status =
      reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  out.timeout = timedOut && !out.cancelled;
  out.networkError = !timedOut && !out.cancelled &&
                     reply->error() != QNetworkReply::NoError &&
                     out.status < 400;
  out.body = (timedOut || out.cancelled) ? QByteArray() : reply->readAll();
  for (const auto& pair : reply->rawHeaderPairs())
    out.headers.insert(QString::fromLatin1(pair.first).toLower(),
                       QString::fromLatin1(pair.second));
  reply->disconnect();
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
  const bool retryable =
      !r.cancelled && (r.networkError || r.timeout || r.status >= 500);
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
  st.sync();
  // 批3B：PAT 经 secret_store 保护后存 tqQtGhPat（Win DPAPI/Mac
  // Keychain/其它本机绑定混淆），不再明文；保护失败绝不回退明文。
  if (!pat.trimmed().isEmpty() &&
      !secretstore::storeSecret(dir + QStringLiteral("/settings.ini"),
                                QStringLiteral("tqQtGhPat"),
                                QStringLiteral("github.pat"),
                                pat.trimmed())) {
    githubSyncStatus_ =
        QStringLiteral("PAT 未能存入安全存储，未保存（未写明文）。");
    showStatus(githubSyncStatus_);
    return false;
  }
  QFile::setPermissions(dir + QStringLiteral("/settings.ini"),
                        QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  ghOwner_ = owner.trimmed();
  ghRepo_ = repo.trimmed();
  if (!pat.trimmed().isEmpty()) ghPat_ = pat.trimmed();
  githubSyncStatus_ = QStringLiteral("GitHub 同步设置已保存（只同步歌库）。");
  showStatus(githubSyncStatus_);
  return st.status() == QSettings::NoError;
}

bool MainWindow::clearGithubPat() {
  const QString dir = settingsDirOf(settingsDir_);
  const bool ok = secretstore::storeSecret(
      dir + QStringLiteral("/settings.ini"), QStringLiteral("tqQtGhPat"),
      QStringLiteral("github.pat"), QString());
  if (ok) {
    ghPat_.clear();
    githubSyncStatus_ = QStringLiteral("GitHub PAT 已清除。");
    showStatus(githubSyncStatus_);
  }
  return ok;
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
    *pat = secretstore::loadSecret(dir + QStringLiteral("/settings.ini"),
                                   QStringLiteral("tqQtGhPat"),
                                   QStringLiteral("github.pat"))
               .trimmed();
  return !owner->isEmpty() && !repo->isEmpty() && !pat->isEmpty();
}
}  // namespace

bool MainWindow::githubCreateRepo() {
  if (githubOpInFlight_) return false;  // 防连点重入
  githubOpInFlight_ = true;
  struct InFlightReset { bool* f; ~InFlightReset() { *f = false; } }
      inFlight{&githubOpInFlight_};
  OpProgressGuard guard{this, false, QString()};
  guard.token = beginOpProgress(uiTr(QStringLiteral("qt.progressSyncing"))
                                    .arg(QStringLiteral("GitHub")));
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
  if (r.cancelled || guard.token->isCancelled()) {
    githubSyncStatus_ = uiTr(QStringLiteral("qt.progressCancelled"));
    showStatus(githubSyncStatus_);
    guard.cancelled = true;
    return false;
  }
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
  if (githubOpInFlight_) return false;
  githubOpInFlight_ = true;
  struct InFlightReset { bool* f; ~InFlightReset() { *f = false; } }
      inFlight{&githubOpInFlight_};
  OpProgressGuard guard{this, false, QString()};
  guard.token = beginOpProgress(uiTr(QStringLiteral("qt.progressSyncing"))
                                    .arg(QStringLiteral("GitHub")));
  const OpToken token = guard.token;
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
    } else if (r.cancelled || token->isCancelled()) {
      githubSyncStatus_ = uiTr(QStringLiteral("qt.progressCancelled"));
      showStatus(githubSyncStatus_);
      guard.cancelled = true;
      return false;
    } else if (r.status != 404) {
      githubSyncStatus_ =
          QStringLiteral("读取远端索引失败（HTTP %1）。").arg(r.status);
      showStatus(githubSyncStatus_);
      return false;
    }
  }
  const int totalSongs = (int)library_.songs.size();
  int songIndex = 0;
  for (const auto& song : library_.songs) {
    ++songIndex;
    if (token->isCancelled()) {
      githubSyncStatus_ =
          QStringLiteral("同步推送已取消：已推 %1/%2 首，索引未更新，"
                         "下次推送会补齐。")
              .arg(pushed)
              .arg(totalSongs);
      showStatus(githubSyncStatus_);
      guard.cancelled = true;
      return false;
    }
    // 逐歌真实进度 i/N + 歌名（审计 L10）。
    updateOpProgress(uiTr(QStringLiteral("qt.progressSyncSong"))
                         .arg(songIndex)
                         .arg(totalSongs)
                         .arg(QString::fromUtf8(song.title)),
                     songIndex - 1, totalSongs);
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
    if (put.cancelled || token->isCancelled()) {
      githubSyncStatus_ =
          QStringLiteral("同步推送已取消：已推 %1/%2 首，索引未更新，"
                         "下次推送会补齐。")
              .arg(pushed)
              .arg(totalSongs);
      showStatus(githubSyncStatus_);
      guard.cancelled = true;
      return false;
    }
    if (put.status != 200 && put.status != 201) {
      githubSyncStatus_ =
          QStringLiteral("推送歌曲失败（HTTP %1）：%2（已推 %3/%4 首，"
                         "索引未更新）")
              .arg(put.status)
              .arg(QString::fromUtf8(song.title))
              .arg(pushed)
              .arg(totalSongs);
      showStatus(githubSyncStatus_);
      return false;
    }
    ++pushed;
    updateOpProgress(uiTr(QStringLiteral("qt.progressSyncSong"))
                         .arg(songIndex)
                         .arg(totalSongs)
                         .arg(QString::fromUtf8(song.title)),
                     songIndex, totalSongs);
  }
  if (token->isCancelled()) {
    githubSyncStatus_ =
        QStringLiteral("同步推送已取消：已推 %1/%2 首，索引未更新。")
            .arg(pushed)
            .arg(totalSongs);
    showStatus(githubSyncStatus_);
    guard.cancelled = true;
    return false;
  }
  updateOpProgress(uiTr(QStringLiteral("qt.progressSyncing"))
                       .arg(QStringLiteral("GitHub")));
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
  if (put.cancelled || token->isCancelled()) {
    githubSyncStatus_ = uiTr(QStringLiteral("qt.progressCancelled"));
    showStatus(githubSyncStatus_);
    guard.cancelled = true;
    return false;
  }
  if (put.status != 200 && put.status != 201) {
    githubSyncStatus_ =
        QStringLiteral("推送索引失败（HTTP %1，已推 %2 首）。")
            .arg(put.status)
            .arg(pushed);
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
  if (githubOpInFlight_) return false;
  githubOpInFlight_ = true;
  struct InFlightReset { bool* f; ~InFlightReset() { *f = false; } }
      inFlight{&githubOpInFlight_};
  OpProgressGuard guard{this, false, QString()};
  guard.token = beginOpProgress(uiTr(QStringLiteral("qt.progressSyncing"))
                                    .arg(QStringLiteral("GitHub")));
  const OpToken token = guard.token;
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
  if (idx.cancelled || token->isCancelled()) {
    githubSyncStatus_ = uiTr(QStringLiteral("qt.progressCancelled"));
    showStatus(githubSyncStatus_);
    guard.cancelled = true;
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
  int entryIndex = 0, failedPulls = 0;
  QStringList failedTitles;
  for (const auto& e : entries) {
    ++entryIndex;
    if (token->isCancelled()) {
      // 取消不合并半截结果，本地歌库保持原样。
      githubSyncStatus_ =
          QStringLiteral("同步拉取已取消：已查 %1/%2 首，未合并，"
                         "本地歌库未改动。")
              .arg(entryIndex - 1)
              .arg((int)entries.size());
      showStatus(githubSyncStatus_);
      guard.cancelled = true;
      return false;
    }
    updateOpProgress(uiTr(QStringLiteral("qt.progressSyncSong"))
                         .arg(entryIndex)
                         .arg((int)entries.size())
                         .arg(QString::fromUtf8(e.title)),
                     entryIndex - 1, (int)entries.size());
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
    if (r.cancelled || token->isCancelled()) {
      githubSyncStatus_ =
          QStringLiteral("同步拉取已取消：未合并，本地歌库未改动。");
      showStatus(githubSyncStatus_);
      guard.cancelled = true;
      return false;
    }
    if (r.status != 200) {
      ++failedPulls;  // 失败如实计数，不再静默跳过（审计 L10）
      failedTitles << QString::fromUtf8(e.title);
      continue;
    }
    auto f = lyriccore::parseGithubContentsFile(r.body.toStdString());
    auto song = lyriccore::parseSongSyncFile(f.content);
    if (song) remote.songs.push_back(*song);
    else {
      ++failedPulls;
      failedTitles << QString::fromUtf8(e.title);
    }
  }
  // 冲突保留双方、删除不同步（core mergeSharedLibrary 口径）
  auto result = lyriccore::mergeSharedLibrary(library_, remote);
  library_ = lyriccore::normalizeLibrary(library_);
  refreshLibraryUi();
  scheduleAutoSave();
  githubSyncStatus_ =
      QStringLiteral("同步拉取完成：新增 %1、冲突保留双方 %2、未变 %3%4。")
          .arg(result.added)
          .arg(result.conflicts)
          .arg(result.unchanged)
          .arg(failedPulls
                   ? QStringLiteral("，%1 首拉取失败（%2）")
                         .arg(failedPulls)
                         .arg(failedTitles.join(QStringLiteral("、")))
                   : QString());
  showStatus(githubSyncStatus_);
  guard.ok = true;
  return true;
}

QDialog* MainWindow::createGithubSyncDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("githubSyncDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.ghSyncTitle")));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  loadGithubSettings(this, &ghOwner_, &ghRepo_, &ghPat_, settingsDir_);
  auto* note = new QLabel(uiTr(QStringLiteral("qt.ghSyncNote")), dialog);
  note->setWordWrap(true);
  layout->addWidget(note);
  auto* ownerEdit = new QLineEdit(ghOwner_, dialog);
  ownerEdit->setObjectName(QStringLiteral("ghOwnerEdit"));
  ownerEdit->setPlaceholderText(uiTr(QStringLiteral("qt.ghOwnerPh")));
  auto* repoEdit = new QLineEdit(ghRepo_, dialog);
  repoEdit->setObjectName(QStringLiteral("ghRepoEdit"));
  repoEdit->setPlaceholderText(uiTr(QStringLiteral("qt.ghRepoPh")));
  auto* patEdit = new QLineEdit(dialog);
  patEdit->setObjectName(QStringLiteral("ghPatEdit"));
  patEdit->setEchoMode(QLineEdit::Password);
  patEdit->setPlaceholderText(
      ghPat_.isEmpty() ? uiTr(QStringLiteral("qt.ghPatPh"))
                       : uiTr(QStringLiteral("qt.ghPatSavedPh")));
  layout->addWidget(ownerEdit);
  layout->addWidget(repoEdit);
  layout->addWidget(patEdit);
  auto* status = new QLabel(dynTr(githubSyncStatus_), dialog);
  status->setObjectName(QStringLiteral("ghSyncStatus"));
  status->setWordWrap(true);
  layout->addWidget(status);
  auto* row = new QHBoxLayout();
  auto opBtns = std::make_shared<QList<QPushButton*>>();
  auto* opCancelBtn = new QPushButton(
      uiTr(QStringLiteral("button.cancel")), dialog);
  opCancelBtn->setObjectName(QStringLiteral("ghOpCancelBtn"));
  opCancelBtn->setVisible(false);
  connect(opCancelBtn, &QPushButton::clicked, this,
          [this] { requestOpCancel(); });
  auto mk = [&, opBtns, opCancelBtn](const char* name,
                                     const QString& label, auto fn) {
    auto* b = new QPushButton(label, dialog);
    b->setObjectName(QLatin1String(name));
    opBtns->append(b);
    connect(b, &QPushButton::clicked, this,
            [this, fn, status, ownerEdit, repoEdit, patEdit, opBtns,
             opCancelBtn] {
              if (githubOpInFlight_) return;
              saveGithubSyncSettings(ownerEdit->text(), repoEdit->text(),
                                     patEdit->text());
              patEdit->clear();
              // 同步期间禁用全部操作钮防重入，阶段行+取消在对话框内
              // （模态时状态栏点不到，审计 L2/L11）。
              for (auto* btn : *opBtns) btn->setEnabled(false);
              opCancelBtn->setVisible(true);
              status->setText(uiTr(QStringLiteral("qt.progressSyncing"))
                                  .arg(QStringLiteral("GitHub")));
              fn();
              for (auto* btn : *opBtns) btn->setEnabled(true);
              opCancelBtn->setVisible(false);
              status->setText(dynTr(githubSyncStatus_));
            });
    row->addWidget(b);
  };
  mk("ghCreateRepoBtn", uiTr(QStringLiteral("qt.ghCreateRepoBtn")),
     [this] { githubCreateRepo(); });
  mk("ghPushBtn", uiTr(QStringLiteral("qt.ghPushBtn")), [this] { githubSyncPush(); });
  mk("ghPullBtn", uiTr(QStringLiteral("qt.ghPullBtn")), [this] { githubSyncPull(); });
  auto* clearPatBtn = new QPushButton(uiTr(QStringLiteral("qt.ghClearPatBtn")), dialog);
  clearPatBtn->setObjectName(QStringLiteral("ghClearPatBtn"));
  connect(clearPatBtn, &QPushButton::clicked, this,
          [this, status, patEdit] {
            clearGithubPat();
            patEdit->clear();
            patEdit->setPlaceholderText(
                uiTr(QStringLiteral("qt.ghPatPh")));
            status->setText(dynTr(githubSyncStatus_));
          });
  row->addWidget(clearPatBtn);
  auto* closeBtn = new QPushButton(uiTr(QStringLiteral("qt.closeBtn")), dialog);
  closeBtn->setObjectName(QStringLiteral("dialogClose"));  // ❓残留补测：与其它对话框关闭钮统一命名接入
  connect(closeBtn, &QPushButton::clicked, dialog, [this, dialog] {
    if (!githubOpInFlight_) dialog->accept();  // 同步中不许关窗悬空
  });
  opBtns->append(closeBtn);
  row->addWidget(opCancelBtn);
  row->addWidget(closeBtn);
  layout->addLayout(row);
  dialog->resize(520, 340);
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
      const OpToken token =
          beginOpProgress(uiTr(QStringLiteral("qt.progressUsage")));
      SyncHttpResult r = syncHttp(QStringLiteral("GET"), url, QByteArray());
      endOpFrame(token,
                 (r.cancelled || token->isCancelled())
                     ? OpOutcome::Cancelled
                     : (r.status >= 200 && r.status < 300)
                           ? OpOutcome::Ok
                           : OpOutcome::Fail,
                 QString());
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
  // 构造只显本地估算（旧实现构造时同步查服务端，打开先冻一下，
  // 审计 L12）；对话框真正打开后自动刷新服务端用量。
  auto* label = new QLabel(enzonicUsageSummaryText(false), dialog);
  label->setObjectName(QStringLiteral("enzonicUsageLabel"));
  label->setWordWrap(true);
  layout->addWidget(label);
  auto* row = new QHBoxLayout();
  auto* refreshBtn =
      new QPushButton(uiTr(QStringLiteral("qt.enzonicUsageRefresh")), dialog);
  refreshBtn->setObjectName(QStringLiteral("enzonicUsageRefreshBtn"));
  auto* opCancelBtn = new QPushButton(
      uiTr(QStringLiteral("button.cancel")), dialog);
  opCancelBtn->setObjectName(QStringLiteral("enzonicUsageCancelBtn"));
  opCancelBtn->setVisible(false);
  connect(opCancelBtn, &QPushButton::clicked, this,
          [this] { requestOpCancel(); });
  auto* closeBtn =
      new QPushButton(uiTr(QStringLiteral("qt.closeBtn")), dialog);
  closeBtn->setObjectName(QStringLiteral("enzonicUsageCloseBtn"));
  auto usageBusy = std::make_shared<bool>(false);
  auto refreshUsage = [this, label, refreshBtn, closeBtn, opCancelBtn,
                       usageBusy] {
    if (*usageBusy) return;
    *usageBusy = true;
    refreshBtn->setEnabled(false);
    closeBtn->setEnabled(false);
    opCancelBtn->setVisible(true);
    label->setText(enzonicUsageSummaryText(true));
    *usageBusy = false;
    refreshBtn->setEnabled(true);
    closeBtn->setEnabled(true);
    opCancelBtn->setVisible(false);
  };
  connect(refreshBtn, &QPushButton::clicked, this, refreshUsage);
  connect(closeBtn, &QPushButton::clicked, dialog,
          [usageBusy, dialog] {
            if (!*usageBusy) dialog->accept();
          });
  row->addWidget(refreshBtn);
  row->addWidget(opCancelBtn);
  row->addWidget(closeBtn);
  QTimer::singleShot(0, dialog, [dialog, refreshUsage] {
    if (dialog->isVisible()) refreshUsage();  // 打开后才查，不冻构造
  });
  layout->addLayout(row);
  dialog->resize(480, 260);
  return dialog;
}

bool MainWindow::downloadUpdateFile(const QString& url,
                                    const QString& sha256Url,
                                    const QString& destPath) {
  // 选线顺序：GitHub（主）-> Enzonic 备用镜像（用量 >=100% 跳过）->
  // 普鲁文（配置分享才启用）-> 备用模板。
  // P0-D 修三件事：
  // 1) 超时：下载专用通道，无活动超时（默认 30s 无新字节才断，有
  //    进度续期），慢网整包再久也不被整腿截断；状态栏取消按钮可
  //    中止（取消后不换腿、不保存）。
  // 2) 换腿：任一腿失败（网络错误/无活动超时/404/403 限流/5xx/
  //    空包/sha256 不一致）都换下一腿，不再只有网络错误/5xx 才换。
  // 3) 校验随腿走：sha256 依次可从 GitHub 校验地址、镜像同名
  //    .sha256、普鲁文分享内同名 .sha256、备用模板套校验地址取，
  //    任一来源取到即可校验任一腿下到的包（包先下到、校验后取到
  //    时用已下到的包核，不重下）。发布带了校验文件而所有来源都
  //    取不到时仍不保存未校验包，如实报错；发布没带校验文件时
  //    保存但文案明说未校验，不冒充校验通过。
  lastDownloadRoute_.clear();
  // 资产名取目标文件名：生产流程 downloadUpdateTo 的目标名即发布
  // 资产名，镜像/普鲁文/校验文件都按此名查（既有口径不变）。
  if (downloadInFlight_) return false;  // 防连点重复下载
  downloadInFlight_ = true;
  struct InFlightReset { bool* f; ~InFlightReset() { *f = false; } }
      inFlight{&downloadInFlight_};
  const QString assetName = QFileInfo(destPath).fileName();
  OpProgressGuard guard{this, false, QString()};
  guard.token = beginOpProgress(uiTr(QStringLiteral("qt.progressDownloading"))
                                    .arg(assetName));
  const OpToken token = guard.token;
  int inactivityMs = 30000;
  {
    bool ok = false;
    const int v =
        qEnvironmentVariableIntValue("LYRICTOOL_DOWNLOAD_INACTIVITY_MS",
                                     &ok);
    if (ok && v >= 200) inactivityMs = v;  // 测试注入短无活动超时
  }
  struct DlState {
    bool cancelled = false;
    // N2：QPointer 防竞态——reply 被 deleteLater/销毁后自动变空，
    // abort 钩子不再碰悬垂指针。
    QPointer<QNetworkReply> current;
  };
  auto state = std::make_shared<DlState>();
  auto* cancelBtn =
      new QPushButton(uiTr(QStringLiteral("button.cancel")), this);
  cancelBtn->setObjectName(QStringLiteral("updateDownloadCancelBtn"));
  statusBar()->addPermanentWidget(cancelBtn);
  // 专用取消钮与状态栏通用取消同走令牌：令牌 abort 钩子中止
  // 在途 reply 并置 state（普鲁文/用量等 syncHttp 腿由 syncHttp
  // 自己的令牌钩子中止；钩子被 syncHttp 覆盖期间 state 仍置位，
  // 各腿返回后查 state/token 不再换腿）。
  token->setAbort([state] {
    state->cancelled = true;
    if (state->current) {
      QNetworkReply* reply = state->current.data();
      QMetaObject::invokeMethod(reply, [reply] { reply->abort(); },
                                Qt::QueuedConnection);
    }
  });
  QPointer<MainWindow> selfPtr(this);  // B4 判空
  connect(cancelBtn, &QPushButton::clicked, this,
          [selfPtr] { if (selfPtr) selfPtr->requestOpCancel(); });
  struct CancelBtnGuard {
    QPushButton* b;
    ~CancelBtnGuard() {
      if (b) {
        b->hide();
        b->deleteLater();
      }
    }
  } cancelGuard{cancelBtn};

  // N2：落盘上限 512MB（更新包 66-92MB，防恶意/异常源无限写盘）；
  // 小请求（校验文件等）内存上限 16MB。
  constexpr qint64 kMaxPackageBytes = 512LL * 1024 * 1024;
  constexpr qint64 kMaxSmallBodyBytes = 16LL * 1024 * 1024;
  // 下载专用通道：无活动超时 + 进度续期 + 可取消。showProgress 时
  // 更新字节进度/速度；校验文件等小请求不劫持进度条。
  auto downloadLeg = [this, state, inactivityMs, token](
                         const QString& u,
                         const std::map<QString, QString>& headers,
                         bool showProgress) -> SyncHttpResult {
    SyncHttpResult out;
    if (state->cancelled) return out;
    if (u.trimmed().isEmpty()) {
      out.networkError = true;
      return out;
    }
    if (!updateNam_) {
      updateNam_ = new QNetworkAccessManager(this);
      NetworkWatch::instance().registerManager(updateNam_);
    }
    NetworkWatch::instance().checkBeforeRequest();
    QNetworkRequest request{QUrl(u)};
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("ProPagesTool/") + appVersion());
    for (const auto& [k, v] : headers)
      request.setRawHeader(k.toUtf8(), v.toUtf8());
    request.setTransferTimeout(inactivityMs);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* reply = updateNam_->get(request);
    state->current = reply;
    // 每腿重设 abort 钩子：syncHttp 腿（普鲁文/用量）会覆盖并
    // 清除令牌钩子，不重设则本腿取消只能等腿结束。
    token->setAbort([state] {
      state->cancelled = true;
      if (state->current) {
        QNetworkReply* r = state->current.data();
        QMetaObject::invokeMethod(r, [r] { r->abort(); },
                                  Qt::QueuedConnection);
      }
    });
    bool timedOut = false;
    QElapsedTimer dlTimer;
    dlTimer.start();
    QTimer watchdog;
    watchdog.setSingleShot(true);
    connect(&watchdog, &QTimer::timeout, reply, [&] {
      timedOut = true;
      reply->abort();
    });
    // 有新字节就续期：慢速但持续传输不算超时，停滞才断。
    bool tooLarge = false;
    connect(reply, &QNetworkReply::readyRead, &watchdog, [&] {
      watchdog.start(inactivityMs);
      if (reply->bytesAvailable() > kMaxSmallBodyBytes) {
        tooLarge = true;
        reply->abort();
      }
    });
    qint64 lastReceived = -1;
    connect(reply, &QNetworkReply::downloadProgress, this,
            [&](qint64 received, qint64 total) {
              if (received != lastReceived) {
                lastReceived = received;
                watchdog.start(inactivityMs);
              }
              if (!showProgress || received <= 0) return;
              const double secs = qMax(0.001, dlTimer.elapsed() / 1000.0);
              const double mbps = received / secs / 1e6;
              // 真字节进度写本下载帧（嵌套用量帧不被劫持）。
              for (auto& f : opStack_) {
                if (f.token != token) continue;
                f.speed = uiTr(QStringLiteral("qt.progressSpeed"))
                              .arg(QString::number(received / 1e6, 'f', 1),
                                   total > 0
                                       ? QString::number(total / 1e6, 'f', 1)
                                       : QStringLiteral("?"),
                                   QString::number(mbps, 'f', 2));
                if (total > 0) {
                  f.done = (int)qMin<qint64>(100, received * 100 / total);
                  f.total = 100;
                }
                if (&f == &opStack_.back()) {
                  syncOpMirror();
                  applyOpFrameToUi();
                }
                break;
              }
            });
    watchdog.start(inactivityMs);
    QEventLoop loop;
    connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    watchdog.stop();
    state->current = nullptr;
    out.status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    out.timeout = timedOut;
    out.networkError = tooLarge ||
                       (!timedOut && !state->cancelled &&
                        reply->error() != QNetworkReply::NoError &&
                        out.status < 400);
    out.body = (timedOut || state->cancelled || tooLarge)
                   ? QByteArray()
                   : reply->readAll();
    for (const auto& pair : reply->rawHeaderPairs())
      out.headers.insert(QString::fromLatin1(pair.first).toLower(),
                         QString::fromLatin1(pair.second));
    reply->disconnect();  // 防 deleteLater 前残余信号碰已失效捕获
    reply->deleteLater();
    return out;
  };


  // 批B：更新包流式落盘 + 增量 SHA256。旧实现整包进内存
  // QByteArray（66-92MB 包 + stash 副本，低内存机易爆）；现
  // readyRead 分块写 .part 并同步喂哈希，内存恒定一块。校验
  // 文件等小请求仍走上面的 downloadLeg。
  struct PkgDownload {
    SyncHttpResult result;  // body 恒空（包在文件里）
    QString path;           // 成功时为落盘的 .part 路径
    QString sha256;         // 增量计算的整包哈希（小写 hex）
    qint64 bytes = 0;
  };
  auto downloadLegToFile =
      [this, state, inactivityMs, token](
          const QString& u,
          const std::map<QString, QString>& headers,
          const QString& partPath) -> PkgDownload {
    PkgDownload out;
    if (state->cancelled) return out;
    if (u.trimmed().isEmpty()) {
      out.result.networkError = true;
      return out;
    }
    QFile file(partPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      out.result.networkError = true;  // 写不进盘：换腿也无用但如实失败
      return out;
    }
    if (!updateNam_) {
      updateNam_ = new QNetworkAccessManager(this);
      NetworkWatch::instance().registerManager(updateNam_);
    }
    NetworkWatch::instance().checkBeforeRequest();
    QNetworkRequest request{QUrl(u)};
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("ProPagesTool/") + appVersion());
    for (const auto& [k, v] : headers)
      request.setRawHeader(k.toUtf8(), v.toUtf8());
    request.setTransferTimeout(inactivityMs);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* reply = updateNam_->get(request);
    state->current = reply;
    token->setAbort([state] {
      state->cancelled = true;
      if (state->current) {
        QNetworkReply* r = state->current.data();
        QMetaObject::invokeMethod(r, [r] { r->abort(); },
                                  Qt::QueuedConnection);
      }
    });
    bool timedOut = false;
    bool writeFailed = false;
    bool tooLarge = false;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 written = 0;
    auto drain = [&] {
      while (!writeFailed && reply->bytesAvailable() > 0) {
        const QByteArray chunk = reply->read(256 * 1024);
        if (chunk.isEmpty()) break;
        if (written + chunk.size() > kMaxPackageBytes) {
          tooLarge = true;  // 超 512MB 上限：中止并丢弃 .part
          reply->abort();
          break;
        }
        hash.addData(chunk);
        if (file.write(chunk) != chunk.size()) {
          writeFailed = true;
          reply->abort();
          break;
        }
        written += chunk.size();
      }
    };
    QElapsedTimer dlTimer;
    dlTimer.start();
    QTimer watchdog;
    watchdog.setSingleShot(true);
    connect(&watchdog, &QTimer::timeout, reply, [&] {
      timedOut = true;
      reply->abort();
    });
    connect(reply, &QNetworkReply::readyRead, &watchdog, [&] {
      watchdog.start(inactivityMs);  // 有新字节续期，同 downloadLeg
      drain();
    });
    qint64 lastReceived = -1;
    connect(reply, &QNetworkReply::downloadProgress, this,
            [&](qint64 received, qint64 total) {
              if (received != lastReceived) {
                lastReceived = received;
                watchdog.start(inactivityMs);
              }
              if (received <= 0) return;
              const double secs = qMax(0.001, dlTimer.elapsed() / 1000.0);
              const double mbps = received / secs / 1e6;
              for (auto& f : opStack_) {
                if (f.token != token) continue;
                f.speed = uiTr(QStringLiteral("qt.progressSpeed"))
                              .arg(QString::number(received / 1e6, 'f', 1),
                                   total > 0
                                       ? QString::number(total / 1e6, 'f', 1)
                                       : QStringLiteral("?"),
                                   QString::number(mbps, 'f', 2));
                if (total > 0) {
                  f.done = (int)qMin<qint64>(100, received * 100 / total);
                  f.total = 100;
                }
                if (&f == &opStack_.back()) {
                  syncOpMirror();
                  applyOpFrameToUi();
                }
                break;
              }
            });
    watchdog.start(inactivityMs);
    QEventLoop loop;
    connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    watchdog.stop();
    state->current = nullptr;
    if (!timedOut && !state->cancelled && !writeFailed && !tooLarge) drain();
    const bool flushed = file.flush();
    file.close();
    out.result.status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    out.result.timeout = timedOut;
    out.result.networkError =
        tooLarge || writeFailed || !flushed ||
        (!timedOut && !state->cancelled &&
         reply->error() != QNetworkReply::NoError &&
         out.result.status < 400);
    for (const auto& pair : reply->rawHeaderPairs())
      out.result.headers.insert(QString::fromLatin1(pair.first).toLower(),
                                QString::fromLatin1(pair.second));
    reply->disconnect();
    reply->deleteLater();
    // Content-Length 对账：声明长度与落盘字节不符 = 截断包，丢弃。
    bool lengthOk = true;
    const QString encoding =
        out.result.headers.value(QStringLiteral("content-encoding"))
            .trimmed()
            .toLower();
    const QString declared =
        (encoding.isEmpty() || encoding == QStringLiteral("identity"))
            ? out.result.headers.value(QStringLiteral("content-length"))
            : QString();  // 压缩传输时声明长度与解压后字节不可比
    if (!declared.isEmpty()) {
      bool parsed = false;
      const qint64 expected = declared.toLongLong(&parsed);
      if (parsed && expected >= 0 && expected != written) lengthOk = false;
    }
    if (timedOut || state->cancelled || writeFailed || tooLarge ||
        !flushed ||
        !lengthOk || out.result.status < 200 ||
        out.result.status >= 300 || written == 0) {
      QFile::remove(partPath);  // 半截/错误包不留 .part 冒充
      if (!lengthOk && !timedOut && !state->cancelled)
        out.result.networkError = true;
      return out;
    }
    out.path = partPath;
    out.sha256 = QString::fromLatin1(hash.result().toHex());
    out.bytes = written;
    return out;
  };

  const bool shaExpected = !sha256Url.trimmed().isEmpty();
  QString expectedSha;
  bool shaMismatchSeen = false;
  auto tryFetchSha = [&](const QString& shaUrl,
                         const std::map<QString, QString>& headers =
                             std::map<QString, QString>{}) {
    if (!shaExpected || !expectedSha.isEmpty() ||
        shaUrl.trimmed().isEmpty() || state->cancelled)
      return;
    const SyncHttpResult sr = downloadLeg(shaUrl, headers, false);
    if (sr.status >= 200 && sr.status < 300 && !sr.body.isEmpty()) {
      const QString parsed = QString::fromUtf8(
          lyriccore::parseSha256File(sr.body.toStdString(),
                                     assetName.toStdString()));
      if (!parsed.isEmpty()) expectedSha = parsed;
    }
  };
  // 流式增量哈希与期望值比对（不再整包进内存算哈希）。
  auto shaMatches = [&](const QString& actualHex) {
    return !expectedSha.isEmpty() && !actualHex.isEmpty() &&
           actualHex.compare(expectedSha, Qt::CaseInsensitive) == 0;
  };
  // 镜像/备用地址先算好（只算不请求；镜像腿仍受用量检查把关）。
  const QString mirrorUrl = QString::fromUtf8(lyriccore::enzonicMirrorUrl(
      enzonicMirrorConfig().toStdString(), assetName.toStdString(),
      url.toStdString()));
  auto appendShaSuffix = [](QString u) {
    const int q = u.indexOf(QLatin1Char('?'));
    if (q >= 0)
      u.insert(q, QStringLiteral(".sha256"));
    else
      u += QStringLiteral(".sha256");
    return u;
  };
  QString backupTempl =
      qEnvironmentVariable("LYRICTOOL_UPDATE_BACKUP_DOWNLOAD").trimmed();
  if (backupTempl.isEmpty()) {
    QSettings st(settingsDirOf(settingsDir_) +
                     QStringLiteral("/settings.ini"),
                 QSettings::IniFormat);
    backupTempl =
        st.value(QStringLiteral("tqQtUpdateBackupDownload"))
            .toString()
            .trimmed();
  }
  auto backupUrlFor = [&](const QString& orig) {
    return backupTempl.isEmpty()
               ? QString()
               : backupTempl.arg(QString::fromUtf8(
                     QUrl::toPercentEncoding(orig)));
  };

  SyncHttpResult r;  // 成功包或最后一腿失败（body 恒空，包在文件里）
  QString usageNote;
  // 流式落盘的临时文件：本腿 .part；包已下到但当时无校验值可核
  // 时改名 .stash.part 留着（只留路径+增量哈希，不留内存副本）。
  const QString partPath = destPath + QStringLiteral(".part");
  const QString stashPath = destPath + QStringLiteral(".stash.part");
  QDir().mkpath(QFileInfo(destPath).absolutePath());
  QFile::remove(partPath);   // 清上次崩溃/取消残留
  QFile::remove(stashPath);
  struct StashedPkg {
    QString path;
    QString sha256;
    QString route;
    qint64 bytes = 0;
  };
  StashedPkg stash;
  QString successPath;  // 已校验（或无校验要求）包的临时路径
  qint64 lastAttemptBytes = 0;
  auto attemptLeg = [&](const QString& route, const QString& routeLabel,
                        const QString& pkgUrl, const QString& shaUrl,
                        const std::map<QString, QString>& headers =
                            std::map<QString, QString>{}) -> bool {
    lastAttemptBytes = 0;
    if (state->cancelled || token->isCancelled()) {
      state->cancelled = true;
      return false;
    }
    for (auto& f : opStack_)
      if (f.token == token) f.speed.clear();
    updateOpProgress(uiTr(QStringLiteral("qt.progressDownloadingRoute"))
                         .arg(routeLabel));
    tryFetchSha(shaUrl, headers);
    if (state->cancelled) return false;
    if (!stash.path.isEmpty() && shaExpected && !expectedSha.isEmpty()) {
      if (shaMatches(stash.sha256)) {
        r = SyncHttpResult{200, QByteArray(), false, false};
        successPath = stash.path;
        lastDownloadRoute_ = stash.route;
        stash = StashedPkg{};
        return true;  // 先前腿的包已核过，不重下
      }
      shaMismatchSeen = true;  // 已证伪，丢弃后下本腿的包
      QFile::remove(stash.path);
      stash = StashedPkg{};
    }
    const PkgDownload leg = downloadLegToFile(pkgUrl, headers, partPath);
    if (state->cancelled) return false;
    if (leg.path.isEmpty()) {
      r = leg.result;  // 404/403 限流/5xx/网络/超时一律换下一腿
      return false;
    }
    lastAttemptBytes = leg.bytes;
    if (shaExpected && expectedSha.isEmpty()) {
      // 本腿校验没取到，再试 GitHub 原校验地址（瞬时失败可恢复）；
      // 镜像/备用校验随各自腿取，不绕过用量/配置把关。
      tryFetchSha(sha256Url);
      if (state->cancelled) return false;
    }
    if (shaExpected && expectedSha.isEmpty()) {
      if (stash.path.isEmpty() && QFile::rename(partPath, stashPath)) {
        stash = StashedPkg{stashPath, leg.sha256, route, leg.bytes};
      } else {
        QFile::remove(partPath);  // 已有 stash（或改名失败）丢本腿副本
      }
      r = leg.result;
      return false;  // 继续下一腿找校验来源（或下到可核的包）
    }
    if (shaExpected && !shaMatches(leg.sha256)) {
      shaMismatchSeen = true;
      QFile::remove(partPath);
      r = SyncHttpResult{502, QByteArray(), false, false};
      lastDownloadRoute_.clear();
      return false;
    }
    r = leg.result;
    successPath = partPath;
    lastDownloadRoute_ = route;
    return true;
  };

  bool ok = attemptLeg(QStringLiteral("github"), QStringLiteral("GitHub"),
                       url, sha256Url);
  if (!ok && !state->cancelled && !mirrorUrl.isEmpty()) {
    // Enzonic 备用镜像腿：先查用量，>=100% 跳过本腿切其它线路，
    // 80/90/95 提醒附在结果状态里。
    const lyriccore::EnzonicUsage usage = enzonicUsage(true);
    if (!state->cancelled) {
      if (usage.exhausted) {
        usageNote = uiTr(QStringLiteral("qt.enzonicUsageExhausted"));
      } else {
        if (usage.alertLevel > 0)
          usageNote = uiTr(QStringLiteral("qt.enzonicUsageAlert"))
                          .arg(usage.alertLevel);
        ok = attemptLeg(QStringLiteral("enzonic"),
                        uiTr(QStringLiteral("qt.routeBackup")), mirrorUrl,
                        mirrorUrl.endsWith(QStringLiteral("/download"))
                            ? mirrorUrl + QLatin1Char('/') +
                                  QString::fromLatin1(
                                      QUrl::toPercentEncoding(assetName)) +
                                  QStringLiteral(".sha256")
                            : appendShaSuffix(mirrorUrl));
        if (lastAttemptBytes > 0)
          recordEnzonicLocalBytes(lastAttemptBytes);  // 流量已发生
      }
    }
  }
  if (!ok && !state->cancelled) {
    // 普鲁文腿：分享 id 经配置（setter/env/QSettings），默认未配置
    // 跳过；Qt 包不与 Electron 包混放同一分享，故不写死分享 id。
    lyriccore::PluwenConfig pcfg;
    pcfg.base = pluwenBase_.trimmed().isEmpty()
                    ? pcfg.base
                    : pluwenBase_.trimmed().toStdString();
    pcfg.shareId = pluwenShareId_.trimmed().toStdString();
    if (pcfg.shareId.empty()) {
      pcfg.shareId = qEnvironmentVariable("LYRICTOOL_PLUWEN_SHARE_ID")
                         .trimmed()
                         .toStdString();
      const QString envBase =
          qEnvironmentVariable("LYRICTOOL_PLUWEN_BASE").trimmed();
      if (!envBase.isEmpty()) pcfg.base = envBase.toStdString();
    }
    if (pcfg.shareId.empty()) {
      QSettings st(settingsDirOf(settingsDir_) +
                       QStringLiteral("/settings.ini"),
                   QSettings::IniFormat);
      pcfg.shareId = st.value(QStringLiteral("tqQtPluwenShareId"))
                         .toString()
                         .trimmed()
                         .toStdString();
      const QString cfgBase =
          st.value(QStringLiteral("tqQtPluwenBase")).toString().trimmed();
      if (!cfgBase.isEmpty()) pcfg.base = cfgBase.toStdString();
    }
    if (!pcfg.shareId.empty()) {
      const SyncHttpResult tr = syncHttp(
          QStringLiteral("POST"),
          QString::fromUtf8(lyriccore::pluwenTokenUrl(pcfg)),
          QByteArrayLiteral("{\"password\":\"\"}"));
      const std::string token =
          lyriccore::parsePluwenToken(tr.body.toStdString());
      if (!token.empty() && !state->cancelled) {
        const std::map<QString, QString> cookie{
            {QStringLiteral("Cookie"),
             QString::fromUtf8(
                 lyriccore::pluwenCookieHeader(pcfg, token))}};
        const SyncHttpResult sr = syncHttp(
            QStringLiteral("GET"),
            QString::fromUtf8(lyriccore::pluwenShareUrl(pcfg)),
            QByteArray(), QString(), cookie);
        const std::string fileId = lyriccore::parsePluwenFileId(
            sr.body.toStdString(), assetName.toStdString());
        if (!fileId.empty()) {
          const std::string shaFileId = lyriccore::parsePluwenFileId(
              sr.body.toStdString(),
              (assetName + QStringLiteral(".sha256")).toStdString());
          ok = attemptLeg(
              QStringLiteral("pluwen"), uiTr(QStringLiteral("qt.pluwenName")),
              QString::fromUtf8(lyriccore::pluwenFileUrl(pcfg, fileId)),
              shaFileId.empty()
                  ? QString()
                  : QString::fromUtf8(
                        lyriccore::pluwenFileUrl(pcfg, shaFileId)),
              cookie);
        }
      }
    }
  }
  if (!ok && !state->cancelled && !backupTempl.isEmpty())
    ok = attemptLeg(QStringLiteral("backup"),
                    uiTr(QStringLiteral("qt.routeBackup")),
                    backupUrlFor(url), backupUrlFor(sha256Url));
  if (!ok && !state->cancelled && !stash.path.isEmpty()) {
    // 收尾再试一次原校验地址（瞬时失败），取到即可核已下到的包。
    tryFetchSha(sha256Url);
    if (!expectedSha.isEmpty() && shaMatches(stash.sha256)) {
      r = SyncHttpResult{200, QByteArray(), false, false};
      successPath = stash.path;
      lastDownloadRoute_ = stash.route;
      stash = StashedPkg{};
      ok = true;
    } else if (!expectedSha.isEmpty()) {
      shaMismatchSeen = true;
    }
  }
  if (state->cancelled || token->isCancelled()) {
    QFile::remove(partPath);
    QFile::remove(stashPath);
    showStatus(QStringLiteral("更新下载已取消，未保存更新包。"));
    guard.cancelled = true;
    return false;
  }
  // 校验阶段无真实分母：忙碌动画，不报假 95%（审计 L1）。
  updateOpProgress(uiTr(QStringLiteral("qt.progressVerifying")));
  if (!ok) {
    const bool stashUnverified =
        !stash.path.isEmpty() && shaExpected && expectedSha.isEmpty();
    QFile::remove(partPath);
    QFile::remove(stashPath);
    if (stashUnverified)
      showStatus(QStringLiteral(
          "更新包已下载，但各线路校验文件（sha256）均取不到，"
          "未保存未校验的更新包。"));
    else if (shaMismatchSeen)
      showStatus(QStringLiteral(
          "更新包校验不通过（sha256 不一致），各线路均未通过，已丢弃。"));
    else
      showStatus(
          QStringLiteral("更新下载失败（HTTP %1）。").arg(r.status));
    return false;
  }
  // 包已流式落盘在 .part/.stash.part 并增量算过哈希：改名即
  // 交付，不再整包进内存重写一遍。另一临时文件一并清掉。
  if (successPath.isEmpty() || !QFile::exists(successPath)) {
    QFile::remove(partPath);
    QFile::remove(stashPath);
    showStatus(QStringLiteral("更新包无法写入：%1").arg(destPath));
    return false;
  }
  if (QFile::exists(destPath)) QFile::remove(destPath);
  if (!QFile::rename(successPath, destPath)) {
    QFile::remove(partPath);
    QFile::remove(stashPath);
    showStatus(QStringLiteral("更新包无法写入：%1").arg(destPath));
    return false;
  }
  QFile::remove(partPath);
  QFile::remove(stashPath);
  lastDownloadedUpdate_ = destPath;
  showStatus(
      (shaExpected
           ? QStringLiteral("更新已下载并校验通过（%1 线路）：%2")
           : QStringLiteral(
                 "更新已下载（%1 线路，发布未提供校验文件，未校验）：%2"))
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
void MainWindow::recordFeedbackReceipt(const QString& title, bool submitted) {
  const QString dir = settingsDirOf(settingsDir_);
  QDir().mkpath(dir);
  QSettings st(dir + QStringLiteral("/settings.ini"), QSettings::IniFormat);
  QStringList receipts =
      st.value(QStringLiteral("tqQtFeedbackReceipts")).toStringList();
  receipts.prepend(QDateTime::currentDateTime().toString(
                       QStringLiteral("yyyy-MM-dd HH:mm")) +
                   QStringLiteral(" · ") + title.trimmed() +
                   (submitted
                        ? QStringLiteral(" · 已提交")
                        : QStringLiteral(" · 待提交（浏览器确认后生效）")));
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
  if (feedbackListInFlight_) return false;
  feedbackListInFlight_ = true;
  struct InFlightReset { bool* f; ~InFlightReset() { *f = false; } }
      inFlight{&feedbackListInFlight_};
  OpProgressGuard guard{this, false, QString()};
  guard.token =
      beginOpProgress(uiTr(QStringLiteral("qt.progressFeedbackList")));
  const QString base = stripSlash(
      updateDirectBase_.trimmed().isEmpty()
          ? QStringLiteral("https://api.github.com")
          : updateDirectBase_.trimmed());
  const QString path = QStringLiteral("/repos/") +
                       QString::fromUtf8(lyriccore::defaultUpdateRepo()) +
                       QStringLiteral("/issues?state=all&per_page=30");
  SyncHttpResult r = syncHttp(QStringLiteral("GET"), base + path, QByteArray());
  if (r.cancelled || guard.token->isCancelled()) {
    showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
    guard.cancelled = true;
    return false;
  }
  const bool retryable = r.networkError || r.timeout || r.status >= 500;
  const QString backup = stripSlash(updateBackupBase_.trimmed().isEmpty()
                                        ? updateBackupApiBase()
                                        : updateBackupBase_.trimmed());
  // 备用更新 API 强制 https（localhost 放行）：不合规不发请求，
  // 失败状态里明说，不静默当作无备用。
  const bool backupRejected =
      retryable && !backup.isEmpty() && !isSecureOrLocalBase(backup);
  if (backupRejected)
    qWarning("feedback list: backup API base rejected (https required)");
  if (retryable && !backup.isEmpty() && !backupRejected &&
      r.status != 401 && r.status != 403)
    r = syncHttp(QStringLiteral("GET"), backup + path, QByteArray());
  if (r.cancelled || guard.token->isCancelled()) {
    showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
    guard.cancelled = true;
    return false;
  }
  if (r.status < 200 || r.status >= 300) {
    showStatus(QStringLiteral("反馈列表读取失败（HTTP %1）。%2")
                   .arg(r.status)
                   .arg(backupRejected
                            ? QStringLiteral(
                                  "备用更新地址不是 https，已弃用；"
                                  "请改成 https。")
                            : QString()));
    return false;
  }
  guard.ok = true;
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
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.feedbackListTitle")));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  auto* list = new QListWidget(dialog);
  list->setObjectName(QStringLiteral("feedbackList"));
  auto fill = [this, list] {
    list->clear();
    for (const QString& r : feedbackReceipts())
      list->addItem(dynTr(QStringLiteral("本地回执 · ") + r));
    for (const auto& f : feedbackIssues_)
      list->addItem(QStringLiteral("#%1 [%2] %3")
                        .arg(f.number)
                        .arg(QString::fromUtf8(f.state),
                             QString::fromUtf8(f.title)));
    if (list->count() == 0)
      list->addItem(uiTr(QStringLiteral("qt.feedbackListEmpty")));
  };
  fill();
  layout->addWidget(list);
  auto* row = new QHBoxLayout();
  auto* refreshBtn = new QPushButton(uiTr(QStringLiteral("qt.feedbackRefreshBtn")), dialog);
  refreshBtn->setObjectName(QStringLiteral("feedbackRefreshBtn"));
  auto* opCancelBtn = new QPushButton(
      uiTr(QStringLiteral("button.cancel")), dialog);
  opCancelBtn->setObjectName(QStringLiteral("feedbackListCancelBtn"));
  opCancelBtn->setVisible(false);
  connect(opCancelBtn, &QPushButton::clicked, this,
          [this] { requestOpCancel(); });
  connect(refreshBtn, &QPushButton::clicked, this,
          [this, fill, refreshBtn, opCancelBtn] {
            if (feedbackListInFlight_) return;
            refreshBtn->setEnabled(false);
            opCancelBtn->setVisible(true);
            refreshFeedbackIssues();
            refreshBtn->setEnabled(true);
            opCancelBtn->setVisible(false);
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
  row->addWidget(opCancelBtn);
  auto* closeBtn = new QPushButton(uiTr(QStringLiteral("qt.closeBtn")), dialog);
  closeBtn->setObjectName(QStringLiteral("dialogClose"));  // ❓残留补测：与其它对话框关闭钮统一命名接入
  connect(closeBtn, &QPushButton::clicked, dialog, [this, dialog] {
    if (!feedbackListInFlight_) dialog->accept();
  });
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
  // 批B：先 protect 再写任何设置。钥匙串（DPAPI/Keychain）失败时
  // protect 返回空——旧代码照写空值并报「已保存」，密钥静默丢失/
  // 降级。现明确失败：不写空值、不覆盖旧值、不报已保存。
  const QString keyToStore =
      !cloudApiKey.trimmed().isEmpty()
          ? cloudApiKey.trimmed()
          : readCloudKey(settingsDir_, provider);  // 旧明文借此迁移
  QString protectedKey;
  if (!keyToStore.isEmpty()) {
    protectedKey =
        secretstore::protect(keyToStore, cloudKeyAccount(provider));
    if (protectedKey.isEmpty() ||
        !secretstore::isProtected(protectedKey)) {
      showStatus(QStringLiteral(
          "云端 OCR 密钥未能存入系统钥匙串，未保存（未写明文，"
          "旧设置未改动）。请检查系统钥匙串后重试。"));
      return false;
    }
  }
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
  if (!keyToStore.isEmpty()) {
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
  if (http.cancelled) {
    // 用户取消：不走备用端点；上层导入按令牌丢弃结果。
    r.error = "云端识别已取消。";
    return r;
  }
  const bool retryable =
      http.networkError || http.timeout || http.status >= 500;
  const QString backup =
      ocrSetting(settingsDir_, "tqQtCloudOcrBackupEndpoint");
  if (retryable && !backup.isEmpty() && http.status != 401 &&
      http.status != 403)
    http = syncHttp(QStringLiteral("POST"), backup, body, bearer, headers);
  if (http.cancelled) {
    r.error = "云端识别已取消。";
    return r;
  }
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
  OpProgressGuard guard{this, false, QString()};
  guard.token =
      beginOpProgress(uiTr(QStringLiteral("qt.progressCloudOcrTest")));
  const SyncHttpResult http =
      syncHttp(QStringLiteral("POST"), url, body, bearer, headers);
  if (http.cancelled || guard.token->isCancelled()) {
    guard.cancelled = true;
    result.latencyMs = timer.elapsed();
    result.message = uiTr(QStringLiteral("qt.progressCancelled"));
    result.quota = render("qt.ocrTestQuotaUnknown", {});
    return result;
  }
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
  guard.ok = result.ok;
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
  // 批3B F22：识别认下载目录——先把随包包合并进可写目录，再把
  // 该目录传 core 作 --tessdata-dir（下载包与随包包同目录共存）。
  prepareOcrTessdataDir();
  cfg.tessdataDir = ocrTessdataDir().toUtf8().toStdString();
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
  return uiTr(r.source == lyriccore::OcrEngineSource::Bundled
                  ? QStringLiteral("qt.pdfRendererBundled")
                  : QStringLiteral("qt.pdfRendererPath"))
      .arg(QString::fromUtf8(r.exePath));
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
  auto* opCancelBtn = new QPushButton(
      uiTr(QStringLiteral("button.cancel")), dialog);
  opCancelBtn->setObjectName(QStringLiteral("ocrCloudTestCancelBtn"));
  opCancelBtn->setVisible(false);
  connect(opCancelBtn, &QPushButton::clicked, this,
          [this] { requestOpCancel(); });
  connect(testBtn, &QPushButton::clicked, this,
          [this, dialog, providerCombo, cloudEndpointEdit, cloudModelEdit,
           cloudKeyEdit, testStatus, testBtn, opCancelBtn] {
            testBtn->setEnabled(false);
            opCancelBtn->setVisible(true);
            // 测试期间禁用保存/清密钥/关闭，防关窗后回填悬空控件。
            QList<QPushButton*> others;
            for (const char* name :
                 {"ocrEngineSaveBtn", "ocrCloudClearKeyBtn"})
              if (auto* b = dialog->findChild<QPushButton*>(
                      QLatin1String(name))) {
                others << b;
                b->setEnabled(false);
              }
            testStatus->setText(
                uiTr(QStringLiteral("qt.ocrCloudTestRunning")));
            const CloudOcrTestResult r = testCloudOcrConnection(
                providerCombo->currentData().toString(),
                cloudEndpointEdit->text(), cloudModelEdit->text(),
                cloudKeyEdit->text());
            testStatus->setText(r.message);
            testBtn->setEnabled(true);
            opCancelBtn->setVisible(false);
            for (auto* b : others) b->setEnabled(true);
          });
  row->addWidget(testBtn);
  row->addWidget(opCancelBtn);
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
  closeBtn->setObjectName(QStringLiteral("dialogClose"));  // ❓残留补测：与其它对话框关闭钮统一命名接入
  connect(closeBtn, &QPushButton::clicked, dialog, &QDialog::reject);
  row->addWidget(closeBtn);
  layout->addLayout(row);
  dialog->resize(600, 620);
  return dialog;
}

// ---- OCR 语言包 ----
// 批3B（审计 F22）：下载目录恒为可写设置目录 ocr-tessdata，绝不
// 写随包目录（Win Program Files/Mac .app 内通常只读，旧实现优先
// 随包目录致下载失败或装了识别不认）。识别前 prepare 把随包包
// 合并进可写目录，tesseract --tessdata-dir 只认这一个目录。
QStringList MainWindow::ocrBundledTessdataDirs() const {
  const QString appDir = QCoreApplication::applicationDirPath();
  return {QDir::cleanPath(appDir + QStringLiteral("/ocr/tessdata")),
          QDir::cleanPath(appDir +
                          QStringLiteral("/../Resources/ocr/tessdata"))};
}
QString MainWindow::ocrTessdataDir() const {
  return QDir::cleanPath(settingsDirOf(settingsDir_) +
                         QStringLiteral("/ocr-tessdata"));
}
bool MainWindow::prepareOcrTessdataDir() const {
  const QString dir = ocrTessdataDir();
  if (!QDir().mkpath(dir)) return false;
  bool ok = true;
  for (const QString& bundled : ocrBundledTessdataDirs()) {
    QDir src(bundled);
    if (!src.exists()) continue;
    for (const QFileInfo& fi :
         src.entryInfoList({QStringLiteral("*.traineddata")},
                           QDir::Files)) {
      const QString dst = dir + QLatin1Char('/') + fi.fileName();
      if (QFileInfo(dst).size() > 0) continue;  // 已有（下载版优先）
      // 先拷临时名再改名，半截文件不冒充已安装包。
      const QString tmp = dst + QStringLiteral(".part");
      QFile::remove(tmp);
      if (!QFile::copy(fi.absoluteFilePath(), tmp) ||
          !QFile::rename(tmp, dst)) {
        QFile::remove(tmp);
        ok = false;
      }
    }
  }
  return ok;
}
bool MainWindow::ocrPackInstalled(const QString& code) const {
  // 真实状态：可写下载目录或任一随包目录有非空包文件才算已安装
  // （旧实现只看 ocrTessdataDir 首选目录，随包有包也可能报未装，
  // 下载到兜底目录却报已装但识别不认——两头都不实）。
  QStringList dirs = ocrBundledTessdataDirs();
  dirs << ocrTessdataDir();
  for (const QString& d : dirs)
    if (QFileInfo(d + QLatin1Char('/') + code +
                  QStringLiteral(".traineddata")).size() > 0)
      return true;
  return false;
}
namespace {
// 批B：OCR 语言包钉版 SHA256 强校验。来源：tesseract-ocr/
// tessdata_fast 钉版 commit 87416418657359cb625c412a48b6e1d6d41c29bd
//（与 core ocrPackDownloadUrl / CI fetch_ocr_data.py 同一 commit），
// 2026-12-23 逐包从 raw.githubusercontent.com 该 commit 下载后
// 本地 sha256sum 计算；抽查 chi_tra/vie/eng 的 GitHub API blob
// sha 与本地 git blob sha1 一致，证明下载内容即钉版树内容。
// 升级钉版 commit 时必须同步重算全表，否则下载会被强校验拒绝
// （这是有意的 fail-closed）。
struct OcrPackPin {
  const char* code;
  const char* sha256;
  qint64 bytes;
};
const OcrPackPin kOcrPackPins[] = {
      {"chi_sim", "a5fcb6f0db1e1d6d8522f39db4e848f05984669172e584e8d76b6b3141e1f730", 2469156},
      {"eng", "7d4322bd2a7749724879683fc3912cb542f19906c83bcc1a52132556427170b2", 4113088},
      {"chi_tra", "529c5b5797d64b126065cd55f2bb4c7fd7b15790798091b1ff259941a829330b", 2366642},
      {"jpn", "1f5de9236d2e85f5fdf4b3c500f2d4926f8d9449f28f5394472d9e8d83b91b4d", 2471260},
      {"kor", "6b85e11d9bbf07863b97b3523b1b112844c43e713df8b66418a081fd1060b3b2", 1677415},
      {"ara", "e3206d3dc87fd50c24a0fb9f01838615911d25168f4e64415244b67d2bb3e729", 1432056},
      {"ces", "934bcaf97ef3348413263331131c9fa7f55f30db333c711929c124fb635f7e1b", 3795684},
      {"dan", "acb1fd074487a31d1294fcdfd7d7c673467ffd8aeacb2ccd61ebcbf04eb4e2fa", 2580059},
      {"deu", "19d219bbb6672c869d20a9636c6816a81eb9a71796cb93ebe0cb1530e2cdb22d", 1525436},
      {"ell", "4fba8a0b461038d51f1c20d043d4f2ac38c4e778f1b90830847f7bd8fa3ba726", 1419514},
      {"fin", "61a04cd62b507c3d9ae0e1cda399e6715ebf49dea9df47897c8acdcd3bd3e13c", 7865732},
      {"fra", "ced037562e8c80c13122dece28dd477d399af80911a28791a66a63ac1e3445ca", 1130365},
      {"heb", "11f9e43ab227f786352a50f75c94c2e9906f1baba86d93276da19da7ce0904db", 961404},
      {"hin", "4c73ffc59d497c186b19d1e90f5d721d678ea6b2e277b719bee4e2af12271825", 1122751},
      {"hun", "35067e7cfe102dcdc953f9a758fdfaa6296b17a1ee6d874ee780fa306430b9fb", 5296273},
      {"ind", "69786901da87ab8766c1ea7fbb10b28f2110c14da3f6c8f2735df131fba95d88", 1122661},
      {"ita", "b8f89e1e785118dac4d51ae042c029a64edb5c3ee42ef73027a6d412748d8827", 2701314},
      {"msa", "e41a3e5febfec50c90371eb1cbb17a48b10cad387900e3420b1f134c1b766cba", 1747801},
      {"nld", "ced0e5e046a84c908a6aa7accbef9a232c4a5d9a8276691b81c6ee64d02963f6", 6050296},
      {"nor", "0451eb4f8049ae78196806bf878a389a2f40f1386fe038568cf4441226ba6ef2", 3610079},
      {"pol", "c4476cdbc0e33d898d32345122b7be1cbf85ace15f920f06c7714756e1ef79b2", 4765518},
      {"por", "c4932b937207a9514b7514d518b931a99938c02a28a5a5a553f8599ed58b7deb", 1982756},
      {"rus", "e16e5e036cce1d9ec2b00063cf8b54472625b9e14d893a169e2b0dedeb4df225", 3861738},
      {"spa", "6f2e04d02774a18f01bed44b1111f2cd7f3ba7ac9dc4373cd3f898a40ea6b464", 2294433},
      {"swe", "f7304988d41f833efebcc2d529df54b1903ecebbc3da1faabd19a0fddd4fe586", 4167034},
      {"tha", "294227cc2d1292b0acb28d61d4115c88252b96d466ca90b417cf4cf0c67bf07c", 1072600},
      {"tur", "7393381111e1152420fc4092cb44eef4237580d21b92bf30d7d221aad192c6b7", 4550554},
      {"ukr", "d59e53e2bded32f4445f124b4b00240fcac7e8044c003ab822ccb94f0b3db59b", 3825102},
      {"vie", "79df64caf7bcfb2a27df5042ecb6121e196eada34da774956995747636d5bfa1", 531275},
};
const OcrPackPin* ocrPackPin(const QString& code) {
  for (const auto& pin : kOcrPackPins)
    if (code == QLatin1String(pin.code)) return &pin;
  return nullptr;
}
}  // namespace

bool MainWindow::downloadOcrPack(const QString& code) {
  // 包名白名单（29 包清单）：防 code 含路径分隔符写出下载目录。
  bool known = false;
  for (const auto& pack : lyriccore::ocrLanguagePacks())
    if (code == QString::fromUtf8(pack.code)) known = true;
  if (!known) {
    showStatus(QStringLiteral("未知 OCR 语言包：%1").arg(code));
    return false;
  }
  QString url;
  bool localhostCustomBase = false;
  if (!ocrPackBaseUrl_.trimmed().isEmpty()) {
    // ocrPackBaseUrl 强制 https（localhost 放行）：语言包会被
    // tesseract 解析，明文 http 可被中间人换包。
    if (!isSecureOrLocalBase(ocrPackBaseUrl_.trimmed())) {
      showStatus(QStringLiteral(
          "OCR 语言包地址不是 https，已拒绝下载；请改成 https。"));
      qWarning("ocr pack: base URL rejected (https required)");
      return false;
    }
    localhostCustomBase = isLocalBase(ocrPackBaseUrl_.trimmed());
    url = stripSlash(ocrPackBaseUrl_.trimmed()) + QLatin1Char('/') + code +
          QStringLiteral(".traineddata");
  } else {
    url = QString::fromUtf8(lyriccore::ocrPackDownloadUrl(
        code.toStdString()));
  }
  if (url.isEmpty()) {
    showStatus(QStringLiteral("未知 OCR 语言包：%1").arg(code));
    return false;
  }
  if (ocrPackInFlight_) return false;
  ocrPackInFlight_ = true;
  struct InFlightReset { bool* f; ~InFlightReset() { *f = false; } }
      inFlight{&ocrPackInFlight_};
  OpProgressGuard guard{this, false, QString()};
  guard.token = beginOpProgress(
      uiTr(QStringLiteral("qt.progressOcrPack")).arg(code));
  SyncHttpResult r = syncHttp(QStringLiteral("GET"), url, QByteArray());
  if (r.cancelled || guard.token->isCancelled()) {
    showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
    guard.cancelled = true;
    return false;
  }
  if (r.networkError || r.timeout || r.status < 200 || r.status >= 300 ||
      r.body.size() < 1024) {
    showStatus(QStringLiteral("OCR 语言包下载失败（HTTP %1，%2 字节）。")
                   .arg(r.status)
                   .arg(r.body.size()));
    return false;
  }
  // Content-Length 对账（截断/多余字节都拒）。
  {
    const QString encoding =
        r.headers.value(QStringLiteral("content-encoding"))
            .trimmed()
            .toLower();
    const QString declared =
        (encoding.isEmpty() || encoding == QStringLiteral("identity"))
            ? r.headers.value(QStringLiteral("content-length"))
            : QString();
    bool parsed = false;
    const qint64 expected = declared.toLongLong(&parsed);
    if (!declared.isEmpty() && parsed && expected != r.body.size()) {
      showStatus(QStringLiteral(
          "OCR 语言包下载不完整（声明 %1 字节，实收 %2 字节），已丢弃。")
                     .arg(expected)
                     .arg(r.body.size()));
      return false;
    }
  }
  // 钉版 SHA256 强校验：默认钉版地址与 https 自定义镜像都必须
  // 与钉版表逐字节一致才落盘。唯一例外是 localhost 自定义基址
  // （本机测试假服务端注入，与 https 的 localhost 放行同口径）；
  // 生产路径无此注入点（setter 仅测试用）。
  if (!localhostCustomBase) {
    const OcrPackPin* pin = ocrPackPin(code);
    const QString actual = QString::fromLatin1(
        QCryptographicHash::hash(r.body, QCryptographicHash::Sha256)
            .toHex());
    if (!pin || r.body.size() != pin->bytes ||
        actual.compare(QLatin1String(pin->sha256),
                       Qt::CaseInsensitive) != 0) {
      showStatus(QStringLiteral(
          "OCR 语言包校验不通过（与钉版 SHA256 不一致），已丢弃：%1")
                     .arg(code));
      qWarning("ocr pack: pinned sha256 mismatch, discarded");
      return false;
    }
  }
  const QString dir = ocrTessdataDir();  // 恒可写目录
  if (!QDir().mkpath(dir)) {
    showStatus(QStringLiteral("OCR 语言包无法写入：%1").arg(dir));
    return false;
  }
  const QString dst = dir + QLatin1Char('/') + code +
                      QStringLiteral(".traineddata");
  const QString tmp = dst + QStringLiteral(".part");
  {
    QFile f(tmp);
    if (!f.open(QIODevice::WriteOnly) || f.write(r.body) != r.body.size()) {
      f.close();
      QFile::remove(tmp);
      showStatus(QStringLiteral("OCR 语言包无法写入：%1").arg(dir));
      return false;
    }
    f.close();
  }
  QFile::remove(dst);
  if (!QFile::rename(tmp, dst) || !ocrPackInstalled(code)) {
    QFile::remove(tmp);
    showStatus(QStringLiteral("OCR 语言包无法写入：%1").arg(dir));
    return false;
  }
  prepareOcrTessdataDir();  // 随包包合并进来，识别同目录可用
  showStatus(QStringLiteral("OCR 语言包已安装：%1").arg(code));
  guard.ok = true;
  return true;
}
QDialog* MainWindow::createOcrPacksDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("ocrPacksDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.ocrPacksTitle")));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  auto* note = new QLabel(uiTr(QStringLiteral("qt.ocrPacksNote")), dialog);
  note->setWordWrap(true);
  layout->addWidget(note);
  auto* list = new QListWidget(dialog);
  list->setObjectName(QStringLiteral("ocrPackList"));
  auto fill = [this, list] {
    list->clear();
    for (const auto& pack : lyriccore::ocrLanguagePacks()) {
      const bool installed = ocrPackInstalled(QString::fromUtf8(pack.code));
      static const QHash<QString, QString> kNativeNames = {
          {"chi_sim", "简体中文"}, {"eng", "English"},
          {"chi_tra", "繁體中文"}, {"jpn", "日本語"}, {"kor", "한국어"},
          {"ara", "العربية"}, {"ces", "Čeština"}, {"dan", "Dansk"},
          {"deu", "Deutsch"}, {"ell", "Ελληνικά"}, {"fin", "Suomi"},
          {"fra", "Français"}, {"heb", "עברית"}, {"hin", "हिन्दी"},
          {"hun", "Magyar"}, {"ind", "Bahasa Indonesia"},
          {"ita", "Italiano"}, {"msa", "Bahasa Melayu"},
          {"nld", "Nederlands"}, {"nor", "Norsk"}, {"pol", "Polski"},
          {"por", "Português"}, {"rus", "Русский"}, {"spa", "Español"},
          {"swe", "Svenska"}, {"tha", "ไทย"}, {"tur", "Türkçe"},
          {"ukr", "Українська"}, {"vie", "Tiếng Việt"}};
      auto* item = new QListWidgetItem(
          QStringLiteral("%1（%2）· %3")
              .arg(kNativeNames.value(QString::fromUtf8(pack.code),
                                      QString::fromUtf8(pack.nameZh)),
                   QString::fromUtf8(pack.code),
                   installed ? (pack.bundled
                                    ? uiTr(QStringLiteral("qt.ocrPackInstalledBundled"))
                                    : uiTr(QStringLiteral("qt.ocrPackInstalledTag")))
                             : uiTr(QStringLiteral("qt.ocrPackNotInstalled"))),
          list);
      item->setData(Qt::UserRole, QString::fromUtf8(pack.code));
    }
  };
  fill();
  layout->addWidget(list);
  auto* row = new QHBoxLayout();
  auto* dlBtn = new QPushButton(uiTr(QStringLiteral("qt.ocrPackDownloadBtn")), dialog);
  dlBtn->setObjectName(QStringLiteral("ocrPackDownloadBtn"));
  auto* opCancelBtn = new QPushButton(
      uiTr(QStringLiteral("button.cancel")), dialog);
  opCancelBtn->setObjectName(QStringLiteral("ocrPackCancelBtn"));
  opCancelBtn->setVisible(false);
  connect(opCancelBtn, &QPushButton::clicked, this,
          [this] { requestOpCancel(); });
  connect(dlBtn, &QPushButton::clicked, this,
          [this, list, fill, dlBtn, opCancelBtn] {
            if (ocrPackInFlight_) return;
            dlBtn->setEnabled(false);
            opCancelBtn->setVisible(true);
            if (auto* item = list->currentItem())
              downloadOcrPack(item->data(Qt::UserRole).toString());
            dlBtn->setEnabled(true);
            opCancelBtn->setVisible(false);
            fill();
          });
  row->addWidget(dlBtn);
  row->addWidget(opCancelBtn);
  auto* closeBtn = new QPushButton(uiTr(QStringLiteral("qt.closeBtn")), dialog);
  closeBtn->setObjectName(QStringLiteral("dialogClose"));  // ❓残留补测：与其它对话框关闭钮统一命名接入
  connect(closeBtn, &QPushButton::clicked, dialog, [this, dialog] {
    if (!ocrPackInFlight_) dialog->accept();
  });
  row->addWidget(closeBtn);
  layout->addLayout(row);
  dialog->resize(520, 440);
  return dialog;
}
