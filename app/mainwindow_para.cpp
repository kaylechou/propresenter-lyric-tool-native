// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
// 批2-C（2026-12-21）：段落管理/逐字格式/段落标签/下一句分区与每控件
// 标签（审计 B22/B33）、段落名只标首现的标签预览色块、输出标签语言
// 简/繁/英/日/韩 + 背景/文字色可改（色块+色值）、下一句编辑回填与
// 改名迁移（审计 C④次要）。原地精修，objectName 不变。
#include "mainwindow_internal.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QLabel>
#include <QColor>
#include <QColorDialog>
#include <QIcon>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>
#include "color_palette.hpp"
#include "font_combo.hpp"
#include "lyriccore/font_names.hpp"
#include <QSlider>
#include <QMap>

namespace {
// 标签预览色块：按输出语言本地化段落名 + 背景/文字色实时呈现，
// 与预览页列表首标、txt/pptx 页角标签同口径（只标同段首现页）。
void updateLabelChip(QLabel* chip, const std::string& sectionName,
                     const QString& effectiveLang, const QString& bgHex,
                     const QString& textHex) {
  if (!chip) return;
  const std::string name = sectionName.empty() ? "主歌一" : sectionName;
  QString localized = QString::fromUtf8(
      lyriccore::localizedSectionLabel(name, effectiveLang.toStdString()));
  if (localized.isEmpty()) localized = QString::fromUtf8(name);
  chip->setText(localized);
  const QColor bg(bgHex), fg(textHex);
  chip->setStyleSheet(
      QStringLiteral("background:%1;color:%2;border-radius:6px;"
                     "padding:3px 12px;font-weight:bold")
          .arg(bg.isValid() ? bg.name() : QStringLiteral("#335577"),
               fg.isValid() ? fg.name() : QStringLiteral("#ffffff")));
}
// 预设色板（beta.7）：段落类默认色 + 常用色，点选即用；「自定义…」
// 打开取色器。色值框保留作精确输入，不再是唯一改色方式。
const char* kPalettePresets[] = {
    "#0078cc", "#e6801a", "#cc004f", "#d93373", "#33b34d", "#6666e6",
    "#4d99e6", "#9933b3", "#e64d1a", "#e6b31a", "#335577", "#00bfa5",
    "#5e35b1", "#c62828", "#ffd54f", "#ffffff", "#000000",
};
QIcon paletteIcon(const QString& hex) {
  QPixmap pm(28, 16);
  pm.fill(QColor(hex));
  return QIcon(pm);
}
void fillPaletteCombo(QComboBox* combo, const QString& customText) {
  combo->addItem(customText, QString());
  for (const char* hex : kPalettePresets)
    combo->addItem(paletteIcon(QString::fromUtf8(hex)),
                   QString::fromUtf8(hex), QString::fromUtf8(hex));
  combo->setMaximumWidth(128);
}
void syncPaletteCombo(QComboBox* combo, const QString& hex) {
  if (!combo) return;
  QSignalBlocker block(combo);
  const int i = combo->findData(QColor(hex).name());
  combo->setCurrentIndex(i >= 0 ? i : 0);
}
QString swatchStyle(const QString& hex) {
  const QColor c(hex);
  return QStringLiteral(
             "background:%1;border:1px solid #888;border-radius:6px;"
             "min-width:36px;max-width:36px;min-height:28px;max-height:28px")
      .arg(c.isValid() ? c.name() : QStringLiteral("#ffffff"));
}
}  // namespace

