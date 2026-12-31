// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
// 批2-C（2026-12-21）：34 主题缩略图/预览按主题描边·渐变·形状小样
// （审计 B10/B11/G32）、装饰框按示例行实际宽高（B12）、初始选中与
// 「已应用/预览中」两态、主题/模板应用后字体页回同步（B09）、
// 模板 id 防撞（G7）。原地精修，objectName 不变。
#include "mainwindow_internal.hpp"
#include <QSet>
#include <QComboBox>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QListView>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QTimer>
#include <QVBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QIcon>
#include <QLinearGradient>
#include <QSignalBlocker>
#include "lyriccore/protheme_export.hpp"
#include "lyriccore/theme.hpp"
#include "color_palette.hpp"
#include <algorithm>
#include <functional>

namespace {
// 主题缩略/预览渲染：按主题字体/颜色/粗斜/对齐/描边/阴影/渐变 +
// gen-* 与命名主题的形状小样 + 当前装饰叠加；深色底模拟敬拜输出。
// 装饰框按示例行实际宽高算（B12），不再是固定比例盒。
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

  QFont f(QString::fromUtf8(t.fontFamily));
  int px = qMax(11, (int)(h * (lines.size() > 1 ? 0.17 : 0.22)));
  f.setPixelSize(px);
  f.setBold(t.bold);
  f.setItalic(t.italic);
  double textW = 0;
  {
    const QFontMetrics fm0(f);
    for (const QString& l : lines)
      textW = qMax(textW, (double)fm0.horizontalAdvance(l));
  }
  if (textW > w * 0.84) {  // 长行缩字号入卡，不溢出缩略图边缘
    px = qMax(9, (int)(px * w * 0.84 / textW));
    f.setPixelSize(px);
    textW = 0;
    const QFontMetrics fm0(f);
    for (const QString& l : lines)
      textW = qMax(textW, (double)fm0.horizontalAdvance(l));
  }
  p.setFont(f);
  const QFontMetrics fm(f);
  textW = qMin(textW, w * 0.84);
  const double lineH = fm.height() * qMax(0.8, t.lineHeight);
  const double textH = lineH * lines.size();
  const Qt::Alignment align = t.align == lyriccore::TextAlign::Left
                                  ? Qt::AlignLeft
                              : t.align == lyriccore::TextAlign::Right
                                  ? Qt::AlignRight
                                  : Qt::AlignCenter;
  const double boxX = align == Qt::AlignLeft    ? w * 0.08
                      : align == Qt::AlignRight ? w * 0.92 - textW
                                                : (w - textW) / 2.0;
  const QRectF box(boxX, (h - textH) / 2.0, textW, textH);
  QColor textColor(QString::fromUtf8(t.colorHex));
  if (!textColor.isValid()) textColor = Qt::white;
  QColor strokeColor = accent;

