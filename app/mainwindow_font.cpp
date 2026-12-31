// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
// 批2-C（2026-12-21）：字体枚举补全过滤真机口径（审计 B05/B06）、每控件
// 独立标签（B07）、色块与非法色值提示（B08）、双行行距实时预览与
// 主题/模板应用后控件回同步（B09）。原地精修，objectName 不变。
#include "mainwindow_internal.hpp"
#include "lyriccore/font_names.hpp"
#include "color_palette.hpp"
#include <QSlider>
#include <QCheckBox>
#include <QDateTime>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QPushButton>
#include <QColorDialog>
#include <QColor>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QListView>
#include <QAbstractItemView>
#include <QEvent>
#include <QTimer>
#include <functional>
#include <memory>
#include <QHash>
#include <cmath>

namespace {
// 字体下拉 delegate（批4集成性能）：此前每项 setItemData(FontRole)
// 使 QComboBox sizeHint 逐项按该族字体量宽、逐族加载字体面
// （本机 1521 族，构造 wrap 字体页实测 2.3s）。改绘制时才给
// 可见行设族字体（下拉里仍以自身字体呈现），sizeHint 用界面
// 字体量宽不扫全表。族名存 item 的 UserRole（addItem data）。
class FontItemDelegate : public QStyledItemDelegate {
 public:
  using QStyledItemDelegate::QStyledItemDelegate;
  void paint(QPainter* painter, const QStyleOptionViewItem& option,
             const QModelIndex& index) const override {
    QStyleOptionViewItem opt = option;
    const QString fam = index.data(Qt::UserRole).toString();
    if (!fam.isEmpty()) {
      opt.font = cachedFont(fam);
      // beta.7：每项以该字体本身渲染，字体名后附中文样字+字母数字，
      // 一眼看中文字形（无中文字形的字体样字会回退显示，本身即提示）。
      // 样字只在绘制时拼，不改 item 文本（搜索/选中口径不变）。
      if (!opt.text.contains(QStringLiteral("歌词赞美")))
        opt.text += QStringLiteral(" · 歌词赞美 Aa 123");
    }
    QStyledItemDelegate::paint(painter, opt, index);
  }
  QSize sizeHint(const QStyleOptionViewItem& option,
                 const QModelIndex& index) const override {
    // 固定行高：不逐项按各族字体量宽（数百字体 sizeHint 全表扫描
    // 是构造热点），宽度由下拉 min/max 与弹出层钳定。
    QSize s = QStyledItemDelegate::sizeHint(option, index);
    s.setHeight(26);
    return s;
  }

 private:
  // 懒渲染+缓存：delegate 只画可见行（maxVisibleItems 18），字体
  // 对象按族缓存、上限 256 族清表重建，滚动数百字体不卡顿。
  QFont cachedFont(const QString& fam) const {
    auto it = cache_.find(fam);
    if (it != cache_.end()) return it.value();
    if (cache_.size() >= 256) cache_.clear();
    QFont f;
    f.setFamily(fam);
    f.setPixelSize(15);
    cache_.insert(fam, f);
    return f;
  }
  mutable QHash<QString, QFont> cache_;
};
// 首次展开字体下拉即全量（beta.7）：启动延后枚举时若用户抢在空闲
// 填充前展开，弹出层 Show 时同步补齐全量再显示，不只见占位一项。
class FontPopupFilter : public QObject {
 public:
  std::function<void()> onShow;
  bool eventFilter(QObject*, QEvent* e) override {
    if (e->type() == QEvent::Show && onShow) onShow();
    return false;
  }
};
// 字体枚举缓存（审计15）：60 秒自动失效 + 手动/打开下拉强制失效，
// 主题「已安装」判定与字体下拉共用同一缓存，不再永不重枚举。
struct FontFamilyCache { QStringList list; qint64 atMs = -1; qint64 gen = 0; };
FontFamilyCache& fontFamilyCache() {
  static FontFamilyCache cache;
  return cache;
}
}  // namespace