QWidget* MainWindow::buildParaPage(QWidget* stack) {
// 段落页：段落管理 + 逐句/逐字格式 + 段落标签 + 下一句提示四分区
auto* page = new QWidget(stack); auto* pl = new QVBoxLayout(page);
auto* manageGroup = new QGroupBox(QStringLiteral("段落管理"), page);
manageGroup->setObjectName("paraManageGroup");
auto* manageLayout = new QVBoxLayout(manageGroup);
manageLayout->setSpacing(5);
auto* sectionListLabel = new QLabel(QStringLiteral("段落列表"), page);
sectionListLabel->setObjectName("sectionListLabel");
manageLayout->addWidget(sectionListLabel);
sectionList_ = new QListWidget(page); sectionList_->setObjectName("sectionList");
sectionList_->setMinimumHeight(84);
sectionList_->setMaximumHeight(124);
sectionList_->setToolTip(QStringLiteral(
    "同段落连续多页只在首现页标一次标签；选中段落后可改名/移动/删除。"));
manageLayout->addWidget(sectionList_);
auto* nameEdit = new QLineEdit(page); nameEdit->setObjectName("sectionNameEdit");
nameEdit->setPlaceholderText(QStringLiteral("段落名"));
auto* alignCombo = new QComboBox(page); alignCombo->setObjectName("sectionAlign");
alignCombo->addItems({QStringLiteral("左对齐"), QStringLiteral("右对齐"), QStringLiteral("居中")});
alignCombo->setCurrentIndex(2);
auto* lhSpin = new QDoubleSpinBox(page); lhSpin->setObjectName("sectionLineHeight");
lhSpin->setRange(0.5, 3.0); lhSpin->setSingleStep(0.1); lhSpin->setValue(1.0);
lhSpin->setMaximumWidth(160);
auto* row = new QHBoxLayout();
auto mk = [&](const char* n, const QString& label, auto fn) {
  auto* b = new QPushButton(label, page); b->setObjectName(n);
  b->setMaximumWidth(170);
  connect(b, &QPushButton::clicked, this, fn); row->addWidget(b); };
mk("sectionRename", QStringLiteral("改名"), [this, nameEdit]{
  renameSection(sectionList_->currentRow(), nameEdit->text()); });
mk("sectionUp", QStringLiteral("上移"), [this]{ moveSection(sectionList_->currentRow(), -1); });
mk("sectionDown", QStringLiteral("下移"), [this]{ moveSection(sectionList_->currentRow(), 1); });
mk("sectionRemove", QStringLiteral("删除段落"), [this]{
  const int row = sectionList_->currentRow();
  if (row < 0) return;
  const QString name = sectionList_->item(row)
                           ? sectionList_->item(row)->text() : QString();
  if (!confirmDestructive(
          uiTr(QStringLiteral("qt.confirmRemoveSection")).arg(name)))
    return;
  removeSection(row); });
mk("sectionAdd", QStringLiteral("新增段落"), [this, nameEdit]{ addSection(nameEdit->text()); });
mk("sectionFormatApply", QStringLiteral("应用对齐/行距"), [this, alignCombo, lhSpin]{
  setSectionFormat(sectionList_->currentRow(), alignCombo->currentIndex(), lhSpin->value()); });
{
  auto* nameRow = new QHBoxLayout();
  auto* nl = new QLabel(QStringLiteral("段落名"), page);
  nl->setObjectName("sectionNameLabel");
  nameRow->addWidget(nl); nameRow->addWidget(nameEdit, 1);
  manageLayout->addLayout(nameRow);
}
{
  auto* r1 = new QHBoxLayout();
  auto* al = new QLabel(QStringLiteral("对齐方式"), page);
  al->setObjectName("sectionAlignLabel");
  r1->addWidget(al); r1->addWidget(alignCombo);
  auto* ll = new QLabel(QStringLiteral("行距倍数"), page);
  ll->setObjectName("sectionLineHeightLabel");
  r1->addWidget(ll); r1->addWidget(lhSpin); r1->addStretch();
  manageLayout->addLayout(r1);
}
row->addStretch();
manageLayout->addLayout(row);
pl->addWidget(manageGroup);

// 逐句/逐字格式入口：段号/行号/字区间/颜色/粗体
auto* cfGroup = new QGroupBox(QStringLiteral("逐句 / 逐字格式"), page);
cfGroup->setObjectName("paraCharFormatGroup");
auto* cfLayout = new QVBoxLayout(cfGroup);
cfLayout->setSpacing(5);
auto* cfRow = new QHBoxLayout();
auto* cfLine = new QSpinBox(page); cfLine->setObjectName("charFormatLine");
cfLine->setRange(0, 99); cfLine->setMaximumWidth(110);
auto* cfStart = new QSpinBox(page); cfStart->setObjectName("charFormatStart");
cfStart->setRange(0, 99); cfStart->setMaximumWidth(110);
auto* cfEnd = new QSpinBox(page); cfEnd->setObjectName("charFormatEnd");
cfEnd->setRange(0, 99); cfEnd->setValue(2); cfEnd->setMaximumWidth(110);
auto* cfColor = new QLineEdit(page); cfColor->setObjectName("charFormatColor");
cfColor->setText(QStringLiteral("#ffd54f"));
cfColor->setMaximumWidth(120);
auto* cfBtn = new QPushButton(QStringLiteral("应用逐字格式"), page);
cfBtn->setObjectName("applyCharFormat");
connect(cfBtn, &QPushButton::clicked, this,
        [this, cfLine, cfStart, cfEnd, cfColor]{
  applyCharFormatUi(sectionList_->currentRow(), cfLine->value(),
                    cfStart->value(), cfEnd->value(), cfColor->text(), true); });
auto* lfBtn = new QPushButton(QStringLiteral("应用逐句格式"), page);
lfBtn->setObjectName("applyLineFormat");
connect(lfBtn, &QPushButton::clicked, this, [this, cfLine, cfColor]{
  applyLineFormatUi(sectionList_->currentRow(), cfLine->value(),
                    cfColor->text(), true); });
auto* tfBtn = new QPushButton(QStringLiteral("歌名逐字格式"), page);
tfBtn->setObjectName("applyTitleCharFormat");
connect(tfBtn, &QPushButton::clicked, this, [this, cfStart, cfEnd, cfColor]{
  applyTitleCharFormatUi(false, cfStart->value(), cfEnd->value(),
                         cfColor->text(), true); });
auto* afBtn = new QPushButton(QStringLiteral("歌手逐字格式"), page);
afBtn->setObjectName("applyArtistCharFormat");
connect(afBtn, &QPushButton::clicked, this, [this, cfStart, cfEnd, cfColor]{
  applyTitleCharFormatUi(true, cfStart->value(), cfEnd->value(),
                         cfColor->text(), true); });
{
  auto mkLab = [&](const char* n, const QString& t, QWidget* w) {
    auto* l = new QLabel(t, page); l->setObjectName(n);
    cfRow->addWidget(l); cfRow->addWidget(w);
  };
  mkLab("charFormatLineLabel", QStringLiteral("行号"), cfLine);
  mkLab("charFormatStartLabel", QStringLiteral("起字"), cfStart);
  mkLab("charFormatEndLabel", QStringLiteral("止字"), cfEnd);
  mkLab("charFormatColorLabel", QStringLiteral("颜色"), cfColor);
  cfRow->addWidget(colorpalette::makeForHex(
      page, QStringLiteral("charFormatColorPalette"), cfColor,
      uiTr(QStringLiteral("qt.paletteCustom"))));
}
cfRow->addWidget(cfBtn); cfRow->addWidget(lfBtn);
cfRow->addWidget(tfBtn); cfRow->addWidget(afBtn);
cfRow->addStretch();
cfLayout->addLayout(cfRow);
// 逐字格式补全（0.4.0）：斜体/字号倍率/字体与颜色粗体同行生效
auto* cfRow2 = new QHBoxLayout();
auto* cfBold = new QCheckBox(QStringLiteral("粗体"), page);
cfBold->setObjectName("charFormatBold"); cfBold->setChecked(true);
auto* cfItalic = new QCheckBox(QStringLiteral("斜体"), page);
cfItalic->setObjectName("charFormatItalic");
// 审计5：字号绝对口径（720高基准）下拉+滑杆+数字框，内部换算倍率
auto* cfScale = new QDoubleSpinBox(page);
cfScale->setObjectName("charFormatScale");
cfScale->setRange(12, 400); cfScale->setSingleStep(1);
cfScale->setValue(zhBaseSize_);
cfScale->setMaximumWidth(140);
auto* cfSizeCombo = new QComboBox(page);
cfSizeCombo->setObjectName(QStringLiteral("charFormatSizeCombo"));
fontcombo::fillSizes(cfSizeCombo, zhBaseSize_);
auto* cfSizeSlider = new QSlider(Qt::Horizontal, page);
cfSizeSlider->setObjectName(QStringLiteral("charFormatSizeSlider"));
cfSizeSlider->setRange(12, 400);
cfSizeSlider->setValue((int)zhBaseSize_);
cfSizeSlider->setMinimumWidth(120);
connect(cfSizeCombo, &QComboBox::activated, this,
        [cfSizeCombo, cfScale](int i) {
          cfScale->setValue(cfSizeCombo->itemData(i).toDouble());
        });
connect(cfSizeSlider, &QSlider::valueChanged, this,
        [cfScale](int v) { cfScale->setValue(v); });
connect(cfScale, &QDoubleSpinBox::valueChanged, this,
        [cfSizeCombo, cfSizeSlider](double v) {
          fontcombo::fillSizes(cfSizeCombo, v);
          QSignalBlocker block(cfSizeSlider);
          cfSizeSlider->setValue((int)std::lround(v));
        });
auto* cfFont = new QLineEdit(page);
cfFont->setObjectName("charFormatFont");
cfFont->setPlaceholderText(QStringLiteral("逐字字体（空=继承）"));
// 审计5：逐字字体下拉可选（系统枚举/自身预览/拖动条/首次全显）
auto* cfFontCombo = new QComboBox(page);
cfFontCombo->setObjectName(QStringLiteral("charFormatFontCombo"));
fontcombo::setupView(cfFontCombo,
                     QStringLiteral("charFormatFontComboView"));
fontcombo::fillFamilies(cfFontCombo, systemFontFamilies(), QString(),
                        uiTr(QStringLiteral("qt.fontInherit")));
{
  auto* filter = new fontcombo::PopupFilter();
  filter->setParent(cfFontCombo);
  filter->onShow = [this, cfFontCombo, cfFont] {
    refreshSystemFontFamilies();
    fontcombo::fillFamilies(cfFontCombo, systemFontFamilies(),
                            cfFont->text().trimmed(),
                            uiTr(QStringLiteral("qt.fontInherit")));
  };
  cfFontCombo->view()->window()->installEventFilter(filter);
  cfFontCombo->view()->installEventFilter(filter);
}
connect(cfFontCombo, &QComboBox::activated, this,
        [cfFontCombo, cfFont](int i) {
          cfFont->setText(cfFontCombo->itemData(i).toString());
        });
connect(cfFont, &QLineEdit::textChanged, this,
        [cfFontCombo](const QString& t) {
          fontcombo::syncFamily(cfFontCombo, t.trimmed());
        });
auto* cfFullBtn = new QPushButton(QStringLiteral("应用逐字全格式"), page);
cfFullBtn->setObjectName("applyCharFormatFull");
connect(cfFullBtn, &QPushButton::clicked, this,
        [this, cfLine, cfStart, cfEnd, cfColor, cfBold, cfItalic, cfScale,
         cfFont] {
          lyriccore::CharFormat cf;
          if (!cfColor->text().trimmed().isEmpty())
            cf.colorHex = cfColor->text().trimmed().toUtf8().toStdString();
          cf.bold = cfBold->isChecked();
          cf.italic = cfItalic->isChecked();
          if (zhBaseSize_ > 0 &&
              std::abs(cfScale->value() - zhBaseSize_) > 0.01)
            cf.sizeScale = cfScale->value() / zhBaseSize_;
          if (!cfFont->text().trimmed().isEmpty()) {
            const QString in = cfFont->text().trimmed();
            cf.fontFamily =
                systemFontFamilies().contains(in)
                    ? in.toStdString()
                    : lyriccore::fontFamilyFromDisplay(
                          in.toStdString());
          }
          if (lyriccore::applyCharFormat(song_, sectionList_->currentRow(),
                                         cfLine->value(), cfStart->value(),
                                         cfEnd->value(), cf)) {
            repaginate();
            showStatus(QStringLiteral("逐字格式已应用（颜色/粗斜/字号/字体）。"));
          }
        });
auto* cfStyleLabel = new QLabel(QStringLiteral("粗体 / 斜体"), page);
cfStyleLabel->setObjectName("charFormatStyleLabel");
cfRow2->addWidget(cfStyleLabel);
cfRow2->addWidget(cfBold); cfRow2->addWidget(cfItalic);
{
  auto* l = new QLabel(QStringLiteral("字号（720高基准）"), page);
  l->setObjectName("charFormatScaleLabel");
  cfRow2->addWidget(l);
}
cfRow2->addWidget(cfSizeCombo);
cfRow2->addWidget(cfSizeSlider);
cfRow2->addWidget(cfScale);
cfRow2->addStretch();
cfLayout->addLayout(cfRow2);
auto* cfRow3 = new QHBoxLayout();
{
  auto* l = new QLabel(QStringLiteral("逐字字体"), page);
  l->setObjectName("charFormatFontLabel");
  cfRow3->addWidget(l);
}
cfRow3->addWidget(cfFontCombo, 1);
cfRow3->addWidget(cfFont, 1);
cfRow3->addWidget(cfFullBtn);
cfLayout->addLayout(cfRow3);
pl->addWidget(cfGroup);

// 输出段落标签：语言可选简/繁/英/日/韩 + 背景/文字色（色块+色值）
// + 预览色块；同段落只在首现页标一次，预览与导出同步。
auto* labelGroup = new QGroupBox(QStringLiteral("段落标签"), page);
labelGroup->setObjectName("paraLabelGroup");
auto* labelLayout = new QVBoxLayout(labelGroup);
labelLayout->setSpacing(5);
auto* chip = new QLabel(page);
chip->setObjectName("labelPreviewChip");
// B路真机审计：标签语言/颜色改动刷新预览时保留当前页，
// 不跳回第一页（refreshPreview 固定回第 0 页）。
auto refreshPreviewKeepPage = [this] {
  const int keep = currentPreviewPage_;
  refreshPreview();
  if (keep > 0 && keep < (int)pages_.size()) selectPreviewPage(keep);
};
auto refreshChip = [this, chip] {
  const int r = sectionList_ ? sectionList_->currentRow() : -1;
  const std::string name =
      (r >= 0 && r < (int)song_.sections.size())
          ? song_.sections[(size_t)r].name
          : std::string();
  const auto colors = labelColorsFor(name);
  updateLabelChip(chip, name, effectiveLabelLang(), colors.first,
                  colors.second);
};
{
  auto* labRow = new QHBoxLayout();
  auto* ll = new QLabel(QStringLiteral("段落标签语言"), page);
  ll->setObjectName("labelLangLabel");
  labRow->addWidget(ll);
  auto* langCombo = new QComboBox(page);
  langCombo->setObjectName("labelLangCombo");
  langCombo->addItem(uiTr(QStringLiteral("qt.labelLangFollow")),
                     QStringLiteral("follow"));
  langCombo->addItem(QStringLiteral("简体中文"), QStringLiteral("zh-CN"));
  langCombo->addItem(QStringLiteral("繁體中文"), QStringLiteral("zh-TW"));
  langCombo->addItem(QStringLiteral("English"), QStringLiteral("en"));
  langCombo->addItem(QStringLiteral("日本語"), QStringLiteral("ja"));
  langCombo->addItem(QStringLiteral("한국어"), QStringLiteral("ko"));
  const int li = langCombo->findData(labelLang_);
  langCombo->setCurrentIndex(li >= 0 ? li : 0);
  langCombo->setMaximumWidth(200);
  connect(langCombo, &QComboBox::currentIndexChanged, this,
          [this, langCombo, refreshChip, refreshPreviewKeepPage](int i) {
            labelLang_ = langCombo->itemData(i).toString();
            refreshChip();
            refreshSectionList();
            refreshSplitPreview();
            refreshPreviewKeepPage();
            scheduleAutoSave();
          });
  labRow->addWidget(langCombo);
  auto mkSwatch = [&](const char* name, const QString& labelText,
                      QString* target) {
    auto* l = new QLabel(labelText, page);
    l->setObjectName(QString::fromUtf8(name) + QStringLiteral("Label"));
    labRow->addWidget(l);
    auto* b = new QPushButton(page);
    b->setObjectName(QString::fromUtf8(name));
    b->setFixedSize(36, 28);
    b->setToolTip(labelText + QStringLiteral("（点选色块选色）"));
    b->setStyleSheet(swatchStyle(*target));
    auto* hex = new QLineEdit(page);
    hex->setObjectName(QString::fromUtf8(name) + QStringLiteral("HexEdit"));
    hex->setText(*target);
    hex->setMaximumWidth(100);
    hex->setPlaceholderText(QStringLiteral("#rrggbb"));
    connect(b, &QPushButton::clicked, this,
            [this, b, hex, target, refreshChip, refreshPreviewKeepPage] {
              const QColor picked =
                  QColorDialog::getColor(QColor(*target), this);
              if (!picked.isValid()) return;
              *target = picked.name();
              b->setStyleSheet(swatchStyle(*target));
              QSignalBlocker block(hex);
              hex->setText(*target);
              hex->setStyleSheet(QString());
              refreshChip();
              refreshPreviewKeepPage();
              scheduleAutoSave();
            });
    auto* palette = new QComboBox(page);
    palette->setObjectName(QString::fromUtf8(name) +
                           QStringLiteral("Palette"));
    fillPaletteCombo(palette, uiTr(QStringLiteral("qt.paletteCustom")));
    syncPaletteCombo(palette, *target);
    connect(palette, &QComboBox::currentIndexChanged, this,
            [this, palette, b, hex, target, refreshChip,
             refreshPreviewKeepPage](int i) {
              QString v = palette->itemData(i).toString();
              if (v.isEmpty()) {  // 自定义取色
                const QColor picked =
                    QColorDialog::getColor(QColor(*target), this);
                if (!picked.isValid()) {
                  syncPaletteCombo(palette, *target);
                  return;
                }
                v = picked.name();
              }
              *target = v;
              b->setStyleSheet(swatchStyle(v));
              QSignalBlocker block(hex);
              hex->setText(v);
              hex->setStyleSheet(QString());
              syncPaletteCombo(palette, v);
              refreshChip();
              refreshPreviewKeepPage();
              scheduleAutoSave();
            });
    connect(hex, &QLineEdit::textChanged, this,
            [this, b, hex, palette, target, refreshChip, refreshPreviewKeepPage](const QString& t) {
              const QString v = t.trimmed();
              const QColor c(v);
              hex->setStyleSheet(
                  c.isValid() ? QString()
                              : QStringLiteral("border:1px solid #c0392b;"
                                               "border-radius:4px"));
              if (!c.isValid()) return;  // 非法色值不落状态，只红框提示
              *target = c.name();
              b->setStyleSheet(swatchStyle(*target));
              syncPaletteCombo(palette, *target);
              refreshChip();
              refreshPreviewKeepPage();
              scheduleAutoSave();
            });
    labRow->addWidget(b);
    labRow->addWidget(palette);
    labRow->addWidget(hex);
  };
  mkSwatch("labelTextSwatch", QStringLiteral("标签文字色"), &labelTextHex_);
  labRow->addStretch();
  labelLayout->addLayout(labRow);
  // 差异化配色（beta.7，用户定）：主歌/副歌/桥段/预副歌/前奏/间奏/
  // 尾声等每类不同背景色，逐类可改；预览色块/预览列表/.pro 分组色/
  // .pptx 页角标签共用同一解析。other=未知段落回退（旧单一背景色
  // 迁移到此，objectName 沿用 labelBgSwatch）。
  {
    auto* grid = new QGridLayout();
    grid->setSpacing(5);
    struct Cls { const char* id; const char* obj; const char* zh; };
    static const Cls kClasses[] = {
        {"verse", "labelClassVerse", "主歌"},
        {"prechorus", "labelClassPrechorus", "预副歌"},
        {"chorus", "labelClassChorus", "副歌"},
        {"postchorus", "labelClassPostchorus", "后副歌"},
        {"bridge", "labelClassBridge", "桥段"},
        {"intro", "labelClassIntro", "前奏"},
        {"interlude", "labelClassInterlude", "间奏"},
        {"outro", "labelClassOutro", "尾声"},
        {"rap", "labelClassRap", "说唱"},
        {"solo", "labelClassSolo", "独唱"},
        {"other", "labelBg", "其他标签背景色"},
    };
    int idx = 0;
    for (const auto& cls : kClasses) {
      const QString classId = QString::fromUtf8(cls.id);
      const QString base = QString::fromUtf8(cls.obj);
      auto* cell = new QHBoxLayout();
      auto* l = new QLabel(QString::fromUtf8(cls.zh), page);
      l->setObjectName(base + QStringLiteral("SwatchLabel"));
      cell->addWidget(l);
      auto* b = new QPushButton(page);
      b->setObjectName(base + QStringLiteral("Swatch"));
      b->setFixedSize(36, 28);
      b->setToolTip(QString::fromUtf8(cls.zh) +
                    QStringLiteral("（点选色块选色）"));
      b->setStyleSheet(swatchStyle(labelClassHexFor(classId)));
      auto* hex = new QLineEdit(page);
      hex->setObjectName(base + QStringLiteral("SwatchHexEdit"));
      hex->setText(labelClassHexFor(classId));
      hex->setMaximumWidth(92);
      hex->setPlaceholderText(QStringLiteral("#rrggbb"));
      auto* palette = new QComboBox(page);
      palette->setObjectName(base + QStringLiteral("Palette"));
      fillPaletteCombo(palette, uiTr(QStringLiteral("qt.paletteCustom")));
      syncPaletteCombo(palette, labelClassHexFor(classId));
      auto applyColor = [this, classId, b, palette, refreshChip,
                         refreshPreviewKeepPage](const QString& v) {
        labelClassHex_[classId] = v;
        if (classId == QStringLiteral("other")) labelBgHex_ = v;
        b->setStyleSheet(swatchStyle(v));
        syncPaletteCombo(palette, v);
        refreshChip();
        refreshPreviewKeepPage();
        scheduleAutoSave();
      };
      connect(palette, &QComboBox::currentIndexChanged, this,
              [this, classId, palette, hex, applyColor](int i) {
                QString v = palette->itemData(i).toString();
                if (v.isEmpty()) {  // 自定义取色
                  const QColor picked = QColorDialog::getColor(
                      QColor(labelClassHexFor(classId)), this);
                  if (!picked.isValid()) {
                    syncPaletteCombo(palette, labelClassHexFor(classId));
                    return;
                  }
                  v = picked.name();
                }
                QSignalBlocker block(hex);
                hex->setText(v);
                hex->setStyleSheet(QString());
                applyColor(v);
              });
      connect(b, &QPushButton::clicked, this,
              [this, classId, hex, applyColor] {
                const QColor picked =
                    QColorDialog::getColor(QColor(labelClassHexFor(classId)),
                                           this);
                if (!picked.isValid()) return;
                QSignalBlocker block(hex);
                hex->setText(picked.name());
                hex->setStyleSheet(QString());
                applyColor(picked.name());
              });
      connect(hex, &QLineEdit::textChanged, this,
              [hex, applyColor](const QString& t) {
                const QColor c(t.trimmed());
                hex->setStyleSheet(
                    c.isValid()
                        ? QString()
                        : QStringLiteral("border:1px solid #c0392b;"
                                         "border-radius:4px"));
                if (!c.isValid()) return;
                applyColor(c.name());
              });
      cell->addWidget(b);
      cell->addWidget(palette);
      cell->addWidget(hex);
      cell->addStretch();
      grid->addLayout(cell, idx / 2, idx % 2);
      ++idx;
    }
    labelLayout->addLayout(grid);
    // 分组快捷键下拉（beta.7）：每类可选默认/无/A–Z，不再只能在
    // 高级设置手填「段落名=A」。按类存键（verse/chorus/…/other），
    // 导出时段落名无论中英都命中；高级设置文本表仍可改逐段名键。
    auto* hkLabel = new QLabel(QStringLiteral("分组快捷键"), page);
    hkLabel->setObjectName(QStringLiteral("labelHotKeysLabel"));
    labelLayout->addWidget(hkLabel);
    auto* hkGrid = new QGridLayout();
    hkGrid->setSpacing(5);
    static const struct { const char* id; const char* obj; const char* zh;
                          const char* def; } kHotKeys[] = {
        {"verse", "labelClassVerse", "主歌", "A"},
        {"prechorus", "labelClassPrechorus", "预副歌", "P"},
        {"chorus", "labelClassChorus", "副歌", "C"},
        {"postchorus", "labelClassPostchorus", "后副歌", "T"},
        {"bridge", "labelClassBridge", "桥段", "B"},
        {"intro", "labelClassIntro", "前奏", "I"},
        {"interlude", "labelClassInterlude", "间奏", "N"},
        {"outro", "labelClassOutro", "尾声", "O"},
        {"rap", "labelClassRap", "说唱", "R"},
        {"solo", "labelClassSolo", "独唱", "L"},
        {"other", "labelBg", "其他", ""},
    };
    int hi = 0;
    for (const auto& hk : kHotKeys) {
      const QString classId = QString::fromUtf8(hk.id);
      auto* cell = new QHBoxLayout();
      auto* l = new QLabel(QString::fromUtf8(hk.zh), page);
      l->setObjectName(QString::fromUtf8(hk.obj) +
                       QStringLiteral("HotKeyLabel"));
      cell->addWidget(l);
      auto* combo = new QComboBox(page);
      combo->setObjectName(QString::fromUtf8(hk.obj) +
                           QStringLiteral("HotKey"));
      combo->addItem(
          hk.def[0] ? uiTr(QStringLiteral("qt.hotKeyDefault"))
                          .arg(QString::fromUtf8(hk.def))
                    : uiTr(QStringLiteral("qt.hotKeyDefaultNone")),
          QString());
      combo->addItem(uiTr(QStringLiteral("qt.hotKeyNone")),
                     QStringLiteral("none"));
      for (char c = 'A'; c <= 'Z'; ++c)
        combo->addItem(QString(QChar(c)), QString(QChar(c)));
      combo->setMaximumWidth(150);
      if (auto* v = adv_.labelHotKeys.find(hk.id);
          v && v->isString()) {
        const int i = combo->findData(
            QString::fromUtf8(v->stringValue).toUpper() ==
                    QStringLiteral("NONE")
                ? QStringLiteral("none")
                : QString::fromUtf8(v->stringValue).toUpper());
        if (i >= 0) combo->setCurrentIndex(i);
      }
      connect(combo, &QComboBox::currentIndexChanged, this,
              [this, classId, combo](int i) {
                const QString v = combo->itemData(i).toString();
                auto& obj = adv_.labelHotKeys.objectValue;
                obj.erase(std::remove_if(
                              obj.begin(), obj.end(),
                              [&](const auto& kv) {
                                return kv.first ==
                                       classId.toStdString();
                              }),
                          obj.end());
                if (!v.isEmpty())
                  adv_.labelHotKeys.set(
                      classId.toStdString(),
                      lyriccore::JsonValue(v.toStdString()));
                scheduleAutoSave();
              });
      cell->addWidget(combo);
      cell->addStretch();
      hkGrid->addLayout(cell, hi / 3, hi % 3);
      ++hi;
    }
    labelLayout->addLayout(hkGrid);
    // 快捷键冲突明示（beta.8 P1）：重复字母点名类别，说明导出改派
    auto* hkConflict = new QLabel(page);
    hkConflict->setObjectName(QStringLiteral("labelHotKeyConflict"));
    hkConflict->setWordWrap(true);
    hkConflict->setStyleSheet(QStringLiteral("color:#e65100;font-weight:bold"));
    labelLayout->addWidget(hkConflict);
    auto refreshHkConflict = [this, hkConflict] {
      static const struct { const char* id; const char* key; const char* def; }
          kCls[] = {{"verse","qt.labelClassVerse","A"},
                    {"prechorus","qt.labelClassPrechorus","P"},
                    {"chorus","qt.labelClassChorus","C"},
                    {"postchorus","qt.labelClassPostchorus","T"},
                    {"bridge","qt.labelClassBridge","B"},
                    {"intro","qt.labelClassIntro","I"},
                    {"interlude","qt.labelClassInterlude","N"},
                    {"outro","qt.labelClassOutro","O"},
                    {"rap","qt.labelClassRap","R"},
                    {"solo","qt.labelClassSolo","L"},
                    {"other","qt.labelBgLabel",""}};
      QMap<QString, QStringList> byKey;
      for (const auto& c : kCls) {
        QString key = QString::fromUtf8(c.def);
        if (auto* v = adv_.labelHotKeys.find(c.id); v && v->isString()) {
          const QString s = QString::fromUtf8(v->stringValue).toUpper();
          key = (s == QStringLiteral("NONE") || s == QStringLiteral("-"))
                    ? QString() : s.left(1);
        }
        if (!key.isEmpty())
          byKey[key] << uiTr(QLatin1String(c.key));
      }
      QStringList parts;
      for (auto it = byKey.begin(); it != byKey.end(); ++it)
        if (it.value().size() > 1)
          parts << uiTr(QStringLiteral("qt.hotKeyConflictItem"))
                       .arg(it.key(), it.value().join(QStringLiteral("/")));
      hkConflict->setText(
          parts.isEmpty()
              ? QString()
              : uiTr(QStringLiteral("qt.hotKeyConflict"))
                    .arg(parts.join(QStringLiteral("；"))));
      hkConflict->setVisible(!parts.isEmpty());
    };
    // 任一下拉变化后刷新（连接在下方统一补挂）
    for (const char* obj : {"labelClassVerseHotKey","labelClassPrechorusHotKey",
                            "labelClassChorusHotKey","labelClassPostchorusHotKey",
                            "labelClassBridgeHotKey","labelClassIntroHotKey",
                            "labelClassInterludeHotKey","labelClassOutroHotKey",
                            "labelClassRapHotKey","labelClassSoloHotKey",
                            "labelBgHotKey"})
      if (auto* combo = page->findChild<QComboBox*>(QLatin1String(obj)))
        connect(combo, &QComboBox::currentIndexChanged, hkConflict,
                [refreshHkConflict](int) { refreshHkConflict(); });
    refreshHkConflict();
  }
  auto* chipRow = new QHBoxLayout();
  auto* chipLabel = new QLabel(QStringLiteral("标签预览"), page);
  chipLabel->setObjectName("labelPreviewLabel");
  chipRow->addWidget(chipLabel);
  chipRow->addWidget(chip);
  auto* onceNote = new QLabel(QStringLiteral(
      "同段落连续多页只在首现页标一次；非连续复现（如副歌再现）会再标。"
      "标签作分组标记，不上屏歌词。"), page);
  onceNote->setObjectName("labelOnceNote");
  onceNote->setWordWrap(true);
  chipRow->addWidget(onceNote, 1);
  labelLayout->addLayout(chipRow);
}
pl->addWidget(labelGroup);

// 本段落下一句提示：开关/自定义文本（段末页）/字号/颜色/位置
auto* nxGroup = new QGroupBox(QStringLiteral("下一句提示"), page);
nxGroup->setObjectName("paraNextLineGroup");
auto* nxLayout = new QVBoxLayout(nxGroup);
QLineEdit* nxEditPtr = nullptr;
QComboBox* nxModePtr = nullptr;
{
  // 审计6：下一句一行溢出窗口（1024宽「位置」够不着）改网格
  // 自适应换行：控件按序进 4 列网格，位置下拉在第二行可达。
  auto* nxRow = new QGridLayout();
  nxRow->setSpacing(6);
  int nxCol = 0, nxGridRow = 0;
  auto addNx = [&](QWidget* w, int span = 1) {
    if (nxCol + span > 4) { nxCol = 0; ++nxGridRow; }
    nxRow->addWidget(w, nxGridRow, nxCol, 1, span);
    nxCol += span;
  };
  auto* nxCheck = new QCheckBox(QStringLiteral("显示下一句"), page);
  nxCheck->setObjectName("nextLineCheck");
  if (auto* v = adv_.extra.find("tqQtNextLine"); v && v->isBool())
    nxCheck->setChecked(v->boolValue);
  connect(nxCheck, &QCheckBox::toggled, this, [this](bool on) {
    adv_.extra.set("tqQtNextLine", lyriccore::JsonValue(on));
    refreshPreview();
    scheduleAutoSave();
  });
  addNx(nxCheck);
  // 段末下一句三档（beta.7）：显示下一段首句/不显示/自定义文本，
  // 按段落名存 tqQtNextLineMode；旧设置只有自定义文本时回填 custom。
  auto* nxModeLabel = new QLabel(QStringLiteral("段末下一句"), page);
  nxModeLabel->setObjectName("nextLineModeLabel");
  addNx(nxModeLabel);
  auto* nxMode = new QComboBox(page);
  nxMode->setObjectName("nextLineModeCombo");
  nxMode->addItem(QStringLiteral("显示下一段首句"), QStringLiteral("auto"));
  nxMode->addItem(QStringLiteral("不显示"), QStringLiteral("none"));
  nxMode->addItem(QStringLiteral("自定义文本"), QStringLiteral("custom"));
  nxMode->setMaximumWidth(190);
  connect(nxMode, &QComboBox::currentIndexChanged, this,
          [this, nxMode](int i) {
            const int row = sectionList_ ? sectionList_->currentRow() : -1;
            if (row < 0 || row >= (int)song_.sections.size()) return;
            auto* obj = adv_.extra.find("tqQtNextLineMode");
            if (!obj) {
              adv_.extra.set("tqQtNextLineMode",
                             lyriccore::JsonValue::makeObject());
              obj = adv_.extra.find("tqQtNextLineMode");
            }
            obj->set(song_.sections[(size_t)row].name,
                     lyriccore::JsonValue(
                         nxMode->itemData(i).toString().toStdString()));
            // beta.8 P0：此前 lambda 按值捕获尚未赋值的 nxEditPtr
            // (nullptr)，切自定义输入框永远禁用；改按名查找。
            if (auto* edit = findChild<QLineEdit*>(
                    QStringLiteral("nextLineEdit")))
              edit->setEnabled(nxMode->itemData(i).toString() ==
                               QStringLiteral("custom"));
            refreshPreview();
            scheduleAutoSave();
          });
  nxModePtr = nxMode;
  addNx(nxMode);
  auto* nxLabel = new QLabel(QStringLiteral("本段下一句"), page);
  nxLabel->setObjectName("nextLineLabel");
  addNx(nxLabel);
  auto* nxEdit = new QLineEdit(page);
  nxEditPtr = nxEdit;
  nxEdit->setObjectName("nextLineEdit");
  nxEdit->setPlaceholderText(
      QStringLiteral("段末页自定义，留空自动取下一页首行"));
  nxEdit->setMaximumWidth(320);
  connect(nxEdit, &QLineEdit::editingFinished, this, [this, nxEdit] {
    const int row = sectionList_ ? sectionList_->currentRow() : -1;
    if (row < 0 || row >= (int)song_.sections.size()) return;
    auto* obj = adv_.extra.find("tqQtNextLineCustom");
    if (!obj) {
      adv_.extra.set("tqQtNextLineCustom",
                     lyriccore::JsonValue::makeObject());
      obj = adv_.extra.find("tqQtNextLineCustom");
    }
    obj->set(song_.sections[(size_t)row].name,
             lyriccore::JsonValue(nxEdit->text().toUtf8().toStdString()));
    refreshPreview();
    scheduleAutoSave();
  });
  addNx(nxEdit, 2);
  auto* nxSizeLabel = new QLabel(QStringLiteral("字号"), page);
  nxSizeLabel->setObjectName("nextLineSizeLabel");
  addNx(nxSizeLabel);
  auto* nxSize = new QSpinBox(page);
  nxSize->setObjectName("nextLineSizeSpin");
  nxSize->setRange(12, 96);
  nxSize->setValue(36);
  if (auto* v = adv_.extra.find("tqQtNextLineSize"); v && v->isNumber())
    nxSize->setValue((int)v->numberValue);
  nxSize->setMaximumWidth(110);
  connect(nxSize, &QSpinBox::valueChanged, this, [this](int v) {
    adv_.extra.set("tqQtNextLineSize", lyriccore::JsonValue(v));
    refreshPreview();
    scheduleAutoSave();
  });
  addNx(nxSize);
  auto* nxColorLabel = new QLabel(QStringLiteral("颜色"), page);
  nxColorLabel->setObjectName("nextLineColorLabel");
  addNx(nxColorLabel);
  auto* nxColor = new QPushButton(page);
  nxColor->setObjectName("nextLineColorSwatch");
  nxColor->setFixedSize(36, 28);
  nxColor->setToolTip(QStringLiteral("下一句颜色（点选色块选色）"));
  QString cur = QStringLiteral("#bbbbbb");
  if (auto* v = adv_.extra.find("tqQtNextLineColor");
      v && v->isString() && !v->stringValue.empty())
    cur = QString::fromUtf8(v->stringValue);
  nxColor->setStyleSheet(swatchStyle(cur));
  connect(nxColor, &QPushButton::clicked, this, [this, nxColor] {
    QString curHex = QStringLiteral("#bbbbbb");
    if (auto* v = adv_.extra.find("tqQtNextLineColor");
        v && v->isString() && !v->stringValue.empty())
      curHex = QString::fromUtf8(v->stringValue);
    const QColor picked = QColorDialog::getColor(QColor(curHex), this);
    if (!picked.isValid()) return;
    adv_.extra.set("tqQtNextLineColor",
                   lyriccore::JsonValue(picked.name().toStdString()));
    nxColor->setStyleSheet(swatchStyle(picked.name()));
    if (auto* hex = findChild<QLineEdit*>(
            QStringLiteral("nextLineColorHexEdit"))) {
      QSignalBlocker block(hex);
      hex->setText(picked.name());
    }
    if (auto* pal = findChild<QComboBox*>(
            QStringLiteral("nextLineColorPalette")))
      colorpalette::sync(pal, picked.name());
    refreshPreview();
    scheduleAutoSave();
  });
  addNx(nxColor);
  auto* nxColorHex = new QLineEdit(page);
  nxColorHex->setObjectName("nextLineColorHexEdit");
  nxColorHex->setText(cur);
  nxColorHex->setMaximumWidth(92);
  nxColorHex->setPlaceholderText(QStringLiteral("#rrggbb"));
  connect(nxColorHex, &QLineEdit::textChanged, this,
          [this, nxColor, nxColorHex](const QString& t) {
            const QColor c(t.trimmed());
            nxColorHex->setStyleSheet(
                c.isValid() ? QString()
                            : QStringLiteral("border:1px solid #c0392b;"
                                             "border-radius:4px"));
            if (!c.isValid()) return;
            adv_.extra.set("tqQtNextLineColor",
                           lyriccore::JsonValue(c.name().toStdString()));
            nxColor->setStyleSheet(swatchStyle(c.name()));
            refreshPreview();
            scheduleAutoSave();
          });
  addNx(nxColorHex);
  addNx(colorpalette::makeForHex(
      page, QStringLiteral("nextLineColorPalette"), nxColorHex,
      uiTr(QStringLiteral("qt.paletteCustom"))));
  auto* nxStrokeFollow = new QCheckBox(
      uiTr(QStringLiteral("qt.nextLineStrokeFollow")), page);
  nxStrokeFollow->setObjectName("nextLineStrokeFollowCheck");
  nxStrokeFollow->setChecked(true);
  if (auto* v = adv_.extra.find("tqQtNextLineStrokeFollow");
      v && v->isBool())
    nxStrokeFollow->setChecked(v->boolValue);
  connect(nxStrokeFollow, &QCheckBox::toggled, this, [this](bool on) {
    adv_.extra.set("tqQtNextLineStrokeFollow", lyriccore::JsonValue(on));
    refreshPreview();
    scheduleAutoSave();
  });
  addNx(nxStrokeFollow);
  auto* nxPosLabel = new QLabel(QStringLiteral("位置"), page);
  nxPosLabel->setObjectName("nextLinePosLabel");
  addNx(nxPosLabel);
  auto* nxPos = new QComboBox(page);
  nxPos->setObjectName("nextLinePosCombo");
  nxPos->addItem(QStringLiteral("底部居中"), QStringLiteral("bottom"));
  nxPos->addItem(QStringLiteral("顶部居中"), QStringLiteral("top"));
  nxPos->addItem(QStringLiteral("左下"), QStringLiteral("bottom-left"));
  nxPos->addItem(QStringLiteral("右下"), QStringLiteral("bottom-right"));
  nxPos->addItem(QStringLiteral("左上"), QStringLiteral("top-left"));
  nxPos->addItem(QStringLiteral("右上"), QStringLiteral("top-right"));
  if (auto* v = adv_.extra.find("tqQtNextLinePos");
      v && v->isString()) {
    const int idx = nxPos->findData(QString::fromUtf8(
        lyriccore::normalizeNextLinePos(v->stringValue)));
    if (idx >= 0) nxPos->setCurrentIndex(idx);
  }
  nxPos->setMaximumWidth(170);
  connect(nxPos, &QComboBox::currentIndexChanged, this,
          [this, nxPos](int i) {
            adv_.extra.set(
                "tqQtNextLinePos",
                lyriccore::JsonValue(
                    nxPos->itemData(i).toString().toStdString()));
            refreshPreview();
            scheduleAutoSave();
          });
  addNx(nxPos);
  nxLayout->addLayout(nxRow);
}
pl->addWidget(nxGroup);
// 选中段落变化：段落名/下一句自定义回填（C④次要：此前不回填，
// 用户看不到已存下一句、误以为没存）+ 标签预览色块跟随。
connect(sectionList_, &QListWidget::currentRowChanged, this,
        [this, nameEdit, nxEditPtr, nxModePtr, refreshChip](int r) {
          if (r >= 0 && r < (int)song_.sections.size()) {
            const std::string& secName = song_.sections[(size_t)r].name;
            QSignalBlocker blockName(nameEdit);
            nameEdit->setText(QString::fromUtf8(secName));
            QString custom;
            if (auto* obj = adv_.extra.find("tqQtNextLineCustom");
                obj && obj->isObject())
              if (auto* v = obj->find(secName); v && v->isString())
                custom = QString::fromUtf8(v->stringValue);
            QSignalBlocker blockNx(nxEditPtr);
            nxEditPtr->setText(custom);
            QString mode = custom.isEmpty() ? QStringLiteral("auto")
                                            : QStringLiteral("custom");
            if (auto* obj = adv_.extra.find("tqQtNextLineMode");
                obj && obj->isObject())
              if (auto* v = obj->find(secName); v && v->isString())
                mode = QString::fromUtf8(v->stringValue);
            if (nxModePtr) {
              QSignalBlocker blockMode(nxModePtr);
              const int mi = nxModePtr->findData(mode);
              nxModePtr->setCurrentIndex(mi >= 0 ? mi : 0);
            }
            nxEditPtr->setEnabled(mode == QStringLiteral("custom"));
          }
          refreshChip();
          // B路真机审计：禁用态即时跟随选择，不等 600ms 定时器
          // （此前选段落后立刻点改名/上移，按钮仍禁用、点击无反应）。
          refreshControlStates();
        });
refreshChip();
return page;
}

