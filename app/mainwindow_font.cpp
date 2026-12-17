// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include "lyriccore/font_names.hpp"
#include <QCheckBox>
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

QWidget* MainWindow::buildFontPage(QWidget* stack) {
// 字体页（1.1.1 重排）：分组表单、每控件有标签、颜色带色块选择器、
// 控件合理宽度不拉满、改动实时预览。
auto* page = new QWidget(stack); auto* pl = new QVBoxLayout(page);
fontCombo_ = new QComboBox(page); fontCombo_->setObjectName("fontCombo");
fontCombo_->setEditable(true);
fontCombo_->setMaximumWidth(420);
for (const QString& fam : systemFontFamilies())
  fontCombo_->addItem(QString::fromUtf8(
      lyriccore::fontDisplayName(fam.toUtf8().toStdString())), fam);
fontCombo_->setCurrentText(QString::fromUtf8(
    lyriccore::fontDisplayName(fontFamily_.toUtf8().toStdString())));
fontHint_ = new QLabel(page); fontHint_->setObjectName("fontHint"); fontHint_->setWordWrap(true);
zhSizeSpin_ = new QDoubleSpinBox(page); zhSizeSpin_->setObjectName("zhSizeSpin");
zhSizeSpin_->setRange(20, 200); zhSizeSpin_->setValue(zhBaseSize_);
zhSizeSpin_->setMaximumWidth(180);
connect(fontCombo_, &QComboBox::currentTextChanged, this,
        [this](const QString& t){ setFontFamily(t); refreshFontPreview(); });
connect(zhSizeSpin_, &QDoubleSpinBox::valueChanged, this,
        [this](double v){ setZhBaseSize(v); refreshFontPreview(); });
auto* fontGroup = new QGroupBox(QStringLiteral("字体"), page);
fontGroup->setObjectName("fontGroupFamily");
auto* fontForm = new QFormLayout(fontGroup);
auto* fontLabel = new QLabel(QStringLiteral("字体（系统枚举）"), page);
fontLabel->setObjectName("fontLabel");
fontForm->addRow(fontLabel, fontCombo_);
fontForm->addRow(QString(), fontHint_);
auto* zhSizeLabel = new QLabel(QStringLiteral("歌词字号（720 高基准）"), page);
zhSizeLabel->setObjectName("zhSizeLabel");
fontForm->addRow(zhSizeLabel, zhSizeSpin_);
pl->addWidget(fontGroup);

auto* styleGroup = new QGroupBox(QStringLiteral("文字样式"), page);
styleGroup->setObjectName("fontGroupStyle");
auto* styleForm = new QFormLayout(styleGroup);
auto* colorEdit = new QLineEdit(page); colorEdit->setObjectName("textColorEdit");
colorEdit->setText(textColorHex_);
colorEdit->setMaximumWidth(140);
colorEdit->setPlaceholderText(QStringLiteral("文字颜色 #rrggbb"));
auto* swatch = new QPushButton(page);
swatch->setObjectName("textColorSwatch");
swatch->setFixedSize(36, 28);
swatch->setToolTip(QStringLiteral("文字颜色"));
auto* colorRow = new QHBoxLayout();
colorRow->addWidget(swatch); colorRow->addWidget(colorEdit);
colorRow->addStretch();
connect(swatch, &QPushButton::clicked, this, [this, colorEdit] {
  const QColor picked = QColorDialog::getColor(
      QColor(textColorHex_), this, uiTr(QStringLiteral("qt.fontColorLabel")));
  if (picked.isValid()) colorEdit->setText(picked.name());
});
connect(colorEdit, &QLineEdit::textChanged, this,
        [this](const QString& t){
          textColorHex_ = t.trimmed(); fontPageTouched_ = true;
          refreshFontPreview();
        });
auto* colorLabel = new QLabel(QStringLiteral("文字颜色"), page);
colorLabel->setObjectName("textColorLabel");
styleForm->addRow(colorLabel, colorRow);
auto* boldCheck = new QCheckBox(QStringLiteral("粗体"), page);
boldCheck->setObjectName("boldCheck"); boldCheck->setChecked(bold_);
connect(boldCheck, &QCheckBox::toggled, this,
        [this](bool on){ bold_ = on; fontPageTouched_ = true; refreshFontPreview(); });
auto* italicCheck = new QCheckBox(QStringLiteral("斜体"), page);
italicCheck->setObjectName("italicCheck"); italicCheck->setChecked(italic_);
connect(italicCheck, &QCheckBox::toggled, this,
        [this](bool on){ italic_ = on; fontPageTouched_ = true; refreshFontPreview(); });
auto* styleRow = new QHBoxLayout();
styleRow->addWidget(boldCheck); styleRow->addWidget(italicCheck);
styleRow->addStretch();
styleForm->addRow(QString(), styleRow);
auto* alignCombo = new QComboBox(page); alignCombo->setObjectName("alignCombo");
alignCombo->addItems({QStringLiteral("左对齐"), QStringLiteral("右对齐"),
                      QStringLiteral("居中")});
alignCombo->setCurrentIndex(align_);
alignCombo->setMaximumWidth(200);
connect(alignCombo, &QComboBox::currentIndexChanged, this,
        [this](int i){ align_ = i; fontPageTouched_ = true; refreshFontPreview(); });
auto* alignLabel = new QLabel(QStringLiteral("对齐方式"), page);
alignLabel->setObjectName("alignLabel");
styleForm->addRow(alignLabel, alignCombo);
auto* lhSpin2 = new QDoubleSpinBox(page); lhSpin2->setObjectName("lineHeightSpin");
lhSpin2->setRange(0.5, 3.0); lhSpin2->setSingleStep(0.1);
lhSpin2->setValue(lineHeight_);
lhSpin2->setMaximumWidth(180);
connect(lhSpin2, &QDoubleSpinBox::valueChanged, this,
        [this](double v){ lineHeight_ = v; fontPageTouched_ = true; refreshFontPreview(); });
auto* lhLabel = new QLabel(QStringLiteral("行距倍数"), page);
lhLabel->setObjectName("lineHeightLabel");
styleForm->addRow(lhLabel, lhSpin2);
pl->addWidget(styleGroup);

auto* previewGroup = new QGroupBox(QStringLiteral("实时预览"), page);
previewGroup->setObjectName("fontPreviewGroup");
auto* previewLayout = new QVBoxLayout(previewGroup);
fontPreview_ = new QLabel(QStringLiteral("祢使一切都更新"), page);
fontPreview_->setObjectName("fontPreview");
fontPreview_->setMinimumHeight(90);
fontPreview_->setWordWrap(true);
previewLayout->addWidget(fontPreview_);
pl->addWidget(previewGroup);
pl->addStretch();
setFontFamily(fontFamily_);  // 与拆分前一致：建页末尾刷字体提示
refreshFontPreview();
return page;
}