QWidget* MainWindow::buildFontPage(QWidget* stack) {
// 字体页：分组表单、每控件独立标签、颜色带色块选择器、
// 控件合理宽度不拉满、改动实时预览。
auto* page = new QWidget(stack); auto* pl = new QVBoxLayout(page);
fontCombo_ = new QComboBox(page); fontCombo_->setObjectName("fontCombo");
// 真机口径（B05）：可编辑下拉的默认补全器按当前文本「微软雅黑」过滤
// 弹出列表，展开只见匹配项，看起来像只剩一个字体。枚举本身是全量
// （systemFontFamilies），故下拉改不可编辑（无补全器过滤），搜索走
// 独立搜索框按中文名/英文名过滤，展开即见全部系统字体。
fontCombo_->setEditable(false);
// 批4集成性能：sizeHint 不再逐项量 1521 个字体名（布局激活时
// 反复全量扫描是构造 stack-wrap 段热点）；宽度由 min/max 钳定，
// 下拉列表仍按内容宽弹出（view 自身 sizeHint）。
fontCombo_->setSizeAdjustPolicy(
    QComboBox::AdjustToMinimumContentsLengthWithIcon);
fontCombo_->setMinimumContentsLength(24);
fontCombo_->setMinimumWidth(420);
fontCombo_->setMaximumWidth(560);
fontCombo_->setMaxVisibleItems(18);
// 真机反馈（2026-12-21）：字体下拉展开没有可见拖拉条（滚动条），
// 数百字体只能滚轮盲滚。显式装 QListView 并常显垂直滚动条
// （不依赖平台默认 AsNeeded 在弹出层里的表现），横向关闭防挤占，
// 按项滚动与滚轮一致；uniformItemSizes 兼顾长列表滚动性能。
auto* fontView = new QListView(fontCombo_);
fontView->setObjectName("fontComboView");
fontCombo_->setView(fontView);
// 注意顺序：QComboBox::setView 会重置 view 的滚动条策略（实测
// vertical 被改回 AlwaysOff，这正是真机无拖拉条的根源），
// 必须在 setView 之后再设，常显才生效。
fontView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
fontView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
fontView->setVerticalScrollMode(QAbstractItemView::ScrollPerItem);
fontView->setUniformItemSizes(true);
// 弹出层高度钳到 18 行（beta.7 Windows CI 实证：不钳时弹出层
// 撑满全部字体、滚动条 maximum=0 无拖动范围）。行高 delegate 26。
fontView->setMaximumHeight(18 * 26 + 8);
// delegate 必须在 setView 之后装：setView 会重置为默认 delegate
// （此前装在 setView 前，字体自身渲染实际未生效，beta.7 回归测试实证）。
fontCombo_->setItemDelegate(new FontItemDelegate(fontCombo_));
// beta.6 启动提速：真实启动时字体全量枚举（Win 数百族）延到主窗口
// 显示后空闲填充，构造期下拉只有当前字体占位；搜索/展开前若先触发
// fillFonts 会同步补齐（懒枚举只跑一次）。测试无钩子走同步旧路。
auto allFamsPtr = std::make_shared<QStringList>();
auto allDispPtr = std::make_shared<QStringList>();
auto famsAtPtr = std::make_shared<qint64>(0);
auto famsGenPtr = std::make_shared<qint64>(-1);
auto ensureFams = [this, allFamsPtr, allDispPtr, famsAtPtr, famsGenPtr] {
  // 字体重枚举（审计15）：60 秒后重枚举，或缓存被强制失效（打开
  // 下拉/主题页/手动刷新 gen 变化）立即重枚举，新装字体不重启可认。
  const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
  if (!allFamsPtr->isEmpty() && nowMs - *famsAtPtr < 60000 &&
      *famsGenPtr == fontFamilyCache().gen) return;
  *famsAtPtr = nowMs;
  *famsGenPtr = fontFamilyCache().gen;
  *allFamsPtr = systemFontFamilies();
  allDispPtr->clear();
  allDispPtr->reserve(allFamsPtr->size());
  for (const QString& fam : *allFamsPtr)
    *allDispPtr << QString::fromUtf8(
        lyriccore::fontDisplayName(fam.toUtf8().toStdString()));
  // 重枚举时显示名表须重建（上方 reserve 不清旧表）
};
if (!startupDeferHeavyWork()) ensureFams();
const QStringList& allFams = *allFamsPtr;
auto* fontCount = new QLabel(page);
fontCount->setObjectName("fontCountLabel");
fontCount->setWordWrap(true);
// 复审计性能：显示名映射每键过滤都对全部字体重算（Win 数百字体），
// 预计算一次随 lambda 捕获，过滤只做子串匹配。
auto fillFonts = [this, allFamsPtr, allDispPtr, ensureFams, fontCount](const QString& filter) {
  ensureFams();
  const QStringList& allFams = *allFamsPtr;
  const QStringList& allDisp = *allDispPtr;
  const QString keep = fontFamily_;
  QSignalBlocker block(fontCombo_);
  fontCombo_->clear();
  int shown = 0;
  for (int fi = 0; fi < allFams.size(); ++fi) {
    const QString& fam = allFams[fi];
    const QString& disp = allDisp[fi];
    if (!filter.isEmpty() &&
        !disp.contains(filter, Qt::CaseInsensitive) &&
        !fam.contains(filter, Qt::CaseInsensitive))
      continue;
    // 推荐清单（Windows/WPS 自带）加 ★，与字体提示口径一致；
    // item 文本只是显示名，选中回调走 data 里的 family（B06）。
    const bool rec = isRecommendedFont(fam);
    fontCombo_->addItem(rec ? disp + QStringLiteral(" ★") : disp, fam);
    const int row = fontCombo_->count() - 1;
    // 族字体呈现走 FontItemDelegate 绘制时设置（见上），不在此
    // 逐项写 FontRole（sizeHint 全表量宽热点）。
    fontCombo_->setItemData(
        row,
        rec ? uiTr(QStringLiteral("qt.fontRecommendedTip")).arg(fam)
            : fam,
        Qt::ToolTipRole);
    ++shown;
  }
  int idx = fontCombo_->findData(keep);
  if (idx < 0) {
    // 当前字体被搜索过滤掉：不静默跳到第一项（界面与实际字体不一致，
    // B06），把当前字体以占位项保留在首行并选中，清空搜索即恢复。
    const QString disp = QString::fromUtf8(
        lyriccore::fontDisplayName(keep.toUtf8().toStdString()));
    fontCombo_->insertItem(
        0,
        uiTr(QStringLiteral("qt.fontCurrentPlaceholder"))
            .arg(disp, filter.isEmpty()
                           ? uiTr(QStringLiteral("qt.fontNotInstalled"))
                           : uiTr(QStringLiteral("qt.fontFilteredOut"))),
        keep);
    idx = 0;
  }
  fontCombo_->setCurrentIndex(idx);
  fontCount->setProperty("fontTotal", (int)allFams.size());
  fontCount->setProperty("fontShown", shown);
  fontCount->setText(uiTr(QStringLiteral("qt.fontCount"))
                         .arg(allFams.size())
                         .arg(shown));
};
if (startupDeferHeavyWork()) {
  fontCombo_->addItem(QString::fromUtf8(lyriccore::fontDisplayName(
                          fontFamily_.toUtf8().toStdString())),
                      fontFamily_);
  QTimer::singleShot(0, page, [fillFonts] { fillFonts(QString()); });
} else {
  fillFonts(QString());
}
// 首次展开补齐：弹出层显示前若全量未填充（fontTotal 未设），先同步
// 枚举填充全部字体（搜索框有词时按词过滤），首次展开即全量。
{
  auto* filter = new FontPopupFilter();
  filter->setParent(fontCombo_);
  filter->onShow = [this, fillFonts, fontCount] {
    // 每次展开先失效字体缓存再 fillFonts（审计15）：新装字体
    // 打开下拉即可见，不等 60 秒、不重启。
    refreshSystemFontFamilies();
    if (true) {
      QString f;
      if (auto* search = findChild<QLineEdit*>(
              QStringLiteral("fontSearch")))
        f = search->text().trimmed();
      fillFonts(f);
    }
  };
  fontView->window()->installEventFilter(filter);
  fontView->installEventFilter(filter);
}
auto* fontSearch = new QLineEdit(page);
fontSearch->setObjectName("fontSearch");
fontSearch->setPlaceholderText(
    uiTr(QStringLiteral("qt.fontSearchPh")).arg(allFams.isEmpty() ? QStringLiteral("…") : QString::number(allFams.size())));
fontSearch->setMinimumWidth(420);
fontSearch->setMaximumWidth(560);
fontSearch->setClearButtonEnabled(true);
connect(fontSearch, &QLineEdit::textChanged, this,
        [fillFonts](const QString& t) { fillFonts(t.trimmed()); });
fontHint_ = new QLabel(page); fontHint_->setObjectName("fontHint"); fontHint_->setWordWrap(true);
zhSizeSpin_ = new QDoubleSpinBox(page); zhSizeSpin_->setObjectName("zhSizeSpin");
zhSizeSpin_->setRange(20, 200); zhSizeSpin_->setValue(zhBaseSize_);
zhSizeSpin_->setMaximumWidth(180);
// B06：回调走 currentData（family 原值），不经显示名反查——同名显示
// （隶书 SimLi/LiShu 等）选哪项就是哪项，非优先表字体也不回小写 key。
connect(fontCombo_, &QComboBox::currentIndexChanged, this,
        [this](int i) {
          if (i < 0) return;
          const QString fam = fontCombo_->itemData(i).toString();
          if (!fam.isEmpty()) {
            setFontFamily(fam);
            markManualStyle(QStringLiteral("font"));
          }
          refreshFontPreview();
          refreshPreviewCanvas();
        });
connect(zhSizeSpin_, &QDoubleSpinBox::valueChanged, this,
        [this](double v){ setZhBaseSize(v); refreshFontPreview();
                          refreshPreviewCanvas(); });  // 字号改后刷预览
// 字号可选下拉 + 滑杆（beta.8 用户新规）：预设档 + 自定义值保留，
// spin/下拉/滑杆三者同步（setZhBaseSize 统一回同步）。
auto* zhSizeCombo = new QComboBox(page);
zhSizeCombo->setObjectName("zhSizeCombo");
for (double preset : {36.0, 48.0, 60.0, 72.0, 84.0, 92.0, 100.0, 110.0,
                      120.0, 140.0, 160.0, 180.0, 200.0})
  zhSizeCombo->addItem(QString::number(preset, 'f', 0), preset);
zhSizeCombo->setMaximumWidth(110);
auto* zhSizeSlider = new QSlider(Qt::Horizontal, page);
zhSizeSlider->setObjectName("zhSizeSlider");
zhSizeSlider->setRange(20, 200);
zhSizeSlider->setValue((int)zhBaseSize_);
zhSizeSlider->setMinimumWidth(180);
connect(zhSizeCombo, &QComboBox::activated, this,
        [this, zhSizeCombo](int i) {
          const double v = zhSizeCombo->itemData(i).toDouble();
          if (v > 0) setZhBaseSize(v);
          refreshFontPreview();
          refreshPreviewCanvas();
        });
connect(zhSizeSlider, &QSlider::valueChanged, this,
        [this](int v) {
          setZhBaseSize(v);
          refreshFontPreview();
          refreshPreviewCanvas();
        });
auto* fontGroup = new QGroupBox(QStringLiteral("字体"), page);
fontGroup->setObjectName("fontGroupFamily");
auto* fontForm = new QFormLayout(fontGroup);
fontForm->setVerticalSpacing(6);
auto* fontSearchLabel = new QLabel(QStringLiteral("搜索字体"), page);
fontSearchLabel->setObjectName("fontSearchLabel");
fontForm->addRow(fontSearchLabel, fontSearch);
auto* fontLabel = new QLabel(QStringLiteral("字体（系统枚举）"), page);
fontLabel->setObjectName("fontLabel");
auto* comboCell = new QVBoxLayout();
comboCell->setSpacing(2);
comboCell->addWidget(fontCombo_);
comboCell->addWidget(fontCount);
fontForm->addRow(fontLabel, comboCell);
auto* fontHintLabel = new QLabel(QStringLiteral("字体提示"), page);
fontHintLabel->setObjectName("fontHintLabel");
fontForm->addRow(fontHintLabel, fontHint_);
auto* zhSizeLabel = new QLabel(QStringLiteral("歌词字号（720 高基准）"), page);
zhSizeLabel->setObjectName("zhSizeLabel");
auto* zhSizeRow = new QHBoxLayout();
zhSizeRow->addWidget(zhSizeCombo);
zhSizeRow->addWidget(zhSizeSlider);
zhSizeRow->addWidget(zhSizeSpin_);
zhSizeRow->addStretch();
fontForm->addRow(zhSizeLabel, zhSizeRow);
pl->addWidget(fontGroup);

auto* styleGroup = new QGroupBox(QStringLiteral("文字样式"), page);
styleGroup->setObjectName("fontGroupStyle");
auto* styleForm = new QFormLayout(styleGroup);
styleForm->setVerticalSpacing(6);
auto* colorEdit = new QLineEdit(page); colorEdit->setObjectName("textColorEdit");
colorEdit->setText(textColorHex_);
colorEdit->setMaximumWidth(140);
colorEdit->setPlaceholderText(QStringLiteral("文字颜色 #rrggbb"));
auto* swatch = new QPushButton(page);
swatch->setObjectName("textColorSwatch");
swatch->setFixedSize(36, 28);
swatch->setToolTip(QStringLiteral("文字颜色（点选色块选色）"));
auto* colorRow = new QHBoxLayout();
colorRow->addWidget(swatch);
auto* colorHexLabel = new QLabel(QStringLiteral("色值"), page);
colorHexLabel->setObjectName("textColorHexLabel");
colorRow->addWidget(colorHexLabel);
colorRow->addWidget(colorEdit);
colorRow->addWidget(colorpalette::makeForHex(
    page, QStringLiteral("textColorPalette"), colorEdit,
    uiTr(QStringLiteral("qt.paletteCustom"))));
colorRow->addStretch();
connect(swatch, &QPushButton::clicked, this, [this, colorEdit] {
  const QColor picked = QColorDialog::getColor(
      QColor(textColorHex_), this, uiTr(QStringLiteral("qt.fontColorLabel")));
  if (picked.isValid()) colorEdit->setText(picked.name());
});
connect(colorEdit, &QLineEdit::textChanged, this,
        [this](const QString& t){
          textColorHex_ = t.trimmed();
          markManualStyle(QStringLiteral("color"));
          refreshFontPreview();
          refreshPreviewCanvas();
        });
auto* colorLabel = new QLabel(QStringLiteral("文字颜色"), page);
colorLabel->setObjectName("textColorLabel");
styleForm->addRow(colorLabel, colorRow);
auto* boldCheck = new QCheckBox(QStringLiteral("粗体"), page);
boldCheck->setObjectName("boldCheck"); boldCheck->setChecked(bold_);
connect(boldCheck, &QCheckBox::toggled, this,
        [this](bool on){ bold_ = on; markManualStyle(QStringLiteral("bold"));
                         refreshFontPreview(); refreshPreviewCanvas(); });
auto* italicCheck = new QCheckBox(QStringLiteral("斜体"), page);
italicCheck->setObjectName("italicCheck"); italicCheck->setChecked(italic_);
connect(italicCheck, &QCheckBox::toggled, this,
        [this](bool on){ italic_ = on; markManualStyle(QStringLiteral("italic"));
                         refreshFontPreview(); refreshPreviewCanvas(); });
auto* styleRow = new QHBoxLayout();
styleRow->setSpacing(28);
styleRow->addWidget(boldCheck); styleRow->addWidget(italicCheck);
styleRow->addStretch();
auto* styleRowLabel = new QLabel(QStringLiteral("粗体 / 斜体"), page);
styleRowLabel->setObjectName("fontStyleRowLabel");
styleForm->addRow(styleRowLabel, styleRow);
// 字体效果可选（beta.7）：描边/阴影/渐变开关，默认全关；关时预览与
// 导出都不带该效果（主题效果也不强制打开），开时用高级设置数值。
auto* fxRow = new QHBoxLayout();
fxRow->setSpacing(28);
auto mkFx = [this, page, fxRow](const char* name, const QString& text,
                                bool init, auto setter) {
  auto* box = new QCheckBox(text, page);
  box->setObjectName(QLatin1String(name));
  box->setChecked(init);
  connect(box, &QCheckBox::toggled, this, [this, setter](bool on) {
    setter(on);
    refreshFontPreview();
    refreshPreviewCanvas();
    scheduleAutoSave();
  });
  fxRow->addWidget(box);
  return box;
};
mkFx("strokeCheck", QStringLiteral("描边"), adv_.strokeOn,
     [this](bool on) { adv_.strokeOn = on; });
mkFx("shadowCheck", QStringLiteral("阴影"), adv_.shadowOn,
     [this](bool on) { adv_.shadowOn = on; });
mkFx("gradientCheck", QStringLiteral("渐变"), adv_.textGradOn,
     [this](bool on) {
       adv_.textGradOn = on;
       // 审计4 一致口径：显式开渐变接管纯色手选（清 manual.color），
       // 与高级设置同口径；手选纯色则关渐变（markManualStyle）。
       // 预览与 .pro/.pptx 因此同为渐变或同为纯色，不再双轨。
       if (on) manual_.color = false;
     });
// 拼音/英文描边可选默认关（审计22）：存 adv extra tqQtAuxStrokeOn，
// 导出传 Pro/PptxOptions.auxStrokeOn，预览拼音/英文同步。
{
  auto* aux = new QCheckBox(uiTr(QStringLiteral("qt.auxStroke")), page);
  aux->setObjectName(QStringLiteral("auxStrokeCheck"));
  aux->setChecked(auxStrokeOn());
  connect(aux, &QCheckBox::toggled, this, [this](bool on) {
    setAuxStrokeOn(on);
  });
  fxRow->addWidget(aux);
}
fxRow->addStretch();
auto* fxLabel = new QLabel(QStringLiteral("字体效果"), page);
fxLabel->setObjectName("fontEffectsLabel");
styleForm->addRow(fxLabel, fxRow);
auto* alignCombo = new QComboBox(page); alignCombo->setObjectName("alignCombo");
alignCombo->addItems({QStringLiteral("左对齐"), QStringLiteral("右对齐"),
                      QStringLiteral("居中")});
alignCombo->setCurrentIndex(align_);
alignCombo->setMaximumWidth(200);
connect(alignCombo, &QComboBox::currentIndexChanged, this,
        [this](int i){ align_ = i; markManualStyle(QStringLiteral("align"));
                       refreshFontPreview(); refreshPreviewCanvas(); });
auto* alignLabel = new QLabel(QStringLiteral("对齐方式"), page);
alignLabel->setObjectName("alignLabel");
styleForm->addRow(alignLabel, alignCombo);
auto* lhSpin2 = new QDoubleSpinBox(page); lhSpin2->setObjectName("lineHeightSpin");
lhSpin2->setRange(0.5, 3.0); lhSpin2->setSingleStep(0.1);
lhSpin2->setValue(lineHeight_);
lhSpin2->setMaximumWidth(180);
connect(lhSpin2, &QDoubleSpinBox::valueChanged, this,
        [this](double v){ lineHeight_ = v;
                          markManualStyle(QStringLiteral("lineHeight"));
                          refreshFontPreview(); refreshPreviewCanvas(); });
auto* lhLabel = new QLabel(QStringLiteral("行距倍数"), page);
lhLabel->setObjectName("lineHeightLabel");
styleForm->addRow(lhLabel, lhSpin2);
pl->addWidget(styleGroup);

auto* previewGroup = new QGroupBox(QStringLiteral("实时预览"), page);
previewGroup->setObjectName("fontPreviewGroup");
auto* previewLayout = new QVBoxLayout(previewGroup);
fontPreview_ = new QLabel(QStringLiteral("祢使一切都更新"), page);
fontPreview_->setObjectName("fontPreview");
fontPreview_->setMinimumHeight(84);
fontPreview_->setWordWrap(true);
previewLayout->addWidget(fontPreview_);
auto* previewCaption = new QLabel(page);
previewCaption->setObjectName("fontPreviewCaption");
previewCaption->setWordWrap(true);
previewLayout->addWidget(previewCaption);
pl->addWidget(previewGroup);
pl->addStretch();
setFontFamily(fontFamily_);  // 与拆分前一致：建页末尾刷字体提示
refreshFontPreview();
return page;
}

