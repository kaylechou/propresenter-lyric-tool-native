// 0.4.0 收尾批：高级设置入口（描边/阴影/渐变/字距/段距/边距/大小写/
// 歌名页单独字体/形状/逐行显示/下一句/段落名颜色快捷键/.pro 转场媒体
// 滚动/CCLI）、逐页主题、导入 .pro/.proTheme、导出 .probundle、语义
// 错字建议、设置预设、预览背景视频、演示窗、右键菜单与无障碍。
// 高级设置状态住 lyriccore::Settings adv_（67 字段口径与预设共用），
// 转场/滚动/CCLI/下一句等 67 字段外项存 adv_.extra 原始 JSON 保真。
#include "mainwindow_internal.hpp"
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QInputDialog>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMediaPlayer>
#include <QMenu>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSpinBox>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QVideoFrame>
#include <QVideoSink>
#include "preview_canvas.hpp"
#include "lyriccore/extras040.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/theme.hpp"
#include "lyriccore/library_ops.hpp"
#include "lyriccore/font_names.hpp"
#include "color_palette.hpp"
#include "font_combo.hpp"

namespace {
using lyriccore::JsonValue;
double extraNum(const lyriccore::Settings& s, const char* k, double dflt) {
  if (auto* v = s.extra.find(k); v && v->isNumber()) return v->numberValue;
  return dflt;
}
std::string extraStr(const lyriccore::Settings& s, const char* k,
                     const std::string& dflt = "") {
  if (auto* v = s.extra.find(k); v && v->isString()) return v->stringValue;
  return dflt;
}
bool extraBool(const lyriccore::Settings& s, const char* k, bool dflt) {
  if (auto* v = s.extra.find(k); v && v->isBool()) return v->boolValue;
  return dflt;
}
// 逐页滚动规格（adv extra tqQtPageScroll）：逗号/分号/空格分隔，
// "2"/"4-6"=本页滚，"!3"/"!4-6"=本页不滚，页码 1 基含歌名页。
// 返回 0 基页序->滚/不滚；坏 token 跳过不整表丢弃，后写覆盖先写。
std::map<int, bool> parsePageScrollSpec(const QString& spec) {
  std::map<int, bool> out;
  const QStringList toks = spec.split(
      QRegularExpression(QStringLiteral("[,;\\s]+")), Qt::SkipEmptyParts);
  for (QString tok : toks) {
    bool on = true;
    if (tok.startsWith(QLatin1Char('!'))) { on = false; tok = tok.mid(1); }
    const QStringList parts = tok.split(QLatin1Char('-'));
    bool ok1 = false, ok2 = true;
    const int a = parts.value(0).toInt(&ok1);
    const int b = parts.size() > 1 ? parts.value(1).toInt(&ok2) : a;
    if (!ok1 || !ok2 || a < 1 || b < a || b - a > 500) continue;
    for (int pg = a; pg <= b; ++pg) out[pg - 1] = on;
  }
  return out;
}
QString formatPageScrollSpec(const std::map<int, bool>& m) {
  QStringList toks;
  for (const auto& [idx, on] : m)
    toks << (on ? QString::number(idx + 1)
                : QStringLiteral("!") + QString::number(idx + 1));
  return toks.join(QLatin1Char(','));
}
// 滚动文本分页规格（adv extra tqQtScrollPages）：每行「页码|文本」，
// 页码 1 基含歌名页=插在该页后，0=歌首，末/end/空=歌末；无 |
// 整行作歌末文本。文本内 | 保留（只切第一个）。
std::vector<lyriccore::ScrollTextPage> parseScrollPagesSpec(
    const QString& spec) {
  std::vector<lyriccore::ScrollTextPage> out;
  for (const QString& raw : spec.split(QLatin1Char('\n'))) {
    const QString line = raw.trimmed();
    if (line.isEmpty()) continue;
    lyriccore::ScrollTextPage sp;
    QString text = line;
    if (const int bar = line.indexOf(QLatin1Char('|')); bar >= 0) {
      const QString pos = line.left(bar).trimmed();
      text = line.mid(bar + 1).trimmed();
      bool ok = false;
      const int pg = pos.toInt(&ok);
      if (ok) sp.afterPage = pg <= 0 ? -2 : pg - 1;
      else sp.afterPage = -1;  // 末/end/其它=歌末
    }
    if (text.isEmpty()) continue;
    sp.text = text.toUtf8().toStdString();
    out.push_back(sp);
  }
  return out;
}
lyriccore::Rgb rgbOf(const std::string& hex) { return lyriccore::hexToRgb(hex); }

template <typename Opt>
void applyNextLineExtra(const lyriccore::Settings& a, Opt& opt) {
  // 下一句开关必须进导出选项（审计 C④：此前此处误写自递归，
  // .pro/.pptx 导出必经 applyAdv*，任何导出都栈溢出崩溃，
  // 且 showNextLine 从未赋值、开关永远进不了导出）。
  opt.showNextLine = extraBool(a, "tqQtNextLine", false);
  // nxSizeMode=pt 时 adv.nxSizePt 为权威（批3B 单一来源），
  // extra tqQtNextLineSize 只是段落页控件镜像；ratio 时镜像已由
  // syncUiFromAdv 按 zh*nxRatioA/nxRatioB 算好。
  opt.nextLineSize = (a.nxSizeMode == "pt" && a.nxSizePt)
      ? *a.nxSizePt
      : extraNum(a, "tqQtNextLineSize", 36.0);
  const std::string col = extraStr(a, "tqQtNextLineColor");
  if (!col.empty()) opt.nextLineColor = rgbOf(col);
  opt.nextLinePos = extraStr(a, "tqQtNextLinePos", "bottom");
  opt.nextLineStrokeFollow =
      extraBool(a, "tqQtNextLineStrokeFollow", true);
  if (auto* v = a.extra.find("tqQtNextLineCustom");
      v && v->isObject())
    for (const auto& [k, val] : v->objectValue)
      if (val.isString() && !val.stringValue.empty())
        opt.nextLineCustom[k] = val.stringValue;
  if (auto* v = a.extra.find("tqQtNextLineMode"); v && v->isObject())
    for (const auto& [k, val] : v->objectValue)
      if (val.isString()) opt.nextLineMode[k] = val.stringValue;
}

// ---- 标签差异化配色（beta.7）----
// 旧单一背景色优先级纠正（审计 C③）已退役：core 解析本身即
// 类覆盖>单表类色>other 回退，旧单色只作未知段落回退（设置载入时
// 迁移到 other），不再刷掉各段落类差异色；逐段 labelColors 仍最高。

// ---- 过期分页导出防护（审计 G36）----
// 输入框/歌名/歌手改动后不重跑管线直接导出，此前导出的是旧分页
// 且无提示。脏标记存 QObject property（不加成员）：文本变更置脏；
// pipelineFinished 时若输入已与 song_ 一致（手动跑过管线）清脏——
// repaginate 也发该信号，但此时输入与 song_ 不一致、脏标记保留。
// 段落页改名/移动/格式只改 song_ 不碰输入框，不置脏，不会被误
// 重跑冲掉。导出必经的 applyAdv* 在组装选项前检查：脏且输入与
// song_ 不一致时重跑管线（译文按页内容保全），重跑失败则清空
// 分页，宁可导出空文件也不静默导出旧歌词。txt/文件夹导出不经
// applyAdv*，不在本批覆盖内。
constexpr const char* kInputDirtyProp = "tqInputDirty040";
bool inputMatchesSong(QPlainTextEdit* input, QLineEdit* titleEdit,
                      QLineEdit* artistEdit, const lyriccore::Song& song,
                      const lyriccore::CleanOptions& clean) {
  if (!input) return true;
  if (titleEdit &&
      titleEdit->text().toUtf8().toStdString() != song.title)
    return false;
  if (artistEdit &&
      artistEdit->text().toUtf8().toStdString() != song.artist)
    return false;
  const std::string cleaned = lyriccore::cleanLyrics(
      input->toPlainText().toUtf8().toStdString(), clean);
  const lyriccore::Song parsed = lyriccore::parsePlainText(cleaned);
  if (parsed.sections.size() != song.sections.size()) return false;
  for (size_t i = 0; i < parsed.sections.size(); ++i) {
    const auto& a = parsed.sections[i];
    const auto& b = song.sections[i];
    if (a.name != b.name || a.lines.size() != b.lines.size())
      return false;
    for (size_t j = 0; j < a.lines.size(); ++j)
      if (a.lines[j].text != b.lines[j].text) return false;
  }
  return true;
}
void ensureFreshPagesForExport(
    MainWindow* self, QPlainTextEdit* input, QLineEdit* titleEdit,
    QLineEdit* artistEdit, const lyriccore::Song& song,
    std::vector<lyriccore::Page>& pages,
    const lyriccore::CleanOptions& clean,
    const std::function<bool()>& runPipeline) {
  if (!self->property(kInputDirtyProp).toBool()) return;
  if (inputMatchesSong(input, titleEdit, artistEdit, song, clean)) {
    self->setProperty(kInputDirtyProp, false);
    return;
  }
  // 保全译文：重跑管线会重建 pages_，内容未变的页译文带回。
  struct SavedTr {
    std::string sectionName;
    std::vector<std::string> lines;
    std::vector<std::string> translations;
    bool used = false;
  };
  std::vector<SavedTr> saved;
  for (const auto& pg : pages)
    if (!pg.translations.empty())
      saved.push_back({pg.sectionName, pg.lines, pg.translations, false});
  if (!runPipeline()) {
    pages.clear();  // 输入已改但管线失败：不许拿旧分页冒充导出
    return;         // 脏标记保留，修好输入后下次导出再重跑
  }
  for (auto& pg : pages) {
    if (!pg.translations.empty()) continue;
    for (auto& s : saved) {
      if (!s.used && s.sectionName == pg.sectionName &&
          s.lines == pg.lines) {
        pg.translations = s.translations;
        s.used = true;
        break;
      }
    }
  }
  self->setProperty(kInputDirtyProp, false);
}
}  // namespace

// ---- 批3-D：中央库同步状态/查重 + 译文落盘（mwdetail 实现）----
namespace mwdetail {
namespace {
QString batch3dSettingsDir(const QString& dir) {
  return dir.isEmpty()
             ? QStandardPaths::writableLocation(
                   QStandardPaths::AppDataLocation)
             : dir;
}
QString centralSyncPath(const QString& settingsDir) {
  return batch3dSettingsDir(settingsDir) +
         QStringLiteral("/central-sync.json");
}
QJsonArray readJsonArrayFile(const QString& path, const char* key) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) return {};
  const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
  if (doc.isArray()) return doc.array();
  if (doc.isObject())
    return doc.object().value(QLatin1String(key)).toArray();
  return {};
}
bool writeJsonObjectFile(const QString& path, const QJsonObject& obj) {
  QDir().mkpath(QFileInfo(path).absolutePath());
  // 先写临时文件再 rename，崩溃不留半截覆盖旧好文件。
  const QString tmp = path + QStringLiteral(".tmp");
  QFile f(tmp);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
  const QByteArray bytes =
      QJsonDocument(obj).toJson(QJsonDocument::Indented);
  if (f.write(bytes) != bytes.size()) {
    f.close();
    QFile::remove(tmp);
    return false;
  }
  f.close();
  QFile::remove(path);
  return QFile::rename(tmp, path);
}
QString normalizeLyricsForCompare(const QString& s) {
  QStringList lines;
  for (const QString& line : s.split(QLatin1Char('\n'))) {
    const QString t = line.trimmed();
    if (!t.isEmpty()) lines << t;
  }
  return lines.join(QLatin1Char('\n'));
}
}  // namespace

QString centralSongHash(const QString& title, const QString& artist,
                        const QString& lyrics) {
  return QString::fromLatin1(
      QCryptographicHash::hash(
          (title.trimmed() + QLatin1Char('|') + artist.trimmed() +
           QLatin1Char('|') + lyrics.trimmed())
              .toUtf8(),
          QCryptographicHash::Sha256)
          .toHex());
}

QString normalizeCentralName(const QString& s) {
  QString t = QString::fromUtf8(
      lyriccore::toSimplified(s.trimmed().toUtf8().toStdString()));
  t.replace(QStringLiteral("你"), QStringLiteral("祢"));
  QString out;
  for (const QChar c : t)
    if (c.isLetterOrNumber()) out += c.toLower();
  return out;
}

bool centralMarkSynced(const QString& settingsDir, const QString& title,
                       const QString& artist, const QString& lyrics) {
  const QString hash = centralSongHash(title, artist, lyrics);
  QJsonArray entries =
      readJsonArrayFile(centralSyncPath(settingsDir), "entries");
  QJsonArray kept;
  for (const QJsonValue& v : entries)
    if (v.isObject() &&
        v.toObject().value(QStringLiteral("hash")).toString() != hash)
      kept.append(v);
  QJsonObject e;
  e.insert(QStringLiteral("hash"), hash);
  e.insert(QStringLiteral("title"), title.trimmed());
  e.insert(QStringLiteral("artist"), artist.trimmed());
  kept.append(e);
  while (kept.size() > 500) kept.removeFirst();  // 只留最近 500 首
  QJsonObject root;
  root.insert(QStringLiteral("version"), 1);
  root.insert(QStringLiteral("entries"), kept);
  if (!writeJsonObjectFile(centralSyncPath(settingsDir), root))
    return false;
  // 落盘复核：读回确认哈希在册才算记上。
  return centralIsSynced(settingsDir, title, artist, lyrics);
}

bool centralIsSynced(const QString& settingsDir, const QString& title,
                     const QString& artist, const QString& lyrics) {
  const QString hash = centralSongHash(title, artist, lyrics);
  for (const QJsonValue& v :
       readJsonArrayFile(centralSyncPath(settingsDir), "entries"))
    if (v.isObject() &&
        v.toObject().value(QStringLiteral("hash")).toString() == hash)
      return true;
  // 旧单槽只读迁移：上次上传那一首仍认已同步，新记录走多槽。
  QSettings st(batch3dSettingsDir(settingsDir) +
                   QStringLiteral("/settings.ini"),
               QSettings::IniFormat);
  return st.value(QStringLiteral("tqQtCentralLastHash")).toString() ==
         hash;
}

CentralDedup centralDedupDecision(
    const QString& title, const QString& artist, const QString& lyrics,
    const std::vector<CentralExisting>& existing, bool searchOk) {
  if (!searchOk) return CentralDedup::CheckFailed;
  const QString wantTitle = normalizeCentralName(title);
  const QString wantArtist = normalizeCentralName(artist);
  const QString wantLyrics = normalizeLyricsForCompare(lyrics);
  bool conflict = false;
  bool fetchFailedSameTitle = false;
  for (const CentralExisting& e : existing) {
    if (normalizeCentralName(e.title) != wantTitle) continue;
    const QString otherArtist = normalizeCentralName(e.artist);
    if (!wantArtist.isEmpty() && !otherArtist.isEmpty() &&
        otherArtist != wantArtist)
      continue;  // 同名不同歌手是另一首歌，不算冲突
    if (!e.fetchOk) {
      fetchFailedSameTitle = true;
      continue;
    }
    if (normalizeLyricsForCompare(e.lyrics) == wantLyrics)
      return CentralDedup::AlreadySame;  // 查完全部才下结论
    conflict = true;
  }
  if (fetchFailedSameTitle && !conflict)
    return CentralDedup::CheckFailed;  // 同名条目正文取不到，不敢传
  if (conflict) return CentralDedup::Conflict;
  return CentralDedup::NotFound;
}