void MainWindow::refreshSectionList() {
if (!sectionList_) return;
const int keepRow = sectionList_->currentRow();
{
  QSignalBlocker block(sectionList_);
  sectionList_->clear();
  std::string prevName;
  for (const auto& sec : song_.sections) {
    const QString secName = sec.name.empty()
        ? uiTr(QStringLiteral("qt.noSectionName"))
        : QString::fromUtf8(sec.name);
    QString text = secName + uiTr(QStringLiteral("qt.sectionLines"))
        .replace(QStringLiteral("%1"),
                 QString::number(static_cast<int>(sec.lines.size())));
    // 输出标签预览：本地化名与原名不同时附注；与上一段同名连续时
    // 明示标签不重复标（只标首现）。
    if (!sec.name.empty() && sec.name == prevName) {
      text += uiTr(QStringLiteral("qt.sectionLabelNoRepeat"));
    } else if (!sec.name.empty()) {
      const QString localized = QString::fromUtf8(
          lyriccore::localizedSectionLabel(
              sec.name, effectiveLabelLang().toStdString()));
      if (!localized.isEmpty() && localized != secName)
        text += uiTr(QStringLiteral("qt.sectionLabelTag")).arg(localized);
    }
    prevName = sec.name;
    sectionList_->addItem(text);
  }
  if (keepRow >= 0 && keepRow < sectionList_->count())
    sectionList_->setCurrentRow(keepRow);
}
// 标签预览色块跟随当前段落/语言/颜色。
if (auto* chip = findChild<QLabel*>(QStringLiteral("labelPreviewChip"))) {
  const int r = sectionList_->currentRow();
  const std::string name =
      (r >= 0 && r < (int)song_.sections.size())
          ? song_.sections[(size_t)r].name
          : std::string();
  const auto colors = labelColorsFor(name);
  updateLabelChip(chip, name, effectiveLabelLang(), colors.first,
                  colors.second);
}
// 导入管线只调 refreshSectionList 不调拆页刷新：此处顺带刷新拆页
// 实时预览，避免导入后拆页页仍显示「尚未导入歌词」空状态。
refreshSplitPreview();
}

