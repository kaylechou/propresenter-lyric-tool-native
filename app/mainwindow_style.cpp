// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QListView>
#include <QPushButton>
#include <QVBoxLayout>
#include "lyriccore/protheme_export.hpp"
#include "lyriccore/theme.hpp"
#include <algorithm>

QWidget* MainWindow::buildStylePage(QWidget* stack) {
// 样式页：内置主题列表（数据来自 core theme）
auto* page = new QWidget(stack); auto* pl = new QVBoxLayout(page);
themeList_ = new QListWidget(page); themeList_->setObjectName("themeList");
themeList_->setFlow(QListView::LeftToRight);
themeList_->setWrapping(true);
themeList_->setResizeMode(QListView::Adjust);
themeList_->setGridSize(QSize(190, 40));
for (const auto& t : lyriccore::builtinThemes()) {
  auto* it = new QListWidgetItem(QString::fromUtf8(t.name), themeList_);
  it->setData(Qt::UserRole, QString::fromUtf8(t.id));
}
pl->addWidget(themeList_);
auto* decoCombo = new QComboBox(page); decoCombo->setObjectName("decorationCombo");
decoCombo->addItems({QStringLiteral("无装饰"), QStringLiteral("上下横线"),
  QStringLiteral("左侧竖线"), QStringLiteral("四角「」"), QStringLiteral("边框")});
decoCombo->setCurrentIndex(static_cast<int>(decoration_));
connect(decoCombo, &QComboBox::currentIndexChanged, this,
        [this](int i){ setDecorationKind(i); });
pl->addWidget(decoCombo);
auto* row = new QHBoxLayout();
auto* applyBtn = new QPushButton(QStringLiteral("应用所选主题"), page);
applyBtn->setObjectName("themeApply");
connect(applyBtn, &QPushButton::clicked, this, [this]{
  auto* it = themeList_->currentItem();
  if (it) setThemeId(it->data(Qt::UserRole).toString()); });
auto* expBtn = new QPushButton(QStringLiteral("导出 .proTheme（各页分别文件）"), page);
expBtn->setObjectName("exportProTheme");
connect(expBtn, &QPushButton::clicked, this, [this]{
  const QString dir = QFileDialog::getExistingDirectory(this, uiTr(QStringLiteral("qt.chooseExportDir")));
  if (!dir.isEmpty()) exportProThemeTo(dir); });
row->addWidget(applyBtn); row->addWidget(expBtn); pl->addLayout(row);
// 样式模板保存复用
templateList_ = new QListWidget(page); templateList_->setObjectName("templateList");
pl->addWidget(templateList_);
auto* tplName = new QLineEdit(page); tplName->setObjectName("templateNameEdit");
tplName->setPlaceholderText(QStringLiteral("模板名"));
pl->addWidget(tplName);
auto* tplRow = new QHBoxLayout();
auto mkTpl = [&](const char* n, const QString& label, auto fn) {
  auto* b = new QPushButton(label, page); b->setObjectName(n);
  connect(b, &QPushButton::clicked, this, fn); tplRow->addWidget(b); };
mkTpl("saveTemplate", QStringLiteral("保存为模板"),
      [this, tplName]{ saveStyleTemplate(tplName->text()); });
mkTpl("applyTemplate", QStringLiteral("应用模板"), [this]{
  if (auto* it = templateList_->currentItem())
    applyStyleTemplateByName(it->text()); });
mkTpl("deleteTemplate", QStringLiteral("删除模板"), [this]{
  if (auto* it = templateList_->currentItem())
    deleteStyleTemplate(it->text()); });
pl->addLayout(tplRow);
return page;
}

// 样式/翻译/装饰接线
int MainWindow::themeCount() const { return themeList_ ? themeList_->count() : 0; }
void MainWindow::setThemeId(const QString& id) {
  themeId_ = id;
  fontPageTouched_ = false;  // 新选主题：主题样式为准，之后字体页改动再优先
  if (auto* t = resolveTheme(id))
    fontFamily_ = QString::fromUtf8(t->fontFamily);
  refreshPreview();
  scheduleAutoSave();
  showStatusKey(QStringLiteral("qt.appliedTheme"), {id});
}
void MainWindow::setDecorationKind(int kind) {
  decoration_ = static_cast<lyriccore::DecorationKind>(qBound(0, kind, 4));
  refreshPreview();
  scheduleAutoSave();
}
bool MainWindow::exportProThemeTo(const QString& dirPath) {
  // 各页分别文件（不要 zip 打包多页）：每页一个 .proTheme，生效层示例
  // 文本取该页首行，字体/字号取当前设置。
  auto* t = resolveTheme(themeId_);
  if (!t) { setErrorKey(QStringLiteral("qt.selectTheme")); return false; }
  if (pages_.empty()) { setErrorKey(QStringLiteral("qt.noPages")); return false; }
  QDir dir(dirPath);
  if (!dir.exists()) { setErrorKey(QStringLiteral("qt.targetDirMissing")); return false; }
  for (size_t i = 0; i < pages_.size(); ++i) {
    lyriccore::ProThemeEffectiveStyle eff;
    eff.text = pages_[i].lines.empty() ? song_.title : pages_[i].lines[0];
    eff.fontFamily = fontFamily_.toUtf8().toStdString();
    eff.size = lyriccore::zhSizeAtCanvas(zhBaseSize_, canvas_.height);
    eff.nameSuffix = " p" + std::to_string(i + 1) +
        (pages_[i].isTitlePage ? " 歌名页" : " " + pages_[i].sectionName);
    auto bytes = lyriccore::exportProTheme(*t, canvas_.width,
                                           canvas_.height, eff);
    const QString name = QStringLiteral("%1-p%2.proTheme")
        .arg(QString::fromUtf8(t->name)).arg((int)i + 1);
    QFile f(dir.filePath(name));
    if (!f.open(QIODevice::WriteOnly) ||
        f.write(reinterpret_cast<const char*>(bytes.data()),
                (qint64)bytes.size()) != (qint64)bytes.size()) {
      setErrorKey(QStringLiteral("qt.cannotWriteName"), {name}); return false;
    }
  }
  recordRecentFile(dirPath);
  showStatusKey(QStringLiteral("qt.proThemeExported"),
                {QString::number((int)pages_.size())});
  return true;
}