QString translationsSidecarPath(const QString& settingsDir) {
  return batch3dSettingsDir(settingsDir) +
         QStringLiteral("/translations.json");
}

bool persistTranslations(const QString& settingsDir,
                         const lyriccore::Song& song, const QString& lang) {
  QJsonArray lines;
  for (const auto& sec : song.sections)
    for (const auto& ln : sec.lines)
      if (!ln.translation.empty()) {
        QJsonObject o;
        o.insert(QStringLiteral("src"), QString::fromUtf8(ln.text));
        o.insert(QStringLiteral("tr"),
                 QString::fromUtf8(ln.translation));
        lines.append(o);
      }
  if (lines.isEmpty()) return false;  // 无译文不写空记录冲掉旧的
  const QString title = QString::fromUtf8(song.title).trimmed();
  const QString artist = QString::fromUtf8(song.artist).trimmed();
  QJsonArray songs =
      readJsonArrayFile(translationsSidecarPath(settingsDir), "songs");
  QJsonArray kept;
  for (const QJsonValue& v : songs) {
    if (!v.isObject()) continue;
    const QJsonObject o = v.toObject();
    if (o.value(QStringLiteral("title")).toString() == title &&
        o.value(QStringLiteral("artist")).toString() == artist)
      continue;  // 同歌新译文整体替换旧记录
    kept.append(v);
  }
  QJsonObject rec;
  rec.insert(QStringLiteral("title"), title);
  rec.insert(QStringLiteral("artist"), artist);
  rec.insert(QStringLiteral("lang"), lang);
  rec.insert(QStringLiteral("lines"), lines);
  kept.append(rec);
  while (kept.size() > 200) kept.removeFirst();
  QJsonObject root;
  root.insert(QStringLiteral("version"), 1);
  root.insert(QStringLiteral("songs"), kept);
  return writeJsonObjectFile(translationsSidecarPath(settingsDir), root);
}

int applyPersistedTranslations(const QString& settingsDir,
                               lyriccore::Song& song) {
  const QString title = QString::fromUtf8(song.title).trimmed();
  const QString artist = QString::fromUtf8(song.artist).trimmed();
  if (title.isEmpty()) return 0;
  QJsonArray storedLines;
  for (const QJsonValue& v :
       readJsonArrayFile(translationsSidecarPath(settingsDir), "songs")) {
    if (!v.isObject()) continue;
    const QJsonObject o = v.toObject();
    if (o.value(QStringLiteral("title")).toString() == title &&
        o.value(QStringLiteral("artist")).toString() == artist) {
      storedLines = o.value(QStringLiteral("lines")).toArray();
      break;
    }
  }
  if (storedLines.isEmpty()) return 0;
  // 同文多行（副歌重复）按出现序一一对应，已填行也消耗一条记录，
  // 避免恢复时错位套到下一行。
  std::map<QString, std::vector<QString>> bySrc;
  for (const QJsonValue& v : storedLines)
    if (v.isObject())
      bySrc[v.toObject().value(QStringLiteral("src")).toString()]
          .push_back(
              v.toObject().value(QStringLiteral("tr")).toString());
  std::map<QString, size_t> used;
  int filled = 0;
  for (auto& sec : song.sections)
    for (auto& ln : sec.lines) {
      const QString src = QString::fromUtf8(ln.text);
      auto it = bySrc.find(src);
      if (it == bySrc.end()) continue;
      const size_t idx = used[src]++;
      if (!ln.translation.empty() || idx >= it->second.size()) continue;
      ln.translation = it->second[idx].toUtf8().toStdString();
      ++filled;
    }
  return filled;
}
}  // namespace mwdetail

bool MainWindow::persistCurrentTranslations() {
  return mwdetail::persistTranslations(settingsDir_, song_, targetLang_);
}

int MainWindow::restorePersistedTranslations() {
  const int filled =
      mwdetail::applyPersistedTranslations(settingsDir_, song_);
  if (filled > 0 && englishCheck_) englishCheck_->setChecked(true);
  return filled;
}

const lyriccore::ThemeStyle* MainWindow::resolveThemeIn(
    const QString& id,
    const std::vector<lyriccore::ThemeStyle>& importedThemes) {
  if (auto* t = lyriccore::themeById(id.toUtf8().toStdString())) return t;
  for (const auto& t : importedThemes)
    if (t.id == id.toUtf8().toStdString()) return &t;
  return nullptr;
}

const lyriccore::ThemeStyle* MainWindow::resolveTheme(const QString& id) const {
  return resolveThemeIn(id, importedThemes_);
}

MainWindow::AdvExportSnapshot MainWindow::advExportSnapshot() const {
  AdvExportSnapshot snap;
  snap.adv = adv_;
  snap.labelLang = effectiveLabelLang();
  snap.labelBgHex = labelBgHex_;
  snap.labelTextHex = labelTextHex_;
  snap.labelClassHex = labelClassHex_;
  snap.previewBgPath = previewBgPath_;
  snap.previewBgVideoPath = previewBgVideoPath_;
  snap.importedThemes = importedThemes_;
  snap.manual = manual_;
  snap.fontFamily = fontFamily_;
  snap.textColorHex = textColorHex_;
  snap.bold = bold_; snap.italic = italic_;
  snap.align = align_; snap.lineHeight = lineHeight_;
  return snap;
}

void MainWindow::applyAdvToProOptions(lyriccore::ProOptions& opt) const {
  // 导出前保鲜：歌词改过未重跑管线时先重跑（见 ensureFreshPagesForExport）。
  // 本函数历史签名为 const，重跑需改 song_/pages_，故 const_cast 局部突破。
  ensureFreshPagesForExport(
      const_cast<MainWindow*>(this), input_, titleEdit_, artistEdit_, song_,
      const_cast<std::vector<lyriccore::Page>&>(pages_), cleanOptions(),
      [this] { return const_cast<MainWindow*>(this)->runPipeline(); });
  applyAdvToProOptionsFor(opt, pageThemes_, pages_);
}

void MainWindow::applyAdvToProOptionsFor(
    lyriccore::ProOptions& opt,
    const std::map<int, QString>& pageThemes,
    const std::vector<lyriccore::Page>& labelPages) const {
  applyAdvToProOptionsFor(opt, pageThemes, labelPages,
                          advExportSnapshot());
}

void MainWindow::applyAdvToProOptionsFor(
    lyriccore::ProOptions& opt,
    const std::map<int, QString>& pageThemes,
    const std::vector<lyriccore::Page>& labelPages,
    const AdvExportSnapshot& snap, bool applyManual) {
  // 批3-D：与单首同一套高级设置组装；逐页主题与标签分组页由调用方
  // 传被导出歌曲自身的，文件夹批量不串当前歌的主题/分页。批3集成
  // 改读入口快照（snap），后台组装不碰成员。
  const auto& a = snap.adv;
  opt.charSpacing = a.charSpacing;
  opt.paraSpacing = a.paraSpacing;
  opt.marginL = a.marginL; opt.marginT = a.marginT;
  opt.marginR = a.marginR; opt.marginB = a.marginB;
  opt.textTransform = (int)a.textTransform;
  opt.titleSizeScale = extraNum(a, "tqQtTitleSizeScale", 1.0);
  opt.auxStrokeOn = extraBool(a, "tqQtAuxStrokeOn", false);  // 审计22
  // 描边/阴影/渐变默认关（beta.7）：开关关时明确清掉主题带来的
  // 效果，不被主题/旧设置强制打开；开时用高级设置数值。
  if (a.strokeOn) {
    opt.strokeWidthAt720 = a.strokeWidth;
    opt.strokeColor = rgbOf(a.strokeColor);
  } else {
    opt.strokeWidthAt720 = 0;
  }
  if (!a.shadowOn) opt.shadow.reset();
  if (!a.textGradOn) opt.gradient.reset();
  if (a.shadowOn) {
    lyriccore::TextShadow sh;
    sh.angle = a.shadowAngle; sh.offset = a.shadowOffset;
    sh.radius = a.shadowRadius; sh.opacity = a.shadowOpacity;
    sh.color = rgbOf(a.shadowColor);
    opt.shadow = sh;
  }
  if (a.textGradOn) {
    lyriccore::TextGradient g;
    g.start = rgbOf(a.textGradFrom); g.end = rgbOf(a.textGradTo);
    g.angle = a.textGradAngle;
    opt.gradient = g;
  }
  // 歌名页单独字体/颜色/粗斜/对齐（titleStyle 覆盖入口）
  if (extraBool(a, "tqQtTitleSeparate", false)) {
    opt.titleStyle.fontName = a.titleFontKey;
    opt.titleStyle.fontFamily = a.titleFontKey;
    opt.titleStyle.color = rgbOf(a.titleColor);
    opt.titleStyle.bold = a.titleBold;
    opt.titleStyle.italic = a.titleItalic;
    opt.titleStyle.align = a.titleAlign == "left"
        ? lyriccore::TextAlign::Left
        : a.titleAlign == "right" ? lyriccore::TextAlign::Right
                                  : lyriccore::TextAlign::Center;
  }
  opt.shape.kind = a.shapeKind;
  opt.shape.fill = rgbOf(a.shapeFill);
  opt.shape.fillAlpha = a.shapeFillAlpha;
  opt.shape.strokeOn = a.shapeStrokeOn;
  opt.shape.strokeW = a.shapeStrokeW;
  opt.shape.strokeColor = rgbOf(a.shapeStrokeColor);
  opt.shape.strokeStyle = (int)a.strokeStyle;
  opt.shape.pos = a.shapePos;
  opt.shape.round = a.shapeRound;
  opt.shape.sides = (int)a.shapeSides;
  opt.shape.w = a.shapeW.value_or(0);
  opt.shape.h = a.shapeH.value_or(0);
  opt.revealMode = a.revealMode;
  applyNextLineExtra(a, opt);
  for (const auto& [k, v] : a.labelColors.objectValue)
    if (v.isString()) opt.labelColors[k] = rgbOf(v.stringValue);
  for (const auto& [k, v] : a.labelHotKeys.objectValue)
    if (v.isString()) opt.labelHotKeys[k] = v.stringValue;
  // 差异化类色进导出选项（与预览同源）；逐段色在 core 内最高优先。
  for (const auto& [k, v] : snap.labelClassHex)
    opt.labelClassColors[k.toStdString()] =
        lyriccore::hexToRgb(v.toStdString());
  (void)labelPages;
  // 转场/滚动（extra）
  const int tr = (int)extraNum(a, "tqQtTransition", 0);
  opt.transition = tr == 1 ? lyriccore::TransitionKind::Door
      : tr == 2 ? lyriccore::TransitionKind::Amoeba
      : tr == 3 ? lyriccore::TransitionKind::KaleidoscopeWipe
      : tr == 4 ? lyriccore::TransitionKind::FlyIn
                : lyriccore::TransitionKind::None;
  opt.transitionDuration = extraNum(a, "tqQtTransitionDuration", 1.0);
  {
    // 参数恒填（全歌关也填）：逐页强制滚/滚动文本分页要用同一套
    // 速度/方向/重复/淡化，且歌名歌词保持不滚（enabled 只管全歌）。
    opt.textScroller.enabled = extraBool(a, "tqQtScrollerOn", false);
    opt.textScroller.rate = extraNum(a, "tqQtScrollerRate", 0.15);
    opt.textScroller.repeat = extraBool(a, "tqQtScrollerRepeat", true);
    opt.textScroller.repeatDistance =
        extraNum(a, "tqQtScrollerRepeatDistance", 0.06172839506172839);
    opt.textScroller.fadeLeft = extraNum(a, "tqQtScrollerFade", 0.087);
    opt.textScroller.fadeRight =
        extraNum(a, "tqQtScrollerFadeRight", opt.textScroller.fadeLeft);
    const int dir = (int)extraNum(a, "tqQtScrollerDirection", 0);
    opt.textScroller.direction =
        dir == 1 ? lyriccore::ScrollDirection::Right
        : dir == 2 ? lyriccore::ScrollDirection::Up
        : dir == 3 ? lyriccore::ScrollDirection::Down
                   : lyriccore::ScrollDirection::Left;
    opt.textScroller.startsOffScreen =
        extraBool(a, "tqQtScrollerStartsOff", false);
    opt.textScroller.onLyrics = extraBool(a, "tqQtScrollerOnLyrics", true);
    opt.textScroller.onTitle = extraBool(a, "tqQtScrollerOnTitle", true);
    opt.textScroller.onNextLine =
        extraBool(a, "tqQtScrollerOnNextLine", false);
    opt.textScroller.onLabel = extraBool(a, "tqQtScrollerOnLabel", false);
    opt.textScroller.onCustom = extraBool(a, "tqQtScrollerOnCustom", false);
    opt.customNoticeText = extraStr(a, "tqQtCustomNoticeText");
  }
  opt.ccli.author = extraStr(a, "tqQtCcliAuthor");
  opt.ccli.artist = extraStr(a, "tqQtCcliArtist");
  opt.ccli.songTitle = extraStr(a, "tqQtCcliTitle");
  opt.ccli.publisher = extraStr(a, "tqQtCcliPublisher");
  opt.ccli.year = (int)extraNum(a, "tqQtCcliYear", 0);
  opt.ccli.number = (int)extraNum(a, "tqQtCcliNumber", 0);
  // 逐页主题
  for (const auto& [idx, id] : pageThemes) {
    lyriccore::PageStyleOverride po;
    po.themeId = id.toUtf8().toStdString();
    if (auto* t = resolveThemeIn(id, snap.importedThemes)) {
      po.fontName = t->fontName;
      po.fontFamily = t->fontFamily;
      po.color = t->color();
      po.gradient = t->gradient;
      po.strokeColor = t->strokeColor();
      po.strokeWidthAt720 = t->size > 0 ? 100.0 * t->strokeWidth / t->size : 0;
      po.bold = t->bold;
      po.italic = t->italic;
      po.align = t->align;
      po.lineHeight = t->lineHeight;
      if (t->hasShadow) po.shadow = t->textShadow();
      if (!a.strokeOn) po.strokeWidthAt720 = 0;
      if (!a.shadowOn) po.shadow.reset();
      if (!a.textGradOn) po.gradient.reset();
    }
    opt.pageStyles[idx] = po;
  }
  if (applyManual) {
    // 逐页滚动/滚动文本分页是当前歌页序口径，文件夹批量其它歌不串
    for (const auto& [idx, on] : parsePageScrollSpec(QString::fromUtf8(
             extraStr(a, "tqQtPageScroll"))))
      opt.pageStyles[idx].scroll = on;
    opt.scrollPages = parseScrollPagesSpec(
        QString::fromUtf8(extraStr(a, "tqQtScrollPages")));
  }
  if (applyManual && snap.manual.any()) {
    const auto align = static_cast<lyriccore::TextAlign>(snap.align);
    if (snap.manual.font) {
      opt.fontName = snap.fontFamily.toUtf8().toStdString();
      opt.fontFamily = opt.fontName;
    }
    if (snap.manual.color) {
      opt.color = lyriccore::hexToRgb(snap.textColorHex.toStdString());
      opt.gradient.reset();
    }
    if (snap.manual.bold) opt.bold = snap.bold;
    if (snap.manual.italic) opt.italic = snap.italic;
    if (snap.manual.align) opt.align = align;
    if (snap.manual.lineHeight) opt.lineHeight = snap.lineHeight;
    for (auto& [idx, po] : opt.pageStyles) {
      (void)idx;
      if (snap.manual.font) {
        po.fontName = snap.fontFamily.toUtf8().toStdString();
        po.fontFamily = po.fontName;
      }
      if (snap.manual.color) {
        po.color = opt.color;
        po.gradient.reset();
      }
      if (snap.manual.bold) po.bold = snap.bold;
      if (snap.manual.italic) po.italic = snap.italic;
      if (snap.manual.align) po.align = align;
      if (snap.manual.lineHeight) po.lineHeight = snap.lineHeight;
    }
  }
  // 背景视频每页挂载（引用本体路径；>100MB 仍只写引用，probundle 不进包）
  if (!snap.previewBgVideoPath.isEmpty()) {
    lyriccore::MediaRef media;
    media.kind = lyriccore::MediaRef::Kind::Video;
    media.absolutePath = snap.previewBgVideoPath.toUtf8().toStdString();
    media.displayName =
        QFileInfo(snap.previewBgVideoPath).completeBaseName().toUtf8().toStdString();
    opt.backgroundMedia = media;
  }
  // 编排/时间线（审计 F07/F08，批4集成补 app 入口）：高级设置
  // 文本口径存 adv extra——编排每行「名称=分组1,分组2」（空=
  // core 默认 Master 全分组）、触发点每行「秒,页序(1基),名称」。
  // 解析容错：坏行跳过不整表丢弃；页序转 core 0 基 cue 序。
  opt.writeArrangement = extraBool(a, "tqQtWriteArrangement", true);
  opt.selectedArrangement = extraStr(a, "tqQtSelectedArrangement");
  {
    const QString text = QString::fromUtf8(
        extraStr(a, "tqQtArrangements"));
    for (const QString& line : text.split('\n')) {
      const int eq = line.indexOf('=');
      if (eq <= 0) continue;
      lyriccore::ArrangementSettings arr;
      arr.name = line.left(eq).trimmed().toUtf8().toStdString();
      if (arr.name.empty()) continue;
      for (const QString& g : line.mid(eq + 1).split(','))
        if (!g.trimmed().isEmpty())
          arr.groupNames.push_back(g.trimmed().toUtf8().toStdString());
      opt.arrangements.push_back(arr);
    }
  }
  opt.writeTimeline = extraBool(a, "tqQtWriteTimeline", true);
  opt.timelineDuration = extraNum(a, "tqQtTimelineDuration", 300);
  opt.timelineLoop = extraBool(a, "tqQtTimelineLoop", false);
  opt.timelineTimecodeEnable =
      extraBool(a, "tqQtTimelineTimecode", false);
  opt.timelineTimecodeOffset =
      extraNum(a, "tqQtTimelineTimecodeOffset", 0);
  {
    const QString text = QString::fromUtf8(
        extraStr(a, "tqQtTimelineCues"));
    for (const QString& line : text.split('\n')) {
      const QStringList parts = line.split(',');
      if (parts.size() < 2) continue;
      bool okT = false, okP = false;
      const double t = parts[0].trimmed().toDouble(&okT);
      const int page1 = parts[1].trimmed().toInt(&okP);
      if (!okT || !okP || page1 < 1) continue;
      lyriccore::TimelineCueSettings cue;
      cue.triggerTime = t;
      cue.pageIndex = page1 - 1;
      if (parts.size() > 2)
        cue.name = parts.mid(2).join(',').trimmed().toUtf8().toStdString();
      opt.timelineCues.push_back(cue);
    }
  }
  const QString titleMedia = QString::fromUtf8(
      extraStr(a, "tqQtTitleMediaPath"));
  if (!titleMedia.isEmpty()) {
    lyriccore::MediaRef media;
    media.kind = titleMedia.endsWith(QStringLiteral(".mp3"), Qt::CaseInsensitive) ||
                         titleMedia.endsWith(QStringLiteral(".wav"), Qt::CaseInsensitive)
                     ? lyriccore::MediaRef::Kind::Audio
                     : lyriccore::MediaRef::Kind::Video;
    media.absolutePath = titleMedia.toUtf8().toStdString();
    media.displayName =
        QFileInfo(titleMedia).completeBaseName().toUtf8().toStdString();
    opt.media = media;
  }
}