  // 形状小样（G32）：gen-* 十个 + cmgw2 bar/frame 按 id 画对应几何，
  // 让 34 张卡片靠形状也能区分；其余命名主题无形状，只靠字体/颜色。
  const QString id = QString::fromUtf8(t.id);
  QColor shapeColor = textColor;
  shapeColor.setAlpha(90);
  p.setPen(Qt::NoPen);
  p.setBrush(shapeColor);
  const double barH = qMax(3.0, h * 0.07);
  if (id == QStringLiteral("gen-bottom-bar") ||
      id == QStringLiteral("cmgw2bar")) {
    p.drawRect(QRectF(0, h - barH * 1.6, w, barH * 1.6));
  } else if (id == QStringLiteral("gen-top-bar")) {
    p.drawRect(QRectF(0, 0, w, barH * 1.6));
  } else if (id == QStringLiteral("gen-double-bars")) {
    p.drawRect(QRectF(0, h * 0.10, w, barH));
    p.drawRect(QRectF(0, h * 0.90 - barH, w, barH));
  } else if (id == QStringLiteral("gen-side-bars")) {
    p.drawRect(QRectF(0, 0, barH * 1.4, h));
    p.drawRect(QRectF(w - barH * 1.4, 0, barH * 1.4, h));
  } else if (id == QStringLiteral("gen-circle-center")) {
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(shapeColor, qMax(2.0, h * 0.02)));
    const double d = h * 0.86;
    p.drawEllipse(QRectF((w - d) / 2.0, (h - d) / 2.0, d, d));
  } else if (id == QStringLiteral("gen-diamond-center")) {
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(shapeColor, qMax(2.0, h * 0.02)));
    QPolygonF diamond;
    diamond << QPointF(w / 2.0, h * 0.06) << QPointF(w * 0.94, h / 2.0)
            << QPointF(w / 2.0, h * 0.94) << QPointF(w * 0.06, h / 2.0);
    p.drawPolygon(diamond);
  } else if (id == QStringLiteral("gen-translucent-box")) {
    QColor fill = textColor;
    fill.setAlpha(46);
    p.setBrush(fill);
    p.drawRoundedRect(box.adjusted(-w * 0.05, -h * 0.10, w * 0.05, h * 0.10),
                      8, 8);
  } else if (id == QStringLiteral("gen-frame-line") ||
             id == QStringLiteral("cmgw2frame") ||
             id == QStringLiteral("gen-title-frame")) {
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(shapeColor, qMax(2.0, h * 0.018)));
    p.drawRect(QRectF(w * 0.045, h * 0.07, w * 0.91, h * 0.86));
  } else if (id == QStringLiteral("gen-title-lines")) {
    p.drawRect(QRectF(w * 0.30, h * 0.13, w * 0.40, barH * 0.7));
    p.drawRect(QRectF(w * 0.30, h * 0.87 - barH * 0.7, w * 0.40, barH * 0.7));
  }

  // 装饰叠加：框随示例行实际宽高（与导出「随整首最长行」同口径的
  // 小样版），线长 = 文本宽 + 两侧留白，不再固定比例。
  const double m = qMax(4.0, h * 0.07);
  const double padX = w * 0.035;
  QPen decoPen(textColor, qMax(1.5, h * 0.018));
  p.setPen(decoPen);
  p.setBrush(Qt::NoBrush);
  if (decoration == 1) {  // 上下横线
    p.drawLine(QPointF(box.left() - padX, box.top() - m),
               QPointF(box.right() + padX, box.top() - m));
    p.drawLine(QPointF(box.left() - padX, box.bottom() + m),
               QPointF(box.right() + padX, box.bottom() + m));
  } else if (decoration == 2) {  // 左侧竖线
    p.drawLine(QPointF(box.left() - padX - m * 0.6, box.top()),
               QPointF(box.left() - padX - m * 0.6, box.bottom()));
  } else if (decoration == 3) {  // 四角「」
    const double a = qMax(8.0, h * 0.11);
    const QRectF r = box.adjusted(-padX - m * 0.6, -m, padX + m * 0.6, m);
    p.drawLine(r.topLeft(), r.topLeft() + QPointF(a, 0));
    p.drawLine(r.topLeft(), r.topLeft() + QPointF(0, a));
    p.drawLine(r.topRight(), r.topRight() - QPointF(a, 0));
    p.drawLine(r.topRight(), r.topRight() + QPointF(0, a));
    p.drawLine(r.bottomLeft(), r.bottomLeft() + QPointF(a, 0));
    p.drawLine(r.bottomLeft(), r.bottomLeft() - QPointF(0, a));
    p.drawLine(r.bottomRight(), r.bottomRight() - QPointF(a, 0));
    p.drawLine(r.bottomRight(), r.bottomRight() - QPointF(0, a));
  } else if (decoration == 4) {  // 边框
    p.drawRect(box.adjusted(-padX - m * 0.6, -m, padX + m * 0.6, m));
  }

  // 文字：阴影 → 描边（路径描边，宽按主题字号口径缩放）→ 填充
  // （有渐变数据时渐变填充，否则纯色）。逐行按对齐定位。
  // 小样描边封顶随图高：白字白描边主题按原宽画会糊成一团（G32），
  // 缩略图只示意描边存在，真实宽窄以分页预览/导出为准。
  const double strokePx =
      t.size > 0
          ? qBound(0.0, t.strokeWidth * px / t.size, qMax(1.0, h * 0.014))
          : 0.0;
  for (int i = 0; i < lines.size(); ++i) {
    const double lw = fm.horizontalAdvance(lines[i]);
    const double x = align == Qt::AlignLeft    ? box.left()
                     : align == Qt::AlignRight ? box.right() - lw
                                               : box.left() + (textW - lw) / 2.0;
    const double baseline = box.top() + fm.ascent() + i * lineH;
    QPainterPath path;
    path.addText(QPointF(x, baseline), f, lines[i]);
    if (t.hasShadow) {
      p.save();
      p.translate(qMax(1.0, h * 0.008), qMax(1.0, h * 0.008));
      p.fillPath(path, QColor(0, 0, 0, 170));
      p.restore();
    }
    // 描边与文字同色（如白字白描边）时小样不画描边：画了只会糊字，
    // 真实效果是字形加粗，分页预览/导出仍按主题原值。
    if (strokePx > 0.3 && strokeColor != textColor) {
      QPen sp(strokeColor, strokePx);
      sp.setJoinStyle(Qt::RoundJoin);
      p.strokePath(path, sp);
    }
    if (t.gradient) {
      QLinearGradient grad(box.topLeft(), box.bottomRight());
      const auto& g = *t.gradient;
      grad.setColorAt(0, QColor::fromRgbF(g.start.r, g.start.g, g.start.b));
      grad.setColorAt(1, QColor::fromRgbF(g.end.r, g.end.g, g.end.b));
      p.fillPath(path, QBrush(grad));
    } else {
      p.fillPath(path, textColor);
    }
  }
  return pm;
}

