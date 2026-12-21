// 批3-D：中央库同步状态真实化/查重失败不上传/同意撤回落盘、
// 译文落盘重跑清理不丢、文件夹批量与单首同源（主题/高级/标签色/
// 保鲜不旧分页）。离线假中央库（QTcpServer），真实中央库未验。
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <cstdio>
#include <functional>
#include <vector>
#include "../app/mainwindow.hpp"

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { \
  std::printf("FAIL %d %s\n", __LINE__, #cond); ++failures; } } while (0)

namespace {
struct FakeCentral {
  struct Song { QString id, title, artist, lyrics; };
  QTcpServer server;
  std::vector<Song> songs;
  int posts = 0;
  bool failSearch = false;
  bool failSongFetch = false;
  int searchDelayMs = 0;  // 慢搜索：验对话框内取消（批3集成）
  int nextId = 100;
  bool listen() {
    QObject::connect(&server, &QTcpServer::newConnection, [this] {
      while (QTcpSocket* sock = server.nextPendingConnection()) {
        auto* buf = new QByteArray;
        QObject::connect(sock, &QTcpSocket::readyRead, [this, sock, buf] {
          *buf += sock->readAll();
          const int headEnd = buf->indexOf("\r\n\r\n");
          if (headEnd < 0) return;
          const QString head = QString::fromLatin1(buf->left(headEnd));
          int len = 0;
          for (const QString& line : head.split(QStringLiteral("\r\n")))
            if (line.startsWith(QStringLiteral("Content-Length:"),
                                Qt::CaseInsensitive))
              len = line.mid(15).trimmed().toInt();
          if (buf->size() < headEnd + 4 + len) return;
          const QStringList parts = head.split(QLatin1Char(' '));
          const QString method = parts.value(0);
          const QString path = parts.value(1);
          const QByteArray body = buf->mid(headEnd + 4, len);
          int status = 404;
          QByteArray resp = "{\"error\":\"not found\"}";
          if (path.startsWith(QStringLiteral("/search"))) {
            if (failSearch) {
              status = 500;
              resp = "{\"error\":\"boom\"}";
            } else {
              QJsonArray arr;
              for (const Song& s : songs) {
                QJsonObject o;
                o.insert(QStringLiteral("id"), s.id);
                o.insert(QStringLiteral("title"), s.title);
                o.insert(QStringLiteral("artist"), s.artist);
                o.insert(QStringLiteral("categories"),
                         QJsonArray{QStringLiteral("敬拜")});
                o.insert(QStringLiteral("updatedAt"),
                         QStringLiteral("2026-12-01"));
                arr.append(o);
              }
              status = 200;
              resp = QJsonDocument(arr).toJson();
            }
          } else if (path.startsWith(QStringLiteral("/song"))) {
            if (failSongFetch) {
              status = 500;
              resp = "{\"error\":\"fetch boom\"}";
            } else {
              const QString id =
                  QUrl::fromPercentEncoding(
                      path.mid(path.indexOf(QStringLiteral("id=")) + 3)
                          .toLatin1());
              for (const Song& s : songs)
                if (s.id == id) {
                  QJsonObject o;
                  o.insert(QStringLiteral("id"), s.id);
                  o.insert(QStringLiteral("title"), s.title);
                  o.insert(QStringLiteral("artist"), s.artist);
                  o.insert(QStringLiteral("lyrics"), s.lyrics);
                  status = 200;
                  resp = QJsonDocument(o).toJson();
                }
            }
          } else if (method == QStringLiteral("POST") &&
                     path.startsWith(QStringLiteral("/submit"))) {
            ++posts;
            const QJsonObject o =
                QJsonDocument::fromJson(body).object();
            Song s;
            s.id = QString::number(nextId++);
            s.title = o.value(QStringLiteral("title")).toString();
            s.artist = o.value(QStringLiteral("artist")).toString();
            s.lyrics = o.value(QStringLiteral("lyrics")).toString();
            songs.push_back(s);
            status = 200;
            resp = "{\"ok\":true}";
          }
          const QByteArray out =
              "HTTP/1.1 " + QByteArray::number(status) +
              " X\r\nContent-Type: application/json\r\nContent-Length: " +
              QByteArray::number(resp.size()) +
              "\r\nConnection: close\r\n\r\n" + resp;
          delete buf;
          if (searchDelayMs > 0 &&
              path.startsWith(QStringLiteral("/search"))) {
            QTimer::singleShot(searchDelayMs, sock, [sock, out] {
              if (sock->state() == QAbstractSocket::ConnectedState) {
                sock->write(out);
                sock->disconnectFromHost();
              }
            });
            return;
          }
          sock->write(out);
          sock->disconnectFromHost();
        });
      }
    });
    return server.listen(QHostAddress::LocalHost, 0);
  }
  QString base() const {
    return QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
  }
};
QByteArray readAll(const QString& path) {
  QFile f(path);
  return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
QStringList filesUnder(const QString& dir) {
  QStringList out;
  QDir d(dir);
  for (const QFileInfo& fi : d.entryInfoList(
           QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot))
    if (fi.isDir()) out += filesUnder(fi.absoluteFilePath());
    else out << fi.absoluteFilePath();
  return out;
}
}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QTemporaryDir tmp;
  CHECK(tmp.isValid());

  // ---------- 中央库：上传/查重/多槽状态/失败不上传/同意落盘 ----------
  FakeCentral central;
  CHECK(central.listen());
  // 预置：同名不同词（冲突）+ 空正文条目
  central.songs.push_back({QStringLiteral("1"), QStringLiteral("冲突歌"),
                           QStringLiteral("歌手甲"),
                           QStringLiteral("旧版歌词第一行\n旧版第二行")});
  central.songs.push_back({QStringLiteral("2"), QStringLiteral("空歌"),
                           QStringLiteral("歌手甲"), QString()});
  qputenv("LYRICTOOL_CENTRAL_BASE", central.base().toUtf8());
  {
    MainWindow win;
    const QString dir = tmp.path() + QStringLiteral("/central");
    win.setSettingsDir(dir);
    win.setTitleArtist(QStringLiteral("第一首"), QStringLiteral("歌手甲"));
    win.setInputText(QStringLiteral("主歌\n第一首第一行\n第一首第二行"));
    QDialog* dlg = win.createCentralLibraryDialogFixed();
    CHECK(dlg != nullptr);
    auto* upload = dlg->findChild<QPushButton*>(
        QStringLiteral("centralUploadBtn"));
    auto* consent = dlg->findChild<QCheckBox*>(
        QStringLiteral("centralConsentCheck"));
    auto* sync = dlg->findChild<QLabel*>(
        QStringLiteral("centralSyncStatus"));
    auto* title = dlg->findChild<QLineEdit*>(
        QStringLiteral("centralTitleEdit"));
    CHECK(upload && consent && sync && title);
    CHECK(sync && sync->text().contains(QStringLiteral("待上传")));
    // 未同意不上传
    if (upload) upload->click();
    CHECK(central.posts == 0);
    if (consent) consent->setChecked(true);
    if (upload) upload->click();
    CHECK(central.posts == 1);
    CHECK(sync && sync->text().contains(QStringLiteral("已同步")));
    // 再次上传：查重命中相同歌词，不重复 POST
    if (upload) upload->click();
    CHECK(central.posts == 1);
    // 换第二首上传，再换回第一首：多槽状态仍认已同步（非单槽）
    win.setTitleArtist(QStringLiteral("第二首"), QStringLiteral("歌手甲"));
    win.setInputText(QStringLiteral("主歌\n第二首第一行\n第二首第二行"));
    QDialog* dlg2 = win.createCentralLibraryDialogFixed();
    auto* upload2 = dlg2->findChild<QPushButton*>(
        QStringLiteral("centralUploadBtn"));
    auto* sync2 = dlg2->findChild<QLabel*>(
        QStringLiteral("centralSyncStatus"));
    CHECK(sync2 && sync2->text().contains(QStringLiteral("待上传")));
    if (upload2) upload2->click();
    CHECK(central.posts == 2);
    CHECK(sync2 && sync2->text().contains(QStringLiteral("已同步")));
    delete dlg2;
    win.setTitleArtist(QStringLiteral("第一首"), QStringLiteral("歌手甲"));
    win.setInputText(QStringLiteral("主歌\n第一首第一行\n第一首第二行"));
    QDialog* dlg3 = win.createCentralLibraryDialogFixed();
    auto* sync3 = dlg3->findChild<QLabel*>(
        QStringLiteral("centralSyncStatus"));
    CHECK(sync3 && sync3->text().contains(QStringLiteral("已同步")));
    delete dlg3;
    // 冲突：同名同歌手不同词 -> 新增一条不覆盖，状态明示冲突
    win.setTitleArtist(QStringLiteral("冲突歌"), QStringLiteral("歌手甲"));
    win.setInputText(QStringLiteral("主歌\n新版歌词第一行\n新版第二行"));
    QDialog* dlg4 = win.createCentralLibraryDialogFixed();
    auto* upload4 = dlg4->findChild<QPushButton*>(
        QStringLiteral("centralUploadBtn"));
    auto* sync4 = dlg4->findChild<QLabel*>(
        QStringLiteral("centralSyncStatus"));
    if (upload4) upload4->click();
    CHECK(central.posts == 3);
    int conflictCount = 0;
    for (const auto& s : central.songs)
      if (s.title == QStringLiteral("冲突歌")) ++conflictCount;
    CHECK(conflictCount == 2);
    CHECK(sync4 && sync4->text().contains(QStringLiteral("冲突")));
    delete dlg4;
    // 查重搜索失败：不上传
    central.failSearch = true;
    win.setTitleArtist(QStringLiteral("第三首"), QStringLiteral("歌手甲"));
    win.setInputText(QStringLiteral("主歌\n第三首第一行\n第三首第二行"));
    QDialog* dlg5 = win.createCentralLibraryDialogFixed();
    auto* upload5 = dlg5->findChild<QPushButton*>(
        QStringLiteral("centralUploadBtn"));
    auto* sync5 = dlg5->findChild<QLabel*>(
        QStringLiteral("centralSyncStatus"));
    if (upload5) upload5->click();
    CHECK(central.posts == 3);
    CHECK(sync5 && sync5->text().contains(QStringLiteral("查重失败")));
    CHECK(sync5 && sync5->text().contains(QStringLiteral("未上传")));
    delete dlg5;
    central.failSearch = false;
    // 同名条目正文取不到：查重失败不上传
    central.failSongFetch = true;
    win.setTitleArtist(QStringLiteral("冲突歌"), QStringLiteral("歌手甲"));
    win.setInputText(QStringLiteral("主歌\n又一版第一行\n又一版第二行"));
    QDialog* dlg6 = win.createCentralLibraryDialogFixed();
    auto* upload6 = dlg6->findChild<QPushButton*>(
        QStringLiteral("centralUploadBtn"));
    auto* sync6 = dlg6->findChild<QLabel*>(
        QStringLiteral("centralSyncStatus"));
    if (upload6) upload6->click();
    CHECK(central.posts == 3);
    CHECK(sync6 && sync6->text().contains(QStringLiteral("查重失败")));
    delete dlg6;
    central.failSongFetch = false;
    // 空正文载入：不改输入、不关窗
    win.setTitleArtist(QStringLiteral("空歌"), QStringLiteral("歌手甲"));
    win.setInputText(QStringLiteral("主歌\n我原来的歌词\n第二行"));
    QDialog* dlg7 = win.createCentralLibraryDialogFixed();
    auto* search7 = dlg7->findChild<QPushButton*>(
        QStringLiteral("centralSearchBtn"));
    auto* load7 = dlg7->findChild<QPushButton*>(
        QStringLiteral("centralLoadBtn"));
    auto* list7 = dlg7->findChild<QListWidget*>(
        QStringLiteral("centralResults"));
    if (search7) search7->click();
    CHECK(list7 && list7->count() >= 1);
    if (list7) {
      for (int i = 0; i < list7->count(); ++i)
        if (list7->item(i)->text().startsWith(QStringLiteral("空歌")))
          list7->setCurrentRow(i);
    }
    if (load7) load7->click();
    CHECK(dlg7->result() != QDialog::Accepted);
    auto* input = win.findChild<QPlainTextEdit*>(
        QStringLiteral("lyricInput"));
    CHECK(input && input->toPlainText().contains(
                       QStringLiteral("我原来的歌词")));
    delete dlg7;
    // 同意撤回落盘复核：取消后重开仍未勾选
    QDialog* dlg8 = win.createCentralLibraryDialogFixed();
    auto* consent8 = dlg8->findChild<QCheckBox*>(
        QStringLiteral("centralConsentCheck"));
    CHECK(consent8 && consent8->isChecked());
    if (consent8) consent8->setChecked(false);
    {
      QSettings st(dir + QStringLiteral("/settings.ini"),
                   QSettings::IniFormat);
      CHECK(st.contains(QStringLiteral("tqQtCentralConsent")) &&
            !st.value(QStringLiteral("tqQtCentralConsent")).toBool());
    }
    delete dlg8;
    QDialog* dlg9 = win.createCentralLibraryDialogFixed();
    auto* consent9 = dlg9->findChild<QCheckBox*>(
        QStringLiteral("centralConsentCheck"));
    CHECK(consent9 && !consent9->isChecked());
    delete dlg9;
    delete dlg;
    // 批3集成：慢搜索中途点对话框内取消钮 -> 结算已取消、结果
    // 不被迟到响应填充、按钮恢复可用、取消钮重新隐藏。
    central.searchDelayMs = 3000;
    win.setTitleArtist(QStringLiteral("第一首"), QStringLiteral("歌手甲"));
    QDialog* dlgC = win.createCentralLibraryDialogFixed();
    auto* searchC = dlgC->findChild<QPushButton*>(
        QStringLiteral("centralSearchBtn"));
    auto* cancelC = dlgC->findChild<QPushButton*>(
        QStringLiteral("centralOpCancelBtn"));
    auto* syncC = dlgC->findChild<QLabel*>(
        QStringLiteral("centralSyncStatus"));
    auto* listC = dlgC->findChild<QListWidget*>(
        QStringLiteral("centralResults"));
    CHECK(searchC && cancelC && syncC && listC);
    CHECK(cancelC && !cancelC->isVisibleTo(dlgC));
    if (cancelC)
      QTimer::singleShot(300, cancelC, [cancelC] { cancelC->click(); });
    if (searchC) searchC->click();  // 同步等待，取消在嵌套循环生效
    CHECK(syncC && syncC->text().contains(QStringLiteral("已取消")));
    CHECK(listC && listC->count() == 0);
    CHECK(searchC && searchC->isEnabled());
    CHECK(cancelC && !cancelC->isVisibleTo(dlgC));
    central.searchDelayMs = 0;
    delete dlgC;
  }
  qunsetenv("LYRICTOOL_CENTRAL_BASE");

  // ---------- 译文落盘：填入 -> 重跑清理不丢 -> 新窗口恢复 ----------
  {
    const QString dir = tmp.path() + QStringLiteral("/tr");
    MainWindow win;
    win.setSettingsDir(dir);
    win.setTitleArtist(QStringLiteral("译文歌"), QStringLiteral("歌手乙"));
    win.setInputText(QStringLiteral(
        "主歌\n祢的慈爱永远长存\n祢的信实直到万代"));
    CHECK(win.runPipeline());
    auto* trEdit = win.findChild<QPlainTextEdit*>(
        QStringLiteral("translateResult"));
    CHECK(trEdit != nullptr);
    if (trEdit)
      trEdit->setPlainText(QStringLiteral(
          "Your love endures forever\nYour faithfulness to all generations"));
    CHECK(win.applyTranslationToLines());
    CHECK(QFile::exists(dir + QStringLiteral("/translations.json")));
    // 重跑清理（此前译文静默全丢）
    CHECK(win.runPipeline());
    const QString singlePro = tmp.path() + QStringLiteral("/tr-single.pro");
    CHECK(win.exportProTo(singlePro));
    CHECK(readAll(singlePro).contains("Your love endures"));
    // 存入歌库后新窗口载入+重跑，译文仍恢复
    CHECK(win.saveCurrentToLibrary());
    CHECK(win.saveSettingsNow());
    MainWindow win2;
    win2.setSettingsDir(dir);
    CHECK(win2.loadSettingsNow());
    win2.refreshLibraryUi();
    CHECK(win2.librarySongCount() >= 1);
    CHECK(win2.loadLibrarySong(0));
    CHECK(win2.runPipeline());
    const QString pro2 = tmp.path() + QStringLiteral("/tr-reload.pro");
    CHECK(win2.exportProTo(pro2));
    CHECK(readAll(pro2).contains("Your love endures"));
  }

  // ---------- 文件夹批量与单首同源：主题/高级/标签色/译文/保鲜 ----------
  {
    const QString dir = tmp.path() + QStringLiteral("/folder");
    MainWindow win;
    win.setSettingsDir(dir);
    win.setTitleArtist(QStringLiteral("批量歌"), QStringLiteral("歌手丙"));
    win.setInputText(QStringLiteral(
        "主歌\n清晨的阳光照亮大地\n微风吹过青青草原\n\n副歌\n我要歌唱祢的恩典\n心中充满喜乐平安"));
    CHECK(win.runPipeline());
    auto* trEdit = win.findChild<QPlainTextEdit*>(
        QStringLiteral("translateResult"));
    if (trEdit)
      trEdit->setPlainText(QStringLiteral(
          "Batch line one\nBatch line two\nBatch chorus one\nBatch chorus two"));
    CHECK(win.applyTranslationToLines());
    win.setThemeId(QStringLiteral("gen-bottom-bar"));
    CHECK(win.setPageTheme(1, QStringLiteral("gen-top-bar")));
    win.advSettings().strokeOn = true;
    win.advSettings().strokeWidth = 9;
    win.advSettings().labelColors = lyriccore::JsonValue::makeObject();
    win.advSettings().labelColors.set(
        "主歌", lyriccore::JsonValue(std::string("#123456")));
    win.applyAdvancedToExports();
    CHECK(win.saveCurrentToLibrary());
    const QString singlePro = tmp.path() + QStringLiteral("/batch-single.pro");
    CHECK(win.exportProTo(singlePro));
    const QByteArray singleBytes = readAll(singlePro);
    CHECK(!singleBytes.isEmpty());
    CHECK(singleBytes.contains("Batch line one"));
    // 文件夹批量：同主题/高级/标签色/译文，结果与单首一致
    const QString folderDir = tmp.path() + QStringLiteral("/batch-folder");
    CHECK(win.exportLibraryFolderTo(folderDir, QStringLiteral("pro"), true));
    const QStringList files = filesUnder(folderDir);
    CHECK(files.size() == 1);
    if (files.size() == 1) {
      const QByteArray folderBytes = readAll(files[0]);
      CHECK(folderBytes.contains("Batch line one"));
      // 同源同结果：去随机 UUID 后字节一致（不一致即批量丢主题/
      // 高级设置/标签色/译文中的某一项）
      auto stripUuid = [](const QByteArray& b) {
        QString t = QString::fromLatin1(b);
        t.replace(QRegularExpression(
                      QStringLiteral("[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-"
                                     "[0-9a-f]{4}-[0-9a-f]{12}")),
                  QStringLiteral("UUID"));
        return t;
      };
      CHECK(folderBytes.size() == singleBytes.size());
      CHECK(stripUuid(folderBytes) == stripUuid(singleBytes));
    }
    // 保鲜：改歌词未重跑管线，文件夹导出不得用旧分页/旧歌词
    win.setInputText(QStringLiteral(
        "主歌\n改过的全新第一行\n微风吹过青青草原\n\n副歌\n我要歌唱祢的恩典\n心中充满喜乐平安"));
    const QString folderDir2 = tmp.path() + QStringLiteral("/batch-folder2");
    CHECK(win.exportLibraryFolderTo(folderDir2, QStringLiteral("pro"), true));
    const QStringList files2 = filesUnder(folderDir2);
    CHECK(files2.size() == 1);
    if (files2.size() == 1) {
      const QByteArray b2 = readAll(files2[0]);
      // .pro 中文为 RTF \u 转义：改=U+6539=25913，清=U+6E05=28165
      CHECK(b2.contains("\\u25913"));
      CHECK(!b2.contains("\\u28165"));
    }
    // pptx 批量含译文
    const QString folderDir3 = tmp.path() + QStringLiteral("/batch-folder3");
    CHECK(win.exportLibraryFolderTo(folderDir3, QStringLiteral("pptx"), true));
    const QStringList files3 = filesUnder(folderDir3);
    CHECK(files3.size() == 1);
    if (files3.size() == 1)
      CHECK(readAll(files3[0]).contains("Batch line one") ||
            readAll(files3[0]).contains("Batch chorus"));
  }

  // ---------- 文件夹批量真后台取消（批3集成）：中途取消已写
  // 保留、未写不落盘、无 .part 残留、状态如实报已取消 ----------
  {
    const QString dir = tmp.path() + QStringLiteral("/folder-cancel");
    MainWindow win;
    win.setSettingsDir(dir);
    QString longLyrics = QStringLiteral("主歌\n");
    for (int i = 0; i < 120; ++i)
      longLyrics += QStringLiteral("祢的慈爱永远长存第%1行\n").arg(i);
    for (int i = 0; i < 120; ++i) {
      win.setTitleArtist(QStringLiteral("取消测试歌%1").arg(i),
                         QStringLiteral("歌手丁"));
      win.setInputText(longLyrics);
      CHECK(win.saveCurrentToLibrary());
    }
    CHECK(win.librarySongCount() == 120);
    const QString folderDir =
        tmp.path() + QStringLiteral("/batch-folder-cancel");
    QTimer::singleShot(60, &win, [&win] { win.requestOpCancel(); });
    CHECK(!win.exportLibraryFolderTo(folderDir, QStringLiteral("pro"),
                                     true));
    CHECK(win.lastOpCancelled());
    CHECK(win.statusText().contains(QStringLiteral("已取消")));
    const QStringList files = filesUnder(folderDir);
    CHECK(files.size() < 120);
    bool anyPart = false;
    for (const QString& f : files)
      if (f.endsWith(QStringLiteral(".part"))) anyPart = true;
    CHECK(!anyPart);
    CHECK(!win.property("tqFolderExportRunning").toBool());
    // 取消后可再次完整导出（防重入标志已恢复）
    const QString folderDir2 =
        tmp.path() + QStringLiteral("/batch-folder-after-cancel");
    CHECK(win.exportLibraryFolderTo(folderDir2, QStringLiteral("txt"),
                                    true));
    CHECK(filesUnder(folderDir2).size() == 120);
  }

  std::printf("batch3d checks=%d failures=%d\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
