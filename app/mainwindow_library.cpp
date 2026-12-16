// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include <QPlainTextEdit>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include "lyriccore/library_ops.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/pptx_export.hpp"
#include "lyriccore/txt_export.hpp"
#include <algorithm>

QWidget* MainWindow::buildLibraryPage(QWidget* stack) {
// 歌库页：分类树+搜索+编辑+文件夹导出，接 core library_ops
auto* page = new QWidget(stack); auto* pl = new QVBoxLayout(page);
auto* topRow = new QHBoxLayout();
librarySearch_ = new QLineEdit(page); librarySearch_->setObjectName("librarySearch");
librarySearch_->setPlaceholderText(QStringLiteral("搜索歌名或歌词内容…"));
connect(librarySearch_, &QLineEdit::textChanged, this,
        [this](const QString&){ refreshLibraryUi(); });
libraryCatFilter_ = new QComboBox(page);
libraryCatFilter_->setObjectName("libraryCatFilter");
connect(libraryCatFilter_, &QComboBox::currentIndexChanged, this,
        [this](int){ refreshLibraryUi(); });
topRow->addWidget(librarySearch_); topRow->addWidget(libraryCatFilter_);
pl->addLayout(topRow);
auto* midRow = new QHBoxLayout();
categoryTree_ = new QTreeWidget(page);
categoryTree_->setObjectName("categoryTree");
categoryTree_->setHeaderLabel(QStringLiteral("分类"));
libraryList_ = new QListWidget(page); libraryList_->setObjectName("libraryList");
midRow->addWidget(categoryTree_, 1); midRow->addWidget(libraryList_, 2);
pl->addLayout(midRow);
auto* catNameEdit = new QLineEdit(page);
catNameEdit->setObjectName("categoryNameEdit");
catNameEdit->setPlaceholderText(QStringLiteral("分类名"));
pl->addWidget(catNameEdit);
auto* row = new QHBoxLayout();
auto mkLib = [&](const char* n, const QString& label, auto fn) {
  auto* b = new QPushButton(label, page); b->setObjectName(n);
  connect(b, &QPushButton::clicked, this, fn); row->addWidget(b); };
mkLib("saveToLibrary", QStringLiteral("保存当前歌到歌库"),
      [this]{ saveCurrentToLibrary(); });
mkLib("loadLibrarySong", QStringLiteral("载入所选歌"),
      [this]{ loadLibrarySong(libraryList_->currentRow()); });
mkLib("deleteLibrarySong", QStringLiteral("删除所选歌"),
      [this]{ deleteLibrarySong(libraryList_->currentRow()); });
mkLib("addCategory", QStringLiteral("新增分类"), [this, catNameEdit]{
  QString parent;
  if (auto* it = categoryTree_->currentItem())
    parent = it->data(0, Qt::UserRole).toString();
  addCategory(catNameEdit->text(), parent); });
mkLib("renameCategory", QStringLiteral("分类改名"), [this, catNameEdit]{
  if (auto* it = categoryTree_->currentItem())
    renameCategory(it->data(0, Qt::UserRole).toString(), catNameEdit->text()); });
mkLib("deleteCategory", QStringLiteral("删除分类"), [this]{
  if (auto* it = categoryTree_->currentItem())
    deleteCategory(it->data(0, Qt::UserRole).toString()); });
pl->addLayout(row);
auto* row2 = new QHBoxLayout();
auto* expBtn = new QPushButton(QStringLiteral("导出歌库.json"), page);
expBtn->setObjectName("exportLibrary");
connect(expBtn, &QPushButton::clicked, this, [this] {
  const QString path = QFileDialog::getSaveFileName(
      this, uiTr(QStringLiteral("exportLib")), uiTr(QStringLiteral("qt.libraryJsonName")),
      QStringLiteral("JSON (*.json)"));
  if (!path.isEmpty()) exportLibraryTo(path);
});
auto* impBtn = new QPushButton(QStringLiteral("导入歌库.json"), page);
impBtn->setObjectName("importLibrary");
connect(impBtn, &QPushButton::clicked, this, [this] {
  const QString path = QFileDialog::getOpenFileName(
      this, uiTr(QStringLiteral("importLib")), QString(), QStringLiteral("JSON (*.json)"));
  if (!path.isEmpty()) importLibraryFrom(path);
});
auto* folderFmt = new QComboBox(page);
folderFmt->setObjectName("libraryFolderFormat");
folderFmt->addItem(QStringLiteral(".txt"), QStringLiteral("txt"));
folderFmt->addItem(QStringLiteral(".pro"), QStringLiteral("pro"));
folderFmt->addItem(QStringLiteral(".pptx"), QStringLiteral("pptx"));
auto* folderBtn = new QPushButton(QStringLiteral("导出到文件夹"), page);
folderBtn->setObjectName("exportLibraryFolder");
connect(folderBtn, &QPushButton::clicked, this, [this, folderFmt] {
  const QString dir = QFileDialog::getExistingDirectory(
      this, uiTr(QStringLiteral("qt.chooseExportFolder")));
  if (!dir.isEmpty())
    exportLibraryFolderTo(dir, folderFmt->currentData().toString(), false);
});
auto* categorizeBtn = new QPushButton(QStringLiteral("归类到所选分类"), page);
categorizeBtn->setObjectName("categorizeSong");
connect(categorizeBtn, &QPushButton::clicked, this, [this] {
  if (auto* it = categoryTree_->currentItem())
    setSongCategories(libraryList_->currentRow(),
                      {it->data(0, Qt::UserRole).toString()});
});
row2->addWidget(expBtn); row2->addWidget(impBtn); row2->addWidget(folderFmt);
row2->addWidget(folderBtn); row2->addWidget(categorizeBtn);
auto* ghBtn = new QPushButton(QStringLiteral("GitHub 同步"), page);
ghBtn->setObjectName("githubSyncBtn");
connect(ghBtn, &QPushButton::clicked, this,
        [this] { createGithubSyncDialog()->exec(); });
auto* centralBtn = new QPushButton(QStringLiteral("中央共享歌库"), page);
centralBtn->setObjectName("centralLibraryBtn");
connect(centralBtn, &QPushButton::clicked, this,
        [this] { createCentralLibraryDialog()->exec(); });
row2->addWidget(ghBtn); row2->addWidget(centralBtn);
pl->addLayout(row2);
return page;
}