bool MainWindow::saveStyleTemplate(const QString& name) {
  const QString n = name.trimmed();
  if (n.isEmpty()) { setErrorKey(QStringLiteral("qt.templateNameEmpty")); return false; }
  lyriccore::SectionStyleTemplate tpl;
  tpl.id = "tpl-" + std::to_string(templates_.size() + 1);
  tpl.name = n.toUtf8().toStdString();
  tpl.font = fontFamily_.toUtf8().toStdString();
  tpl.size = zhBaseSize_;
  tpl.color = textColorHex_.toUtf8().toStdString();
  tpl.bold = bold_; tpl.italic = italic_;
  tpl.align = align_ == 0 ? "left" : align_ == 1 ? "right" : "center";
  tpl.lh = lineHeight_;
  if (adv_.strokeOn) {
    tpl.strokeW = adv_.strokeWidth;
    tpl.strokeColor = adv_.strokeColor;
  }
  if (adv_.shadowOn) {
    lyriccore::JsonValue sh = lyriccore::JsonValue::makeObject();
    sh.set("angle", lyriccore::JsonValue(adv_.shadowAngle));
    sh.set("offset", lyriccore::JsonValue(adv_.shadowOffset));
    sh.set("radius", lyriccore::JsonValue(adv_.shadowRadius));
    sh.set("opacity", lyriccore::JsonValue(adv_.shadowOpacity));
    sh.set("color", lyriccore::JsonValue(adv_.shadowColor));
    tpl.shadowJson = lyriccore::stringifyJson(sh, -1);
  }
  templates_.erase(std::remove_if(templates_.begin(), templates_.end(),
      [&](const lyriccore::SectionStyleTemplate& t){ return t.name == tpl.name; }),
      templates_.end());
  templates_.push_back(tpl);
  if (templateList_) {
    templateList_->clear();
    for (auto& t : templates_)
      templateList_->addItem(QString::fromUtf8(t.name));
  }
  scheduleAutoSave();
  showStatusKey(QStringLiteral("qt.templateSaved"), {n});
  return true;
}
bool MainWindow::applyStyleTemplateByName(const QString& name) {
  for (const auto& t : templates_) {
    if (t.name != name.toUtf8().toStdString()) continue;
    if (t.font) setFontFamily(QString::fromUtf8(*t.font));
    if (t.size) setZhBaseSize(*t.size);
    if (t.color) textColorHex_ = QString::fromUtf8(*t.color);
    if (t.bold) bold_ = *t.bold;
    if (t.italic) italic_ = *t.italic;
    if (t.lh) lineHeight_ = *t.lh;
    if (t.strokeW || t.strokeColor) {
      adv_.strokeOn = true;
      if (t.strokeW) adv_.strokeWidth = *t.strokeW;
      if (t.strokeColor) adv_.strokeColor = *t.strokeColor;
    }
    if (t.shadowJson) {
      if (auto v = lyriccore::parseJson(*t.shadowJson); v && v->isObject()) {
        adv_.shadowOn = true;
        auto num = [&](const char* k, double& dst) {
          if (auto* x = v->find(k); x && x->isNumber()) dst = x->numberValue;
        };
        num("angle", adv_.shadowAngle); num("offset", adv_.shadowOffset);
        num("radius", adv_.shadowRadius); num("opacity", adv_.shadowOpacity);
        if (auto* x = v->find("color"); x && x->isString())
          adv_.shadowColor = x->stringValue;
      }
    }
    if (t.align) align_ = *t.align == "left" ? 0 : *t.align == "right" ? 1 : 2;
    for (int i = 0; i < sectionCount(); ++i)
      lyriccore::applySectionStyleTemplate(song_, i, t);
    repaginate();
    showStatusKey(QStringLiteral("qt.templateApplied"), {name});
    return true;
  }
  setErrorKey(QStringLiteral("qt.templateNotFound")); return false;
}
bool MainWindow::deleteStyleTemplate(const QString& name) {
  auto before = templates_.size();
  templates_.erase(std::remove_if(templates_.begin(), templates_.end(),
      [&](const lyriccore::SectionStyleTemplate& t){
        return t.name == name.toUtf8().toStdString(); }), templates_.end());
  if (templateList_) {
    templateList_->clear();
    for (auto& t : templates_)
      templateList_->addItem(QString::fromUtf8(t.name));
  }
  if (templates_.size() != before) scheduleAutoSave();
  return templates_.size() != before;
}
QStringList MainWindow::styleTemplateNames() const {
  QStringList out;
  for (auto& t : templates_) out << QString::fromUtf8(t.name);
  return out;
}