// 预览标签尺寸变化时防抖重渲染（B11：固定像素图小窗口裁切/大窗口
// 留白）。无 Q_OBJECT 的 QObject 子类只重写 eventFilter 即可。
class PreviewResizer : public QObject {
 public:
  explicit PreviewResizer(std::function<void()> fn, QObject* parent)
      : QObject(parent), fn_(std::move(fn)) {
    timer_ = new QTimer(this);
    timer_->setSingleShot(true);
    timer_->setInterval(120);
    connect(timer_, &QTimer::timeout, this, [this] { fn_(); });
  }
 protected:
  bool eventFilter(QObject*, QEvent* e) override {
    if (e->type() == QEvent::Resize) timer_->start();
    return false;
  }
 private:
  std::function<void()> fn_;
  QTimer* timer_ = nullptr;
};
}  // namespace

QWidget* MainWindow::buildStylePage(QWidget* stack) {
// 样式页：左主题卡片网格（缩略小样），右选中实时预览 +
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
themeList_->setToolTip(QStringLiteral(
    "单击看预览；双击或点「应用所选主题」才生效。加粗卡片为当前已应用主题。"));
for (const auto& t : lyriccore::builtinThemes()) {
  auto* it = new QListWidgetItem(QString::fromUtf8(t.name), themeList_);
  it->setData(Qt::UserRole, QString::fromUtf8(t.id));
  it->setTextAlignment(Qt::AlignCenter);
  it->setToolTip(uiTr(QStringLiteral("qt.themeCardFontTip"))
                     .arg(QString::fromUtf8(t.name),
                          QString::fromUtf8(t.fontFamily)));
}
left->addWidget(themeList_, 1);
root->addLayout(left, 3);

auto* right = new QVBoxLayout();
auto* previewLabel = new QLabel(QStringLiteral("选中主题预览"), page);
previewLabel->setObjectName("themePreviewLabel");
right->addWidget(previewLabel);
themePreview_ = new QLabel(page);
themePreview_->setObjectName("themePreview");
themePreview_->setMinimumSize(360, 202);
themePreview_->setSizePolicy(QSizePolicy::Expanding,
                             QSizePolicy::Preferred);
themePreview_->setAlignment(Qt::AlignCenter);
themePreview_->setStyleSheet(QStringLiteral(
    "background:#14181f;border-radius:12px"));
right->addWidget(themePreview_);
auto* themeState = new QLabel(page);
themeState->setObjectName("themeStateLabel");
themeState->setWordWrap(true);
right->addWidget(themeState);
themePreview_->installEventFilter(
    new PreviewResizer([this] { refreshThemePreview(); }, themePreview_));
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
applyBtn->setProperty("class", "primary");  // 批4-A/B28 主操作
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
  if (auto* it = templateList_->currentItem()) {
    if (!confirmDestructive(
            uiTr(QStringLiteral("qt.confirmDeleteTemplate")).arg(it->text())))
      return;
    deleteStyleTemplate(it->text());
  } });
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
// B10：初始选中当前已应用主题卡（无则首卡），不再无高亮。
{
  int rowIdx = 0;
  for (int i = 0; i < themeList_->count(); ++i)
    if (themeList_->item(i)->data(Qt::UserRole).toString() == themeId_)
      rowIdx = i;
  QSignalBlocker block(themeList_);
  themeList_->setCurrentRow(rowIdx);
}
if (startupDeferHeavyWork()) {
  // beta.6：34 张缩略图+大预览渲染延到主窗口显示后空闲（构造期
  // retranslate 的 refresh 调用由 themeCardsDeferred_ 挡住不偷跑）。
  themeCardsDeferred_ = true;
  QTimer::singleShot(0, page, [this] {
    themeCardsDeferred_ = false;
    refreshThemeCards();
    refreshThemePreview();
  });
} else {
  refreshThemeCards();
  refreshThemePreview();
}
return page;
}

