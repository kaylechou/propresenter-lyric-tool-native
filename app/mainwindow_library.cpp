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
#include <QSettings>
#include <QStandardPaths>
#include <QTreeWidget>
#include <QVBoxLayout>
#include "lyriccore/library_ops.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/pptx_export.hpp"
#include "lyriccore/txt_export.hpp"
#include "lyriccore/theme.hpp"
#include "search_client.hpp"
#include <QCryptographicHash>
#include <QDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QUrl>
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
// B路真机审计：禁用态即时跟随选择，不等 600ms 定时器（此前选歌/
// 选分类后立刻点载入/删除/归类/改名，按钮仍禁用、点击无反应）。
connect(libraryList_, &QListWidget::currentRowChanged, this,
        [this](int) { refreshControlStates(); });
connect(categoryTree_, &QTreeWidget::currentItemChanged, this,
        [this](QTreeWidgetItem*, QTreeWidgetItem*) {
          refreshControlStates();
        });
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
mkLib("loadLibrarySong", QStringLiteral("载入所选歌"), [this]{
  // 批4-A/E07 覆盖确认：当前输入非空先确认再载入。
  if (input_ && !input_->toPlainText().trimmed().isEmpty() &&
      !confirmDestructive(uiTr(QStringLiteral("qt.confirmOverwriteInput"))))
    return;
  loadLibrarySong(libraryList_->currentRow()); });
mkLib("deleteLibrarySong", QStringLiteral("删除所选歌"), [this]{
  const int row = libraryList_->currentRow();
  if (row < 0) return;
  const QString name = libraryList_->item(row)
                           ? libraryList_->item(row)->text() : QString();
  if (!confirmDestructive(
          uiTr(QStringLiteral("qt.confirmDeleteSong")).arg(name)))
    return;
  deleteLibrarySong(row); });
mkLib("addCategory", QStringLiteral("新增分类"), [this, catNameEdit]{
  QString parent;
  if (auto* it = categoryTree_->currentItem())
    parent = it->data(0, Qt::UserRole).toString();
  addCategory(catNameEdit->text(), parent); });
mkLib("renameCategory", QStringLiteral("分类改名"), [this, catNameEdit]{
  if (auto* it = categoryTree_->currentItem())
    renameCategory(it->data(0, Qt::UserRole).toString(), catNameEdit->text()); });