void MainWindow::applyAdvToPptxOptions(lyriccore::PptxOptions& opt) const {
  // 同 .pro：导出前保鲜分页（.pptx 标签背景色是页角标签底色，
  // 不覆盖分组色，默认 #335577 保持原样，不做优先级纠正）。
  ensureFreshPagesForExport(
      const_cast<MainWindow*>(this), input_, titleEdit_, artistEdit_, song_,
      const_cast<std::vector<lyriccore::Page>&>(pages_), cleanOptions(),
      [this] { return const_cast<MainWindow*>(this)->runPipeline(); });
  applyAdvToPptxOptionsFor(opt, pageThemes_);
}

void MainWindow::applyAdvToPptxOptionsFor(
    lyriccore::PptxOptions& opt,
    const std::map<int, QString>& pageThemes) const {
  applyAdvToPptxOptionsFor(opt, pageThemes, advExportSnapshot());
}

void MainWindow::applyAdvToPptxOptionsFor(
    lyriccore::PptxOptions& opt,
    const std::map<int, QString>& pageThemes,
    const AdvExportSnapshot& snap, bool applyManual) {
  const auto& a = snap.adv;
  opt.charSpacing = a.charSpacing;
  for (const auto& [k, v] : snap.labelClassHex)
    opt.labelClassColors[k.toStdString()] =
        lyriccore::hexToRgb(v.toStdString());
  opt.paraSpacing = a.paraSpacing;
  opt.marginL = a.marginL; opt.marginT = a.marginT;
  opt.marginR = a.marginR; opt.marginB = a.marginB;
  opt.textTransform = (int)a.textTransform;
  opt.titleSizeScale = extraNum(a, "tqQtTitleSizeScale", 1.0);
  opt.auxStrokeOn = extraBool(a, "tqQtAuxStrokeOn", false);  // 审计22
  if (a.strokeOn) {
    opt.strokeWidthPt = a.strokeWidth / 10.0;
    opt.strokeColor = rgbOf(a.strokeColor);
  } else {
    opt.strokeWidthPt = 0;
  }
  if (!a.shadowOn) opt.shadow.reset();
  if (!a.textGradOn) opt.gradient.reset();
  if (a.shadowOn) {
    lyriccore::TextShadow sh;
    sh.angle = a.shadowAngle; sh.offset = a.shadowOffset;
    sh.radius = a.shadowRadius; sh.opacity = a.shadowOpacity;
    sh.color = rgbOf(a.shadowColor);
    opt.shadow = sh;
  }
  if (a.textGradOn) {
    lyriccore::TextGradient g;
    g.start = rgbOf(a.textGradFrom); g.end = rgbOf(a.textGradTo);
    g.angle = a.textGradAngle;
    opt.gradient = g;
  }
  opt.shape.kind = a.shapeKind;
  opt.shape.fill = rgbOf(a.shapeFill);
  opt.shape.fillAlpha = a.shapeFillAlpha;
  opt.shape.strokeOn = a.shapeStrokeOn;
  opt.shape.strokeW = a.shapeStrokeW;
  opt.shape.strokeColor = rgbOf(a.shapeStrokeColor);
  opt.shape.strokeStyle = (int)a.strokeStyle;
  opt.shape.pos = a.shapePos;
  opt.shape.round = a.shapeRound;
  opt.shape.sides = (int)a.shapeSides;
  opt.shape.w = a.shapeW.value_or(0);
  opt.shape.h = a.shapeH.value_or(0);
  applyNextLineExtra(a, opt);
  for (const auto& [idx, id] : pageThemes) {
    lyriccore::PageStyleOverride po;
    po.themeId = id.toUtf8().toStdString();
    if (auto* t = resolveThemeIn(id, snap.importedThemes)) {
      po.fontFamily = t->fontFamily;
      po.color = t->color();
      po.gradient = t->gradient;
      po.strokeColor = t->strokeColor();
      po.strokeWidthAt720 = t->size > 0 ? 100.0 * t->strokeWidth / t->size : 0;
      po.bold = t->bold;
      po.italic = t->italic;
      if (t->hasShadow) po.shadow = t->textShadow();
      if (!a.strokeOn) po.strokeWidthAt720 = 0;
      if (!a.shadowOn) po.shadow.reset();
      if (!a.textGradOn) po.gradient.reset();
    }
    opt.pageStyles[idx] = po;
  }
  if (applyManual)
    opt.scrollPages = parseScrollPagesSpec(
        QString::fromUtf8(extraStr(a, "tqQtScrollPages")));
  if (applyManual && snap.manual.any()) {
    const auto align = static_cast<lyriccore::TextAlign>(snap.align);
    if (snap.manual.font) opt.fontName = snap.fontFamily.toStdString();
    if (snap.manual.color) {
      opt.color = lyriccore::hexToRgb(snap.textColorHex.toStdString());
      opt.gradient.reset();
    }
    if (snap.manual.bold) opt.bold = snap.bold;
    if (snap.manual.italic) opt.italic = snap.italic;
    if (snap.manual.align) opt.align = align;
    if (snap.manual.lineHeight) opt.lineHeight = snap.lineHeight;
    for (auto& [idx, po] : opt.pageStyles) {
      (void)idx;
      if (snap.manual.font) po.fontFamily = snap.fontFamily.toStdString();
      if (snap.manual.color) { po.color = opt.color; po.gradient.reset(); }
      if (snap.manual.bold) po.bold = snap.bold;
      if (snap.manual.italic) po.italic = snap.italic;
      if (snap.manual.align) po.align = align;
      if (snap.manual.lineHeight) po.lineHeight = snap.lineHeight;
    }
  }
  // 背景图进 pptx（预览背景图字节）
  if (!snap.previewBgPath.isEmpty()) {
    QFile f(snap.previewBgPath);
    const QString ext = QFileInfo(snap.previewBgPath).suffix().toLower();
    if (f.open(QIODevice::ReadOnly) &&
        (ext == "png" || ext == "jpg" || ext == "jpeg")) {
      const QByteArray bytes = f.readAll();
      opt.backgroundImage.assign(bytes.begin(), bytes.end());
      opt.backgroundImageExt = ext == "jpeg" ? "jpg" : ext.toStdString();
    }
  }
}

void MainWindow::applyAdvancedToExports() {
  // 高级回同步（beta.8 P1）：保存后字体页/段落页控件跟随新值，
  // 不再 stale（fx 开关/下一句/快捷键冲突/下一句颜色等）。
  refreshFontPreview();
  if (auto* c = findChild<QCheckBox*>(QStringLiteral("nextLineCheck"))) {
    QSignalBlocker block(c);
    c->setChecked(extraBool(adv_, "tqQtNextLine", false));
  }
  if (auto* c = findChild<QCheckBox*>(
          QStringLiteral("nextLineStrokeFollowCheck"))) {
    QSignalBlocker block(c);
    c->setChecked(extraBool(adv_, "tqQtNextLineStrokeFollow", true));
  }
  {
    QString cur = QStringLiteral("#bbbbbb");
    if (auto* v = adv_.extra.find("tqQtNextLineColor");
        v && v->isString() && !v->stringValue.empty())
      cur = QString::fromUtf8(v->stringValue);
    if (auto* hex = findChild<QLineEdit*>(
            QStringLiteral("nextLineColorHexEdit"))) {
      QSignalBlocker block(hex);
      hex->setText(cur);
    }
    if (auto* pal = findChild<QComboBox*>(
            QStringLiteral("nextLineColorPalette")))
      colorpalette::sync(pal, cur);
    if (auto* sw = findChild<QPushButton*>(
            QStringLiteral("nextLineColorSwatch")))
      sw->setStyleSheet(
          QStringLiteral("background:%1;border:1px solid #888;"
                         "border-radius:6px;min-width:36px;max-width:36px;"
                         "min-height:28px;max-height:28px")
              .arg(QColor(cur).isValid() ? QColor(cur).name()
                                         : QStringLiteral("#bbbbbb")));
  }
  // 分组快捷键下拉逐类回同步 + 冲突提示刷新（触发 changed）
  static const struct { const char* id; const char* obj; } kHk[] = {
      {"verse","labelClassVerseHotKey"},
      {"prechorus","labelClassPrechorusHotKey"},
      {"chorus","labelClassChorusHotKey"},
      {"postchorus","labelClassPostchorusHotKey"},
      {"bridge","labelClassBridgeHotKey"},
      {"intro","labelClassIntroHotKey"},
      {"interlude","labelClassInterludeHotKey"},
      {"outro","labelClassOutroHotKey"},
      {"rap","labelClassRapHotKey"},
      {"solo","labelClassSoloHotKey"},
      {"other","labelBgHotKey"}};
  for (const auto& hk : kHk) {
    auto* combo = findChild<QComboBox*>(QLatin1String(hk.obj));
    if (!combo) continue;
    QString want;
    if (auto* v = adv_.labelHotKeys.find(hk.id); v && v->isString()) {
      want = QString::fromUtf8(v->stringValue).toUpper();
      if (want == QStringLiteral("NONE")) want = QStringLiteral("none");
    }
    const int i = combo->findData(want);
    if (i >= 0 && i != combo->currentIndex())
      combo->setCurrentIndex(i);  // 触发冲突提示刷新
  }
  refreshPreviewCanvas();
  scheduleAutoSave();
}

