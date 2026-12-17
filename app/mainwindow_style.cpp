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
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QIcon>
#include <QLinearGradient>
#include "lyriccore/protheme_export.hpp"
#include "lyriccore/theme.hpp"
#include <algorithm>

namespace {
// 主题缩略/预览渲染（1.1.1）：按主题字体/颜色/粗斜/对齐/描边色 +
// 当前装饰叠加，画小样图；深色底模拟敬拜输出画面。
QPixmap renderThemeSample(const lyriccore::ThemeStyle& t, int decoration,
                          int w, int h, const QStringList& lines) {
  QPixmap pm(w, h);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  QLinearGradient bg(0, 0, w, h);
  QColor accent(QString::fromUtf8(t.strokeColorHex));
  if (!accent.isValid()) accent = QColor(QStringLiteral("#3a4a6b"));
  QColor dark = accent.darker(320);
  if (dark.lightness() > 70) dark = QColor(24, 28, 38);
  bg.setColorAt(0, dark);
  bg.setColorAt(1, QColor(12, 14, 20));
  p.fillRect(pm.rect(), bg);
  const QRectF box(w * 0.12, h * 0.22, w * 0.76, h * 0.56);
  QColor decoColor(QString::fromUtf8(t.colorHex));
  if (!decoColor.isValid()) decoColor = Qt::white;
  QPen decoPen(decoColor, qMax(1.5, h * 0.018));
  p.setPen(decoPen);
  const double m = h * 0.07;
  if (decoration == 1) {  // 上下横线
    p.drawLine(QPointF(box.left(), box.top() - m),
               QPointF(box.right(), box.top() - m));
    p.drawLine(QPointF(box.left(), box.bottom() + m),
               QPointF(box.right(), box.bottom() + m));
  } else if (decoration == 2) {  // 左侧竖线
    p.drawLine(QPointF(box.left() - m, box.top()),
               QPointF(box.left() - m, box.bottom()));
  } else if (decoration == 3) {  // 四角「」
    const double a = h * 0.16;
    const QRectF r = box.adjusted(-m, -m, m, m);
    p.drawLine(r.topLeft(), r.topLeft() + QPointF(a, 0));
    p.drawLine(r.topLeft(), r.topLeft() + QPointF(0, a));
    p.drawLine(r.topRight(), r.topRight() - QPointF(a, 0));
    p.drawLine(r.topRight(), r.topRight() + QPointF(0, a));
    p.drawLine(r.bottomLeft(), r.bottomLeft() + QPointF(a, 0));
    p.drawLine(r.bottomLeft(), r.bottomLeft() - QPointF(0, a));
    p.drawLine(r.bottomRight(), r.bottomRight() - QPointF(a, 0));
    p.drawLine(r.bottomRight(), r.bottomRight() - QPointF(0, a));
  } else if (decoration == 4) {  // 边框
    p.setBrush(Qt::NoBrush);
    p.drawRect(box.adjusted(-m, -m, m, m));
  }
  QFont f(QString::fromUtf8(t.fontFamily));
  f.setPixelSize(qMax(11, (int)(h * (lines.size() > 1 ? 0.17 : 0.22))));
  f.setBold(t.bold);
  f.setItalic(t.italic);
  p.setFont(f);
  const Qt::Alignment align = t.align == lyriccore::TextAlign::Left
                                  ? Qt::AlignLeft
                              : t.align == lyriccore::TextAlign::Right
                                  ? Qt::AlignRight
                                  : Qt::AlignCenter;
  if (t.hasShadow) {
    p.setPen(QColor(0, 0, 0, 170));
    p.drawText(box.translated(2, 2), align | Qt::AlignVCenter,
               lines.join(QLatin1Char('\n')));
  }
  p.setPen(decoColor);
  p.drawText(box, align | Qt::AlignVCenter, lines.join(QLatin1Char('\n')));
  return pm;
}
}  // namespace