void MainWindow::refreshFontPreview() {
  // B09 回同步：主题/模板/歌库载入改了字体状态后，字体页控件跟随
  // 实际值（全部信号阻断，不触发手选标记、不递归）。
  const QColor c(textColorHex_);
  if (auto* swatch = findChild<QPushButton*>(
          QStringLiteral("textColorSwatch"))) {
    // B08：QSS 尺寸豁免整窗按钮统一最小高，色块保持设计 36×28。
    swatch->setStyleSheet(
        QStringLiteral("background:%1;border:1px solid #888;"
                       "border-radius:6px;min-width:36px;max-width:36px;"
                       "min-height:28px;max-height:28px")
            .arg(c.isValid() ? c.name() : QStringLiteral("#ffffff")));
  }
  if (auto* colorEdit = findChild<QLineEdit*>(
          QStringLiteral("textColorEdit"))) {
    if (colorEdit->text() != textColorHex_) {
      QSignalBlocker block(colorEdit);
      colorEdit->setText(textColorHex_);
    }
    // 审计2：信号阻断回填色值时色板收不到 textChanged，必须显式
    // 同步色板/常用色下拉，套主题后不再显示旧色。
    if (auto* pal = findChild<QComboBox*>(
            QStringLiteral("textColorPalette")))
      colorpalette::sync(pal, textColorHex_);
    // B08：非法色值红框提示，预览回退白色并在说明行明示。
    colorEdit->setStyleSheet(
        c.isValid() ? QString()
                    : QStringLiteral("border:1px solid #c0392b;"
                                     "border-radius:4px"));
  }
  if (fontCombo_) {
    const int idx = fontCombo_->findData(fontFamily_);
    if (idx >= 0 && idx != fontCombo_->currentIndex()) {
      QSignalBlocker block(fontCombo_);
      fontCombo_->setCurrentIndex(idx);
    }
  }
  if (auto* boldCheck = findChild<QCheckBox*>(QStringLiteral("boldCheck"))) {
    QSignalBlocker block(boldCheck);
    boldCheck->setChecked(bold_);
  }
  for (const auto& [name, on] : {std::pair{"strokeCheck", adv_.strokeOn},
                                 {"shadowCheck", adv_.shadowOn},
                                 {"gradientCheck", adv_.textGradOn},
                                 {"auxStrokeCheck", auxStrokeOn()}}) {
    if (auto* box = findChild<QCheckBox*>(QLatin1String(name))) {
      QSignalBlocker block(box);
      box->setChecked(on);
    }
  }
  if (auto* italicCheck =
          findChild<QCheckBox*>(QStringLiteral("italicCheck"))) {
    QSignalBlocker block(italicCheck);
    italicCheck->setChecked(italic_);
  }
  if (auto* alignCombo =
          findChild<QComboBox*>(QStringLiteral("alignCombo"))) {
    QSignalBlocker block(alignCombo);
    alignCombo->setCurrentIndex(qBound(0, align_, 2));
  }
  if (auto* lhSpin =
          findChild<QDoubleSpinBox*>(QStringLiteral("lineHeightSpin"))) {
    QSignalBlocker block(lhSpin);
    lhSpin->setValue(lineHeight_);
  }
  if (!fontPreview_) return;
  QFont f(fontFamily_);
  f.setPixelSize(qBound(16, (int)(zhBaseSize_ * 0.45), 64));
  f.setBold(bold_);
  f.setItalic(italic_);
  fontPreview_->setFont(f);
  fontPreview_->setAlignment(align_ == 0   ? Qt::AlignLeft
                              : align_ == 1 ? Qt::AlignRight
                                            : Qt::AlignCenter);
  // 双行预览：有当前歌词取首个非歌名页前两行，否则示例两行；
  // 行距倍数进富文本 line-height，改行距立刻看得见（B09）。
  QStringList lines;
  for (const auto& pg : pages_) {
    if (pg.isTitlePage || pg.lines.empty()) continue;
    for (const auto& l : pg.lines)
      if (lines.size() < 2) lines << QString::fromUtf8(l);
    break;
  }
  if (lines.isEmpty())
    lines = {uiTr(QStringLiteral("qt.fontPreviewSample")),
             QStringLiteral("祢使一切都更新")};
  if (lines.size() == 1) lines << lines.front();
  const QString alignAttr = align_ == 0   ? QStringLiteral("left")
                            : align_ == 1 ? QStringLiteral("right")
                                          : QStringLiteral("center");
  QStringList escaped;
  for (const QString& l : lines) escaped << l.toHtmlEscaped();
  fontPreview_->setText(
      QStringLiteral("<div align=\"%1\" style=\"line-height:%2%\">%3</div>")
          .arg(alignAttr)
          .arg(qRound(lineHeight_ * 100))
          .arg(escaped.join(QStringLiteral("<br/>"))));
  fontPreview_->setMinimumHeight(qBound(76, (int)(84 * lineHeight_), 180));
  // 渐变开时字体页预览也按渐变起止色呈现（审计4 所见即所得）：
  // QLabel 富文本不支持文字渐变，用渐变边框+起色文字明示渐变态，
  // 画布/.pro/.pptx 为真文字渐变，口径一致。
  if (adv_.textGradOn) {
    const QColor g0(QString::fromUtf8(adv_.textGradFrom));
    const QColor g1(QString::fromUtf8(adv_.textGradTo));
    fontPreview_->setStyleSheet(
        QStringLiteral(
            "background:#20242c;color:%1;"
            "border:2px solid qlineargradient(x1:0,y1:0,x2:1,y2:0,"
            "stop:0 %1,stop:1 %2);border-radius:10px;padding:12px")
            .arg(g0.isValid() ? g0.name() : QStringLiteral("#ffffff"),
                 g1.isValid() ? g1.name() : QStringLiteral("#ffd54f")));
  } else {
    fontPreview_->setStyleSheet(
        QStringLiteral("background:#20242c;color:%1;border-radius:10px;"
                       "padding:12px")
            .arg(c.isValid() ? c.name() : QStringLiteral("#ffffff")));
  }
  if (auto* caption = findChild<QLabel*>(
          QStringLiteral("fontPreviewCaption"))) {
    const QString disp = QString::fromUtf8(
        lyriccore::fontDisplayName(fontFamily_.toUtf8().toStdString()));
    caption->setText(
        uiTr(QStringLiteral("qt.fontPreviewCaptionFmt"))
            .arg(disp, fontFamily_)
            .arg(zhBaseSize_, 0, 'f', 0)
            .arg(c.isValid() ? c.name() : textColorHex_)
            .arg(lineHeight_, 0, 'f', 1)
            .arg(c.isValid()
                     ? QString()
                     : uiTr(QStringLiteral("qt.fontColorInvalidNote"))));
  }
}