QDialog* MainWindow::createAdvancedSettingsDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("advancedSettingsDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.advTitle")));
  dialog->resize(640, 760);
  auto* outer = new QVBoxLayout(dialog);
  auto* scroll = new QScrollArea(dialog);
  scroll->setWidgetResizable(true);
  auto* body = new QWidget(scroll);
  auto* form = new QFormLayout(body);
  scroll->setWidget(body);
  outer->addWidget(scroll, 1);
  auto& a = adv_;
  auto dbl = [&](const char* name, double v, double lo, double hi,
                 double step = 1.0) {
    auto* sp = new QDoubleSpinBox(body);
    sp->setObjectName(QLatin1String(name));
    sp->setRange(lo, hi); sp->setSingleStep(step); sp->setValue(v);
    return sp;
  };
  auto chk = [&](const char* name, const QString& label, bool v) {
    auto* c = new QCheckBox(label, body);
    c->setObjectName(QLatin1String(name)); c->setChecked(v);
    return c;
  };
  auto edit = [&](const char* name, const std::string& v) {
    auto* e = new QLineEdit(QString::fromUtf8(v), body);
    e->setObjectName(QLatin1String(name));
    return e;
  };
  auto combo = [&](const char* name, const QStringList& items, int cur) {
    auto* c = new QComboBox(body);
    c->setObjectName(QLatin1String(name));
    c->addItems(items); c->setCurrentIndex(qBound(0, cur, (int)items.size() - 1));
    return c;
  };
  // 分组整理（beta.8 用户定）：分组标题行 + 颜色行（hex+色板）
  auto groupHead = [&](const char* name, const QString& text) {
    auto* l = new QLabel(text, body);
    l->setObjectName(QLatin1String(name));
    l->setStyleSheet(QStringLiteral(
        "font-weight:bold;font-size:15px;margin-top:10px"));
    form->addRow(l);
    return l;
  };
  auto colorRow = [&](QLineEdit* hex, const char* paletteName) {
    auto* row = new QHBoxLayout();
    row->addWidget(hex);
    row->addWidget(colorpalette::makeForHex(
        body, QLatin1String(paletteName), hex,
        uiTr(QStringLiteral("qt.paletteCustom"))));
    return row;
  };
  groupHead("advGroupFx", uiTr(QStringLiteral("qt.advGroupFx")));
  // 描边/阴影/渐变
  auto* strokeOn = chk("advStrokeOn", uiTr(QStringLiteral("qt.advStrokeOn")), a.strokeOn);
  auto* strokeW = dbl("advStrokeW", a.strokeWidth, 0, 40, 0.5);
  auto* strokeColor = edit("advStrokeColor", a.strokeColor);
  auto* shadowOn = chk("advShadowOn", uiTr(QStringLiteral("qt.advShadowOn")), a.shadowOn);
  auto* shadowAngle = dbl("advShadowAngle", a.shadowAngle, 0, 360, 5);
  auto* shadowOffset = dbl("advShadowOffset", a.shadowOffset, 0, 60);
  auto* shadowRadius = dbl("advShadowRadius", a.shadowRadius, 0, 60);
  auto* shadowOpacity = dbl("advShadowOpacity", a.shadowOpacity, 0, 1, 0.05);
  auto* shadowColor = edit("advShadowColor", a.shadowColor);
  auto* gradOn = chk("advGradOn", uiTr(QStringLiteral("qt.advGradOn")), a.textGradOn);
  auto* gradFrom = edit("advGradFrom", a.textGradFrom);
  auto* gradTo = edit("advGradTo", a.textGradTo);
  auto* gradAngle = dbl("advGradAngle", a.textGradAngle, 0, 360, 5);
  form->addRow(strokeOn, strokeW);
  form->addRow(uiTr(QStringLiteral("qt.advStrokeColor")),
               colorRow(strokeColor, "advStrokeColorPalette"));
  form->addRow(shadowOn, shadowAngle);
  form->addRow(uiTr(QStringLiteral("qt.advShadowOffset")), shadowOffset);
  form->addRow(QString(), shadowRadius);
  form->addRow(uiTr(QStringLiteral("qt.advShadowOpacity")), shadowOpacity);
  form->addRow(QString(), colorRow(shadowColor, "advShadowColorPalette"));
  form->addRow(gradOn, gradAngle);
  form->addRow(uiTr(QStringLiteral("qt.advGradColors")),
               colorRow(gradFrom, "advGradFromPalette"));
  form->addRow(QString(), colorRow(gradTo, "advGradToPalette"));
  groupHead("advGroupPara", uiTr(QStringLiteral("qt.advGroupPara")));
  // 字距/段距/边距/大小写
  auto* charSpacing = dbl("advCharSpacing", a.charSpacing, -20, 60, 0.5);
  auto* paraSpacing = dbl("advParaSpacing", a.paraSpacing, -40, 120);
  auto* marginL = dbl("advMarginL", a.marginL, 0, 400);
  auto* marginT = dbl("advMarginT", a.marginT, 0, 300);
  auto* marginR = dbl("advMarginR", a.marginR, 0, 400);
  auto* marginB = dbl("advMarginB", a.marginB, 0, 300);
  auto* transform = combo("advTextTransform",
      {uiTr(QStringLiteral("qt.advTransformNone")), uiTr(QStringLiteral("qt.advTransformUpper")),
       uiTr(QStringLiteral("qt.advTransformLower")), uiTr(QStringLiteral("qt.advTransformTitle"))},
      (int)a.textTransform);
  form->addRow(uiTr(QStringLiteral("qt.advCharSpacing")), charSpacing);
  form->addRow(uiTr(QStringLiteral("qt.advParaSpacing")), paraSpacing);
  form->addRow(uiTr(QStringLiteral("qt.advMarginLT")), marginL);
  form->addRow(QString(), marginT);
  form->addRow(uiTr(QStringLiteral("qt.advMarginRB")), marginR);
  form->addRow(QString(), marginB);
  form->addRow(uiTr(QStringLiteral("qt.advTransform")), transform);
  groupHead("advGroupTitle", uiTr(QStringLiteral("qt.advGroupTitle")));
  // 歌名页单独
  auto* titleSep = chk("advTitleSeparate",
      uiTr(QStringLiteral("qt.advTitleSeparate")), extraBool(a, "tqQtTitleSeparate", false));
  // 歌名字体可选下拉（beta.8）：自身字体预览+拖动条，空=跟随歌词
  // 字体；旧 key/未装字体保留占位不静默丢。
  auto* titleFont = new QComboBox(body);
  titleFont->setObjectName(QStringLiteral("advTitleFont"));
  fontcombo::setupView(titleFont, QStringLiteral("advTitleFontView"));
  titleFont->setMinimumWidth(320);
  {
    const QString cur = QString::fromUtf8(a.titleFontKey);
    titleFont->addItem(uiTr(QStringLiteral("qt.titleFontFollow")),
                       QString());
    for (const QString& fam : systemFontFamilies()) {
      const QString disp = QString::fromUtf8(
          lyriccore::fontDisplayName(fam.toUtf8().toStdString()));
      titleFont->addItem(isRecommendedFont(fam)
                             ? disp + QStringLiteral(" ★")
                             : disp,
                         fam);
    }
    int idx = titleFont->findData(cur);
    if (idx < 0 && !cur.isEmpty()) {
      titleFont->insertItem(1, cur, cur);
      idx = 1;
    }
    titleFont->setCurrentIndex(idx >= 0 ? idx : 0);
  }
  auto* titleColor = edit("advTitleColor", a.titleColor);
  auto* titleScale = dbl("advTitleScale",
      extraNum(a, "tqQtTitleSizeScale", 1.0), 0.4, 2.5, 0.05);
  auto* titleBold = chk("advTitleBold", uiTr(QStringLiteral("qt.advTitleBold")), a.titleBold);
  auto* titleItalic = chk("advTitleItalic", uiTr(QStringLiteral("qt.advTitleItalic")), a.titleItalic);
  form->addRow(titleSep, titleScale);
  form->addRow(uiTr(QStringLiteral("qt.advTitleFontColor")), titleFont);
  form->addRow(QString(), colorRow(titleColor, "advTitleColorPalette"));
  form->addRow(titleBold, titleItalic);
  groupHead("advGroupShape", uiTr(QStringLiteral("qt.advGroupShape")));
  // 形状/逐行/下一句
  const QStringList shapeKinds = {"none","rect","round","ellipse","triangle",
      "rtriangle","diamond","star","polygon","arrow"};
  auto* shapeKind = combo("advShapeKind",
      {uiTr(QStringLiteral("qt.advShapeNone")), uiTr(QStringLiteral("qt.advShapeRect")), uiTr(QStringLiteral("qt.advShapeRound")),
       uiTr(QStringLiteral("qt.advShapeEllipse")), uiTr(QStringLiteral("qt.advShapeTriangle")), uiTr(QStringLiteral("qt.advShapeRTriangle")),
       uiTr(QStringLiteral("qt.advShapeDiamond")), uiTr(QStringLiteral("qt.advShapeStar")), uiTr(QStringLiteral("qt.advShapePolygon")),
       uiTr(QStringLiteral("qt.advShapeArrow"))},
      qMax(0, (int)shapeKinds.indexOf(QString::fromUtf8(a.shapeKind))));
  auto* shapeFill = edit("advShapeFill", a.shapeFill);
  auto* shapeAlpha = dbl("advShapeAlpha", a.shapeFillAlpha, 0, 1, 0.05);
  auto* shapeStrokeOn = chk("advShapeStrokeOn", uiTr(QStringLiteral("qt.advShapeStrokeOn")), a.shapeStrokeOn);
  auto* shapeStrokeW = dbl("advShapeStrokeW", a.shapeStrokeW, 0, 30, 0.5);
  auto* shapeStrokeColor = edit("advShapeStrokeColor", a.shapeStrokeColor);
  auto* shapeStyle = combo("advShapeStyle",
      {uiTr(QStringLiteral("qt.advLineSolid")), uiTr(QStringLiteral("qt.advLineSquareDash")),
       uiTr(QStringLiteral("qt.advLineShortDash")), uiTr(QStringLiteral("qt.advLineLongDash"))}, (int)a.strokeStyle);
  const QStringList shapePosList = {"text","full","bottom","top"};
  auto* shapePos = combo("advShapePos",
      {uiTr(QStringLiteral("qt.advShapePosText")), uiTr(QStringLiteral("qt.advShapePosFull")),
       uiTr(QStringLiteral("qt.advShapePosBottom")), uiTr(QStringLiteral("qt.advShapePosTop"))},
      qMax(0, (int)shapePosList.indexOf(QString::fromUtf8(a.shapePos))));
  auto* reveal = combo("advRevealMode",
      {uiTr(QStringLiteral("qt.advRevealPage")), uiTr(QStringLiteral("qt.advRevealLine")),
       uiTr(QStringLiteral("qt.advRevealWord"))},
      a.revealMode == "line" ? 1 : a.revealMode == "word" ? 2 : 0);
  auto* nextLine = chk("advNextLine", uiTr(QStringLiteral("qt.advNextLine")),
                       extraBool(a, "tqQtNextLine", false));
  form->addRow(uiTr(QStringLiteral("qt.advShapeKind")), shapeKind);
  form->addRow(uiTr(QStringLiteral("qt.advShapeFill")),
               colorRow(shapeFill, "advShapeFillPalette"));
  form->addRow(QString(), shapeAlpha);
  form->addRow(shapeStrokeOn, shapeStrokeW);
  form->addRow(uiTr(QStringLiteral("qt.advShapeStroke")),
               colorRow(shapeStrokeColor, "advShapeStrokeColorPalette"));
  form->addRow(QString(), shapeStyle);
  form->addRow(uiTr(QStringLiteral("qt.advShapePos")), shapePos);
  form->addRow(uiTr(QStringLiteral("qt.advRevealLine")), reveal);
  form->addRow(nextLine);
  groupHead("advGroupLabel", uiTr(QStringLiteral("qt.advGroupLabel")));
  // 段落名颜色/快捷键（每行 段落名=#rrggbb 或 段落名=A）
  auto* labelColors = new QPlainTextEdit(body);
  labelColors->setObjectName(QStringLiteral("advLabelColors"));
  {
    QStringList lines;
    for (const auto& [k, v] : a.labelColors.objectValue)
      if (v.isString())
        lines << QString::fromUtf8(k) + "=" + QString::fromUtf8(v.stringValue);
    labelColors->setPlainText(lines.join('\n'));
  }
  auto* labelKeys = new QPlainTextEdit(body);
  labelKeys->setObjectName(QStringLiteral("advLabelHotKeys"));
  {
    QStringList lines;
    for (const auto& [k, v] : a.labelHotKeys.objectValue)
      if (v.isString())
        lines << QString::fromUtf8(k) + "=" + QString::fromUtf8(v.stringValue);
    labelKeys->setPlainText(lines.join('\n'));
  }
  form->addRow(uiTr(QStringLiteral("qt.advLabelColors")), labelColors);
  form->addRow(uiTr(QStringLiteral("qt.advLabelKeys")), labelKeys);
  groupHead("advGroupTransition",
            uiTr(QStringLiteral("qt.advGroupTransition")));
  // 转场/媒体/滚动
  auto* transition = combo("advTransition",
      {uiTr(QStringLiteral("qt.advTransitionNone")), QStringLiteral("Door"),
       QStringLiteral("Amoeba"), QStringLiteral("Kaleidoscope Wipe"),
       QStringLiteral("Fly In")},
      (int)extraNum(a, "tqQtTransition", 0));
  auto* transitionDur = dbl("advTransitionDur",
      extraNum(a, "tqQtTransitionDuration", 1.0), 0.1, 10, 0.1);
  auto* titleMedia = edit("advTitleMedia", extraStr(a, "tqQtTitleMediaPath"));
  auto* scrollerOn = chk("advScrollerOn", uiTr(QStringLiteral("qt.advScrollerOn")),
                         extraBool(a, "tqQtScrollerOn", false));
  auto* scrollerRate = dbl("advScrollerRate",
      extraNum(a, "tqQtScrollerRate", 0.15), 0.01, 3, 0.01);
  form->addRow(uiTr(QStringLiteral("qt.advTransition")), transition);
  form->addRow(QString(), transitionDur);
  form->addRow(uiTr(QStringLiteral("qt.advTitleMedia")), titleMedia);
  form->addRow(scrollerOn, scrollerRate);
  // 滚动文本可选对象/速度方向重复淡化（beta.8 用户定）
  auto* scOnLyrics = chk("advScrollerOnLyrics",
      uiTr(QStringLiteral("qt.scrollerOnLyrics")),
      extraBool(a, "tqQtScrollerOnLyrics", true));
  auto* scOnTitle = chk("advScrollerOnTitle",
      uiTr(QStringLiteral("qt.scrollerOnTitle")),
      extraBool(a, "tqQtScrollerOnTitle", true));
  auto* scOnNext = chk("advScrollerOnNextLine",
      uiTr(QStringLiteral("qt.scrollerOnNextLine")),
      extraBool(a, "tqQtScrollerOnNextLine", false));
  auto* scOnLabel = chk("advScrollerOnLabel",
      uiTr(QStringLiteral("qt.scrollerOnLabel")),
      extraBool(a, "tqQtScrollerOnLabel", false));
  auto* scOnCustom = chk("advScrollerOnCustom",
      uiTr(QStringLiteral("qt.scrollerOnCustom")),
      extraBool(a, "tqQtScrollerOnCustom", false));
  auto* scCustomText = edit("advCustomNoticeText",
                            extraStr(a, "tqQtCustomNoticeText"));
  auto* scDirection = combo("advScrollerDirection",
      {uiTr(QStringLiteral("qt.scrollerDirLeft")),
       uiTr(QStringLiteral("qt.scrollerDirRight")),
       uiTr(QStringLiteral("qt.scrollerDirUp")),
       uiTr(QStringLiteral("qt.scrollerDirDown"))},
      (int)extraNum(a, "tqQtScrollerDirection", 0));
  auto* scRepeat = chk("advScrollerRepeat",
      uiTr(QStringLiteral("qt.scrollerRepeat")),
      extraBool(a, "tqQtScrollerRepeat", true));
  auto* scRepeatDist = dbl("advScrollerRepeatDistance",
      extraNum(a, "tqQtScrollerRepeatDistance", 0.06172839506172839),
      0, 1, 0.01);
  auto* scFadeL = dbl("advScrollerFadeLeft",
      extraNum(a, "tqQtScrollerFade", 0.087), 0, 0.5, 0.01);
  auto* scFadeR = dbl("advScrollerFadeRight",
      extraNum(a, "tqQtScrollerFadeRight",
               extraNum(a, "tqQtScrollerFade", 0.087)), 0, 0.5, 0.01);
  auto* scStartsOff = chk("advScrollerStartsOff",
      uiTr(QStringLiteral("qt.scrollerStartsOff")),
      extraBool(a, "tqQtScrollerStartsOff", false));
  form->addRow(uiTr(QStringLiteral("qt.scrollerTargets")), scOnLyrics);
  form->addRow(QString(), scOnTitle);
  form->addRow(QString(), scOnNext);
  form->addRow(QString(), scOnLabel);
  form->addRow(QString(), scOnCustom);
  form->addRow(uiTr(QStringLiteral("qt.customNoticeText")), scCustomText);
  form->addRow(uiTr(QStringLiteral("qt.scrollerDirection")), scDirection);
  form->addRow(scRepeat, scRepeatDist);
  form->addRow(uiTr(QStringLiteral("qt.scrollerFade")), scFadeL);
  form->addRow(QString(), scFadeR);
  form->addRow(scStartsOff);
  // 逐页滚动 + 滚动文本分页（用户定）：歌名歌词不滚只滚新增页，
  // 不必打开全歌滚动；预览右键同口径写同一 extra。
  auto* scrollHint = new QLabel(
      uiTr(QStringLiteral("qt.scrollPagesHint")), body);
  scrollHint->setObjectName(QStringLiteral("advScrollPagesHint"));
  scrollHint->setWordWrap(true);
  form->addRow(scrollHint);
  auto* pageScroll = edit("advPageScroll", extraStr(a, "tqQtPageScroll"));
  pageScroll->setPlaceholderText(
      uiTr(QStringLiteral("qt.advPageScrollPh")));
  form->addRow(uiTr(QStringLiteral("qt.advPageScroll")), pageScroll);
  auto* scrollPages = new QPlainTextEdit(body);
  scrollPages->setObjectName(QStringLiteral("advScrollPages"));
  scrollPages->setPlainText(
      QString::fromUtf8(extraStr(a, "tqQtScrollPages")));
  scrollPages->setPlaceholderText(
      uiTr(QStringLiteral("qt.advScrollPagesPh")));
  form->addRow(uiTr(QStringLiteral("qt.advScrollPages")), scrollPages);
  groupHead("advGroupCcli", uiTr(QStringLiteral("qt.advGroupCcli")));
  // CCLI
  auto* ccliAuthor = edit("advCcliAuthor", extraStr(a, "tqQtCcliAuthor"));
  auto* ccliArtist = edit("advCcliArtist", extraStr(a, "tqQtCcliArtist"));
  auto* ccliTitle = edit("advCcliTitle", extraStr(a, "tqQtCcliTitle"));
  auto* ccliPublisher = edit("advCcliPublisher", extraStr(a, "tqQtCcliPublisher"));
  auto* ccliYear = dbl("advCcliYear", extraNum(a, "tqQtCcliYear", 0), 0, 2100);
  auto* ccliNumber = dbl("advCcliNumber", extraNum(a, "tqQtCcliNumber", 0), 0, 99999999);
  form->addRow(uiTr(QStringLiteral("qt.advCcliAuthor")), ccliAuthor);
  form->addRow(QString(), ccliArtist);
  form->addRow(uiTr(QStringLiteral("qt.advCcliTitle")), ccliTitle);
  form->addRow(QString(), ccliPublisher);
  form->addRow(uiTr(QStringLiteral("qt.advCcliYear")), ccliYear);
  form->addRow(QString(), ccliNumber);
  groupHead("advGroupArrangement",
            uiTr(QStringLiteral("qt.advGroupArrangement")));
  // 编排/时间线（F07/F08）：开关 + 文本编辑（格式见行标签/❓）。
  auto* arrangementOn = chk("advArrangementOn",
      uiTr(QStringLiteral("qt.advArrangementOn")),
      extraBool(a, "tqQtWriteArrangement", true));
  auto* arrangements = new QPlainTextEdit(body);
  arrangements->setObjectName(QStringLiteral("advArrangements"));
  arrangements->setPlainText(
      QString::fromUtf8(extraStr(a, "tqQtArrangements")));
  arrangements->setPlaceholderText(
      uiTr(QStringLiteral("qt.advArrangementsPh")));
  auto* selectedArrangement = edit("advSelectedArrangement",
      extraStr(a, "tqQtSelectedArrangement"));
  auto* timelineOn = chk("advTimelineOn",
      uiTr(QStringLiteral("qt.advTimelineOn")),
      extraBool(a, "tqQtWriteTimeline", true));
  auto* timelineDuration = dbl("advTimelineDuration",
      extraNum(a, "tqQtTimelineDuration", 300), 0, 86400);
  auto* timelineLoop = chk("advTimelineLoop",
      uiTr(QStringLiteral("qt.advTimelineLoop")),
      extraBool(a, "tqQtTimelineLoop", false));
  auto* timelineTimecode = chk("advTimelineTimecode",
      uiTr(QStringLiteral("qt.advTimelineTimecode")),
      extraBool(a, "tqQtTimelineTimecode", false));
  auto* timelineOffset = dbl("advTimelineOffset",
      extraNum(a, "tqQtTimelineTimecodeOffset", 0), -86400, 86400, 0.1);
  auto* timelineCues = new QPlainTextEdit(body);
  timelineCues->setObjectName(QStringLiteral("advTimelineCues"));
  timelineCues->setPlainText(
      QString::fromUtf8(extraStr(a, "tqQtTimelineCues")));
  timelineCues->setPlaceholderText(
      uiTr(QStringLiteral("qt.advTimelineCuesPh")));
  form->addRow(arrangementOn);
  form->addRow(uiTr(QStringLiteral("qt.advArrangements")), arrangements);
  form->addRow(uiTr(QStringLiteral("qt.advSelectedArrangement")),
               selectedArrangement);
  form->addRow(timelineOn, timelineDuration);
  form->addRow(timelineLoop, timelineTimecode);
  form->addRow(uiTr(QStringLiteral("qt.advTimelineOffset")),
               timelineOffset);
  form->addRow(uiTr(QStringLiteral("qt.advTimelineCues")), timelineCues);
  auto* btnRow = new QHBoxLayout();
  auto* ok = new QPushButton(uiTr(QStringLiteral("qt.advSave")), dialog);
  ok->setObjectName(QStringLiteral("advOk"));
  auto* cancel = new QPushButton(uiTr(QStringLiteral("button.cancel")), dialog);
  cancel->setObjectName(QStringLiteral("advCancel"));
  btnRow->addStretch(); btnRow->addWidget(cancel); btnRow->addWidget(ok);
  outer->addLayout(btnRow);
  connect(cancel, &QPushButton::clicked, dialog, &QDialog::reject);
  connect(ok, &QPushButton::clicked, dialog, [=] {
    auto& s = adv_;
    s.strokeOn = strokeOn->isChecked();
    s.strokeWidth = strokeW->value();
    s.strokeColor = strokeColor->text().trimmed().toUtf8().toStdString();
    s.shadowOn = shadowOn->isChecked();
    s.shadowAngle = shadowAngle->value();
    s.shadowOffset = shadowOffset->value();
    s.shadowRadius = shadowRadius->value();
    s.shadowOpacity = shadowOpacity->value();
    s.shadowColor = shadowColor->text().trimmed().toUtf8().toStdString();
    s.textGradOn = gradOn->isChecked();
    if (s.textGradOn) manual_.color = false;  // 显式渐变接管纯色手选
    s.textGradFrom = gradFrom->text().trimmed().toUtf8().toStdString();
    s.textGradTo = gradTo->text().trimmed().toUtf8().toStdString();
    s.textGradAngle = gradAngle->value();
    s.charSpacing = charSpacing->value();
    s.paraSpacing = paraSpacing->value();
    s.marginL = marginL->value(); s.marginT = marginT->value();
    s.marginR = marginR->value(); s.marginB = marginB->value();
    s.textTransform = transform->currentIndex();
    s.extra.set("tqQtTitleSeparate", JsonValue(titleSep->isChecked()));
    s.titleFontKey =
        titleFont->currentData().toString().toUtf8().toStdString();
    s.titleColor = titleColor->text().trimmed().toUtf8().toStdString();
    s.extra.set("tqQtTitleSizeScale", JsonValue(titleScale->value()));
    s.titleBold = titleBold->isChecked();
    s.titleItalic = titleItalic->isChecked();
    s.shapeKind = shapeKinds[shapeKind->currentIndex()].toStdString();
    s.shapeFill = shapeFill->text().trimmed().toUtf8().toStdString();
    s.shapeFillAlpha = shapeAlpha->value();
    s.shapeStrokeOn = shapeStrokeOn->isChecked();
    s.shapeStrokeW = shapeStrokeW->value();
    s.shapeStrokeColor = shapeStrokeColor->text().trimmed().toUtf8().toStdString();
    s.strokeStyle = shapeStyle->currentIndex();
    s.shapePos = shapePosList[shapePos->currentIndex()].toStdString();
    s.revealMode = reveal->currentIndex() == 1 ? "line"
                   : reveal->currentIndex() == 2 ? "word" : "none";
    s.extra.set("tqQtNextLine", JsonValue(nextLine->isChecked()));
    auto parseMap = [](const QString& text) {
      JsonValue obj = JsonValue::makeObject();
      for (const QString& line : text.split('\n')) {
        const int eq = line.indexOf('=');
        if (eq <= 0) continue;
        obj.set(line.left(eq).trimmed().toUtf8().toStdString(),
                JsonValue(line.mid(eq + 1).trimmed().toUtf8().toStdString()));
      }
      return obj;
    };
    s.labelColors = parseMap(labelColors->toPlainText());
    s.labelHotKeys = parseMap(labelKeys->toPlainText());
    s.extra.set("tqQtTransition", JsonValue(transition->currentIndex()));
    s.extra.set("tqQtTransitionDuration", JsonValue(transitionDur->value()));
    s.extra.set("tqQtTitleMediaPath",
                JsonValue(titleMedia->text().trimmed().toUtf8().toStdString()));
    s.extra.set("tqQtScrollerOn", JsonValue(scrollerOn->isChecked()));
    s.extra.set("tqQtScrollerRate", JsonValue(scrollerRate->value()));
    s.extra.set("tqQtScrollerOnLyrics", JsonValue(scOnLyrics->isChecked()));
    s.extra.set("tqQtScrollerOnTitle", JsonValue(scOnTitle->isChecked()));
    s.extra.set("tqQtScrollerOnNextLine", JsonValue(scOnNext->isChecked()));
    s.extra.set("tqQtScrollerOnLabel", JsonValue(scOnLabel->isChecked()));
    s.extra.set("tqQtScrollerOnCustom", JsonValue(scOnCustom->isChecked()));
    s.extra.set("tqQtCustomNoticeText",
                JsonValue(scCustomText->text().trimmed()
                              .toUtf8().toStdString()));
    s.extra.set("tqQtScrollerDirection",
                JsonValue(scDirection->currentIndex()));
    s.extra.set("tqQtScrollerRepeat", JsonValue(scRepeat->isChecked()));
    s.extra.set("tqQtScrollerRepeatDistance",
                JsonValue(scRepeatDist->value()));
    s.extra.set("tqQtScrollerFade", JsonValue(scFadeL->value()));
    s.extra.set("tqQtScrollerFadeRight", JsonValue(scFadeR->value()));
    s.extra.set("tqQtScrollerStartsOff",
                JsonValue(scStartsOff->isChecked()));
    s.extra.set("tqQtPageScroll",
                JsonValue(pageScroll->text().trimmed()
                              .toUtf8().toStdString()));
    s.extra.set("tqQtScrollPages",
                JsonValue(scrollPages->toPlainText().trimmed()
                              .toUtf8().toStdString()));
    s.extra.set("tqQtCcliAuthor",
                JsonValue(ccliAuthor->text().trimmed().toUtf8().toStdString()));
    s.extra.set("tqQtCcliArtist",
                JsonValue(ccliArtist->text().trimmed().toUtf8().toStdString()));
    s.extra.set("tqQtCcliTitle",
                JsonValue(ccliTitle->text().trimmed().toUtf8().toStdString()));
    s.extra.set("tqQtCcliPublisher",
                JsonValue(ccliPublisher->text().trimmed().toUtf8().toStdString()));
    s.extra.set("tqQtCcliYear", JsonValue(ccliYear->value()));
    s.extra.set("tqQtCcliNumber", JsonValue(ccliNumber->value()));
    s.extra.set("tqQtWriteArrangement",
                JsonValue(arrangementOn->isChecked()));
    s.extra.set("tqQtArrangements",
                JsonValue(arrangements->toPlainText().trimmed()
                              .toUtf8().toStdString()));
    s.extra.set("tqQtSelectedArrangement",
                JsonValue(selectedArrangement->text().trimmed()
                              .toUtf8().toStdString()));
    s.extra.set("tqQtWriteTimeline", JsonValue(timelineOn->isChecked()));
    s.extra.set("tqQtTimelineDuration",
                JsonValue(timelineDuration->value()));
    s.extra.set("tqQtTimelineLoop", JsonValue(timelineLoop->isChecked()));
    s.extra.set("tqQtTimelineTimecode",
                JsonValue(timelineTimecode->isChecked()));
    s.extra.set("tqQtTimelineTimecodeOffset",
                JsonValue(timelineOffset->value()));
    s.extra.set("tqQtTimelineCues",
                JsonValue(timelineCues->toPlainText().trimmed()
                              .toUtf8().toStdString()));
    applyAdvancedToExports();
    showStatusKey(QStringLiteral("qt.advSaved"));
    dialog->accept();
  });
  return dialog;
}