bool MainWindow::saveCurrentToLibrary() {
lyriccore::LibSong draft;
draft.title = titleEdit_->text().trimmed().toUtf8().toStdString();
draft.artist = artistEdit_->text().trimmed().toUtf8().toStdString();
draft.lyrics = input_->toPlainText().toUtf8().toStdString();
// 保存捕获逐页主题/歌名页/歌名样式（与 Electron themes/titlePage/titleStyles 互通）
for (const auto& [idx, id] : pageThemes_) {
  lyriccore::ThemeAssign ta;
  ta.page = idx;
  ta.themeId = id.toUtf8().toStdString();
  ta.themeName = ta.themeId;
  if (auto* t = resolveTheme(id)) ta.themeName = t->name;
  draft.themes.push_back(ta);
}
if (!themeId_.isEmpty() && pageThemes_.count(0) == 0) {
  lyriccore::ThemeAssign ta;
  ta.page = 0;
  ta.themeId = themeId_.toUtf8().toStdString();
  ta.themeName = ta.themeId;
  if (auto* t = resolveTheme(themeId_)) ta.themeName = t->name;
  draft.themes.push_back(ta);
}
{
  lyriccore::TitlePage tp;
  tp.showTr = !englishCheck_ || englishCheck_->isChecked();
  tp.showPy = pinyinCheck_ && pinyinCheck_->isChecked();
  tp.lang = targetLang_.toUtf8().toStdString();
  if (!pages_.empty() && pages_[0].isTitlePage &&
      !pages_[0].translations.empty())
    tp.trans = pages_[0].translations[0];
  if (tp.showPy) tp.py = "pinyin";
  if (!tp.trans.empty() || !tp.py.empty()) draft.titlePage = tp;
  lyriccore::TitleStyles ts;
  lyriccore::JsonValue para = lyriccore::JsonValue::makeObject();
  para.set("font", lyriccore::JsonValue(fontFamily_.toUtf8().toStdString()));
  para.set("color", lyriccore::JsonValue(textColorHex_.toUtf8().toStdString()));
  para.set("bold", lyriccore::JsonValue(bold_));
  para.set("italic", lyriccore::JsonValue(italic_));
  para.set("align", lyriccore::JsonValue(
      std::string(align_ == 0 ? "left" : align_ == 1 ? "right" : "center")));
  para.set("lh", lyriccore::JsonValue(lineHeight_));
  ts.para = para;
  draft.titleStyles = ts;
}
if (draft.title.empty()) { setErrorKey(QStringLiteral("qt.titleEmptyLibrary")); return false; }
const std::string id = lyriccore::upsertSong(library_.songs, draft);
if (id.empty()) { setErrorKey(QStringLiteral("qt.saveLibraryFailed")); return false; }
refreshLibraryUi();
scheduleAutoSave();
showStatusKey(QStringLiteral("qt.savedLibrary"),
              {QString::number((int)library_.songs.size())});
return true;
}
bool MainWindow::exportLibraryTo(const QString& path) {
const std::string json = lyriccore::serializeLibrary(library_, "");
const int wr = mwdetail::writeFileBytes(path, json.data(), (qint64)json.size());
if (wr == 1) { setErrorKey(QStringLiteral("qt.cannotWrite"), {path}); return false; }
if (wr == 2) { setErrorKey(QStringLiteral("qt.writeFailed"), {path}); return false; }
showStatusKey(QStringLiteral("qt.exported"), {path});
return true;
}
bool MainWindow::importLibraryFrom(const QString& path) {
QFile f(path);
if (!f.open(QIODevice::ReadOnly)) {
setErrorKey(QStringLiteral("qt.cannotRead"), {path}); return false;
}
auto r = lyriccore::parseImport(QString::fromUtf8(f.readAll()).toUtf8().toStdString());
if (!r.ok) { setError(QString::fromUtf8(r.error)); return false; }
auto merged = lyriccore::mergeImport(library_, r.library);
refreshLibraryUi();
scheduleAutoSave();
showStatusKey(QStringLiteral("qt.libraryImported"),
              {QString::number((int)library_.songs.size())});
return true;
}