mkLib("deleteCategory", QStringLiteral("删除分类"), [this]{
  if (auto* it = categoryTree_->currentItem()) {
    if (!confirmDestructive(uiTr(QStringLiteral("qt.confirmDeleteCategory"))
                                .arg(it->text(0))))
      return;
    deleteCategory(it->data(0, Qt::UserRole).toString());
  } });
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
  // P0-C（审计 G4）：导出目录记忆 tqExportFolderPath——打开对话框时
  // 读回上次选择作默认目录，选定后立即落盘；saveSettingsNow 不再
  // 覆写此键（旧实现每次保存冲成设置目录，记忆永远存不住）。
  QString settingsDir = settingsDir_;
  if (settingsDir.isEmpty())
    settingsDir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  QSettings st(settingsDir + QStringLiteral("/settings.ini"),
               QSettings::IniFormat);
  QString initial = st.value(QStringLiteral("tqExportFolderPath")).toString();
  // 旧版污染值（等于设置目录）不当用户选择，免得默认开到数据目录。
  if (initial == settingsDir || !QDir(initial).exists()) initial.clear();
  const QString dir = QFileDialog::getExistingDirectory(
      this, uiTr(QStringLiteral("qt.chooseExportFolder")), initial);
  if (!dir.isEmpty()) {
    st.setValue(QStringLiteral("tqExportFolderPath"), dir);
    st.sync();
    exportLibraryFolderTo(dir, folderFmt->currentData().toString(), false);
  }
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
        [this] { createCentralLibraryDialogFixed()->exec(); });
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
// B路真机审计：空歌词不入歌库（此前只查歌名，空词歌可保存，
// 载入后无内容、中央库/导出再报错）。
if (QString::fromUtf8(draft.lyrics).trimmed().isEmpty()) {
  setErrorKey(QStringLiteral("qt.emptyLyrics")); return false;
}
// 批3-D：译文随保存落盘 sidecar（LibSong 不存译文，载入重跑管线时恢复）
persistCurrentTranslations();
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
  // B路真机审计：刷新（搜索/切语言/保存/归类后）保留所选歌与
  // 所选分类，此前 clear 后选择全丢、后续操作静默失效。
  std::string keepSongId;
  if (libraryList_->currentRow() >= 0 &&
      libraryList_->currentRow() < (int)visibleSongIds_.size())
    keepSongId = visibleSongIds_[(size_t)libraryList_->currentRow()];
  QString keepCatId;
  if (categoryTree_ && categoryTree_->currentItem())
    keepCatId = categoryTree_->currentItem()->data(0, Qt::UserRole).toString();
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
    if (!keepCatId.isEmpty()) {
      std::function<bool(QTreeWidgetItem*)> restoreCat =
          [&](QTreeWidgetItem* it) -> bool {
        if (it->data(0, Qt::UserRole).toString() == keepCatId) {
          categoryTree_->setCurrentItem(it);
          return true;
        }
        for (int i = 0; i < it->childCount(); ++i)
          if (restoreCat(it->child(i))) return true;
        return false;
      };
      for (int i = 0; i < categoryTree_->topLevelItemCount(); ++i)
        if (restoreCat(categoryTree_->topLevelItem(i))) break;
    }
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
  if (!keepSongId.empty())
    for (size_t i = 0; i < visibleSongIds_.size(); ++i)
      if (visibleSongIds_[i] == keepSongId) {
        libraryList_->setCurrentRow((int)i);
        break;
      }
  refreshControlStates();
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
    QString loadedThemeId;
    for (const auto& ta : s.themes) {
      if (ta.page == 0) loadedThemeId = QString::fromUtf8(ta.themeId);
      pageThemes_[(int)ta.page] = QString::fromUtf8(ta.themeId);
    }
    // 主题经 setThemeId 同步样式页选中态（此前只改 themeId_，
    // 样式页仍显示旧主题）；歌名样式在其后覆盖，不被主题盖回。
    if (!loadedThemeId.isEmpty()) setThemeId(loadedThemeId);
    if (s.titlePage) {
      if (englishCheck_) englishCheck_->setChecked(s.titlePage->showTr);
      if (pinyinCheck_) pinyinCheck_->setChecked(s.titlePage->showPy);
      if (!s.titlePage->lang.empty())
        setTargetLangCode(QString::fromUtf8(s.titlePage->lang));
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
      // 保存时捕获的对齐/行距载入也要恢复（此前只存不读）。
      if (auto* x = para.find("align"); x && x->isString())
        align_ = x->stringValue == "left" ? 0
                 : x->stringValue == "right" ? 1 : 2;
      if (auto* x = para.find("lh"); x && x->isNumber())
        lineHeight_ = x->numberValue;
    }
    // B路真机审计：载入即分页，预览显示所载歌（此前 pages_.clear
    // 但不刷预览，预览仍是上一首歌；导出靠保鲜才纠正）。
    const QString loadedTitle = QString::fromUtf8(s.title);
    if (input_->toPlainText().trimmed().isEmpty() || !runPipeline()) {
      pages_.clear();
      refreshPreview();
    }
    showStatusKey(QStringLiteral("qt.loadedLibrarySong"), {loadedTitle});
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
  // B路真机审计：id 必须全树唯一。旧公式按当前规模生成，删一个
  // 分类再新增会与已有分类撞 id，改名/删除/筛选串到另一分类。
  {
    std::vector<std::string> existing;
    for (const auto& e :
         lyriccore::flattenCategoryTree(library_.categoryTree))
      existing.push_back(e.id);
    int seq = (int)existing.size() + 1;
    for (;;) {
      node.id = "cat-" + std::to_string(seq) + "-" +
                std::to_string(existing.size() + 1);
      if (std::find(existing.begin(), existing.end(), node.id) ==
          existing.end())
        break;
      ++seq;
    }
  }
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
  if (property("tqFolderExportRunning").toBool()) {
    showStatus(QStringLiteral(
        "文件夹导出正在进行，请等它完成或取消后再试。"));
    return false;
  }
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
  // 批3-D 保鲜：当前歌在库中且输入改过未重跑管线时，先重跑一次；
  // 重跑失败直接中止，绝不拿旧分页/旧歌词冒充批量导出结果。
  const QString curTitle =
      titleEdit_ ? titleEdit_->text().trimmed() : QString();
  const QString curArtist =
      artistEdit_ ? artistEdit_->text().trimmed() : QString();
  std::string currentSongId;
  for (const auto& s : library_.songs)
    if (QString::fromUtf8(s.title).trimmed() == curTitle &&
        QString::fromUtf8(s.artist).trimmed() == curArtist &&
        !curTitle.isEmpty()) {
      currentSongId = s.id;
      break;
    }
  if (!currentSongId.empty() &&
      property("tqInputDirty040").toBool()) {
    if (!runPipeline()) {
      showStatus(lastOpCancelled_
          ? QStringLiteral("文件夹导出已取消：清理分页阶段已取消，未导出旧内容。")
          : QStringLiteral(
                "当前歌词已修改但清理分页失败，文件夹导出已中止，未导出旧内容。"));
      return false;
    }
  }
  // 批3集成真后台：入口快照全部输入（歌库/计划/当前歌保鲜后
  // 分页/高级设置快照/字体主题标量），后台逐首解析->译文恢复->
  // 分页->同源选项组装->生成->.part 写盘改名；主线程嵌套事件
  // 循环等待，界面/用时/取消全程响应，不冻结。取消在首间与写盘
  // 前生效：已写文件保留并如实报数，未写的不落盘。
  const auto libraryCopy = library_;
  const auto plan = lyriccore::libraryFolderPlan(
      libraryCopy, fmt.toUtf8().toStdString());
  const AdvExportSnapshot snap = advExportSnapshot();
  const QString settingsDirCopy = settingsDir_;
  const QString dirPathCopy = dirPath;
  const QString fmtCopy = fmt;
  const auto currentSongCopy = song_;
  const auto currentPagesCopy = pages_;
  const QString themeIdCopy = themeId_;
  const auto pageThemesCopy = pageThemes_;
  const QString fontFamilyCopy = fontFamily_;
  const auto canvasCopy = canvas_;
  const double zhBaseCopy = zhBaseSize_;
  const auto decorationCopy = decoration_;
  const bool titleFollowsCopy = titleFollows_;
  const bool withEnglishCopy =
      !englishCheck_ || englishCheck_->isChecked();
  const bool withPinyinCopy = pinyinCheck_ && pinyinCheck_->isChecked();
  const bool pinyinToneCopy = !toneCheck_ || toneCheck_->isChecked();
  const QString textColorHexCopy = textColorHex_;
  const bool boldCopy = bold_;
  const bool italicCopy = italic_;
  const int alignCopy = align_;
  const double lineHeightCopy = lineHeight_;
  const int maxCharsCopy = maxChars_;
  const int maxLinesCopy = maxLines_;
  const bool titlePageCopy = titlePage_;
  struct FolderResult {
    int written = 0;
    int failed = 0;
    int remaining = 0;  // 取消时未导出的首数（含当前首）
    bool cancelled = false;
    QStringList failedNames;
  };
  auto result = std::make_shared<FolderResult>();
  auto reporter = std::make_shared<OpReporter>();
  const OpToken token = beginOpProgress(
      uiTr(QStringLiteral("qt.progressExporting")).arg(fmt), 0,
      (int)plan.size());
  // 防重入 + 关窗拦截（shell closeEvent 认 tqShellOpRunning）；
  // 后台等待期间其它长操作入口据此拒绝，不并发改同一批文件。
  const bool prevShellOp = property("tqShellOpRunning").toBool();
  setProperty("tqFolderExportRunning", true);
  setProperty("tqShellOpRunning", true);
  runOpInBackground(
      [result, reporter, libraryCopy, plan, snap, settingsDirCopy,
       dirPathCopy, fmtCopy, currentSongId, currentSongCopy,
       currentPagesCopy, themeIdCopy, pageThemesCopy, fontFamilyCopy,
       canvasCopy, zhBaseCopy, decorationCopy, titleFollowsCopy,
       withEnglishCopy, withPinyinCopy, pinyinToneCopy,
       textColorHexCopy, boldCopy, italicCopy, alignCopy,
       lineHeightCopy, maxCharsCopy, maxLinesCopy,
       titlePageCopy](const OpToken& tok) {
        const QDir dir(dirPathCopy);
        const int total = (int)plan.size();
        for (int idx = 0; idx < total; ++idx) {
          if (tok && tok->isCancelled()) {
            result->cancelled = true;
            result->remaining = total - idx;
            return;
          }
          const auto& pf = plan[(size_t)idx];
          const lyriccore::LibSong* song = nullptr;
          for (const auto& cand : libraryCopy.songs)
            if (cand.id == pf.songId) song = &cand;
          if (!song) {
            ++result->failed;
            reporter->report(QString(), idx + 1, total);
            continue;
          }
          const QString title = QString::fromUtf8(song->title);
          reporter->report(title, idx, total);
          const bool isCurrent = song->id == currentSongId &&
                                 !currentSongCopy.sections.empty();
          // 当前歌用保鲜后的 song_/pages_（含译文/逐字格式），其余
          // 歌按库中歌词解析 + sidecar 译文恢复，同一分页口径。
          lyriccore::Song parsed;
          std::vector<lyriccore::Page> pages;
          if (isCurrent) {
            parsed = currentSongCopy;
            pages = currentPagesCopy;
          } else {
            parsed = lyriccore::parsePlainText(song->lyrics);
            parsed.title = song->title;
            parsed.artist = song->artist;
            mwdetail::applyPersistedTranslations(settingsDirCopy,
                                                 parsed);
            lyriccore::PaginateOptions po;
            po.maxCharsPerPage = maxCharsCopy;
            po.maxLinesPerPage = maxLinesCopy;
            po.titlePage = titlePageCopy;
            po.pageBy = snap.adv.pageBy;
            po.mode = snap.adv.mode;
            po.labelAsTag = snap.adv.labelAsTag;
            pages = lyriccore::paginate(parsed, po);
          }
          // 主题同源：当前歌用当前主题/逐页主题；其余歌用保存的
          // themes（page0=全歌主题，其余=逐页）。
          QString songThemeId = themeIdCopy;
          std::map<int, QString> songPageThemes = pageThemesCopy;
          if (!isCurrent) {
            songThemeId.clear();
            songPageThemes.clear();
            for (const auto& ta : song->themes) {
              if (ta.page == 0)
                songThemeId = QString::fromUtf8(ta.themeId);
              else
                songPageThemes[(int)ta.page] =
                    QString::fromUtf8(ta.themeId);
            }
          }
          const QString full =
              dir.filePath(QString::fromUtf8(pf.relPath));
          QDir().mkpath(QFileInfo(full).absolutePath());
          QByteArray bytes;
          if (fmtCopy == QStringLiteral("pro")) {
            lyriccore::ProOptions opt;
            opt.labelLang = snap.labelLang.toStdString();
            opt.labelBgColor =
                lyriccore::hexToRgb(snap.labelBgHex.toStdString());
            opt.labelTextColor =
                lyriccore::hexToRgb(snap.labelTextHex.toStdString());
            for (const auto& [k, v] : snap.labelClassHex)
              opt.labelClassColors[k.toStdString()] =
                  lyriccore::hexToRgb(v.toStdString());
            opt.setCanvas(canvasCopy);
            opt.fontName = fontFamilyCopy.toUtf8().toStdString();
            opt.fontFamily = opt.fontName;
            opt.baseZhSizeAt720 = zhBaseCopy;
            opt.decoration = decorationCopy;
            opt.titleFollowsSongRule = titleFollowsCopy;
            opt.withEnglish = withEnglishCopy;
            opt.color = lyriccore::hexToRgb(
                textColorHexCopy.toUtf8().toStdString());
            opt.bold = boldCopy;
            opt.italic = italicCopy;
            opt.align = static_cast<lyriccore::TextAlign>(alignCopy);
            opt.lineHeight = lineHeightCopy;
            if (auto* t = resolveThemeIn(songThemeId,
                                         snap.importedThemes))
              lyriccore::applyTheme(*t, opt);
            applyAdvToProOptionsFor(opt, songPageThemes, pages, snap, isCurrent);
            opt.withPinyin = withPinyinCopy;
            opt.pinyinWithTone = pinyinToneCopy;
            const auto out = lyriccore::exportPro(parsed, pages, opt);
            bytes = QByteArray(
                reinterpret_cast<const char*>(out.data()),
                (qsizetype)out.size());
          } else if (fmtCopy == QStringLiteral("pptx")) {
            lyriccore::PptxOptions opt;
            opt.labelLang = snap.labelLang.toStdString();
            opt.labelBgColor =
                lyriccore::hexToRgb(snap.labelBgHex.toStdString());
            opt.labelTextColor =
                lyriccore::hexToRgb(snap.labelTextHex.toStdString());
            for (const auto& [k, v] : snap.labelClassHex)
              opt.labelClassColors[k.toStdString()] =
                  lyriccore::hexToRgb(v.toStdString());
            opt.setCanvas(canvasCopy);
            opt.fontName = fontFamilyCopy.toUtf8().toStdString();
            opt.baseZhSizeAt720 = zhBaseCopy;
            opt.decoration = decorationCopy;
            opt.titleFollowsSongRule = titleFollowsCopy;
            if (auto* t = resolveThemeIn(songThemeId,
                                         snap.importedThemes))
              lyriccore::applyTheme(*t, opt);
            applyAdvToPptxOptionsFor(opt, songPageThemes, snap, isCurrent);
            opt.withPinyin = withPinyinCopy;
            opt.pinyinWithTone = pinyinToneCopy;
            opt.withEnglish = withEnglishCopy;
            for (const auto& page : pages)
              opt.translations.push_back(page.translations);
            const auto out = lyriccore::exportPptx(parsed, pages, opt);
            bytes = QByteArray(
                reinterpret_cast<const char*>(out.data()),
                (qsizetype)out.size());
          } else {
            const std::string txt = lyriccore::exportTxt(
                pages, snap.labelLang.toStdString());
            bytes = QByteArray(txt.data(), (qsizetype)txt.size());
          }
          if (tok && tok->isCancelled()) {
            // 生成中被取消：当前首不落盘，已写保留。
            result->cancelled = true;
            result->remaining = total - idx;
            return;
          }
          const QString partPath = mwdetail::exportPartPath(full);
          if (bytes.isEmpty() ||
              mwdetail::writeFileBytes(partPath, bytes.data(),
                                       bytes.size()) != 0 ||
              mwdetail::renameExportPart(full) != 0) {
            QFile::remove(partPath);
            ++result->failed;
            result->failedNames << title;
            reporter->report(title, idx + 1, total);
            continue;
          }
          ++result->written;
          reporter->report(title, idx + 1, total);
        }
      },
      reporter);
  setProperty("tqFolderExportRunning", false);
  setProperty("tqShellOpRunning", prevShellOp);
  if (result->cancelled || token->isCancelled()) {
    showStatus(QStringLiteral(
                   "文件夹导出已取消：已写出 %1/%2 个文件，"
                   "未导出其余 %3 个。")
                   .arg(result->written)
                   .arg((int)plan.size())
                   .arg(result->remaining > 0
                            ? result->remaining
                            : (int)plan.size() - result->written -
                                  result->failed));
    endOpFrame(token, OpOutcome::Cancelled, statusText());
    return false;
  }
  if (result->failed > 0) {
    const QString msg =
        QStringLiteral("已导出到文件夹（%1 个文件），失败 %2 个：%3")
            .arg(result->written)
            .arg(result->failed)
            .arg(result->failedNames.join(QStringLiteral("、")));
    showStatus(msg);
    endOpFrame(token, OpOutcome::Fail, statusText());
    return false;
  }
  showStatus(
      QStringLiteral("已导出到文件夹（%1 个文件）").arg(result->written));
  endOpFrame(token, OpOutcome::Ok, statusText());
  return result->written > 0;
}