bool MainWindow::setPageTheme(int pageIdx, const QString& themeId) {
  if (pageIdx < 0) return false;
  if (themeId.isEmpty()) pageThemes_.erase(pageIdx);
  else pageThemes_[pageIdx] = themeId;
  refreshPreviewCanvas();
  scheduleAutoSave();
  return true;
}
QString MainWindow::pageThemeId(int pageIdx) const {
  auto it = pageThemes_.find(pageIdx);
  return it == pageThemes_.end() ? QString() : it->second;
}

int MainWindow::pageScrollMode(int pageIdx) const {
  const auto m = parsePageScrollSpec(
      QString::fromUtf8(extraStr(adv_, "tqQtPageScroll")));
  auto it = m.find(pageIdx);
  return it == m.end() ? -1 : (it->second ? 1 : 0);
}
bool MainWindow::setPageScroll(int pageIdx, int mode) {
  if (pageIdx < 0) return false;
  auto m = parsePageScrollSpec(
      QString::fromUtf8(extraStr(adv_, "tqQtPageScroll")));
  if (mode < 0) m.erase(pageIdx);
  else m[pageIdx] = mode > 0;
  adv_.extra.set("tqQtPageScroll",
                 JsonValue(formatPageScrollSpec(m).toStdString()));
  refreshPreview();
  scheduleAutoSave();
  return true;
}
bool MainWindow::addScrollTextPage(int afterRow, const QString& text) {
  QString oneLine = text;
  oneLine.replace(QRegularExpression(QStringLiteral("\\s+")),
                  QStringLiteral(" "));
  oneLine = oneLine.trimmed();
  if (oneLine.isEmpty()) return false;
  // 只加滚动页，不动全歌滚动开关/歌词歌名对象：歌名歌词不滚，
  // 只有新增页恒滚（core isScrollPage 强制，参数用全歌滚动设置）。
  QString spec = QString::fromUtf8(extraStr(adv_, "tqQtScrollPages"));
  if (!spec.trimmed().isEmpty()) spec += QLatin1Char('\n');
  spec += QString::number(afterRow + 1) + QLatin1Char('|') + oneLine;
  adv_.extra.set("tqQtScrollPages", JsonValue(spec.toStdString()));
  refreshPreview();
  scheduleAutoSave();
  showStatusKey(QStringLiteral("qt.scrollPageAdded"));
  return true;
}
QStringList MainWindow::scrollPageMarkersAfter(int row) const {
  QStringList out;
  for (const auto& sp : parseScrollPagesSpec(
           QString::fromUtf8(extraStr(adv_, "tqQtScrollPages"))))
    if (sp.afterPage == row)
      out << QString::fromUtf8(sp.text);
  return out;
}

