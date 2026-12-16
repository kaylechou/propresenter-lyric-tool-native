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

QWidget* MainWindow::buildFontPage(QWidget* stack) {
// 字体页：系统字体枚举 + 自带清单推荐提示 + 原文字号
auto* page = new QWidget(stack); auto* pl = new QVBoxLayout(page);
fontCombo_ = new QComboBox(page); fontCombo_->setObjectName("fontCombo");
fontCombo_->setEditable(true);
for (const QString& fam : systemFontFamilies())
  fontCombo_->addItem(QString::fromUtf8(
      lyriccore::fontDisplayName(fam.toUtf8().toStdString())), fam);
fontCombo_->setCurrentText(QString::fromUtf8(
    lyriccore::fontDisplayName(fontFamily_.toUtf8().toStdString())));
fontHint_ = new QLabel(page); fontHint_->setObjectName("fontHint"); fontHint_->setWordWrap(true);
zhSizeSpin_ = new QDoubleSpinBox(page); zhSizeSpin_->setObjectName("zhSizeSpin");
zhSizeSpin_->setRange(20, 200); zhSizeSpin_->setValue(zhBaseSize_);
zhSizeSpin_->setPrefix(QStringLiteral("歌词字号（720 高基准）"));
connect(fontCombo_, &QComboBox::currentTextChanged, this,
        [this](const QString& t){ setFontFamily(t); });
connect(zhSizeSpin_, &QDoubleSpinBox::valueChanged, this,
        [this](double v){ setZhBaseSize(v); });
auto* fontLabel = new QLabel(QStringLiteral("字体（系统枚举）"), page);
fontLabel->setObjectName("fontLabel");
pl->addWidget(fontLabel);
pl->addWidget(fontCombo_); pl->addWidget(fontHint_); pl->addWidget(zhSizeSpin_);
auto* colorEdit = new QLineEdit(page); colorEdit->setObjectName("textColorEdit");
colorEdit->setText(textColorHex_);
colorEdit->setPlaceholderText(QStringLiteral("文字颜色 #rrggbb"));
connect(colorEdit, &QLineEdit::textChanged, this,
        [this](const QString& t){ textColorHex_ = t.trimmed(); fontPageTouched_ = true; });
auto* boldCheck = new QCheckBox(QStringLiteral("粗体"), page);
boldCheck->setObjectName("boldCheck"); boldCheck->setChecked(bold_);
connect(boldCheck, &QCheckBox::toggled, this, [this](bool on){ bold_ = on; fontPageTouched_ = true; });
auto* italicCheck = new QCheckBox(QStringLiteral("斜体"), page);
italicCheck->setObjectName("italicCheck"); italicCheck->setChecked(italic_);
connect(italicCheck, &QCheckBox::toggled, this, [this](bool on){ italic_ = on; fontPageTouched_ = true; });
auto* alignCombo = new QComboBox(page); alignCombo->setObjectName("alignCombo");
alignCombo->addItems({QStringLiteral("左对齐"), QStringLiteral("右对齐"),
                      QStringLiteral("居中")});
alignCombo->setCurrentIndex(align_);
connect(alignCombo, &QComboBox::currentIndexChanged, this,
        [this](int i){ align_ = i; fontPageTouched_ = true; });
auto* lhSpin2 = new QDoubleSpinBox(page); lhSpin2->setObjectName("lineHeightSpin");
lhSpin2->setRange(0.5, 3.0); lhSpin2->setSingleStep(0.1);
lhSpin2->setValue(lineHeight_); lhSpin2->setPrefix(QStringLiteral("行距倍数 "));
connect(lhSpin2, &QDoubleSpinBox::valueChanged, this,
        [this](double v){ lineHeight_ = v; fontPageTouched_ = true; });
pl->addWidget(colorEdit); pl->addWidget(boldCheck); pl->addWidget(italicCheck);
pl->addWidget(alignCombo); pl->addWidget(lhSpin2);
pl->addStretch();
setFontFamily(fontFamily_);  // 与拆分前一致：建页末尾刷字体提示
return page;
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
}