// ---- 歌库全量 / 样式模板 / 逐字格式 / 设置持久化（2026-12-16 本阶段）----
namespace {
void fillTree(QTreeWidgetItem* parent,
              const std::vector<lyriccore::CategoryNode>& nodes) {
  for (const auto& n : nodes) {
    auto* it = new QTreeWidgetItem(parent, {QString::fromUtf8(n.name)});
    it->setData(0, Qt::UserRole, QString::fromUtf8(n.id));
    fillTree(it, n.children);
  }
}
bool renameInTree(std::vector<lyriccore::CategoryNode>& nodes,
                  const std::string& id, const std::string& name) {
  for (auto& n : nodes) {
    if (n.id == id) { n.name = name; return true; }
    if (renameInTree(n.children, id, name)) return true;
  }
  return false;
}
bool removeFromTree(std::vector<lyriccore::CategoryNode>& nodes,
                    const std::string& id) {
  for (size_t i = 0; i < nodes.size(); ++i) {
    if (nodes[i].id == id) { nodes.erase(nodes.begin() + (int)i); return true; }
    if (removeFromTree(nodes[i].children, id)) return true;
  }
  return false;
}
bool addToTree(std::vector<lyriccore::CategoryNode>& nodes,
               const std::string& parentId, lyriccore::CategoryNode node) {
  if (parentId.empty()) { nodes.push_back(node); return true; }
  for (auto& n : nodes) {
    if (n.id == parentId) { n.children.push_back(node); return true; }
    if (addToTree(n.children, parentId, node)) return true;
  }
  return false;
}
}  // namespace