int MainWindow::refreshSystemFontFamilies() {
  // 审计15：强制失效并立即重枚举（打开字体下拉/主题页时调用）。
  fontFamilyCache().atMs = -1;
  ++fontFamilyCache().gen;
  return (int)systemFontFamilies().size();
}
bool MainWindow::auxStrokeOn() const {
  if (auto* v = adv_.extra.find("tqQtAuxStrokeOn"); v && v->isBool())
    return v->boolValue;
  return false;  // 默认关（2026-12-31 用户定）
}
void MainWindow::setAuxStrokeOn(bool on) {
  adv_.extra.set("tqQtAuxStrokeOn", lyriccore::JsonValue(on));
  if (auto* box = findChild<QCheckBox*>(QStringLiteral("auxStrokeCheck"))) {
    QSignalBlocker block(box);
    box->setChecked(on);
  }
  refreshPreviewCanvas();
  scheduleAutoSave();
}
QStringList MainWindow::systemFontFamilies() const {
// 批4集成性能：字体族枚举+排序结果进程内缓存（本机 1521 族实测
// ~190ms/次）。审计15：60 秒自动失效 + refreshSystemFontFamilies
// 强制失效，新装字体不重启可认；空库回退清单同样缓存。
auto& cache = fontFamilyCache();
const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
if (cache.atMs >= 0 && nowMs - cache.atMs < 60000) return cache.list;
cache.atMs = nowMs;
cache.list = [] {
QStringList fams = QFontDatabase::families();
if (fams.isEmpty())  // offscreen/无字体库环境：退回 Windows/WPS 自带清单，不给空下拉
  fams = {"Microsoft YaHei", "Microsoft YaHei UI", "SimHei", "SimSun",
          "NSimSun", "KaiTi", "FangSong", "DengXian",
          "Microsoft JhengHei", "MingLiU", "PMingLiU", "DFKai-SB",
          "Arial", "Calibri", "Times New Roman", "Georgia", "Verdana",
          "Tahoma", "Segoe UI", "Consolas"};
// 过滤 standard xx_xx/符号字体，中文常用字体置顶（core font_names）
std::vector<std::string> in;
for (const QString& f : fams) in.push_back(f.toUtf8().toStdString());
QStringList out;
for (const auto& f : lyriccore::sortFontFamilies(in))
  out << QString::fromUtf8(f);
return out;
}();
return cache.list;
}
bool MainWindow::isRecommendedFont(const QString& family) const {
// Windows/WPS 自带清单（~/workspace/your_files/Windows系统自带字体清单.md 实读）
static const QStringList kRec = {
  "Microsoft YaHei", "Microsoft YaHei UI", "SimHei", "SimSun", "NSimSun",
  "KaiTi", "FangSong", "DengXian", "Microsoft JhengHei", "MingLiU",
  "PMingLiU", "DFKai-SB", "Arial", "Times New Roman", "Calibri"};
return kRec.contains(family.trimmed(), Qt::CaseInsensitive);
}
void MainWindow::markManualStyle(const QString& field) {
  if (field == QStringLiteral("font")) manual_.font = true;
  else if (field == QStringLiteral("color")) {
    manual_.color = true;
    adv_.textGradOn = false;  // 手选纯色覆盖主题/高级渐变
  } else if (field == QStringLiteral("bold")) manual_.bold = true;
  else if (field == QStringLiteral("italic")) manual_.italic = true;
  else if (field == QStringLiteral("align")) manual_.align = true;
  else if (field == QStringLiteral("lineHeight")) manual_.lineHeight = true;
  scheduleAutoSave();
}
QString MainWindow::manualStyleSummary() const {
  QStringList parts;
  if (manual_.font) parts << QStringLiteral("字体");
  if (manual_.color) parts << QStringLiteral("颜色");
  if (manual_.bold) parts << QStringLiteral("粗体");
  if (manual_.italic) parts << QStringLiteral("斜体");
  if (manual_.align) parts << QStringLiteral("对齐");
  if (manual_.lineHeight) parts << QStringLiteral("行距");
  return parts.join(QStringLiteral("、"));
}
void MainWindow::fillManualPreviewOpt(PreviewCanvas::Options& opt) const {
  opt.manualFont = manual_.font;
  opt.manualColor = manual_.color;
  opt.manualBold = manual_.bold;
  opt.manualItalic = manual_.italic;
  opt.manualAlign = manual_.align;
  opt.lineHeight = lineHeight_;
  opt.paraSpacing = adv_.paraSpacing;
  opt.marginL = adv_.marginL; opt.marginT = adv_.marginT;
  opt.marginR = adv_.marginR; opt.marginB = adv_.marginB;
  opt.gradientOn = adv_.textGradOn;
  opt.auxStrokeOn = auxStrokeOn();
  opt.gradientFrom = QString::fromUtf8(adv_.textGradFrom);
  opt.gradientTo = QString::fromUtf8(adv_.textGradTo);
  opt.gradientAngle = adv_.textGradAngle;
  opt.textTransform = (int)adv_.textTransform;
  opt.strokeOn = adv_.strokeOn;
  opt.strokeWidth = adv_.strokeWidth;
  opt.strokeColor = QString::fromUtf8(adv_.strokeColor);
  opt.shadowOn = adv_.shadowOn;
  opt.shadowColor = QString::fromUtf8(adv_.shadowColor);
  opt.shadowAngle = adv_.shadowAngle;
  opt.shadowOffset = adv_.shadowOffset;
  opt.shadowRadius = adv_.shadowRadius;
  opt.shadowOpacity = adv_.shadowOpacity;
  opt.selectedLine = previewSelLine_;
  opt.selectedChar = previewSelChar_;
  opt.selectedWholeLine = previewSelWholeLine_;
}
void MainWindow::setFontFamily(const QString& family) {
// 界面显示中文名（微软雅黑），内部/导出仍用英文 family 名。
// 入参若已是下拉 data 里的 family 原值，直接采用（同名显示不串项，
// B06）；否则才按显示名反查（菜单/模板传中文名的旧路径）。
const QString in = family.trimmed();
QString fam;
if (fontCombo_ && fontCombo_->findData(in) >= 0)
  fam = in;
else
  fam = QString::fromUtf8(lyriccore::fontFamilyFromDisplay(
      in.toUtf8().toStdString()));
fontFamily_ = fam.isEmpty() ? QStringLiteral("Microsoft YaHei") : fam;
if (fontCombo_) {
  const int idx = fontCombo_->findData(fontFamily_);
  if (idx >= 0 && idx != fontCombo_->currentIndex()) {
    QSignalBlocker block(fontCombo_);
    fontCombo_->setCurrentIndex(idx);
  }
}
if (fontHint_) fontHint_->setText(uiTr(isRecommendedFont(fontFamily_)
  ? QStringLiteral("qt.fontHintOk") : QStringLiteral("qt.fontHintWarn")));
refreshFontPreview();
}
void MainWindow::setZhBaseSize(double v) {
if (!std::isfinite(v)) v = lyriccore::kBaseZhSizeAt720;  // 默认100
zhBaseSize_ = qBound(20.0, v, 200.0);
v = zhBaseSize_;
if (zhSizeSpin_ && zhSizeSpin_->value() != v) {
  QSignalBlocker block(zhSizeSpin_);
  zhSizeSpin_->setValue(v);
}
if (auto* combo = findChild<QComboBox*>(QStringLiteral("zhSizeCombo"))) {
  int idx = -1;
  for (int i = 0; i < combo->count(); ++i)
    if (qFuzzyCompare(combo->itemData(i).toDouble(), v)) idx = i;
  if (idx < 0) {
    // 自定义值保留为首项，不静默跳档
    if (combo->count() && combo->itemData(0).toDouble() < 0)
      combo->removeItem(0);
    combo->insertItem(0, QString::number(v, 'f', v == (int)v ? 0 : 1), -v);
    idx = 0;
  }
  QSignalBlocker block(combo);
  combo->setCurrentIndex(idx);
}
if (auto* slider = findChild<QSlider*>(QStringLiteral("zhSizeSlider"))) {
  QSignalBlocker block(slider);
  slider->setValue((int)std::lround(v));
}
refreshSplitPreview();  // 拆页页字号引用同步（单一来源）
refreshFontPreview();
}