bool MainWindow::renameSection(int idx, const QString& name) {
if (idx < 0 || idx >= sectionCount()) { setErrorKey(QStringLiteral("qt.selectSection")); return false; }
const std::string oldName = song_.sections[idx].name;
const std::string newName = name.trimmed().toUtf8().toStdString();
song_.sections[idx].name = newName;
// 下一句自定义以段落名为键：改名同步迁移，不留孤儿（C④次要）。
if (oldName != newName) {
  if (auto* obj = adv_.extra.find("tqQtNextLineCustom");
      obj && obj->isObject()) {
    if (auto* v = obj->find(oldName); v && v->isString()) {
      const std::string custom = v->stringValue;
      obj->set(newName, lyriccore::JsonValue(custom));
    }
  }
  if (auto* obj = adv_.extra.find("tqQtNextLineMode");
      obj && obj->isObject()) {
    if (auto* v = obj->find(oldName); v && v->isString())
      obj->set(newName, lyriccore::JsonValue(v->stringValue));
  }
}
return repaginate();
}
bool MainWindow::moveSection(int idx, int delta) {
const int to = idx + delta;
if (idx < 0 || idx >= sectionCount() || to < 0 || to >= sectionCount()) return false;
std::swap(song_.sections[idx], song_.sections[to]);
const bool ok = repaginate();
if (sectionList_) sectionList_->setCurrentRow(to);
return ok;
}
bool MainWindow::removeSection(int idx) {
if (idx < 0 || idx >= sectionCount()) { setErrorKey(QStringLiteral("qt.selectSection")); return false; }
song_.sections.erase(song_.sections.begin() + idx);
return repaginate();
}
bool MainWindow::addSection(const QString& name) {
lyriccore::Section sec;
sec.name = name.trimmed().isEmpty() ? std::string("主歌")
                                   : name.trimmed().toUtf8().toStdString();
song_.sections.push_back(sec);
return repaginate();
}
bool MainWindow::setSectionFormat(int idx, int alignment, double lineHeight) {
if (idx < 0 || idx >= sectionCount()) { setErrorKey(QStringLiteral("qt.selectSection")); return false; }
song_.sections[idx].format.customized = true;
song_.sections[idx].format.alignment = alignment;
song_.sections[idx].format.lineHeightMultiple = lineHeight;
return repaginate();
}