void MainWindow::refreshLibraryUi() {
  if (!libraryList_) return;
  library_ = lyriccore::normalizeLibrary(library_);
  if (categoryTree_) {
    categoryTree_->clear();
    for (const auto& n : library_.categoryTree) {
      auto* it = new QTreeWidgetItem(categoryTree_,
                                     {QString::fromUtf8(n.name)});
      it->setData(0, Qt::UserRole, QString::fromUtf8(n.id));
      fillTree(it, n.children);
    }
    categoryTree_->expandAll();
  }
  if (libraryCatFilter_) {
    const QString cur = libraryCatFilter_->currentData().toString();
    libraryCatFilter_->blockSignals(true);
    libraryCatFilter_->clear();
    libraryCatFilter_->addItem(uiTr(QStringLiteral("allCats")), QString());
    for (auto& e : lyriccore::flattenCategoryTree(library_.categoryTree))
      libraryCatFilter_->addItem(QString::fromUtf8(e.path),
                                 QString::fromUtf8(e.id));
    int idx = libraryCatFilter_->findData(cur);
    libraryCatFilter_->setCurrentIndex(idx < 0 ? 0 : idx);
    libraryCatFilter_->blockSignals(false);
  }
  const QString q = librarySearch_ ? librarySearch_->text() : QString();
  const QString cat = libraryCatFilter_
      ? libraryCatFilter_->currentData().toString() : QString();
  auto visible = lyriccore::filterByCategory(
      lyriccore::searchSongs(library_.songs, q.toUtf8().toStdString(),
                             library_.categoryTree),
      cat.toUtf8().toStdString(), library_.categoryTree);
  visibleSongIds_.clear();
  libraryList_->clear();
  for (const auto& s : visible) {
    visibleSongIds_.push_back(s.id);
    libraryList_->addItem(QString::fromUtf8(s.title) +
        (s.artist.empty() ? QString()
                          : QStringLiteral(" — ") + QString::fromUtf8(s.artist)));
  }
}
int MainWindow::libraryVisibleCount() const {
  return static_cast<int>(visibleSongIds_.size());
}
QStringList MainWindow::libraryCategoryPaths() const {
  QStringList out;
  for (auto& e : lyriccore::flattenCategoryTree(library_.categoryTree))
    out << QString::fromUtf8(e.path);
  return out;
}
bool MainWindow::loadLibrarySong(int visibleIdx) {
  if (visibleIdx < 0 || visibleIdx >= (int)visibleSongIds_.size()) {
    setErrorKey(QStringLiteral("qt.selectLibrarySong")); return false;
  }
  for (const auto& s : library_.songs) {
    if (s.id != visibleSongIds_[visibleIdx]) continue;
    titleEdit_->setText(QString::fromUtf8(s.title));
    artistEdit_->setText(QString::fromUtf8(s.artist));
    input_->setPlainText(QString::fromUtf8(s.lyrics));
    pageThemes_.clear();
    for (const auto& ta : s.themes) {
      if (ta.page == 0) themeId_ = QString::fromUtf8(ta.themeId);
      pageThemes_[(int)ta.page] = QString::fromUtf8(ta.themeId);
    }
    if (s.titleStyles && s.titleStyles->para) {
      const auto& para = *s.titleStyles->para;
      if (auto* x = para.find("font"); x && x->isString())
        fontFamily_ = QString::fromUtf8(x->stringValue);
      if (auto* x = para.find("color"); x && x->isString())
        textColorHex_ = QString::fromUtf8(x->stringValue);
      if (auto* x = para.find("bold"); x && x->isBool()) bold_ = x->boolValue;
      if (auto* x = para.find("italic"); x && x->isBool())
        italic_ = x->boolValue;
    }
    pages_.clear();
    showStatusKey(QStringLiteral("qt.loadedLibrarySong"),
                  {QString::fromUtf8(s.title)});
    return true;
  }
  setErrorKey(QStringLiteral("qt.librarySongNotFound")); return false;
}
bool MainWindow::deleteLibrarySong(int visibleIdx) {
  if (visibleIdx < 0 || visibleIdx >= (int)visibleSongIds_.size()) {
    setErrorKey(QStringLiteral("qt.selectLibrarySong")); return false;
  }
  const std::string id = visibleSongIds_[visibleIdx];
  library_.songs.erase(std::remove_if(library_.songs.begin(),
      library_.songs.end(),
      [&](const lyriccore::LibSong& s){ return s.id == id; }),
      library_.songs.end());
  refreshLibraryUi(); scheduleAutoSave();
  showStatusKey(QStringLiteral("qt.deletedLibrarySong"));
  return true;
}
bool MainWindow::addCategory(const QString& name, const QString& parentId) {
  const QString n = name.trimmed();
  if (n.isEmpty()) { setErrorKey(QStringLiteral("qt.categoryNameEmpty")); return false; }
  lyriccore::CategoryNode node;
  node.id = "cat-" + std::to_string(library_.categoryTree.size() + 1) + "-" +
            std::to_string(lyriccore::flattenCategoryTree(
                               library_.categoryTree).size() + 1);
  node.name = n.toUtf8().toStdString();
  if (!addToTree(library_.categoryTree, parentId.toUtf8().toStdString(), node)) {
    setErrorKey(QStringLiteral("qt.parentCategoryNotFound")); return false;
  }
  refreshLibraryUi(); scheduleAutoSave();
  return true;
}
bool MainWindow::renameCategory(const QString& id, const QString& name) {
  if (name.trimmed().isEmpty() ||
      !renameInTree(library_.categoryTree, id.toUtf8().toStdString(),
                    name.trimmed().toUtf8().toStdString())) {
    setErrorKey(QStringLiteral("qt.renameCategoryFailed")); return false;
  }
  refreshLibraryUi(); scheduleAutoSave();
  return true;
}
bool MainWindow::deleteCategory(const QString& id) {
  // 删分类保护：子树内有歌曲归类时拒绝，先移走歌曲再删
  {
    std::vector<std::string> subtreeIds;
    std::function<void(const std::vector<lyriccore::CategoryNode>&, bool)>
        collect = [&](const std::vector<lyriccore::CategoryNode>& nodes,
                      bool inside) {
          for (const auto& n : nodes) {
            const bool now = inside || n.id == id.toUtf8().toStdString();
            if (now) subtreeIds.push_back(n.id);
            collect(n.children, now);
          }
        };
    collect(library_.categoryTree, false);
    for (const auto& s : library_.songs)
      for (const auto& c : s.categories)
        if (std::find(subtreeIds.begin(), subtreeIds.end(), c) !=
            subtreeIds.end()) {
          setError(QStringLiteral(
              "这个分类（或子分类）下还有歌曲，先把歌曲移走再删分类。"));
          return false;
        }
  }
  if (!removeFromTree(library_.categoryTree, id.toUtf8().toStdString())) {
    setErrorKey(QStringLiteral("qt.categoryNotFound")); return false;
  }
  for (auto& s : library_.songs) {
    auto& cats = s.categories;
    cats.erase(std::remove(cats.begin(), cats.end(),
                           id.toUtf8().toStdString()), cats.end());
  }
  refreshLibraryUi(); scheduleAutoSave();
  return true;
}
bool MainWindow::setSongCategories(int visibleIdx, const QStringList& catIds) {
  if (visibleIdx < 0 || visibleIdx >= (int)visibleSongIds_.size())
    return false;
  for (auto& s : library_.songs) {
    if (s.id != visibleSongIds_[visibleIdx]) continue;
    s.categories.clear();
    for (auto& c : catIds) s.categories.push_back(c.toUtf8().toStdString());
    refreshLibraryUi(); scheduleAutoSave();
    return true;
  }
  return false;
}
bool MainWindow::exportLibraryFolderTo(const QString& dirPath,
                                       const QString& fmt, bool confirmed) {
  if (library_.songs.empty()) {
    setErrorKey(QStringLiteral("qt.libraryEmptyExport")); return false;
  }
  if (!confirmed) {
    // 版权确认包装（ssShareCopyright1/2/3 文案）
    auto r = QMessageBox::question(
        this, uiTr(QStringLiteral("ssShareCopyrightTitle")),
        uiTr(QStringLiteral("ssShareCopyright1")) + QLatin1Char('\n') +
            uiTr(QStringLiteral("ssShareCopyright2")) + QLatin1Char('\n') +
            uiTr(QStringLiteral("ssShareCopyright3")),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (r != QMessageBox::Yes) {
      setErrorKey(QStringLiteral("qt.folderExportCancelled")); return false;
    }
  }
  QDir dir(dirPath);
  if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
    setErrorKey(QStringLiteral("qt.cannotCreateFolder")); return false;
  }
  auto plan = lyriccore::libraryFolderPlan(
      library_, fmt.toUtf8().toStdString());
  int written = 0;
  for (const auto& pf : plan) {
    const lyriccore::LibSong* song = nullptr;
    for (const auto& s : library_.songs)
      if (s.id == pf.songId) song = &s;
    if (!song) continue;
    auto parsed = lyriccore::parsePlainText(song->lyrics);
    parsed.title = song->title; parsed.artist = song->artist;
    lyriccore::PaginateOptions po;
    po.maxCharsPerPage = maxChars_; po.maxLinesPerPage = maxLines_;
    po.titlePage = titlePage_;
    auto pages = lyriccore::paginate(parsed, po);
    const QString rel = QString::fromUtf8(pf.relPath);
    const QString full = dir.filePath(rel);
    QDir().mkpath(QFileInfo(full).absolutePath());
    QFile f(full);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) continue;
    if (fmt == QStringLiteral("pro")) {
      lyriccore::ProOptions opt;
      opt.setCanvas(canvas_);
      opt.fontName = fontFamily_.toUtf8().toStdString();
      opt.fontFamily = opt.fontName;
      opt.baseZhSizeAt720 = zhBaseSize_;
      opt.decoration = decoration_;
      opt.titleFollowsSongRule = titleFollows_;
      opt.withPinyin = pinyinCheck_->isChecked();
      opt.pinyinWithTone = toneCheck_->isChecked();
      auto bytes = lyriccore::exportPro(parsed, pages, opt);
      f.write(reinterpret_cast<const char*>(bytes.data()),
              (qint64)bytes.size());
    } else if (fmt == QStringLiteral("pptx")) {
      lyriccore::PptxOptions opt;
      opt.setCanvas(canvas_);
      opt.fontName = fontFamily_.toUtf8().toStdString();
      opt.baseZhSizeAt720 = zhBaseSize_;
      opt.decoration = decoration_;
      opt.titleFollowsSongRule = titleFollows_;
      opt.withPinyin = pinyinCheck_->isChecked();
      opt.pinyinWithTone = toneCheck_->isChecked();
      auto bytes = lyriccore::exportPptx(parsed, pages, opt);
      f.write(reinterpret_cast<const char*>(bytes.data()),
              (qint64)bytes.size());
    } else {
      const std::string txt = lyriccore::exportTxt(pages);
      f.write(txt.data(), (qint64)txt.size());
    }
    ++written;
  }
  // 中文原句命中 core 动态模板时走 translateDynamic，否则 key 模板
  showStatus(QStringLiteral("已导出到文件夹（%1 个文件）").arg(written));
  return written > 0;
}