bool MainWindow::importProFile(const QString& path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) {
    setError(QStringLiteral("无法读取文件：%1").arg(path));
    return false;
  }
  const QByteArray bytes = f.readAll();
  auto r = lyriccore::parseProImport(
      std::vector<uint8_t>(bytes.begin(), bytes.end()));
  if (r.pages.empty()) {
    setErrorKey(QStringLiteral("qt.proNoLyricPage"));
    return false;
  }
  if (!r.name.empty()) titleEdit_->setText(QString::fromUtf8(r.name));
  else titleEdit_->setText(QFileInfo(path).completeBaseName());
  if (!r.artist.empty()) artistEdit_->setText(QString::fromUtf8(r.artist));
  QStringList blocks;
  for (const auto& page : r.pages) {
    QStringList lines;
    if (!page.label.empty())
      lines << QString::fromUtf8(page.label);
    for (const auto& ln : page.lines) lines << QString::fromUtf8(ln);
    blocks << lines.join('\n');
  }
  input_->setPlainText(blocks.join(QStringLiteral("\n\n")));
  // 编排/时间线回填高级设置（F07/F08 往返）：导入文件带编排本体
  // 或时间线时写入 adv extra，再导出不丢；样件只有 selected 无
  // 本体时只记选中名（为空则不动现有设置，不编造 Master）。
  if (!r.arrangements.empty()) {
    QStringList lines;
    for (const auto& arr : r.arrangements) {
      QStringList groups;
      for (const auto& g : arr.groupNames)
        groups << QString::fromUtf8(g);
      lines << QString::fromUtf8(arr.name) + QStringLiteral("=") +
                   groups.join(',');
    }
    adv_.extra.set("tqQtArrangements",
                   JsonValue(lines.join('\n').toUtf8().toStdString()));
    adv_.extra.set("tqQtWriteArrangement", JsonValue(true));
    if (!r.selectedArrangementName.empty())
      adv_.extra.set("tqQtSelectedArrangement",
                     JsonValue(r.selectedArrangementName));
  }
  if (r.timeline.present) {
    adv_.extra.set("tqQtWriteTimeline", JsonValue(true));
    adv_.extra.set("tqQtTimelineDuration",
                   JsonValue(r.timeline.duration));
    adv_.extra.set("tqQtTimelineLoop", JsonValue(r.timeline.loop));
    adv_.extra.set("tqQtTimelineTimecode",
                   JsonValue(r.timeline.timecodeEnable));
    adv_.extra.set("tqQtTimelineTimecodeOffset",
                   JsonValue(r.timeline.timecodeOffset));
    QStringList lines;
    for (const auto& cue : r.timeline.cues) {
      if (cue.pageIndex < 0) continue;  // action 型无页序，文本口径存不了
      lines << QStringLiteral("%1,%2,%3")
                   .arg(cue.triggerTime, 0, 'f', 3)
                   .arg(cue.pageIndex + 1)
                   .arg(QString::fromUtf8(cue.name));
    }
    adv_.extra.set("tqQtTimelineCues",
                   JsonValue(lines.join('\n').toUtf8().toStdString()));
  }
  pages_.clear();
  recordRecentFile(path);
  showStatusKey(QStringLiteral("qt.proImported"),
                {QString::number((int)r.pages.size())});
  return true;
}

bool MainWindow::importProThemeFile(const QString& path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) {
    setError(QStringLiteral("无法读取文件：%1").arg(path));
    return false;
  }
  const QByteArray bytes = f.readAll();
  auto r = lyriccore::parseProThemeImport(
      std::vector<uint8_t>(bytes.begin(), bytes.end()));
  if (r.styles.empty()) {
    setErrorKey(QStringLiteral("qt.themeFileNoStyle"));
    return false;
  }
  int added = 0;
  for (auto style : r.styles) {
    if (style.id.empty())
      style.id = "imported-" + std::to_string(importedThemes_.size() + 1);
    importedThemes_.erase(
        std::remove_if(importedThemes_.begin(), importedThemes_.end(),
                       [&](const lyriccore::ThemeStyle& t) {
                         return t.id == style.id;
                       }),
        importedThemes_.end());
    importedThemes_.push_back(style);
    ++added;
    if (themeList_) {
      auto* it = new QListWidgetItem(QString::fromUtf8(style.name), themeList_);
      it->setData(Qt::UserRole, QString::fromUtf8(style.id));
    }
  }
  scheduleAutoSave();
  showStatusKey(QStringLiteral("qt.themeImported"), {QString::number(added)});
  return true;
}

bool MainWindow::exportProBundleTo(const QString& path) {
  // C路审计：与 .pro 同口径重入守卫（此前无守卫，后台泵事件期间
  // 可连点其它导出/关窗，closeEvent 只认 tqShellOpRunning）。
  if (property("tqShellOpRunning").toBool()) {
    showStatus(QStringLiteral("已有操作正在进行，请等它完成后再试。"));
    return false;
  }
  struct BundleOpGuard {
    MainWindow* w;
    ~BundleOpGuard() { w->setProperty("tqShellOpRunning", false); }
  } opGuard{this};
  setProperty("tqShellOpRunning", true);
  if (pages_.empty()) {
    setProperty("tqShellOpNestedAllow", true);  // 初始管线合法嵌套
    const bool ok = runPipeline();
    setProperty("tqShellOpNestedAllow", false);
    if (!ok) return false;
  }
  lyriccore::ProOptions opt; applyLabelOptions(opt);
  opt.setCanvas(canvas_);
  opt.fontName = fontFamily_.toUtf8().toStdString();
  opt.fontFamily = opt.fontName;
  opt.baseZhSizeAt720 = zhBaseSize_;
  opt.decoration = decoration_;
  opt.titleFollowsSongRule = titleFollows_;
  // 与 exportProTo 同口径基础样式（此前 probundle 漏设颜色/粗斜/
  // 对齐/行距，无主题或主题失效时与 .pro 导出不一致）。
  opt.color = lyriccore::hexToRgb(textColorHex_.toUtf8().toStdString());
  opt.bold = bold_; opt.italic = italic_;
  opt.align = static_cast<lyriccore::TextAlign>(align_);
  opt.lineHeight = lineHeight_;
  if (auto* t = resolveTheme(themeId_)) lyriccore::applyTheme(*t, opt);
  setProperty("tqShellOpNestedAllow", true);  // applyAdv 保鲜可嵌套重跑
  applyAdvToProOptions(opt);
  setProperty("tqShellOpNestedAllow", false);
  // P1 空歌词拦截：同 .pro，保鲜失败/无有效歌词页不打包空壳
  // .probundle、不覆盖原文件。
  if (!lyriccore::hasExportableLyricPages(pages_)) {
    setErrorKey(QStringLiteral("qt.emptyLyrics"));
    return false;
  }
  opt.withPinyin = pinyinCheck_->isChecked();
  opt.pinyinWithTone = toneCheck_->isChecked();
  opt.withEnglish = !englishCheck_ || englishCheck_->isChecked();
  if (!confirmTextFitExport()) {  // 审计14
    showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
    return false;
  }
  // 批3-A 真后台：.pro 生成→读背景媒体（可达 100MB）→打包→写
  // .part 三步真实步数；取消不落盘。旧实现零状态全程冻结（L7）。
  const OpToken token = beginOpProgress(
      uiTr(QStringLiteral("qt.progressExporting"))
          .arg(QStringLiteral(".probundle")),
      0, 3);
  const auto songCopy = song_;
  const auto pagesCopy = pages_;
  const QString mediaPath = previewBgVideoPath_;
  const std::string bundleTitle =
      song_.title.empty() ? titleEdit_->text().toUtf8().toStdString()
                          : song_.title;
  const QString stage = uiTr(QStringLiteral("qt.progressExporting"))
                            .arg(QStringLiteral(".probundle"));
  const QString partPath = mwdetail::exportPartPath(path);
  QFile::remove(partPath);  // 清陈旧 .part（审计13）
  struct BundleResult {
    bool proEmpty = false;
    bool mediaTooBig = false;
    int wr = 0;
  };
  auto result = std::make_shared<BundleResult>();
  auto reporter = std::make_shared<OpReporter>();
  runOpInBackground(
      [result, reporter, songCopy, pagesCopy, opt, mediaPath, bundleTitle,
       stage, partPath](const OpToken& tok) {
        const auto proBytes = lyriccore::exportPro(songCopy, pagesCopy, opt);
        reporter->report(stage, 1, 3);
        if (proBytes.empty()) { result->proEmpty = true; return; }
        if (tok && tok->isCancelled()) return;
        std::vector<uint8_t> mediaBytes, posterBytes;
        std::string mediaName, posterName;
        if (!mediaPath.isEmpty()) {
          QFile mf(mediaPath);
          const qint64 size = mf.size();
          if (size > 0 && size <= 100LL * 1024 * 1024 &&
              mf.open(QIODevice::ReadOnly)) {
            const QByteArray b = mf.readAll();
            mediaBytes.assign(b.begin(), b.end());
            mediaName =
                QFileInfo(mediaPath).fileName().toUtf8().toStdString();
          } else if (size > 100LL * 1024 * 1024) {
            result->mediaTooBig = true;
          }
        }
        reporter->report(stage, 2, 3);
        if (tok && tok->isCancelled()) return;
        const auto bundle = lyriccore::buildProBundle(
            bundleTitle, proBytes, mediaName, mediaBytes, posterName,
            posterBytes);
        if (bundle.empty()) { result->proEmpty = true; return; }
        result->wr = mwdetail::writeFileBytes(partPath, bundle.data(),
                                              (qint64)bundle.size());
        reporter->report(stage, 3, 3);
      },
      reporter);
  if (token->isCancelled()) {
    QFile::remove(partPath);
    showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
    endOpFrame(token, OpOutcome::Cancelled, statusText());
    return false;
  }
  if (result->proEmpty) {
    QFile::remove(partPath);
    setErrorKey(QStringLiteral("qt.proGenFailed2"));
    endOpFrame(token, OpOutcome::Fail, statusText());
    return false;
  }
  const int wr = result->wr == 0 ? mwdetail::renameExportPart(path)
                                 : result->wr;
  if (wr != 0) {
    QFile::remove(partPath);
    setErrorKey(QStringLiteral("qt.cannotWritePath"), {path});
    endOpFrame(token, OpOutcome::Fail, statusText());
    return false;
  }
  recordRecentFile(path);
  showStatusKey(result->mediaTooBig
                    ? QStringLiteral("qt.probundleExportedBgBig")
                    : QStringLiteral("qt.probundleExported"),
                {path});
  endOpFrame(token, OpOutcome::Ok, statusText());
  return true;
}