void MainWindow::refreshThemeCards() {
  if (!themeList_ || themeCardsDeferred_) return;
  const QStringList sample = {
      uiTr(QStringLiteral("qt.fontPreviewSample"))};
  for (int i = 0; i < themeList_->count(); ++i) {
    auto* it = themeList_->item(i);
    const auto* t = lyriccore::themeById(
        it->data(Qt::UserRole).toString().toUtf8().toStdString());
    if (!t) continue;
    it->setIcon(QIcon(renderThemeSample(
        *t, static_cast<int>(decoration_), 168, 84, sample)));
    // 已应用主题卡加粗（文本不加前缀，五语重译会覆盖文本但不动字体）。
    QFont cardFont = it->font();
    cardFont.setBold(it->data(Qt::UserRole).toString() == themeId_);
    it->setFont(cardFont);
    it->setToolTip(uiTr(QStringLiteral("qt.themeCardFontTip"))
                       .arg(QString::fromUtf8(t->name),
                            QString::fromUtf8(t->fontFamily)));
  }
}

void MainWindow::refreshThemePreview() {
  if (!themePreview_ || themeCardsDeferred_) return;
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
  // B11：按标签当前尺寸重渲染（16:9），小窗口不裁、大窗口不留白。
  int w = themePreview_->width();
  if (w < 360) w = 460;
  w = qMin(w, 720);
  themePreview_->setPixmap(renderThemeSample(
      *t, static_cast<int>(decoration_), w, w * 9 / 16, lines));
  // 两态明示（B10）+ 主题字体可用性（G32：商业字体教会电脑多半没有，
  // 导出后 ProPresenter 会静默替换，先在界面说清）。
  if (auto* state = findChild<QLabel*>(QStringLiteral("themeStateLabel"))) {
    const bool applied = id == themeId_;
    const QString fam = QString::fromUtf8(t->fontFamily);
    // 审计15：已安装判定按当前枚举（缓存60秒失效/打开主题页强制
    // 重枚举），不再 static 永不更新——新装字体不重启可认。
    QSet<QString> installedSet;
    for (const QString& f : systemFontFamilies())
      installedSet.insert(f.toLower());
    const bool installed = installedSet.contains(fam.toLower());
    state->setText(
        uiTr(QStringLiteral("qt.themeStateFmt"))
            .arg(applied ? uiTr(QStringLiteral("qt.themeStateApplied"))
                         : uiTr(QStringLiteral("qt.themeStatePreviewing")),
                 QString::fromUtf8(t->name), fam,
                 installed
                     ? QString()
                     : uiTr(QStringLiteral("qt.themeFontNotInstalled"))));
  }
}