bool MainWindow::applyCharFormatUi(int s, int l, int start, int end,
                                   const QString& colorHex, bool bold) {
  lyriccore::CharFormat cf;
  if (!colorHex.trimmed().isEmpty())
    cf.colorHex = colorHex.trimmed().toUtf8().toStdString();
  cf.bold = bold;
  if (!lyriccore::applyCharFormat(song_, s, l, start, end, cf)) {
    setErrorKey(QStringLiteral("qt.charFormatFailed"));
    return false;
  }
  refreshPreview();
  showStatusKey(QStringLiteral("qt.charFormatApplied"));
  return true;
}
bool MainWindow::applyLineFormatUi(int s, int l, const QString& colorHex,
                                   bool bold) {
  lyriccore::CharFormat cf;
  if (!colorHex.trimmed().isEmpty())
    cf.colorHex = colorHex.trimmed().toUtf8().toStdString();
  cf.bold = bold;
  if (!lyriccore::applyLineFormat(song_, s, l, cf)) {
    setErrorKey(QStringLiteral("qt.lineFormatFailed"));
    return false;
  }
  refreshPreview();
  showStatusKey(QStringLiteral("qt.lineFormatApplied"));
  return true;
}
bool MainWindow::applyTitleCharFormatUi(bool artist, int start, int end,
                                        const QString& colorHex, bool bold) {
  // 入口在段落页逐字行；歌名/歌手以输入框当前值为准同步进 song_
  song_.title = titleEdit_->text().toUtf8().toStdString();
  song_.artist = artistEdit_->text().toUtf8().toStdString();
  lyriccore::CharFormat cf;
  if (!colorHex.trimmed().isEmpty())
    cf.colorHex = colorHex.trimmed().toUtf8().toStdString();
  cf.bold = bold;
  if (!lyriccore::applyTitleCharFormat(song_, artist, start, end, cf)) {
    setErrorKey(QStringLiteral("qt.charFormatFailed"));
    return false;
  }
  if (!song_.sections.empty()) repaginate(); else refreshPreview();
  showStatusKey(QStringLiteral("qt.charFormatApplied"));
  return true;
}
QString MainWindow::charFormatSummary() const {
  QStringList parts;
  for (const auto& [text, fmts] :
       {std::pair{song_.title, song_.titleCharFormats},
        std::pair{song_.artist, song_.artistCharFormats}}) {
    lyriccore::Line ln; ln.text = text; ln.charFormats = fmts;
    for (auto& run : lyriccore::formatRuns(ln))
      if (run.format && run.format->colorHex)
        parts << QStringLiteral("%1:%2").arg(QString::fromUtf8(run.text),
            QString::fromUtf8(*run.format->colorHex));
  }
  for (size_t s = 0; s < song_.sections.size(); ++s)
    for (size_t l = 0; l < song_.sections[s].lines.size(); ++l)
      for (auto& run : lyriccore::formatRuns(song_.sections[s].lines[l]))
        if (run.format && run.format->colorHex)
          parts << QStringLiteral("%1:%2").arg(QString::fromUtf8(run.text),
              QString::fromUtf8(*run.format->colorHex));
  return parts.join(QStringLiteral(";"));
}