// ---- 语义错字建议（只建议、不自动改）----
int MainWindow::runSemanticCheck() {
  semantic_ = lyriccore::semanticSuggestionsText(
      input_->toPlainText().toUtf8().toStdString());
  if (semantic_.empty())
    showStatusKey(QStringLiteral("qt.semanticNone"));
  else
    showStatusKey(QStringLiteral("qt.semanticFound"),
                  {QString::number((int)semantic_.size())});
  return (int)semantic_.size();
}
bool MainWindow::acceptSemanticSuggestion(int idx) {
  if (idx < 0 || idx >= (int)semantic_.size()) return false;
  const auto sug = semantic_[(size_t)idx];
  QStringList lines = input_->toPlainText().split('\n');
  if (sug.line < 0 || sug.line >= lines.size()) return false;
  if (lines[sug.line] != QString::fromUtf8(sug.orig)) return false;
  lines[sug.line] = QString::fromUtf8(sug.suggestion);
  input_->setPlainText(lines.join('\n'));
  pages_.clear();
  semantic_.erase(semantic_.begin() + idx);
  return true;
}
bool MainWindow::ignoreSemanticSuggestion(int idx) {
  if (idx < 0 || idx >= (int)semantic_.size()) return false;
  semantic_.erase(semantic_.begin() + idx);
  return true;
}
QDialog* MainWindow::createSemanticDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("semanticDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.semanticTitle")));
  dialog->resize(620, 440);
  auto* layout = new QVBoxLayout(dialog);
  auto* list = new QListWidget(dialog);
  list->setObjectName(QStringLiteral("semanticList"));
  auto refill = [this, list] {
    list->clear();
    for (const auto& s : semantic_)
      list->addItem(uiTr(QStringLiteral("qt.semanticLine"))
                        .arg(s.line + 1)
                        .arg(QString::fromUtf8(s.orig),
                             QString::fromUtf8(s.suggestion),
                             s.reason.empty()
                                 ? QString()
                                 : QStringLiteral("（%1）").arg(
                                       QString::fromUtf8(s.reason))));
  };
  refill();
  layout->addWidget(list, 1);
  auto* row = new QHBoxLayout();
  auto* accept = new QPushButton(uiTr(QStringLiteral("qt.acceptSelected")), dialog);
  accept->setObjectName(QStringLiteral("semanticAccept"));
  auto* ignore = new QPushButton(uiTr(QStringLiteral("qt.ignoreSelected")), dialog);
  ignore->setObjectName(QStringLiteral("semanticIgnore"));
  auto* acceptAll = new QPushButton(uiTr(QStringLiteral("qt.acceptAllBtn")), dialog);
  acceptAll->setObjectName(QStringLiteral("semanticAcceptAll"));
  auto* close = new QPushButton(QStringLiteral("关闭"), dialog);
  close->setObjectName(QStringLiteral("dialogClose"));
  // 批4-A/E08 空状态 + 未选禁用（此前空白弹窗+四常亮按钮）。
  auto* emptyLabel = new QLabel(uiTr(QStringLiteral("qt.emptySemantic")), dialog);
  emptyLabel->setObjectName(QStringLiteral("semanticEmptyLabel"));
  emptyLabel->setAlignment(Qt::AlignCenter);
  layout->addWidget(emptyLabel);
  auto syncSemantic = [list, accept, ignore, acceptAll, emptyLabel] {
    const bool has = list->count() > 0;
    emptyLabel->setVisible(!has);
    accept->setEnabled(has && list->currentRow() >= 0);
    ignore->setEnabled(has && list->currentRow() >= 0);
    acceptAll->setEnabled(has);
  };
  connect(list, &QListWidget::currentRowChanged, dialog,
          [syncSemantic](int) { syncSemantic(); });
  row->addWidget(accept); row->addWidget(ignore);
  row->addWidget(acceptAll); row->addStretch(); row->addWidget(close);
  layout->addLayout(row);
  connect(accept, &QPushButton::clicked, dialog,
          [this, list, refill] {
            if (acceptSemanticSuggestion(list->currentRow())) refill();
          });
  connect(ignore, &QPushButton::clicked, dialog,
          [this, list, refill] {
            if (ignoreSemanticSuggestion(list->currentRow())) refill();
          });
  connect(acceptAll, &QPushButton::clicked, dialog,
          [this, refill, syncSemantic] {
    if (!semantic_.empty() &&
        !confirmDestructive(uiTr(QStringLiteral("qt.confirmAcceptAll"))
                                .arg(static_cast<int>(semantic_.size()))))
      return;
    while (!semantic_.empty() && acceptSemanticSuggestion(0)) {}
    refill();
    syncSemantic();
  });
  // refill 后同步禁用/空状态（accept/ignore 路径经 currentRow 变化亦覆盖）
  connect(accept, &QPushButton::clicked, dialog,
          [syncSemantic] { syncSemantic(); });
  connect(ignore, &QPushButton::clicked, dialog,
          [syncSemantic] { syncSemantic(); });
  syncSemantic();
  connect(close, &QPushButton::clicked, dialog, &QDialog::accept);
  return dialog;
}

// ---- 设置预设 ----
bool MainWindow::saveSettingsPreset(const QString& name) {
  if (name.trimmed().isEmpty()) return false;
  // 批3B 单一来源：存预设前 UI 镜像全字段写回 adv_（此前只同步
  // 8 项，fontPt/canvasSize/usePinyin 等 16 双轨字段进预设的是
  // 陈旧默认值，应用后界面无变化——审计 G2/G6）。
  syncAdvFromUi();
  lyriccore::Settings snap = adv_;
  const std::string id = lyriccore::savePresetAs(
      presets_, name.trimmed().toUtf8().toStdString(), snap);
  if (id.empty()) return false;
  scheduleAutoSave();
  showStatusKey(QStringLiteral("qt.presetSaved"), {name.trimmed()});
  return true;
}
bool MainWindow::applySettingsPreset(const QString& name) {
  for (const auto& p : presets_) {
    if (p.name != name.trimmed().toUtf8().toStdString()) continue;
    // 批3B：部分预设只覆盖存在的字段（core applyPreset 语义，
    // 此前 typedSettings 整体替换把未写字段全重置为默认值），
    // 应用后 adv_ 全字段推回 UI 镜像（含 16 双轨字段）。
    syncAdvFromUi();
    QStringList present;
    for (const auto& [k, v] : p.settings.objectValue)
      if (lyriccore::isSettingsField(k)) present << QString::fromUtf8(k);
    if (lyriccore::applyPreset(adv_, p) < 0) return false;
    syncUiFromAdv(present);
    if (!song_.sections.empty()) repaginate();
    refreshPreviewCanvas();
    scheduleAutoSave();
    showStatusKey(QStringLiteral("qt.presetApplied"), {name.trimmed()});
    return true;
  }
  return false;
}
bool MainWindow::deleteSettingsPreset(const QString& name) {
  for (const auto& p : presets_) {
    if (p.name != name.trimmed().toUtf8().toStdString()) continue;
    const bool ok = lyriccore::removePreset(presets_, p.id);
    if (newSongPreset_ == name.trimmed()) newSongPreset_.clear();
    if (ok) scheduleAutoSave();
    return ok;
  }
  return false;
}
QStringList MainWindow::settingsPresetNames() const {
  QStringList out;
  for (const auto& p : presets_) out << QString::fromUtf8(p.name);
  return out;
}
bool MainWindow::setNewSongPreset(const QString& name) {
  if (!name.trimmed().isEmpty() &&
      !settingsPresetNames().contains(name.trimmed()))
    return false;
  newSongPreset_ = name.trimmed();
  scheduleAutoSave();
  return true;
}
QDialog* MainWindow::createPresetsDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("presetsDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.presetTitle")));
  dialog->resize(520, 420);
  auto* layout = new QVBoxLayout(dialog);
  auto* list = new QListWidget(dialog);
  list->setObjectName(QStringLiteral("presetList"));
  auto refill = [this, list] {
    list->clear();
    if (settingsPresetNames().isEmpty())
      list->addItem(uiTr(QStringLiteral("qt.emptyPresets")));
    for (const QString& n : settingsPresetNames())
      list->addItem(n + (n == newSongPreset_
                             ? uiTr(QStringLiteral("qt.presetNewSongTag")) : QString()));
  };
  refill();
  layout->addWidget(list, 1);
  auto* nameEdit = new QLineEdit(dialog);
  nameEdit->setObjectName(QStringLiteral("presetNameEdit"));
  nameEdit->setPlaceholderText(uiTr(QStringLiteral("qt.presetNamePh")));
  layout->addWidget(nameEdit);
  auto* row = new QHBoxLayout();
  auto mk = [&](const char* obj, const QString& label, auto fn) {
    auto* b = new QPushButton(label, dialog);
    b->setObjectName(QLatin1String(obj));
    connect(b, &QPushButton::clicked, dialog, fn);
    row->addWidget(b);
  };
  mk("presetSave", uiTr(QStringLiteral("qt.presetSaveBtn")), [this, nameEdit, refill] {
    if (saveSettingsPreset(nameEdit->text())) refill();
  });
  mk("presetApply", uiTr(QStringLiteral("qt.presetApplyBtn")), [this, list] {
    if (auto* it = list->currentItem())
      applySettingsPreset(it->text().remove(uiTr(QStringLiteral("qt.presetNewSongTag"))));
  });
  mk("presetDelete", uiTr(QStringLiteral("qt.presetDeleteBtn")), [this, list, refill] {
    if (auto* it = list->currentItem()) {
      const QString name =
          it->text().remove(uiTr(QStringLiteral("qt.presetNewSongTag")));
      if (!confirmDestructive(
              uiTr(QStringLiteral("qt.confirmDeletePreset")).arg(name)))
        return;
      if (deleteSettingsPreset(name)) refill();
    }
  });
  mk("presetNewSong", uiTr(QStringLiteral("qt.presetNewSongBtn")), [this, list, refill] {
    if (auto* it = list->currentItem())
      if (setNewSongPreset(
              it->text().remove(uiTr(QStringLiteral("qt.presetNewSongTag")))))
        refill();
  });
  layout->addLayout(row);
  auto* hint = new QLabel(uiTr(QStringLiteral("qt.presetNote")), dialog);
  hint->setWordWrap(true);
  layout->addWidget(hint);
  return dialog;
}

// ---- 预览背景视频（Qt Multimedia，循环播放帧进预览画布）----
bool MainWindow::setPreviewBackgroundVideo(const QString& path) {
  if (path.isEmpty()) {
    if (bgPlayer_) static_cast<QMediaPlayer*>(bgPlayer_)->stop();
    previewBgVideoPath_.clear();
    if (previewCanvas_) previewCanvas_->setBackgroundFrame(QPixmap());
    scheduleAutoSave();
    return true;
  }
  const QString ext = QFileInfo(path).suffix().toLower();
  if (ext != "mp4" && ext != "mov") {
    setErrorKey(QStringLiteral("qt.bgVideoFormat"));
    return false;
  }
  if (!QFile::exists(path)) {
    setErrorKey(QStringLiteral("qt.bgVideoMissing"), {path});
    return false;
  }
  if (!bgPlayer_) {
    auto* player = new QMediaPlayer(this);
    auto* sink = new QVideoSink(this);
    player->setVideoSink(sink);
    player->setLoops(QMediaPlayer::Infinite);
    connect(sink, &QVideoSink::videoFrameChanged, this,
            [this](const QVideoFrame& frame) {
              if (!previewCanvas_ || !frame.isValid()) return;
              const QImage img = frame.toImage();
              if (!img.isNull())
                previewCanvas_->setBackgroundFrame(QPixmap::fromImage(img));
            });
    bgPlayer_ = player;
    bgVideoSink_ = sink;
  }
  auto* player = static_cast<QMediaPlayer*>(bgPlayer_);
  player->setSource(QUrl::fromLocalFile(path));
  player->play();
  previewBgVideoPath_ = path;
  scheduleAutoSave();
  showStatusKey(QFileInfo(path).size() > 100LL * 1024 * 1024
                    ? QStringLiteral("qt.bgVideoLoadedBig")
                    : QStringLiteral("qt.bgVideoLoaded"));
  return true;
}
bool MainWindow::backgroundVideoPlaying() const {
  return bgPlayer_ &&
         static_cast<QMediaPlayer*>(bgPlayer_)->playbackState() ==
             QMediaPlayer::PlayingState;
}
void MainWindow::toggleBackgroundVideo() {
  if (!bgPlayer_) return;
  auto* player = static_cast<QMediaPlayer*>(bgPlayer_);
  if (player->playbackState() == QMediaPlayer::PlayingState) player->pause();
  else player->play();
}

// ---- 演示窗（操作端与输出分离，选屏幕全屏翻页）----
namespace {
class PresentWindow : public QWidget {
 public:
  MainWindow* owner = nullptr;
  PreviewCanvas* canvas = nullptr;
  explicit PresentWindow(QWidget* parent = nullptr) : QWidget(parent) {
    setObjectName(QStringLiteral("presentWindow"));
    setWindowTitle(QStringLiteral("Pro Pages tool"));  // 标题由 owner 在 refreshPresentWindow 按语言设置
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    canvas = new PreviewCanvas(this);
    layout->addWidget(canvas);
    setFocusPolicy(Qt::StrongFocus);
  }
 protected:
  void keyPressEvent(QKeyEvent* e) override {
    if (!owner) return;
    if (e->key() == Qt::Key_Escape) owner->closePresentWindow();
    else if (e->key() == Qt::Key_Right || e->key() == Qt::Key_Space ||
             e->key() == Qt::Key_PageDown)
      owner->presentSetPage(owner->presentPage() + 1);
    else if (e->key() == Qt::Key_Left || e->key() == Qt::Key_PageUp)
      owner->presentSetPage(owner->presentPage() - 1);
    else QWidget::keyPressEvent(e);
  }
  void mousePressEvent(QMouseEvent*) override {
    if (owner) owner->presentSetPage(owner->presentPage() + 1);
  }
};
}  // namespace

bool MainWindow::presentToScreen(int screenIdx) {
  // C路审计：改歌词未重跑管线时先重跑，不演示旧分页
  // （与复制/打印/导出保鲜同口径，此前只查 pages 为空）。
  if ((pages_.empty() || property("tqInputDirty040").toBool()) &&
      !runPipeline())
    return false;
  if (!lyriccore::hasExportableLyricPages(pages_)) {
    setErrorKey(QStringLiteral("qt.emptyLyrics"));
    return false;
  }
  if (!presentWindow_) {
    auto* w = new PresentWindow(nullptr);
    w->owner = this;
    presentWindow_ = w;
  }
  auto* w = static_cast<PresentWindow*>(presentWindow_);
  const auto screens = QGuiApplication::screens();
  QScreen* screen = (screenIdx >= 0 && screenIdx < screens.size())
                        ? screens[screenIdx]
                        : QGuiApplication::primaryScreen();
  if (screen) w->setGeometry(screen->geometry());
  presentPage_ = qBound(0, currentPreviewPage_, (int)pages_.size() - 1);
  refreshPresentWindow();
  w->showFullScreen();
  w->raise();
  w->setFocus();
  return true;
}
void MainWindow::presentSetPage(int idx) {
  if (pages_.empty()) return;
  presentPage_ = qBound(0, idx, (int)pages_.size() - 1);
  selectPreviewPage(presentPage_);  // 操作端同步页号
  refreshPresentWindow();
}
void MainWindow::refreshPresentWindow() {
  if (!presentWindow_ || presentPage_ < 0 ||
      presentPage_ >= (int)pages_.size())
    return;
  auto* w = static_cast<PresentWindow*>(presentWindow_);
  w->setWindowTitle(uiTr(QStringLiteral("qt.presentTitle")));
  PreviewCanvas::Options opt;
  opt.withPinyin = pinyinCheck_ && pinyinCheck_->isChecked();
  opt.pinyinTone = toneCheck_ && toneCheck_->isChecked();
  opt.withEnglish = !englishCheck_ || englishCheck_->isChecked();
  opt.zhBaseSizeAt720 = zhBaseSize_;
  opt.fontFamily = fontFamily_;
  opt.textColorHex = textColorHex_;
  opt.bold = bold_; opt.italic = italic_; opt.align = align_;
  const QString ptid = pageThemeId(presentPage_);
  opt.themeId = ptid.isEmpty() ? themeId_ : ptid;
  opt.shapeKind = QString::fromUtf8(adv_.shapeKind);
  opt.shapeFill = QString::fromUtf8(adv_.shapeFill);
  opt.shapeFillAlpha = adv_.shapeFillAlpha;
  opt.shapeStrokeOn = adv_.shapeStrokeOn;
  opt.shapeStrokeW = adv_.shapeStrokeW;
  opt.shapeStrokeColor = QString::fromUtf8(adv_.shapeStrokeColor);
  opt.shapePos = QString::fromUtf8(adv_.shapePos);
  fillManualPreviewOpt(opt);
  fillSongBasisPreviewOpt(opt);  // 全歌装饰基准与预览/导出同源，翻页不跳
  fillNextLinePreviewOpt(presentPage_, opt);
  if (!previewBgPath_.isEmpty()) w->canvas->setBackgroundImage(previewBgPath_);
  w->canvas->setPage(&pages_[(size_t)presentPage_],
                     resolveTheme(opt.themeId), decoration_, canvas_, opt);
}
void MainWindow::closePresentWindow() {
  if (presentWindow_) {
    presentWindow_->close();
    presentWindow_->deleteLater();
    presentWindow_ = nullptr;
  }
  presentPage_ = -1;
}
QDialog* MainWindow::createPresentDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("presentDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.presentScreenTitle")));
  auto* layout = new QVBoxLayout(dialog);
  auto* label = new QLabel(uiTr(QStringLiteral("qt.presentNote")), dialog);
  label->setWordWrap(true);
  layout->addWidget(label);
  auto* screens = new QListWidget(dialog);
  screens->setObjectName(QStringLiteral("presentScreens"));
  const auto all = QGuiApplication::screens();
  for (int i = 0; i < all.size(); ++i)
    screens->addItem(QStringLiteral("%1（%2×%3）")
                         .arg(all[i]->name())
                         .arg(all[i]->geometry().width())
                         .arg(all[i]->geometry().height()));
  if (!all.isEmpty()) screens->setCurrentRow(all.size() > 1 ? 1 : 0);
  layout->addWidget(screens);
  auto* row = new QHBoxLayout();
  auto* start = new QPushButton(uiTr(QStringLiteral("qt.presentStart")), dialog);
  start->setObjectName(QStringLiteral("presentStart"));
  auto* cancel = new QPushButton(uiTr(QStringLiteral("button.cancel")), dialog);
  cancel->setObjectName(QStringLiteral("presentCancel"));  // ❓残留补测
  row->addStretch(); row->addWidget(cancel); row->addWidget(start);
  layout->addLayout(row);
  connect(cancel, &QPushButton::clicked, dialog, &QDialog::reject);
  connect(start, &QPushButton::clicked, dialog, [this, dialog, screens] {
    dialog->accept();
    presentToScreen(screens->currentRow());
  });
  return dialog;
}