QWidget* MainWindow::buildStylePage(QWidget* stack) {
// 样式页（1.1.1 重排）：左主题卡片网格（缩略小样），右选中实时预览 +
// 装饰说明与选择 + 模板；布局填满，不留大片空白。
auto* page = new QWidget(stack);
auto* root = new QHBoxLayout(page);
auto* left = new QVBoxLayout();
auto* themeLabel = new QLabel(QStringLiteral("主题（34 个，点选看预览）"), page);
themeLabel->setObjectName("themeListLabel");
left->addWidget(themeLabel);
themeList_ = new QListWidget(page); themeList_->setObjectName("themeList");
themeList_->setFlow(QListView::LeftToRight);
themeList_->setWrapping(true);
themeList_->setResizeMode(QListView::Adjust);
themeList_->setViewMode(QListView::IconMode);
themeList_->setIconSize(QSize(168, 84));
themeList_->setGridSize(QSize(188, 128));
themeList_->setMovement(QListView::Static);
themeList_->setSelectionMode(QAbstractItemView::SingleSelection);
for (const auto& t : lyriccore::builtinThemes()) {
  auto* it = new QListWidgetItem(QString::fromUtf8(t.name), themeList_);
  it->setData(Qt::UserRole, QString::fromUtf8(t.id));
  it->setTextAlignment(Qt::AlignCenter);
}
left->addWidget(themeList_, 1);
root->addLayout(left, 3);

auto* right = new QVBoxLayout();
auto* previewLabel = new QLabel(QStringLiteral("选中主题预览"), page);
previewLabel->setObjectName("themePreviewLabel");
right->addWidget(previewLabel);
themePreview_ = new QLabel(page);
themePreview_->setObjectName("themePreview");
themePreview_->setMinimumSize(420, 236);
themePreview_->setAlignment(Qt::AlignCenter);
themePreview_->setStyleSheet(QStringLiteral(
    "background:#14181f;border-radius:12px"));
right->addWidget(themePreview_);
auto* decoNote = new QLabel(QStringLiteral(
    "主题决定字体、颜色、描边与阴影；装饰是叠加在主题之上的线条/边框，"
    "可与任意主题组合，尺寸随整首最长行缩放。"), page);
decoNote->setObjectName("decorationNote");
decoNote->setWordWrap(true);
right->addWidget(decoNote);
auto* decoRow = new QHBoxLayout();
auto* decoLabel = new QLabel(QStringLiteral("装饰"), page);
decoLabel->setObjectName("decorationLabel");
decoRow->addWidget(decoLabel);
auto* decoCombo = new QComboBox(page); decoCombo->setObjectName("decorationCombo");
decoCombo->addItems({QStringLiteral("无装饰"), QStringLiteral("上下横线"),
  QStringLiteral("左侧竖线"), QStringLiteral("四角「」"), QStringLiteral("边框")});
decoCombo->setCurrentIndex(static_cast<int>(decoration_));
decoCombo->setMaximumWidth(220);
connect(decoCombo, &QComboBox::currentIndexChanged, this,
        [this](int i){
          setDecorationKind(i);
          refreshThemeCards();
          refreshThemePreview();
        });
decoRow->addWidget(decoCombo);
decoRow->addStretch();
right->addLayout(decoRow);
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
row->addWidget(applyBtn); row->addWidget(expBtn); right->addLayout(row);
// 样式模板保存复用
auto* tplLabel = new QLabel(QStringLiteral("样式模板"), page);
tplLabel->setObjectName("templateListLabel");
right->addWidget(tplLabel);
templateList_ = new QListWidget(page); templateList_->setObjectName("templateList");
templateList_->setMaximumHeight(140);
right->addWidget(templateList_);
auto* tplName = new QLineEdit(page); tplName->setObjectName("templateNameEdit");
tplName->setPlaceholderText(QStringLiteral("模板名"));
right->addWidget(tplName);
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
right->addLayout(tplRow);
right->addStretch();
root->addLayout(right, 2);
connect(themeList_, &QListWidget::currentItemChanged, this,
        [this](QListWidgetItem*, QListWidgetItem*) {
          refreshThemePreview();
        });
connect(themeList_, &QListWidget::itemDoubleClicked, this,
        [this](QListWidgetItem* it) {
          if (it) setThemeId(it->data(Qt::UserRole).toString());
        });
refreshThemeCards();
refreshThemePreview();
return page;
}

void MainWindow::refreshThemeCards() {
  if (!themeList_) return;
  const QStringList sample = {
      uiTr(QStringLiteral("qt.fontPreviewSample"))};
  for (int i = 0; i < themeList_->count(); ++i) {
    auto* it = themeList_->item(i);
    const auto* t = lyriccore::themeById(
        it->data(Qt::UserRole).toString().toUtf8().toStdString());
    if (!t) continue;
    it->setIcon(QIcon(renderThemeSample(
        *t, static_cast<int>(decoration_), 168, 84, sample)));
  }
}

void MainWindow::refreshThemePreview() {
  if (!themePreview_) return;
  QString id = themeId_;
  if (themeList_ && themeList_->currentItem())
    id = themeList_->currentItem()->data(Qt::UserRole).toString();
  const auto* t = lyriccore::themeById(id.toUtf8().toStdString());
  if (!t && !lyriccore::builtinThemes().empty())
    t = &lyriccore::builtinThemes().front();
  if (!t) return;
  QStringList lines;
  if (!pages_.empty() && !pages_.front().lines.empty()) {
    for (const auto& l : pages_.front().lines)
      if (lines.size() < 2) lines << QString::fromUtf8(l);
  }
  if (lines.isEmpty())
    lines = {uiTr(QStringLiteral("qt.fontPreviewSample")),
             QStringLiteral("一切都更新")};
  themePreview_->setPixmap(renderThemeSample(
      *t, static_cast<int>(decoration_), 460, 258, lines));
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
  beginOpProgress(uiTr(QStringLiteral("qt.progressExporting"))
                      .arg(QStringLiteral(".proTheme")),
                  0, (int)pages_.size());
  for (size_t i = 0; i < pages_.size(); ++i) {
    updateOpProgress(uiTr(QStringLiteral("qt.progressExporting"))
                         .arg(QStringLiteral(".proTheme")),
                     (int)i + 1, (int)pages_.size());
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
      setErrorKey(QStringLiteral("qt.cannotWriteName"), {name}); endOpProgress(false, statusText()); return false;
    }
  }
  recordRecentFile(dirPath);
  showStatusKey(QStringLiteral("qt.proThemeExported"),
                {QString::number((int)pages_.size())});
  endOpProgress(true, statusText());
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