void MainWindow::refreshFontPreview() {
  if (auto* swatch = findChild<QPushButton*>(
          QStringLiteral("textColorSwatch"))) {
    const QColor c(textColorHex_);
    swatch->setStyleSheet(
        QStringLiteral("background:%1;border:1px solid #888;"
                       "border-radius:6px")
            .arg(c.isValid() ? c.name() : QStringLiteral("#ffffff")));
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
  const QColor c(textColorHex_);
  fontPreview_->setStyleSheet(
      QStringLiteral("background:#20242c;color:%1;border-radius:10px;"
                     "padding:12px")
          .arg(c.isValid() ? c.name() : QStringLiteral("#ffffff")));
}

QStringList MainWindow::systemFontFamilies() const {
QStringList fams = QFontDatabase::families();
if (fams.isEmpty())  // offscreen/无字体库环境：退回 Windows/WPS 自带清单，不给空下拉
  fams = {"Microsoft YaHei", "SimHei", "SimSun", "KaiTi", "FangSong",
          "DengXian", "Arial", "Calibri", "Times New Roman"};
// 过滤 standard xx_xx/符号字体，中文常用字体置顶（core font_names）
std::vector<std::string> in;
for (const QString& f : fams) in.push_back(f.toUtf8().toStdString());
QStringList out;
for (const auto& f : lyriccore::sortFontFamilies(in))
  out << QString::fromUtf8(f);
return out;
}
bool MainWindow::isRecommendedFont(const QString& family) const {
// Windows/WPS 自带清单（~/workspace/your_files/Windows系统自带字体清单.md 实读）
static const QStringList kRec = {
  "Microsoft YaHei", "Microsoft YaHei UI", "SimHei", "SimSun", "NSimSun",
  "KaiTi", "FangSong", "DengXian", "Microsoft JhengHei", "MingLiU",
  "PMingLiU", "DFKai-SB", "Arial", "Times New Roman", "Calibri"};
return kRec.contains(family.trimmed(), Qt::CaseInsensitive);
}
void MainWindow::setFontFamily(const QString& family) {
fontPageTouched_ = true;
// 界面显示中文名（微软雅黑），内部/导出仍用英文 family 名
QString fam = QString::fromUtf8(lyriccore::fontFamilyFromDisplay(
    family.trimmed().toUtf8().toStdString()));
fontFamily_ = fam.isEmpty() ? QStringLiteral("Microsoft YaHei") : fam;
const QString display = QString::fromUtf8(
    lyriccore::fontDisplayName(fontFamily_.toUtf8().toStdString()));
if (fontCombo_ && fontCombo_->currentText() != display)
fontCombo_->setCurrentText(display);
if (fontHint_) fontHint_->setText(uiTr(isRecommendedFont(fontFamily_)
  ? QStringLiteral("qt.fontHintOk") : QStringLiteral("qt.fontHintWarn")));
}
void MainWindow::setZhBaseSize(double v) {
zhBaseSize_ = v;  // 原文调字号：导出 scale_behavior=1 贯通（pro/pptx 共用基准）
if (zhSizeSpin_ && zhSizeSpin_->value() != v) zhSizeSpin_->setValue(v);
refreshSplitPreview();  // 拆页页字号引用同步（单一来源）
}