// ---- 右键菜单 + 无障碍 ----
void MainWindow::setupContextMenusAndAccessibility() {
  setAccessibleName(uiTr(QStringLiteral("qt.a11yMainWindow")));
  // 过期分页防护接线（审计 G36）：输入/歌名/歌手变更置脏；
  // 管线跑完且输入与 song_ 一致时清脏（repaginate 不一致不清）。
  if (!property("tqInputDirtyHook040").toBool()) {
    setProperty("tqInputDirtyHook040", true);
    auto markDirty = [this] { setProperty(kInputDirtyProp, true); };
    if (input_)
      connect(input_, &QPlainTextEdit::textChanged, this, markDirty);
    if (titleEdit_)
      connect(titleEdit_, &QLineEdit::textChanged, this, markDirty);
    if (artistEdit_)
      connect(artistEdit_, &QLineEdit::textChanged, this, markDirty);
    connect(this, &MainWindow::pipelineFinished, this, [this](int) {
      if (property(kInputDirtyProp).toBool() &&
          inputMatchesSong(input_, titleEdit_, artistEdit_, song_,
                           cleanOptions()))
        setProperty(kInputDirtyProp, false);
      // 批3-D 译文落盘/恢复：有译文即落盘（填入译文走 repaginate
      // 发本信号）；重跑清理后 song_ 译文被冲掉时按原文行从
      // sidecar 恢复再重分页。守卫防 repaginate 再发信号递归。
      if (property("tqTrRestoreGuard040").toBool()) return;
      // 先补空行（部分译文时不让落盘覆盖掉 sidecar 里的其余行），
      // 再落盘当前全量；补了行才需要重分页让译文进预览/导出。
      const int filled = restorePersistedTranslations();
      persistCurrentTranslations();
      if (filled > 0) {
        setProperty("tqTrRestoreGuard040", true);
        repaginate();
        setProperty("tqTrRestoreGuard040", false);
      }
    });
  }
  if (input_) {
    input_->setAccessibleName(uiTr(QStringLiteral("qt.a11yLyricInput")));
    input_->setAccessibleDescription(
        uiTr(QStringLiteral("qt.a11yLyricInputDesc")));
  }
  // 批4-A/E10 右键菜单：五语文案、当前项勾选、到头禁用、删除/覆盖
  // 确认；补主题网格/模板/分类树/搜索结果四处（此前只有三处）。
  if (preview_) {
    preview_->setAccessibleName(uiTr(QStringLiteral("qt.a11yPageList")));
    preview_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(preview_, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
              auto* item = preview_->itemAt(pos);
              if (!item) return;
              const int row = preview_->row(item);
              selectPreviewPage(row);
              QMenu menu(this);
              menu.addAction(uiTr(QStringLiteral("qt.ctxZoom")), this,
                             [this, row] {
                               createPreviewZoomDialog(row)->exec();
                             });
              menu.addAction(uiTr(QStringLiteral("qt.ctxPresentFrom")), this,
                             [this, row] {
                               presentPage_ = row;
                               createPresentDialog()->exec();
                             });
              auto* themeMenu =
                  menu.addMenu(uiTr(QStringLiteral("qt.ctxPageTheme")));
              const QString curTheme =
                  pageThemes_.count(row) ? pageThemes_[row] : QString();
              auto addTheme = [&](const QString& label, const QString& id) {
                auto* a = themeMenu->addAction(
                    label, this, [this, row, id] { setPageTheme(row, id); });
                a->setCheckable(true);
                a->setChecked(id == curTheme);
              };
              addTheme(uiTr(QStringLiteral("qt.ctxFollowSong")), QString());
              for (const auto& t : lyriccore::builtinThemes())
                addTheme(QString::fromUtf8(t.name), QString::fromUtf8(t.id));
              for (const auto& t : importedThemes_)
                addTheme(QString::fromUtf8(t.name), QString::fromUtf8(t.id));
              auto* scrollMenu =
                  menu.addMenu(uiTr(QStringLiteral("qt.ctxPageScroll")));
              const int curMode = pageScrollMode(row);
              auto addScroll = [&](const QString& label, int mode) {
                auto* a = scrollMenu->addAction(
                    label, this, [this, row, mode] {
                      setPageScroll(row, mode);
                    });
                a->setCheckable(true);
                a->setChecked(mode == curMode);
              };
              addScroll(uiTr(QStringLiteral("qt.ctxFollowSong")), -1);
              addScroll(uiTr(QStringLiteral("qt.ctxScrollOnPage")), 1);
              addScroll(uiTr(QStringLiteral("qt.ctxScrollOffPage")), 0);
              menu.addAction(
                  uiTr(QStringLiteral("qt.ctxAddScrollPage")), this,
                  [this, row] {
                    bool ok = false;
                    const QString text = QInputDialog::getText(
                        this, uiTr(QStringLiteral("qt.ctxAddScrollPage")),
                        uiTr(QStringLiteral("qt.scrollPagePrompt")),
                        QLineEdit::Normal, QString(), &ok);
                    if (ok) addScrollTextPage(row, text);
                  });
              menu.addAction(uiTr(QStringLiteral("qt.menuCopyPaged")), this,
                             [this] { copyPagedText(); });
              menu.exec(preview_->mapToGlobal(pos));
            });
  }
  if (libraryList_) {
    libraryList_->setAccessibleName(uiTr(QStringLiteral("qt.a11yLibraryList")));
    libraryList_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(libraryList_, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
              auto* item = libraryList_->itemAt(pos);
              if (!item) return;
              const int row = libraryList_->row(item);
              libraryList_->setCurrentRow(row);
              QMenu menu(this);
              menu.addAction(uiTr(QStringLiteral("qt.loadSelected")), this,
                             [this, row] {
                               if (input_ &&
                                   !input_->toPlainText().trimmed().isEmpty() &&
                                   !confirmDestructive(uiTr(QStringLiteral(
                                       "qt.confirmOverwriteInput"))))
                                 return;
                               loadLibrarySong(row);
                             });
              auto* catMenu =
                  menu.addMenu(uiTr(QStringLiteral("qt.ctxCategorizeTo")));
              for (auto& e :
                   lyriccore::flattenCategoryTree(library_.categoryTree)) {
                const QString id = QString::fromUtf8(e.id);
                catMenu->addAction(QString::fromUtf8(e.path), this,
                                   [this, row, id] {
                                     setSongCategories(row, {id});
                                   });
              }
              catMenu->addAction(uiTr(QStringLiteral("qt.ctxUncategorize")),
                                 this, [this, row] {
                                   setSongCategories(row, {});
                                 });
              menu.addAction(uiTr(QStringLiteral("qt.deleteSelectedSong")),
                             this, [this, row, item] {
                               if (!confirmDestructive(
                                       uiTr(QStringLiteral(
                                                "qt.confirmDeleteSong"))
                                           .arg(item->text())))
                                 return;
                               deleteLibrarySong(row);
                             });
              menu.exec(libraryList_->mapToGlobal(pos));
            });
  }
  if (sectionList_) {
    sectionList_->setAccessibleName(QStringLiteral("段落列表"));
    sectionList_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(sectionList_, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
              auto* item = sectionList_->itemAt(pos);
              if (!item) return;
              const int row = sectionList_->row(item);
              sectionList_->setCurrentRow(row);
              QMenu menu(this);
              auto* up = menu.addAction(
                  uiTr(QStringLiteral("qt.ctxMoveUp")), this,
                  [this, row] { moveSection(row, -1); });
              up->setEnabled(row > 0);
              auto* down = menu.addAction(
                  uiTr(QStringLiteral("qt.ctxMoveDown")), this,
                  [this, row] { moveSection(row, 1); });
              down->setEnabled(row + 1 < sectionList_->count());
              menu.addAction(uiTr(QStringLiteral("qt.removeSection")), this,
                             [this, row, item] {
                               if (!confirmDestructive(
                                       uiTr(QStringLiteral(
                                                "qt.confirmRemoveSection"))
                                           .arg(item->text())))
                                 return;
                               removeSection(row);
                             });
              menu.exec(sectionList_->mapToGlobal(pos));
            });
  }
  if (themeList_) {
    themeList_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(themeList_, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
              auto* item = themeList_->itemAt(pos);
              if (!item) return;
              themeList_->setCurrentItem(item);
              const QString id = item->data(Qt::UserRole).toString();
              QMenu menu(this);
              auto* apply = menu.addAction(
                  uiTr(QStringLiteral("qt.applyThemeBtn")), this,
                  [this, id] { setThemeId(id); });
              apply->setCheckable(true);
              apply->setChecked(id == themeId_);
              menu.addAction(uiTr(QStringLiteral("qt.exportProThemeEach")),
                             this, [this] {
                               if (auto* b = findChild<QPushButton*>(
                                       QStringLiteral("exportProTheme")))
                                 b->click();
                             });
              menu.exec(themeList_->mapToGlobal(pos));
            });
  }
  if (templateList_) {
    templateList_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(templateList_, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
              auto* item = templateList_->itemAt(pos);
              if (!item) return;
              templateList_->setCurrentItem(item);
              QMenu menu(this);
              menu.addAction(uiTr(QStringLiteral("qt.ctxApplyTemplate")), this,
                             [this, item] {
                               applyStyleTemplateByName(item->text());
                             });
              menu.addAction(uiTr(QStringLiteral("qt.ctxDeleteTemplate")),
                             this, [this, item] {
                               if (!confirmDestructive(
                                       uiTr(QStringLiteral(
                                                "qt.confirmDeleteTemplate"))
                                           .arg(item->text())))
                                 return;
                               deleteStyleTemplate(item->text());
                             });
              menu.exec(templateList_->mapToGlobal(pos));
            });
  }
  if (categoryTree_) {
    categoryTree_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(categoryTree_, &QTreeWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
              auto* item = categoryTree_->itemAt(pos);
              if (!item) return;
              categoryTree_->setCurrentItem(item);
              const QString id = item->data(0, Qt::UserRole).toString();
              auto* nameEdit = findChild<QLineEdit*>(
                  QStringLiteral("categoryNameEdit"));
              QMenu menu(this);
              menu.addAction(
                  uiTr(QStringLiteral("qt.ctxAddSubCategory")), this,
                  [this, id, nameEdit] {
                    if (nameEdit) addCategory(nameEdit->text(), id);
                  });
              menu.addAction(
                  uiTr(QStringLiteral("qt.ctxRenameCategory")), this,
                  [this, id, nameEdit] {
                    if (nameEdit) renameCategory(id, nameEdit->text());
                  });
              menu.addAction(
                  uiTr(QStringLiteral("qt.ctxDeleteCategory")), this,
                  [this, id, item] {
                    if (!confirmDestructive(
                            uiTr(QStringLiteral("qt.confirmDeleteCategory"))
                                .arg(item->text(0))))
                      return;
                    deleteCategory(id);
                  });
              menu.exec(categoryTree_->mapToGlobal(pos));
            });
  }
  if (searchResults_) {
    searchResults_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(searchResults_, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
              auto* item = searchResults_->itemAt(pos);
              if (!item) return;
              const int row = searchResults_->row(item);
              searchResults_->setCurrentRow(row);
              QMenu menu(this);
              menu.addAction(
                  uiTr(QStringLiteral("qt.searchApplyCandidate")), this,
                  [this, row] {
                    if (input_ &&
                        !input_->toPlainText().trimmed().isEmpty() &&
                        !confirmDestructive(uiTr(
                            QStringLiteral("qt.confirmOverwriteInput"))))
                      return;
                    applySearchCandidate(row);
                  });
              menu.addAction(uiTr(QStringLiteral("qt.viewSource")), this,
                             [this] {
                               if (auto* b = findChild<QPushButton*>(
                                       QStringLiteral("searchViewSource")))
                                 b->click();
                             });
              menu.exec(searchResults_->mapToGlobal(pos));
            });
  }
  if (themeList_) themeList_->setAccessibleName(uiTr(QStringLiteral("qt.a11yThemeList")));
  if (categoryTree_) categoryTree_->setAccessibleName(uiTr(QStringLiteral("qt.a11yCategoryTree")));
  if (previewCanvas_)
    previewCanvas_->setAccessibleName(uiTr(QStringLiteral("qt.a11yPreviewCanvas")));
  // 键盘流程：主要按钮可聚焦（默认 Tab 顺序即控件创建顺序）
  for (auto* b : findChildren<QPushButton*>())
    if (b->accessibleName().isEmpty()) b->setAccessibleName(b->text());
}