// 样式/翻译/装饰接线
int MainWindow::themeCount() const { return themeList_ ? themeList_->count() : 0; }
void MainWindow::setThemeId(const QString& id) {
  themeId_ = id;
  // beta.2：逐字段优先级。已手选字段保留并覆盖主题；未手选字段
  // 同步为主题实际值，字体页控件与预览/导出一致，不再白/粉双轨。
  if (auto* t = resolveTheme(id)) {
    if (!manual_.font) fontFamily_ = QString::fromUtf8(t->fontFamily);
    if (!manual_.color) textColorHex_ = QString::fromUtf8(t->colorHex);
    if (!manual_.bold) bold_ = t->bold;
    if (!manual_.italic) italic_ = t->italic;
    if (!manual_.align)
      align_ = t->align == lyriccore::TextAlign::Left ? 0
               : t->align == lyriccore::TextAlign::Right ? 1 : 2;
    if (!manual_.lineHeight) lineHeight_ = t->lineHeight;
  }
  // 同步选中卡 + 已应用加粗 + 两态文案 + 字体页回同步（B09/B10）。
  // 阻断信号防 currentItemChanged 反复刷预览；手动刷一次即可。
  if (themeList_) {
    for (int i = 0; i < themeList_->count(); ++i) {
      if (themeList_->item(i)->data(Qt::UserRole).toString() == id) {
        QSignalBlocker block(themeList_);
        themeList_->setCurrentRow(i);
        break;
      }
    }
  }
  refreshThemeCards();
  refreshThemePreview();
  refreshFontPreview();
  // 审计2：套主题后所有色板/色值框/常用色下拉同步刷新——逐个
  // *Palette 下拉按其对应 hex 框当前值同步（信号阻断回填不触发
  // textChanged 的入口在此兜底），不再显示旧色。
  for (auto* pal : findChildren<QComboBox*>()) {
    const QString name = pal->objectName();
    if (!name.endsWith(QStringLiteral("Palette"))) continue;
    const QString base = name.left(name.size() - 7);
    if (auto* hex = findChild<QLineEdit*>(base)) {
      colorpalette::sync(pal, hex->text());
    } else if (auto* hex = findChild<QLineEdit*>(
                   base + QStringLiteral("HexEdit"))) {
      colorpalette::sync(pal, hex->text());
    } else if (auto* hex = findChild<QLineEdit*>(
                   base + QStringLiteral("SwatchHexEdit"))) {
      // 标签类色板 hex 名为 xxxSwatchHexEdit（审计2 补齐）
      colorpalette::sync(pal, hex->text());
    } else if (base == QStringLiteral("textColor")) {
      colorpalette::sync(pal, textColorHex_);
    }
  }
  refreshPreview();
  scheduleAutoSave();
  if (manual_.any())
    showStatus(QStringLiteral("已应用主题：%1；保留手选%2（手选优先于主题）。")
                   .arg(id, manualStyleSummary()));
  else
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
  // 批3-A 真后台逐页生成+写盘，真实页数进度，页间可取消；
  // 取消时已写出的页保留并如实报数，不假装全导出。
  // 真机操作审计 C 路修复：改词未重跑先保鲜，不导出旧词。
  {
    // 与 txt/pro 保鲜同口径：脏标记或输入与当前 song 不一致都重跑。
    bool stale = property("tqInputDirty040").toBool();
    if (!stale && input_) {
      const auto parsed = lyriccore::parsePlainText(lyriccore::cleanLyrics(
          input_->toPlainText().toUtf8().toStdString(), cleanOptions()));
      if (parsed.sections.size() != song_.sections.size()) stale = true;
      for (size_t i = 0; !stale && i < parsed.sections.size(); ++i) {
        if (parsed.sections[i].name != song_.sections[i].name ||
            parsed.sections[i].lines.size() != song_.sections[i].lines.size())
          stale = true;
        for (size_t j = 0; !stale && j < parsed.sections[i].lines.size(); ++j)
          if (parsed.sections[i].lines[j].text !=
              song_.sections[i].lines[j].text)
            stale = true;
      }
    }
    if (stale) {
      if (!runPipeline()) return false;
      setProperty("tqInputDirty040", false);
    }
  }
  // 无主题时与 pro/pptx 同口径用默认（首个内置）主题，不直接失败。
  auto* t = resolveTheme(themeId_);
  lyriccore::ThemeStyle defaultTheme;
  if (!t && !lyriccore::builtinThemes().empty()) {
    defaultTheme = lyriccore::builtinThemes().front();
    t = &defaultTheme;
  }
  if (!t) { setErrorKey(QStringLiteral("qt.selectTheme")); return false; }
  // P1 空歌词拦截：只有歌名页/空白页不逐页导出 .proTheme 空壳。
  if (!lyriccore::hasExportableLyricPages(pages_)) {
    setErrorKey(QStringLiteral("qt.emptyLyrics"));
    return false;
  }
  if (property("tqShellOpRunning").toBool()) {
    showStatus(QStringLiteral("已有操作正在进行，请等它完成后再试。"));
    return false;
  }
  setProperty("tqShellOpRunning", true);
  struct OpGuard {
    MainWindow* w;
    ~OpGuard() { w->setProperty("tqShellOpRunning", false); }
  } opGuard{this};
  QDir dir(dirPath);
  if (!dir.exists()) { setErrorKey(QStringLiteral("qt.targetDirMissing")); return false; }
  if (!confirmTextFitExport()) {  // 审计14
    showStatus(uiTr(QStringLiteral("qt.progressCancelled")));
    return false;
  }
  const OpToken token = beginOpProgress(
      uiTr(QStringLiteral("qt.progressExporting"))
          .arg(QStringLiteral(".proTheme")),
      0, (int)pages_.size());
  const lyriccore::ThemeStyle themeCopy = *t;
  // 逐页主题 + 手选样式（颜色/粗斜/对齐/行距）进生效层，与 pro 一致。
  std::vector<lyriccore::ThemeStyle> pageThemeCopies;
  for (size_t i = 0; i < pages_.size(); ++i) {
    auto it = pageThemes_.find((int)i);
    auto* pt = it == pageThemes_.end() ? nullptr : resolveTheme(it->second);
    pageThemeCopies.push_back(pt ? *pt : themeCopy);
  }
  const auto effColor = lyriccore::hexToRgb(textColorHex_.toUtf8().toStdString());
  const bool effBold = bold_, effItalic = italic_;
  const auto effAlign = align_ == 0 ? lyriccore::TextAlign::Left
                        : align_ == 1 ? lyriccore::TextAlign::Right
                                      : lyriccore::TextAlign::Center;
  const double effLineHeight = lineHeight_;
  const auto pagesCopy = pages_;
  const std::string songTitle = song_.title;
  const std::string fontFamily = fontFamily_.toUtf8().toStdString();
  const double size = lyriccore::zhSizeAtCanvas(zhBaseSize_, canvas_.height);
  const int canvasW = canvas_.width, canvasH = canvas_.height;
  const QString stage = uiTr(QStringLiteral("qt.progressExporting"))
                            .arg(QStringLiteral(".proTheme"));
  struct ThemeResult { int written = 0; QString failName; };
  auto result = std::make_shared<ThemeResult>();
  auto reporter = std::make_shared<OpReporter>();
  runOpInBackground(
      [result, reporter, themeCopy, pageThemeCopies, effColor, effBold,
       effItalic, effAlign, effLineHeight, pagesCopy, songTitle, fontFamily, size,
       canvasW, canvasH, dirPath, stage](const OpToken& tok) {
        const QDir outDir(dirPath);
        // 审计13：先在内存生成全部页，任一为空先失败且不写任何
        // 新文件/不覆盖原文件；全生成成功才统一落盘。
        struct Pending { QString name; std::vector<uint8_t> bytes; };
        std::vector<Pending> pending;
        for (size_t i = 0; i < pagesCopy.size(); ++i) {
          if (tok && tok->isCancelled()) return;
          lyriccore::ProThemeEffectiveStyle eff;
          eff.text =
              pagesCopy[i].lines.empty() ? songTitle : pagesCopy[i].lines[0];
          eff.fontFamily = fontFamily;
          eff.size = size;
          eff.color = effColor;
          eff.bold = effBold;
          eff.italic = effItalic;
          eff.align = effAlign;
          eff.lineHeight = effLineHeight;
          eff.nameSuffix =
              " p" + std::to_string(i + 1) +
              (pagesCopy[i].isTitlePage ? " 歌名页"
                                        : " " + pagesCopy[i].sectionName);
          auto bytes =
              lyriccore::exportProTheme(pageThemeCopies[i], canvasW, canvasH, eff);
          QString safeName = QString::fromUtf8(pageThemeCopies[i].name);
          for (QChar bad : QStringLiteral("/\\:*?\"<>|"))
            safeName.replace(bad, QLatin1Char('-'));
          const QString name = QStringLiteral("%1-p%2.proTheme")
                                   .arg(safeName)
                                   .arg((int)i + 1);
          if (bytes.empty()) { result->failName = name; return; }
          pending.push_back({name, std::move(bytes)});
          reporter->report(stage, (int)i + 1, (int)pagesCopy.size());
        }
        for (size_t i = 0; i < pending.size(); ++i) {
          if (tok && tok->isCancelled()) return;
          const QString partPath =
              mwdetail::exportPartPath(outDir.filePath(pending[i].name));
          QFile::remove(partPath);
          if (mwdetail::writeFileBytes(partPath, pending[i].bytes.data(),
                                       (qint64)pending[i].bytes.size()) != 0 ||
              mwdetail::renameExportPart(
                  outDir.filePath(pending[i].name)) != 0) {
            QFile::remove(partPath);
            result->failName = pending[i].name;
            return;
          }
          result->written = (int)i + 1;
        }
      },
      reporter);
  if (token->isCancelled()) {
    showStatus(QStringLiteral("导出已取消：已写出 %1/%2 页 .proTheme。")
                   .arg(result->written)
                   .arg((int)pages_.size()));
    endOpFrame(token, OpOutcome::Cancelled, statusText());
    return false;
  }
  if (!result->failName.isEmpty()) {
    setErrorKey(QStringLiteral("qt.cannotWriteName"), {result->failName});
    endOpFrame(token, OpOutcome::Fail, statusText());
    return false;
  }
  recordRecentFile(dirPath);
  showStatusKey(QStringLiteral("qt.proThemeExported"),
                {QString::number((int)pages_.size())});
  endOpFrame(token, OpOutcome::Ok, statusText());
  return true;
}