// ---- 中央共享歌库对话框（唯一版，批3-D 逻辑 + 批3集成接批3-A）----
// services030 旧版已删（同步状态单槽、查重只比第一条同名且搜索失败
// 照样上传、空正文载入改掉用户输入），菜单与歌库页入口均指本函数。
// 本版：多槽状态、查重查全且失败不上传、标题归一化+歌手参与判定、
// 同意撤回落盘并读回核、空查询拦截、空正文不载入不关窗；每操作
// 一帧取消令牌（对话框内取消钮，模态下状态栏不可达）、阶段进同步
// 状态行、取消结算 Cancelled 不报失败色、操作期间禁用全部控件
// 防重入。真实中央库未验（假服务端测试覆盖）。
QDialog* MainWindow::createCentralLibraryDialogFixed() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("centralLibraryDialog"));
  dialog->setWindowTitle(uiTr(QStringLiteral("qt.centralTitle")));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  QString central =
      searchNet_ ? searchNet_->config().centralBaseUrl
                 : SearchNetClient::centralBaseFromEnvOrSettings(
                       settingsDir_);
  while (central.endsWith(QLatin1Char('/'))) central.chop(1);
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
  struct Entry {
    QString id, title, artist, album, language, categories, updatedAt;
  };
  auto entries = std::make_shared<std::vector<Entry>>();
  auto* syncStatus = new QLabel(dialog);
  syncStatus->setObjectName(QStringLiteral("centralSyncStatus"));
  syncStatus->setWordWrap(true);
  layout->addWidget(syncStatus);
  const QString settingsDir =
      settingsDir_.isEmpty()
          ? QStandardPaths::writableLocation(
                QStandardPaths::AppDataLocation)
          : settingsDir_;
  auto* consent = new QCheckBox(uiTr(QStringLiteral("qt.centralConsent")),
                                dialog);
  consent->setObjectName(QStringLiteral("centralConsentCheck"));
  {
    QSettings st(settingsDir + QStringLiteral("/settings.ini"),
                 QSettings::IniFormat);
    consent->setChecked(
        st.value(QStringLiteral("tqQtCentralConsent")).toBool());
  }
  auto setSync = [syncStatus](const QString& text, const char* color) {
    syncStatus->setText(text);
    syncStatus->setStyleSheet(
        QStringLiteral("color:%1;font-weight:600").arg(QLatin1String(color)));
  };
  auto currentLyrics = [this] {
    return input_ ? input_->toPlainText() : QString();
  };
  // 同步状态真实化：按当前歌名/歌手/歌词查多槽记录；改输入即重算，
  // 未记录显示待上传（未核对），不冒充已同步。
  auto refreshSync = [this, titleEdit, artistEdit, setSync, currentLyrics,
                      settingsDir] {
    if (mwdetail::centralIsSynced(settingsDir, titleEdit->text(),
                                  artistEdit->text(), currentLyrics()))
      setSync(uiTr(QStringLiteral("qt.centralSyncOk")), "#1a7f37");
    else
      setSync(uiTr(QStringLiteral("qt.centralSyncPending")), "#b7791f");
  };
  refreshSync();
  connect(titleEdit, &QLineEdit::textChanged, this,
          [refreshSync](const QString&) { refreshSync(); });
  connect(artistEdit, &QLineEdit::textChanged, this,
          [refreshSync](const QString&) { refreshSync(); });
  // 同意双向落盘 + 读回核：撤回立即写 false 并核读回值一致。
  connect(consent, &QCheckBox::toggled, this,
          [this, settingsDir, setSync](bool checked) {
            QDir().mkpath(settingsDir);
            QSettings st(settingsDir + QStringLiteral("/settings.ini"),
                         QSettings::IniFormat);
            st.setValue(QStringLiteral("tqQtCentralConsent"), checked);
            st.sync();
            QSettings verify(
                settingsDir + QStringLiteral("/settings.ini"),
                QSettings::IniFormat);
            if (verify.value(QStringLiteral("tqQtCentralConsent"))
                    .toBool() != checked)
              setSync(dynTr(QStringLiteral(
                          "同意状态保存失败，请检查设置目录后重试。")),
                      "#c0392b");
          });
  layout->addWidget(consent);
  auto* unsupported = new QLabel(
      uiTr(QStringLiteral("qt.centralUnsupported")), dialog);
  unsupported->setObjectName(QStringLiteral("centralUnsupportedNote"));
  unsupported->setWordWrap(true);
  layout->addWidget(unsupported);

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
  auto httpOk = [](const SyncHttpResult& r) {
    return r.status >= 200 && r.status < 300 && !r.timeout &&
           !r.networkError;
  };
  // 搜索：返回是否成功；失败原因进同步状态行，不静默。
  auto doSearch = [this, central, titleEdit, artistEdit, categoryEdit, list,
                   entries, setSync, failText, httpOk]() -> bool {
    const QString q = (titleEdit->text().trimmed() + QLatin1Char(' ') +
                       artistEdit->text().trimmed())
                          .trimmed();
    if (q.isEmpty()) {
      setSync(dynTr(QStringLiteral("请先输入歌名或歌手再搜索中央库。")),
              "#c0392b");
      return false;
    }
    const OpToken token =
        beginOpProgress(uiTr(QStringLiteral("qt.centralSearching")));
    setSync(uiTr(QStringLiteral("qt.centralSearching")), "#555555");
    QString url = central + QStringLiteral("/search?q=") +
                  QString::fromLatin1(QUrl::toPercentEncoding(q));
    if (!categoryEdit->text().trimmed().isEmpty())
      url += QStringLiteral("&cat=") +
             QString::fromLatin1(QUrl::toPercentEncoding(
                 categoryEdit->text().trimmed()));
    SyncHttpResult r = syncHttp(QStringLiteral("GET"), url, QByteArray());
    if (r.cancelled || token->isCancelled()) {
      setSync(uiTr(QStringLiteral("qt.progressCancelled")), "#555555");
      endOpFrame(token, OpOutcome::Cancelled,
                 uiTr(QStringLiteral("qt.progressCancelled")));
      return false;
    }
    entries->clear();
    list->clear();
    if (!httpOk(r)) {
      const QString msg = failText(r);
      setSync(uiTr(QStringLiteral("qt.centralSyncFailed")).arg(msg),
              "#c0392b");
      endOpFrame(token, OpOutcome::Fail, msg);
      logger_.log(lyriccore::LogLevel::Error, "central",
                  "search failed status=" + std::to_string(r.status));
      return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(r.body);
    QJsonArray arr;
    if (doc.isArray()) arr = doc.array();
    if (doc.isObject())
      for (const char* k : {"songs", "results", "items", "list"})
        if (doc.object().value(QLatin1String(k)).isArray()) {
          arr = doc.object().value(QLatin1String(k)).toArray();
          break;
        }
    for (const QJsonValue& v : arr) {
      if (!v.isObject()) continue;
      const QJsonObject o = v.toObject();
      Entry e;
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
      // 分类可能是数组（旧版 toString 取空不显示）
      const QJsonValue cats = o.value(QStringLiteral("categories"));
      if (cats.isArray()) {
        QStringList names;
        for (const QJsonValue& c : cats.toArray())
          names << c.toVariant().toString();
        e.categories = names.join(QStringLiteral("、"));
      } else {
        e.categories = cats.toString();
      }
      if (e.categories.isEmpty())
        e.categories = o.value(QStringLiteral("category")).toString();
      e.updatedAt = o.value(QStringLiteral("updatedAt")).toString();
      if (e.updatedAt.isEmpty())
        e.updatedAt = o.value(QStringLiteral("updated_at")).toString();
      entries->push_back(e);
      QString line = e.title;
      for (const QString& part :
           {e.artist, e.album, e.language, e.categories, e.updatedAt})
        if (!part.isEmpty()) line += QStringLiteral(" · ") + part;
      list->addItem(line);
    }
    const QString msg = entries->empty()
                            ? uiTr(QStringLiteral("qt.centralNoResults"))
                            : uiTr(QStringLiteral("qt.centralResults"))
                                  .arg((int)entries->size());
    setSync(msg, "#1a7f37");
    endOpFrame(token, OpOutcome::Ok, msg);
    return true;
  };
  // cancelledOut 非空时回填是否因用户取消失败（与取不到正文区分，
  // 取消结算 Cancelled 且上传绝不继续 POST）。
  auto fetchLyrics = [this, central, httpOk](const QString& id,
                                             QString& lyricsOut,
                                             bool* cancelledOut = nullptr) {
    SyncHttpResult r = syncHttp(
        QStringLiteral("GET"),
        central + QStringLiteral("/song?id=") +
            QString::fromLatin1(QUrl::toPercentEncoding(id)),
        QByteArray());
    if (cancelledOut)
      *cancelledOut = r.cancelled || currentOpCancelled();
    if (!httpOk(r)) return false;
    const QJsonDocument doc = QJsonDocument::fromJson(r.body);
    QJsonObject o = doc.isObject() ? doc.object() : QJsonObject();
    if (o.value(QStringLiteral("song")).isObject())
      o = o.value(QStringLiteral("song")).toObject();
    lyricsOut = o.value(QStringLiteral("lyrics")).toString();
    if (lyricsOut.isEmpty())
      lyricsOut = o.value(QStringLiteral("text")).toString();
    return true;
  };
  auto loadSelected = [this, list, entries, dialog, setSync, fetchLyrics] {
    const int i = list->currentRow();
    if (i < 0 || i >= (int)entries->size()) {
      setSync(uiTr(QStringLiteral("qt.centralSelectFirst")), "#c0392b");
      return;
    }
    const Entry e = (*entries)[(size_t)i];
    const OpToken token =
        beginOpProgress(uiTr(QStringLiteral("qt.centralLoading")));
    setSync(uiTr(QStringLiteral("qt.centralLoading")), "#555555");
    QString lyrics;
    bool fetchCancelled = false;
    if (!fetchLyrics(e.id, lyrics, &fetchCancelled)) {
      if (fetchCancelled || token->isCancelled()) {
        setSync(uiTr(QStringLiteral("qt.progressCancelled")), "#555555");
        endOpFrame(token, OpOutcome::Cancelled,
                   uiTr(QStringLiteral("qt.progressCancelled")));
        return;
      }
      const QString msg =
          dynTr(QStringLiteral("载入失败：取不到这首歌的歌词正文。"));
      setSync(uiTr(QStringLiteral("qt.centralSyncFailed")).arg(msg),
              "#c0392b");
      endOpFrame(token, OpOutcome::Fail, msg);
      return;
    }
    if (lyrics.trimmed().isEmpty()) {
      // 空正文不载入、不关窗、不改用户现有输入（审计 A C1）。
      const QString msg =
          dynTr(QStringLiteral("中央库这条记录歌词为空，未载入。"));
      setSync(uiTr(QStringLiteral("qt.centralSyncFailed")).arg(msg),
              "#c0392b");
      endOpFrame(token, OpOutcome::Fail, msg);
      return;
    }
    if (titleEdit_ && !e.title.isEmpty()) titleEdit_->setText(e.title);
    if (artistEdit_ && !e.artist.isEmpty()) artistEdit_->setText(e.artist);
    if (input_) input_->setPlainText(lyrics);
    // B路真机审计：中央库载入即分页，预览不残留上一首歌。
    if (!runPipeline()) { pages_.clear(); refreshPreview(); }
    endOpFrame(token, OpOutcome::Ok,
               uiTr(QStringLiteral("qt.centralResults")).arg(1));
    dialog->accept();
  };
  auto doUpload = [this, central, titleEdit, artistEdit, categoryEdit,
                   consent, setSync, failText, httpOk, currentLyrics,
                   doSearch, fetchLyrics, entries, settingsDir] {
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
    // 外层帧覆盖查重->取正文->上传全程：阶段进对话框状态行，取消
    // 在任一段生效且不再继续 POST（批3-A 口径）。
    const OpToken token =
        beginOpProgress(uiTr(QStringLiteral("qt.centralSearching")));
    auto endUpload = [this, token](OpOutcome outcome,
                                   const QString& msg) {
      endOpFrame(token, outcome, msg);
    };
    auto endUploadCancelled = [this, setSync, endUpload] {
      setSync(uiTr(QStringLiteral("qt.progressCancelled")), "#555555");
      endUpload(OpOutcome::Cancelled,
                uiTr(QStringLiteral("qt.progressCancelled")));
    };
    // 查重：搜索失败或同名条目正文取不到 -> 不上传，原因明示。
    setSync(dynTr(QStringLiteral("同步状态：上传前查重中…")), "#b7791f");
    if (!doSearch()) {
      if (token->isCancelled() || lastOpCancelled_) {
        endUploadCancelled();
        return;
      }
      setSync(dynTr(QStringLiteral(
                  "同步状态：查重失败，未上传。先确认网络/中央库可用再重试，避免重复提交。")),
              "#c0392b");
      endUpload(OpOutcome::Fail,
                dynTr(QStringLiteral("查重失败，未上传。")));
      return;
    }
    std::vector<mwdetail::CentralExisting> existing;
    int fetched = 0;
    for (const Entry& e : *entries) {
      if (mwdetail::normalizeCentralName(e.title) !=
          mwdetail::normalizeCentralName(title))
        continue;
      if (++fetched > 20) break;
      updateOpFrame(token, uiTr(QStringLiteral("qt.centralLoading")));
      setSync(uiTr(QStringLiteral("qt.centralLoading")), "#555555");
      mwdetail::CentralExisting ce;
      ce.title = e.title;
      ce.artist = e.artist;
      bool fetchCancelled = false;
      ce.fetchOk = fetchLyrics(e.id, ce.lyrics, &fetchCancelled);
      if (fetchCancelled || token->isCancelled()) {
        endUploadCancelled();
        return;
      }
      existing.push_back(ce);
    }
    if (token->isCancelled() || lastOpCancelled_) {
      endUploadCancelled();
      return;
    }
    const mwdetail::CentralDedup decision =
        mwdetail::centralDedupDecision(title, artist, lyrics, existing,
                                       true);
    if (decision == mwdetail::CentralDedup::CheckFailed) {
      setSync(dynTr(QStringLiteral(
                  "同步状态：查重失败（同名条目正文取不到），未上传。稍后重试，避免重复提交。")),
              "#c0392b");
      endUpload(OpOutcome::Fail,
                dynTr(QStringLiteral("查重失败，未上传。")));
      return;
    }
    if (decision == mwdetail::CentralDedup::AlreadySame) {
      mwdetail::centralMarkSynced(settingsDir, title, artist, lyrics);
      setSync(uiTr(QStringLiteral("qt.centralSyncOk")), "#1a7f37");
      showStatus(uiTr(QStringLiteral("qt.centralAlready")));
      endUpload(OpOutcome::Ok,
                uiTr(QStringLiteral("qt.centralAlready")));
      return;
    }
    const bool conflict =
        decision == mwdetail::CentralDedup::Conflict;
    if (conflict)
      setSync(uiTr(QStringLiteral("qt.centralSyncConflict")), "#b7791f");
    QJsonObject payload;
    payload.insert(QStringLiteral("title"), title);
    payload.insert(QStringLiteral("artist"), artist);
    payload.insert(QStringLiteral("lyrics"), lyrics);
    payload.insert(QStringLiteral("consent"), true);
    const QString cat = categoryEdit->text().trimmed();
    if (!cat.isEmpty()) {
      payload.insert(QStringLiteral("category"), cat);
      payload.insert(QStringLiteral("categories"),
                     QJsonArray{cat});
    }
    const QByteArray body =
        QJsonDocument(payload).toJson(QJsonDocument::Compact);
    if (body.size() > 65536) {
      setSync(uiTr(QStringLiteral("qt.centralTooLong")), "#c0392b");
      endUpload(OpOutcome::Fail,
                uiTr(QStringLiteral("qt.centralTooLong")));
      return;
    }
    if (token->isCancelled()) {
      endUploadCancelled();
      return;
    }
    setSync(uiTr(QStringLiteral("qt.centralSyncUploading")), "#1a7f37");
    updateOpFrame(token, uiTr(QStringLiteral("qt.centralUploading")));
    // 收到 HTTP 响应后不换线路重发，防重复提交；401/403 不回退。
    SyncHttpResult r =
        syncHttp(QStringLiteral("POST"), central + QStringLiteral("/submit"),
                 body);
    if (r.cancelled || token->isCancelled()) {
      // POST 可能已到达服务端：如实提示搜索核对，不假装未上传。
      const QString msg = dynTr(QStringLiteral(
          "上传已取消；请求可能已到达服务端，请搜索核对是否已入库。"));
      setSync(msg, "#555555");
      endUpload(OpOutcome::Cancelled, msg);
      return;
    }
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
      mwdetail::centralMarkSynced(settingsDir, title, artist, lyrics);
      setSync(uiTr(QStringLiteral("qt.centralSyncOk")), "#1a7f37");
      endUpload(OpOutcome::Ok,
                uiTr(QStringLiteral("qt.centralAlready")));
      return;
    }
    if (r.status == 413) {
      const QString msg = uiTr(QStringLiteral("qt.centralTooLong"));
      setSync(uiTr(QStringLiteral("qt.centralSyncFailed")).arg(msg),
              "#c0392b");
      endUpload(OpOutcome::Fail, msg);
      return;
    }
    if (!httpOk(r) ||
        (o.contains(QStringLiteral("ok")) &&
         !o.value(QStringLiteral("ok")).toBool())) {
      const QString msg = failText(r);
      setSync(uiTr(QStringLiteral("qt.centralSyncFailed")).arg(msg),
              "#c0392b");
      endUpload(OpOutcome::Fail, msg);
      logger_.log(lyriccore::LogLevel::Error, "central",
                  "submit failed status=" + std::to_string(r.status));
      return;
    }
    mwdetail::centralMarkSynced(settingsDir, title, artist, lyrics);
    if (conflict)
      setSync(dynTr(QStringLiteral(
                  "同步状态：冲突已新增一条（旧条目保留），现已同步。")),
              "#1a7f37");
    else
      setSync(uiTr(QStringLiteral("qt.centralSyncOk")), "#1a7f37");
    endUpload(OpOutcome::Ok,
              uiTr(QStringLiteral("qt.centralUploaded")));
    logger_.log(lyriccore::LogLevel::Info, "central", "submit ok");
  };

  auto* row = new QHBoxLayout();
  auto* searchBtn = new QPushButton(
      uiTr(QStringLiteral("qt.centralSearchBtn")), dialog);
  searchBtn->setObjectName(QStringLiteral("centralSearchBtn"));
  searchBtn->setEnabled(enabled);
  auto* loadBtn =
      new QPushButton(uiTr(QStringLiteral("qt.centralLoadBtn")), dialog);
  loadBtn->setObjectName(QStringLiteral("centralLoadBtn"));
  loadBtn->setEnabled(enabled);
  auto* uploadBtn =
      new QPushButton(uiTr(QStringLiteral("qt.centralUploadBtn")), dialog);
  uploadBtn->setObjectName(QStringLiteral("centralUploadBtn"));
  uploadBtn->setEnabled(enabled);
  auto* closeBtn =
      new QPushButton(uiTr(QStringLiteral("qt.closeBtn")), dialog);
  closeBtn->setObjectName(QStringLiteral("centralCloseBtn"));
  // 对话框内取消钮：模态下主窗状态栏取消钮不可达，取消必须在
  // 对话框内（批3-A 口径，objectName 同旧版 centralOpCancelBtn）。
  auto* opCancelBtn =
      new QPushButton(uiTr(QStringLiteral("button.cancel")), dialog);
  opCancelBtn->setObjectName(QStringLiteral("centralOpCancelBtn"));
  opCancelBtn->setVisible(false);
  connect(opCancelBtn, &QPushButton::clicked, this,
          [this] { requestOpCancel(); });
  // 操作期间禁用全部控件防重入（syncHttp 嵌套事件循环期间可连点/
  // 改输入串状态/关窗悬空），取消钮显形；busy 标志挡双击重入。
  auto centralBusy = std::make_shared<bool>(false);
  auto guarded = [centralBusy, searchBtn, loadBtn, uploadBtn, closeBtn,
                  opCancelBtn, titleEdit, artistEdit, categoryEdit,
                  consent, list, enabled](auto fn) {
    return [centralBusy, searchBtn, loadBtn, uploadBtn, closeBtn,
            opCancelBtn, titleEdit, artistEdit, categoryEdit, consent,
            list, enabled, fn] {
      if (*centralBusy) return;
      *centralBusy = true;
      searchBtn->setEnabled(false);
      loadBtn->setEnabled(false);
      uploadBtn->setEnabled(false);
      closeBtn->setEnabled(false);
      titleEdit->setEnabled(false);
      artistEdit->setEnabled(false);
      categoryEdit->setEnabled(false);
      consent->setEnabled(false);
      list->setEnabled(false);
      opCancelBtn->setVisible(true);
      fn();
      *centralBusy = false;
      searchBtn->setEnabled(enabled);
      loadBtn->setEnabled(enabled);
      uploadBtn->setEnabled(enabled);
      closeBtn->setEnabled(true);
      titleEdit->setEnabled(true);
      artistEdit->setEnabled(true);
      categoryEdit->setEnabled(true);
      consent->setEnabled(true);
      list->setEnabled(true);
      opCancelBtn->setVisible(false);
    };
  };
  connect(searchBtn, &QPushButton::clicked, this,
          guarded([doSearch] { doSearch(); }));
  connect(loadBtn, &QPushButton::clicked, this, guarded(loadSelected));
  connect(list, &QListWidget::itemDoubleClicked, this,
          [guarded, loadSelected](QListWidgetItem*) {
            guarded(loadSelected)();
          });
  connect(uploadBtn, &QPushButton::clicked, this, guarded(doUpload));
  connect(closeBtn, &QPushButton::clicked, dialog,
          [centralBusy, dialog] {
            if (!*centralBusy) dialog->accept();
          });
  row->addWidget(searchBtn);
  row->addWidget(loadBtn);
  row->addWidget(uploadBtn);
  row->addWidget(opCancelBtn);
  row->addStretch();
  row->addWidget(closeBtn);
  layout->addLayout(row);
  dialog->resize(520, 420);
  return dialog;
}