bool MainWindow::saveStyleTemplate(const QString& name) {
  const QString n = name.trimmed();
  if (n.isEmpty()) { setErrorKey(QStringLiteral("qt.templateNameEmpty")); return false; }
  lyriccore::SectionStyleTemplate tpl;
  // G7：id 取现有最大序号 +1 并避撞（旧口径 tpl-(数量+1) 删一个再建必撞）。
  {
    int next = 1;
    for (const auto& t : templates_) {
      const QString id = QString::fromUtf8(t.id);
      if (id.startsWith(QStringLiteral("tpl-")))
        next = qMax(next, id.mid(4).toInt() + 1);
    }
    auto taken = [this](const std::string& id) {
      return std::any_of(templates_.begin(), templates_.end(),
                         [&](const lyriccore::SectionStyleTemplate& t) {
                           return t.id == id;
                         });
    };
    while (taken("tpl-" + std::to_string(next))) ++next;
    tpl.id = "tpl-" + std::to_string(next);
  }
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
    if (t.font) { setFontFamily(QString::fromUtf8(*t.font));
                  markManualStyle(QStringLiteral("font")); }
    if (t.size) setZhBaseSize(*t.size);
    if (t.color) { textColorHex_ = QString::fromUtf8(*t.color);
                   markManualStyle(QStringLiteral("color")); }
    if (t.bold) { bold_ = *t.bold; markManualStyle(QStringLiteral("bold")); }
    if (t.italic) { italic_ = *t.italic;
                    markManualStyle(QStringLiteral("italic")); }
    if (t.lh) { lineHeight_ = *t.lh;
                markManualStyle(QStringLiteral("lineHeight")); }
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
    if (t.align) { align_ = *t.align == "left" ? 0 : *t.align == "right" ? 1 : 2;
                   markManualStyle(QStringLiteral("align")); }
    for (int i = 0; i < sectionCount(); ++i)
      lyriccore::applySectionStyleTemplate(song_, i, t);
    repaginate();
    // B09/G7：字体页控件回同步（色块/粗斜/对齐/行距），且纯颜色模板
    // 也落盘，不靠字体/字号 setter 顺带触发。
    refreshFontPreview();
    scheduleAutoSave();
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
