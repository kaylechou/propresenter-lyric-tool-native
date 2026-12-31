// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include "lyriccore/paginate.hpp"
#include <QStringList>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QColor>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLineEdit>
#include <QScrollArea>
#include <QSplitter>
#include <QPlainTextEdit>
#include <QVBoxLayout>
#include "lyriccore/pinyin.hpp"
#include "lyriccore/theme.hpp"
#include <algorithm>
#include <QFileDialog>
#include "preview_canvas.hpp"
#include "color_palette.hpp"
#include "font_combo.hpp"
#include "lyriccore/font_names.hpp"
#include <QMessageBox>
#include <QSlider>

QWidget* MainWindow::buildPreviewPage(QWidget* stack) {
// 分页预览页（0.2.0 所见即所得）：左页列表（双击放大弹层），右主预览
// 画布铺满整宽留边距（画主题/装饰/背景/拼音译文），下整块入画布校验
// 与翻页/缩放/背景图/画布屏幕控件。previewDetail 保留为逐字格式文本
// 详情（小字），画布为视觉主预览。
auto* page = new QWidget(stack);
// 审计7：整页可滚动——小窗口（1024x640）内容按最小高排布并滚动，
// 不挤压重叠；大窗口正常铺满。
auto* pageScroll = new QScrollArea(page);
pageScroll->setObjectName(QStringLiteral("previewPageScroll"));
pageScroll->setWidgetResizable(true);
pageScroll->setFrameShape(QFrame::NoFrame);
auto* pageInner = new QWidget(pageScroll);
pageInner->setMinimumHeight(760);
pageScroll->setWidget(pageInner);
auto* pageOuter = new QVBoxLayout(page);
pageOuter->setContentsMargins(0, 0, 0, 0);
pageOuter->addWidget(pageScroll);
auto* pl = new QVBoxLayout(pageInner);
auto* mainRow = new QHBoxLayout();
preview_->setMinimumWidth(180);  // 小窗口不挤压右侧（审计7）
preview_->setMaximumWidth(360);
mainRow->addWidget(preview_, 1);
// 预览编辑框加大（用户定）：右列改上下可拖分隔——上画布、下编辑
// 面板，默认编辑区明显高于旧固定 210px 滚动区，可拖分隔条再调，
// 画布与编辑框互不挤死（childrenCollapsible 关）。
auto* rightSplitter = new QSplitter(Qt::Vertical, page);
rightSplitter->setObjectName(QStringLiteral("previewRightSplitter"));
rightSplitter->setChildrenCollapsible(false);
auto* topPane = new QWidget(rightSplitter);
auto* rightCol = new QVBoxLayout(topPane);
rightCol->setContentsMargins(0, 0, 0, 0);
previewCanvas_ = new PreviewCanvas(topPane);
rightCol->addWidget(previewCanvas_, 1);
previewDetail_ = new QLabel(topPane); previewDetail_->setObjectName("previewDetail");
previewDetail_->setWordWrap(true);
previewDetail_->setAlignment(Qt::AlignCenter);
previewDetail_->setMaximumHeight(42);
{ QFont df = previewDetail_->font(); df.setPointSize(12);
  previewDetail_->setFont(df); }
rightCol->addWidget(previewDetail_);
previewFit_ = new QLabel(topPane); previewFit_->setObjectName("previewFit");
previewFit_->setWordWrap(true);
rightCol->addWidget(previewFit_);
rightSplitter->addWidget(topPane);
// 预览逐页逐句逐字编辑（beta.2）：点画布选字，Shift+点选整句；
// 面板改文本/位置/字体/颜色/字号/描边/阴影/渐变/大小写/字距行距。
{
  auto* group = new QGroupBox(QStringLiteral("预览编辑（点选歌词）"), rightSplitter);
  group->setObjectName("previewEditGroup");
  auto* outer = new QVBoxLayout(group);
  auto* sel = new QLabel(QStringLiteral("未选中：点预览中的字；Shift+点选整句"), group);
  sel->setObjectName("previewEditSelection");
  sel->setWordWrap(true);
  outer->addWidget(sel);
  auto* scroll = new QScrollArea(group);
  scroll->setObjectName(QStringLiteral("previewEditScroll"));
  scroll->setWidgetResizable(true);
  scroll->setMinimumHeight(140);  // 审计7：小窗可滚动不重叠（大窗靠分隔拉高）
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  scroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  auto* body = new QWidget(scroll);
  auto* form = new QFormLayout(body);
  form->setVerticalSpacing(4);
  form->setRowWrapPolicy(QFormLayout::WrapLongRows);  // 小窗换行不重叠
  form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  auto mkEdit = [&](const char* name, const QString& label,
                    const QString& value = QString()) {
    auto* e = new QLineEdit(value, body);
    e->setObjectName(QLatin1String(name));
    auto* l = new QLabel(label, body);
    l->setObjectName(QLatin1String(name) + QStringLiteral("Label"));
    const QString n = QLatin1String(name);
    if (n.contains(QStringLiteral("Color")) ||
        n.contains(QStringLiteral("GradientFrom")) ||
        n.contains(QStringLiteral("GradientTo"))) {
      auto* row = new QHBoxLayout();
      row->addWidget(e);
      row->addWidget(colorpalette::makeForHex(
          body, n + QStringLiteral("Palette"), e,
          uiTr(QStringLiteral("qt.paletteCustom"))));
      form->addRow(l, row);
    } else {
      form->addRow(l, e);
    }
    return e;
  };
  auto mkSpin = [&](const char* name, const QString& label, double lo,
                    double hi, double val, double step = 1.0) {
    auto* e = new QDoubleSpinBox(body);
    e->setObjectName(QLatin1String(name));
    e->setRange(lo, hi); e->setValue(val); e->setSingleStep(step);
    e->setDecimals(step < 1 ? 2 : 0);
    auto* l = new QLabel(label, body);
    l->setObjectName(QLatin1String(name) + QStringLiteral("Label"));
    form->addRow(l, e);
    return e;
  };
  auto mkCheck = [&](const char* name, const QString& label, bool val) {
    auto* e = new QCheckBox(label, body);
    e->setObjectName(QLatin1String(name));
    e->setChecked(val);
    form->addRow(e);
    return e;
  };
  auto* whole = mkCheck("previewEditWholeLine", QStringLiteral("整句编辑"), false);
  auto* editText = mkEdit("previewEditText", QStringLiteral("文本"));
  editText->setMinimumHeight(48);  // 文本编辑框加高+大字，好点选改字
  { QFont ef = editText->font(); ef.setPointSize(14); editText->setFont(ef); }
  auto* fontEdit = mkEdit("previewEditFont", QStringLiteral("字体"));
  // 审计5：字体下拉可选（系统枚举/自身字体预览/拖动条/首次全显，
  // 复用 font_combo）；手打字体名保留，应用时转 family。
  auto* fontCombo = new QComboBox(body);
  fontCombo->setObjectName(QStringLiteral("previewEditFontCombo"));
  fontcombo::setupView(fontCombo,
                       QStringLiteral("previewEditFontComboView"));
  fontcombo::fillFamilies(fontCombo, systemFontFamilies(), fontFamily_);
  {
    auto* l = new QLabel(uiTr(QStringLiteral("qt.fontComboLabel")), body);
    l->setObjectName(QStringLiteral("previewEditFontComboLabel"));
    form->addRow(l, fontCombo);
  }
  {
    auto* filter = new fontcombo::PopupFilter();
    filter->setParent(fontCombo);
    filter->onShow = [this, fontCombo, fontEdit] {
      refreshSystemFontFamilies();  // 首次/每次展开全量+新装可认
      fontcombo::fillFamilies(fontCombo, systemFontFamilies(),
                              fontEdit->text().trimmed());
    };
    fontCombo->view()->window()->installEventFilter(filter);
    fontCombo->view()->installEventFilter(filter);
  }
  connect(fontCombo, &QComboBox::activated, this,
          [fontCombo, fontEdit](int i) {
            const QString fam = fontCombo->itemData(i).toString();
            if (!fam.isEmpty()) fontEdit->setText(fam);
          });
  connect(fontEdit, &QLineEdit::textChanged, this,
          [fontCombo](const QString& t) {
            fontcombo::syncFamily(fontCombo, t.trimmed());
          });
  mkEdit("previewEditColor", QStringLiteral("颜色 #rrggbb"), QStringLiteral("#ffffff"));
  // 审计5：字号绝对口径（720 高基准）下拉+滑杆+数字框，内部换算
  // 倍率 sizeScale=绝对字号/zhBaseSize_，不再让用户填倍数。
  auto* sizeSpin = mkSpin("previewEditScale",
                          QStringLiteral("字号（720高基准）"),
                          12, 400, zhBaseSize_, 1.0);
  auto* sizeCombo = new QComboBox(body);
  sizeCombo->setObjectName(QStringLiteral("previewEditSizeCombo"));
  fontcombo::fillSizes(sizeCombo, zhBaseSize_);
  auto* sizeSlider = new QSlider(Qt::Horizontal, body);
  sizeSlider->setObjectName(QStringLiteral("previewEditSizeSlider"));
  sizeSlider->setRange(12, 400);
  sizeSlider->setValue((int)zhBaseSize_);
  {
    auto* l = new QLabel(uiTr(QStringLiteral("qt.sizeComboLabel")), body);
    l->setObjectName(QStringLiteral("previewEditSizeComboLabel"));
    auto* row = new QHBoxLayout();
    row->addWidget(sizeCombo);
    row->addWidget(sizeSlider, 1);
    form->addRow(l, row);
  }
  connect(sizeCombo, &QComboBox::activated, this,
          [sizeCombo, sizeSpin](int i) {
            sizeSpin->setValue(sizeCombo->itemData(i).toDouble());
          });
  connect(sizeSlider, &QSlider::valueChanged, this,
          [sizeSpin](int v) { sizeSpin->setValue(v); });
  connect(sizeSpin, &QDoubleSpinBox::valueChanged, this,
          [sizeCombo, sizeSlider](double v) {
            fontcombo::fillSizes(sizeCombo, v);
            QSignalBlocker block(sizeSlider);
            sizeSlider->setValue((int)std::lround(v));
          });
  mkSpin("previewEditOffsetX", QStringLiteral("横向位置偏移"), -600, 600, 0);
  mkSpin("previewEditOffsetY", QStringLiteral("纵向位置偏移"), -360, 360, 0);
  mkCheck("previewEditBold", QStringLiteral("粗体"), true);
  mkCheck("previewEditItalic", QStringLiteral("斜体"), false);
  mkEdit("previewEditStrokeColor", QStringLiteral("描边色"), QStringLiteral("#000000"));
  mkSpin("previewEditStrokeWidth", QStringLiteral("描边宽"), 0, 40, 0, 0.5);
  mkCheck("previewEditShadowOn", QStringLiteral("阴影"), false);
  mkEdit("previewEditShadowColor", QStringLiteral("阴影色"), QStringLiteral("#000000"));
  mkSpin("previewEditShadowAngle", QStringLiteral("阴影角度"), 0, 360, 315, 5);
  mkSpin("previewEditShadowOffset", QStringLiteral("阴影偏移"), 0, 60, 5);
  mkSpin("previewEditShadowRadius", QStringLiteral("阴影模糊"), 0, 60, 5);
  mkSpin("previewEditShadowOpacity", QStringLiteral("阴影不透明度"), 0, 1, 0.75, 0.05);
  mkCheck("previewEditGradientOn", QStringLiteral("渐变填充"), false);
  mkEdit("previewEditGradientFrom", QStringLiteral("渐变起色"), QStringLiteral("#ffffff"));
  mkEdit("previewEditGradientTo", QStringLiteral("渐变止色"), QStringLiteral("#ffd54f"));
  mkSpin("previewEditGradientAngle", QStringLiteral("渐变角度"), 0, 360, 315, 5);
  auto* transform = new QComboBox(body);
  transform->setObjectName("previewEditTransform");
  transform->addItems({QStringLiteral("大小写不变"), QStringLiteral("全大写"),
                       QStringLiteral("全小写"), QStringLiteral("首字母大写")});
  auto* transformLabel = new QLabel(QStringLiteral("大小写"), body);
  transformLabel->setObjectName("previewEditTransformLabel");
  form->addRow(transformLabel, transform);
  mkSpin("previewEditCharSpacing", QStringLiteral("字距"), -20, 60, 0, 0.5);
  mkSpin("previewEditLineHeight", QStringLiteral("行距倍数"), 0.5, 3.0, 1.0, 0.05);
  scroll->setWidget(body);
  outer->addWidget(scroll);
  auto* row = new QHBoxLayout();
  auto* apply = new QPushButton(QStringLiteral("应用到选中"), group);
  apply->setObjectName("previewEditApply");
  auto* clear = new QPushButton(QStringLiteral("清除选中格式"), group);
  clear->setObjectName("previewEditClear");
  row->addWidget(apply); row->addWidget(clear); row->addStretch();
  outer->addLayout(row);
  rightSplitter->addWidget(group);
  rightSplitter->setStretchFactor(0, 1);
  rightSplitter->setStretchFactor(1, 1);
  rightSplitter->setSizes({300, 300});  // 小窗自适应（审计7）
  group->setMinimumHeight(0);
  topPane->setMinimumHeight(140);
  previewCanvas_->setMinimumSize(320, 120);
  connect(whole, &QCheckBox::toggled, this, [this](bool on) {
    previewSelWholeLine_ = on;
    refreshPreviewEditPanel();
    refreshPreviewCanvas();
  });
  connect(apply, &QPushButton::clicked, this, [this, whole] {
    auto edit = [this](const char* n) {
      auto* e = findChild<QLineEdit*>(QLatin1String(n));
      return e ? e->text().trimmed() : QString();
    };
    auto spin = [this](const char* n) {
      auto* e = findChild<QDoubleSpinBox*>(QLatin1String(n));
      return e ? e->value() : 0.0;
    };
    auto check = [this](const char* n) {
      auto* e = findChild<QCheckBox*>(QLatin1String(n));
      return e && e->isChecked();
    };
    lyriccore::CharFormat fmt;
    if (!edit("previewEditFont").isEmpty()) {
      // 手打显示名（如「微软雅黑」）转 family；已是 family 原样。
      const QString in = edit("previewEditFont");
      fmt.fontFamily =
          systemFontFamilies().contains(in)
              ? in.toStdString()
              : lyriccore::fontFamilyFromDisplay(in.toStdString());
    }
    if (!edit("previewEditColor").isEmpty())
      fmt.colorHex = edit("previewEditColor").toStdString();
    fmt.sizeScale = zhBaseSize_ > 0
                        ? spin("previewEditScale") / zhBaseSize_
                        : 1.0;  // 绝对字号->倍率
    fmt.offsetX = spin("previewEditOffsetX");
    fmt.offsetY = spin("previewEditOffsetY");
    fmt.bold = check("previewEditBold");
    fmt.italic = check("previewEditItalic");
    fmt.strokeColorHex = edit("previewEditStrokeColor").toStdString();
    fmt.strokeWidth = spin("previewEditStrokeWidth");
    fmt.shadowOn = check("previewEditShadowOn");
    fmt.shadowColorHex = edit("previewEditShadowColor").toStdString();
    fmt.shadowAngle = spin("previewEditShadowAngle");
    fmt.shadowOffset = spin("previewEditShadowOffset");
    fmt.shadowRadius = spin("previewEditShadowRadius");
    fmt.shadowOpacity = spin("previewEditShadowOpacity");
    fmt.gradientOn = check("previewEditGradientOn");
    fmt.gradientFromHex = edit("previewEditGradientFrom").toStdString();
    fmt.gradientToHex = edit("previewEditGradientTo").toStdString();
    fmt.gradientAngle = spin("previewEditGradientAngle");
    if (auto* c = findChild<QComboBox*>(
            QStringLiteral("previewEditTransform")))
      fmt.textTransform = c->currentIndex();
    fmt.charSpacing = spin("previewEditCharSpacing");
    fmt.lineHeight = spin("previewEditLineHeight");
    applyPreviewTextEdit(edit("previewEditText"), fmt, whole->isChecked());
  });
  connect(clear, &QPushButton::clicked, this, [this, whole] {
    clearPreviewTextFormat(whole->isChecked());
  });
  connect(previewCanvas_, &PreviewCanvas::textClicked, this,
          [this](int line, int ch, bool wholeLine) {
            selectPreviewText(line, ch, wholeLine);
          });
}

mainRow->addWidget(rightSplitter, 3);
pl->addLayout(mainRow, 1);
auto* pvRow = new QHBoxLayout();
auto* prevBtn = new QPushButton(QStringLiteral("上一页"), page);
prevBtn->setObjectName("prevPage");
connect(prevBtn, &QPushButton::clicked, this,
        [this]{ selectPreviewPage(preview_->currentRow() - 1); });
auto* nextBtn = new QPushButton(QStringLiteral("下一页"), page);
nextBtn->setObjectName("nextPage");
connect(nextBtn, &QPushButton::clicked, this,
        [this]{ selectPreviewPage(preview_->currentRow() + 1); });
auto* zoomBtn = new QPushButton(QStringLiteral("放大查看"), page);
zoomBtn->setObjectName("previewZoomBtn");
connect(zoomBtn, &QPushButton::clicked, this, [this]{
  if (currentPreviewPage_ >= 0)
    createPreviewZoomDialog(currentPreviewPage_)->exec(); });
auto* zoomSpin = new QSpinBox(page); zoomSpin->setObjectName("previewZoom");
zoomSpin->setRange(40, 250); zoomSpin->setValue(100);
zoomSpin->setSuffix(QStringLiteral("%"));
zoomSpin->setMaximumWidth(130);
connect(zoomSpin, &QSpinBox::valueChanged, this,
        [this](int v){ setPreviewZoom(v / 100.0); });
auto* bgBtn = new QPushButton(QStringLiteral("预览背景图…"), page);
bgBtn->setObjectName("previewBgBtn");
connect(bgBtn, &QPushButton::clicked, this, [this]{
  const QString path = QFileDialog::getOpenFileName(
      this, uiTr(QStringLiteral("qt.previewBgTitle")), QString(),
      QStringLiteral("Images (*.png *.jpg *.jpeg *.bmp *.webp)"));
  if (!path.isEmpty()) setPreviewBackground(path); });
auto* bgClearBtn = new QPushButton(QStringLiteral("清除背景"), page);
bgClearBtn->setObjectName("previewBgClearBtn");
connect(bgClearBtn, &QPushButton::clicked, this,
        [this]{ setPreviewBackground(QString()); });
pvRow->addWidget(prevBtn); pvRow->addWidget(nextBtn);
pvRow->addWidget(zoomBtn);
{ auto* zl = new QLabel(QStringLiteral("预览缩放"), page);
  zl->setObjectName("previewZoomLabel"); pvRow->addWidget(zl); }
pvRow->addWidget(zoomSpin);
pvRow->addWidget(bgBtn); pvRow->addWidget(bgClearBtn);
pvRow->addStretch();
pl->addLayout(pvRow);
// 画布屏幕设置入口（首次向导之后在此改；改后预览/导出按新画布重算）
auto* canvasRow = new QHBoxLayout();
canvasLabel_ = new QLabel(page);
canvasLabel_->setObjectName("canvasSizeLabel");
auto* canvasBtn = new QPushButton(QStringLiteral("画布屏幕设置…"), page);
canvasBtn->setObjectName("canvasSettingsBtn");
connect(canvasBtn, &QPushButton::clicked, this,
        [this]{ openCanvasSettings(); });
canvasRow->addWidget(canvasLabel_);
canvasRow->addWidget(canvasBtn);
canvasRow->addStretch();
pl->addLayout(canvasRow);
refreshCanvasUi();
connect(preview_, &QListWidget::currentRowChanged, this, [this](int row){ selectPreviewPage(row); });
connect(preview_, &QListWidget::itemDoubleClicked, this,
        [this](QListWidgetItem* item){
          if (item) createPreviewZoomDialog(preview_->row(item))->exec(); });
refreshPreviewCanvas();
return page;
}

QString MainWindow::textFitWarning() const {
  const auto issues = lyriccore::assessTextFit(
      pages_, canvas_.width, canvas_.height, zhBaseSize_,
      pinyinCheck_ && pinyinCheck_->isChecked(),
      !englishCheck_ || englishCheck_->isChecked(), adv_.marginT,
      adv_.marginB, adv_.paraSpacing);
  QString warn;
  if (!issues.empty()) {
    const auto& worst = *std::min_element(
        issues.begin(), issues.end(),
        [](const lyriccore::TextFitIssue& a,
           const lyriccore::TextFitIssue& b) {
          return a.zhSizeAt720 < b.zhSizeAt720;
        });
    warn = uiTr(worst.kind == lyriccore::TextFitIssueKind::Unreadable
                    ? QStringLiteral("qt.previewFitUnreadable")
                : worst.kind == lyriccore::TextFitIssueKind::Tiny
                    ? QStringLiteral("qt.previewFitTiny")
                    : QStringLiteral("qt.previewFitSmall"))
               .arg(worst.page + 1)
               .arg(QString::number(worst.zhSizeAt720, 'f', 0));
  }
  // 下一句截断不静默：任一页下一句缩到下限仍放不下被省略时提示。
  bool nxOn = false;
  if (auto* v = adv_.extra.find("tqQtNextLine"); v && v->isBool())
    nxOn = v->boolValue;
  if (nxOn) {
    double nxSize = 36;
    if (auto* v = adv_.extra.find("tqQtNextLineSize");
        v && v->isNumber() && v->numberValue > 0)
      nxSize = v->numberValue;
    const auto place = lyriccore::nextLinePlacement(
        "bottom", canvas_.width, canvas_.height, 0, 0, 0, 0, nxSize);
    for (size_t i = 0; i + 1 < pages_.size(); ++i) {
      if (pages_[i].isTitlePage || pages_[i + 1].blank() ||
          pages_[i + 1].lines.empty())
        continue;
      const std::string text = lyriccore::nextLineDisplayText(
          pages_[i + 1].lines[0]);
      const auto fit = lyriccore::fitNextLine(
          text, nxSize * lyriccore::canvasScaleH(canvas_.height), place.w);
      if (fit.text != text) {
        if (!warn.isEmpty()) warn += QStringLiteral(" ");
        warn += uiTr(QStringLiteral("qt.nextLineTruncatedWarn"));
        break;
      }
    }
  }
  return warn;
}
bool MainWindow::confirmTextFitExport() {
  // 审计14：Tiny/Unreadable（实际字号<32/<20@720）导出前必须弹窗
  // 提示重分页/拆行，用户确认才继续，取消不导出、不静默成功。
  const auto issues = lyriccore::assessTextFit(
      pages_, canvas_.width, canvas_.height, zhBaseSize_,
      pinyinCheck_ && pinyinCheck_->isChecked(),
      !englishCheck_ || englishCheck_->isChecked(), adv_.marginT,
      adv_.marginB, adv_.paraSpacing);
  const lyriccore::TextFitIssue* worst = nullptr;
  for (const auto& i : issues)
    if (i.kind == lyriccore::TextFitIssueKind::Tiny ||
        i.kind == lyriccore::TextFitIssueKind::Unreadable)
      if (!worst || i.zhSizeAt720 < worst->zhSizeAt720) worst = &i;
  if (!worst) return true;
  const QString body =
      uiTr(worst->kind == lyriccore::TextFitIssueKind::Unreadable
               ? QStringLiteral("qt.previewFitUnreadable")
               : QStringLiteral("qt.previewFitTiny"))
          .arg(worst->page + 1)
          .arg(QString::number(worst->zhSizeAt720, 'f', 0)) +
      QStringLiteral("\n") +
      uiTr(QStringLiteral("qt.textFitExportConfirm"));
  // 测试钩子：property 预置决定时不弹模态框（自动化/离线测试）。
  if (property("tqTextFitExportDecision").isValid())
    return property("tqTextFitExportDecision").toBool();
  if (property("tqSuppressConfirm").toBool()) return true;
  const auto btn = QMessageBox::question(
      this, uiTr(QStringLiteral("qt.textFitExportTitle")), body,
      QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
  return btn == QMessageBox::Yes;
}
void MainWindow::renderPreviewFit() {
  if (!previewFit_ || previewFitKey_.isEmpty()) return;
  QString out = uiTr(previewFitKey_);
  for (int i = 0; i < previewFitArgs_.size(); ++i)
    out.replace(QStringLiteral("%") + QString::number(i + 1),
                previewFitArgs_[i]);
  if (!decoArgs_.isEmpty()) {
    QString deco = uiTr(QStringLiteral("qt.decoInfo"));
    for (int i = 0; i < decoArgs_.size(); ++i)
      deco.replace(QStringLiteral("%") + QString::number(i + 1), decoArgs_[i]);
    out += deco;
  }
  previewFit_->setText(out);
}

void MainWindow::refreshPreview() {
preview_->clear();
lyriccore::PinyinOptions popt{toneCheck_->isChecked()};
QString prevSection;
for (size_t pageIdx = 0; pageIdx < pages_.size(); ++pageIdx) {
const auto& page = pages_[pageIdx];
QStringList lines;
// 段落名标签只标一次：同一段落首个分组标，后续页不重复（1.1.1）。
const bool sectionHead = !page.sectionName.empty() && !page.isTitlePage &&
    QString::fromUtf8(page.sectionName) != prevSection;
if (sectionHead)
lines << QStringLiteral("\u3010%1\u3011").arg(QString::fromUtf8(
    lyriccore::localizedSectionLabel(page.sectionName,
                                     effectiveLabelLang().toStdString())));
if (!page.isTitlePage) prevSection = QString::fromUtf8(page.sectionName);
for (size_t i = 0; i < page.lines.size(); ++i) {
// 歌名页同样列拼音（审计 C②.4：画布/导出歌名页有拼音层）。
if (pinyinCheck_->isChecked())
lines << QString::fromUtf8(lyriccore::pinyinLine(page.lines[i], popt));
lines << QString::fromUtf8(page.lines[i]);
if (englishCheck_ && englishCheck_->isChecked() && i < page.translations.size() &&
    !page.translations[i].empty())
lines << QString::fromUtf8(page.translations[i]);
}
{
const int scrollMode = pageScrollMode((int)pageIdx);
if (scrollMode == 1)
  lines << uiTr(QStringLiteral("qt.pageScrollMarkerOn"));
else if (scrollMode == 0)
  lines << uiTr(QStringLiteral("qt.pageScrollMarkerOff"));
for (const QString& marker : scrollPageMarkersAfter((int)pageIdx))
  lines << uiTr(QStringLiteral("qt.scrollPageMarker"))
               .arg(marker.left(40));
auto* item = new QListWidgetItem(lines.join('\n'), preview_);
// 标签背景只刷段落首标页（审计 C③缺陷3，批2-D）：此前同段每页
// 整项刷标签底色，整列深底与「只标一次」视觉矛盾、歌词可读性差；
// 后续页保持幻灯纯色（QSS pagePreview），标签色只出现在首标页。
if (sectionHead) {
  const auto colors = labelColorsFor(page.sectionName);
  item->setBackground(QColor(colors.first));
  item->setForeground(QColor(colors.second));
}
}
}
// 审计3：操作后保持当前页（逐页滚动/加滚动文本页/下一句/套主题
// 等经 refreshPreview 的操作不跳回第一页）；页序变化时钳制到最近
// 有效页。首次/无当前页才落第 1 页。
if (!pages_.empty()) {
  const int keep = qBound(0, currentPreviewPage_,
                          (int)pages_.size() - 1);
  preview_->setCurrentRow(keep);
  selectPreviewPage(keep);
} else { currentPreviewPage_ = -1; refreshPreviewCanvas(); }
refreshControlStates();
}

void MainWindow::selectPreviewPage(int idx) {
if (idx < 0 || idx >= static_cast<int>(pages_.size())) return;
currentPreviewPage_ = idx;
refreshControlStates();
if (preview_->currentRow() != idx) preview_->setCurrentRow(idx);
const auto& page = pages_[idx];
if (previewDetail_) {
  // 逐字格式预览（补丁 B 含歌名页）：有有效格式时富文本逐 run 显示
  // 颜色/粗斜/字体/字号倍率（相对预览字号）；无格式保持纯文本。
  bool anyFmt = false;
  for (size_t i = 0; i < page.lines.size() && !anyFmt; ++i) {
    static const std::vector<std::optional<lyriccore::CharFormat>> kEmpty;
    const auto& fmts = i < page.charFormats.size() ? page.charFormats[i] : kEmpty;
    for (const auto& r : lyriccore::resolvedRuns(page.lines[i], fmts))
      if (!r.plain()) { anyFmt = true; break; }
  }
  if (!anyFmt) {
    previewDetail_->setTextFormat(Qt::PlainText);
    previewDetail_->setText(preview_->item(idx)->text());
  } else {
    const double basePt = std::max(1, previewDetail_->font().pointSize());
    QStringList html;
    if (!page.sectionName.empty() && !page.isTitlePage &&
        (idx == 0 || pages_[idx - 1].isTitlePage ||
         pages_[idx - 1].sectionName != page.sectionName)) {
      const auto colors = labelColorsFor(page.sectionName);
      html << QStringLiteral(
                  "<span style=\"background:%1;color:%2\">【%3】</span>")
                  .arg(colors.first, colors.second,
                       QString::fromUtf8(lyriccore::localizedSectionLabel(
                                             page.sectionName,
                                             effectiveLabelLang()
                                                 .toStdString()))
                           .toHtmlEscaped());
    }
    lyriccore::PinyinOptions popt{toneCheck_->isChecked()};
    for (size_t i = 0; i < page.lines.size(); ++i) {
      if (pinyinCheck_->isChecked())  // 歌名页同列拼音（审计 C②.4）
        html << QString::fromUtf8(
                    lyriccore::pinyinLine(page.lines[i], popt))
                    .toHtmlEscaped();
      static const std::vector<std::optional<lyriccore::CharFormat>> kEmpty;
      const auto& fmts = i < page.charFormats.size() ? page.charFormats[i] : kEmpty;
      QString lineHtml;
      for (const auto& r : lyriccore::resolvedRuns(page.lines[i], fmts)) {
        QStringList style;
        if (r.color)
          style << QStringLiteral("color:%1").arg(QString::fromUtf8(
              lyriccore::rgbToHex(*r.color)).prepend('#'));
        if (r.bold) style << (*r.bold ? QStringLiteral("font-weight:bold")
                                      : QStringLiteral("font-weight:normal"));
        if (r.italic) style << (*r.italic ? QStringLiteral("font-style:italic")
                                          : QStringLiteral("font-style:normal"));
        if (r.fontFamily)
          style << QStringLiteral("font-family:'%1'").arg(
              QString::fromUtf8(*r.fontFamily).toHtmlEscaped());
        if (r.sizeScale != 1.0)
          style << QStringLiteral("font-size:%1pt").arg(basePt * r.sizeScale, 0, 'f', 1);
        const QString text = QString::fromUtf8(r.text).toHtmlEscaped();
        lineHtml += style.isEmpty()
            ? text
            : QStringLiteral("<span style=\"%1\">%2</span>")
                  .arg(style.join(';'), text);
      }
      html << lineHtml;
      if (englishCheck_ && englishCheck_->isChecked() &&
          i < page.translations.size() && !page.translations[i].empty())
        html << QString::fromUtf8(page.translations[i]).toHtmlEscaped();
    }
    previewDetail_->setTextFormat(Qt::RichText);
    previewDetail_->setText(html.join(QStringLiteral("<br/>")));
  }
}
if (previewFit_) {
// 英文层只在本页有译文时预留（任务A，同预览画布/.pro pageHasEn
// 口径）：此前无译文页也预留，校验块高虚增、误报自动缩字号。
bool en = englishCheck_ && englishCheck_->isChecked();
if (en) {
  bool anyEn = false;
  for (const auto& tr : page.translations)
    if (!tr.empty()) anyEn = true;
  en = anyEn;
}
// 与 .pro 同一几何：歌名页基准 单行120/多行115 随 zhBaseSize、
// 拼音/英文显式基准、逐字最大倍率进 fitBlock 自动缩整页字号。
const int nLines = static_cast<int>(page.lines.size());
// 画布随输出屏幕：字号/间隙按 s=canvasH/720 缩放，与 .pro 同一几何。
const double canvasH = canvas_.height;
const double s = lyriccore::canvasScaleH(canvasH);
auto m = page.isTitlePage
    ? lyriccore::fitBlock(canvasH, nLines,
          (nLines <= 1 ? lyriccore::kTitleZhSingleAt720
                       : lyriccore::kTitleZhMultiAt720) * s *
              zhBaseSize_ / lyriccore::kBaseZhSizeAt720,
          pinyinCheck_->isChecked(), en, 26.0,
          lyriccore::kTitlePinSizeAt720 * s * zhBaseSize_ /
              lyriccore::kAuxRatioBaseZh,
          lyriccore::kTitleEnSizeAt720 * s * zhBaseSize_ /
              lyriccore::kAuxRatioBaseZh,
          lyriccore::maxCharSizeScale(page), adv_.marginT, adv_.marginB,
          adv_.paraSpacing)
    : lyriccore::fitBlock(canvasH, nLines, zhBaseSize_ * s,
          pinyinCheck_->isChecked(), en, 26.0, 0.0, 0.0,
          lyriccore::maxCharSizeScale(page), adv_.marginT, adv_.marginB,
          adv_.paraSpacing);
double textW = 0;
for (size_t i = 0; i < page.lines.size(); ++i) {
  double w = 0;
  const auto& fmts = i < page.charFormats.size()
      ? page.charFormats[i]
      : std::vector<std::optional<lyriccore::CharFormat>>{};
  const auto cps = QString::fromUtf8(page.lines[i]).toUcs4();
  for (int c = 0; c < (int)cps.size(); ++c) {
    double scale = 1.0;
    if (c < static_cast<int>(fmts.size()) && fmts[c] && fmts[c]->sizeScale &&
        *fmts[c]->sizeScale > 0)
      scale = *fmts[c]->sizeScale;
    w += 1.02 * lyriccore::charCellEm(cps[c]) * scale;
  }
  textW = std::max(textW, w * m.zhSize);
}
// 与画布同一缩小口径（批2-D）：长行超可用宽整块等比缩、装饰 fit
// shrink 同步字号，校验行报告的块高/字号才是画布实际所画，
// 不再报未缩的乐观数值。
bool widthShrunk = false;
{
  const double availW = canvas_.width - 140.0 * s;
  if (textW > availW && textW > 0 && availW > 0) {
    const double f = availW / textW;
    m.zhSize *= f; m.pinSize *= f; m.enSize *= f;
    m.zhBoxHeight *= f; m.blockHeight *= f; m.totalHeight *= f;
    textW = availW;
    widthShrunk = true;
  }
}
auto decoFit = lyriccore::fitDecorationCentered(decoration_, canvas_.width,
  canvasH, (canvasH - m.totalHeight) / 2, m.totalHeight, m.totalHeight,
  m.zhSize, textW);
const auto& deco = decoFit.geometry;
if (decoFit.shrunk && m.zhSize > 0) {
  const double f = decoFit.zhSize / m.zhSize;
  m.zhSize *= f; m.pinSize *= f; m.enSize *= f;
  m.zhBoxHeight *= f; m.blockHeight *= f; m.totalHeight = decoFit.totalHeight;
}
decoArgs_ = decoration_ == lyriccore::DecorationKind::None
    ? QStringList()
    : QStringList{QString::number(deco.arm, 'f', 0),
                  QString::number(deco.thickness, 'f', 1),
                  QString::number(deco.gapV, 'f', 0)};
const QString fitWarn = textFitWarning();
if (!fitWarn.isEmpty()) {
  // 超限明确提示优先于「入画布/已缩字号」常规文案，不静默。
  previewFitKey_.clear();
  previewFit_->setText(fitWarn);
  previewFit_->setStyleSheet(QStringLiteral("color:#e65100;font-weight:bold"));
} else if (m.fitsCanvas && !widthShrunk && !decoFit.shrunk) {
  previewFit_->setStyleSheet(QString());
  previewFitKey_ = QStringLiteral("qt.previewFitOk");
  previewFitArgs_ = {QString::number(m.totalHeight, 'f', 0),
                     QString::number(canvasH * 0.92, 'f', 0)};
} else {
  previewFit_->setStyleSheet(QString());
  previewFitKey_ = QStringLiteral("qt.previewFitShrink");
  previewFitArgs_ = {QString::number(m.zhSize, 'f', 0)};
}
if (fitWarn.isEmpty()) renderPreviewFit();
}
refreshPreviewCanvas();
}
void MainWindow::fillSongBasisPreviewOpt(
    PreviewCanvas::Options& opt) const {
  // 与 core exportPro 装饰基准同一口径：逐页 fitBlock（歌名页
  // 120/115 基准、拼音/英文按开关上限）取最大 totalHeight；行宽
  // charCellEm×1.02×逐字倍率×该页 zhSize 取最大。空白页跳过。
  const double s = lyriccore::canvasScaleH(canvas_.height);
  const bool withPin = pinyinCheck_ && pinyinCheck_->isChecked();
  const bool withEn = !englishCheck_ || englishCheck_->isChecked();
  double songTextW = 0, songBlockH = 0;
  for (const auto& pg : pages_) {
    if (pg.blank()) continue;
    const int nn = static_cast<int>(pg.lines.size());
    const auto mm = pg.isTitlePage
        ? lyriccore::fitBlock(canvas_.height, nn,
              (nn <= 1 ? lyriccore::kTitleZhSingleAt720
                       : lyriccore::kTitleZhMultiAt720) * s *
              zhBaseSize_ / lyriccore::kBaseZhSizeAt720,
              withPin, withEn, 26.0,
              lyriccore::kTitlePinSizeAt720 * s * zhBaseSize_ /
              lyriccore::kAuxRatioBaseZh,
              lyriccore::kTitleEnSizeAt720 * s * zhBaseSize_ /
              lyriccore::kAuxRatioBaseZh,
              lyriccore::maxCharSizeScale(pg), adv_.marginT, adv_.marginB,
              adv_.paraSpacing)
        : lyriccore::fitBlock(canvas_.height, nn, zhBaseSize_ * s,
              withPin, withEn, 26.0, 0.0, 0.0,
              lyriccore::maxCharSizeScale(pg), adv_.marginT, adv_.marginB,
              adv_.paraSpacing);
    songBlockH = std::max(songBlockH, mm.totalHeight);
    for (size_t i = 0; i < pg.lines.size(); ++i) {
      double w = 0;
      const auto& fmts = i < pg.charFormats.size()
          ? pg.charFormats[i]
          : std::vector<std::optional<lyriccore::CharFormat>>{};
      const auto cps = QString::fromUtf8(pg.lines[i]).toUcs4();
      for (int c = 0; c < (int)cps.size(); ++c) {
        double scale = 1.0;
        if (c < static_cast<int>(fmts.size()) && fmts[c] &&
            fmts[c]->sizeScale && *fmts[c]->sizeScale > 0)
          scale = *fmts[c]->sizeScale;
        w += 1.02 * lyriccore::charCellEm(cps[c]) * scale;
      }
      songTextW = std::max(songTextW, w * mm.zhSize);
    }
  }
  fillManualPreviewOpt(opt);
  opt.songTextW = songTextW;
  opt.songBlockH = songBlockH;
  opt.titleFollowsSongRule = titleFollows_;
  opt.charSpacing = adv_.charSpacing;
}
QString MainWindow::previewDetailText() const {
return previewDetail_ ? previewDetail_->text() : QString();
}
QString MainWindow::previewFitText() const {
return previewFit_ ? previewFit_->text() : QString();
}

QString MainWindow::previewText() const {
QStringList all;
for (int i = 0; i < preview_->count(); ++i) all << preview_->item(i)->text();
return all.join(QStringLiteral("\n---\n"));
}


// ---- 预览逐页逐句逐字编辑（beta.2）----
namespace {
QString codepointSlice(const QString& text, int start, int end) {
  const auto cps = text.toUcs4();
  start = qBound(0, start, (int)cps.size());
  end = qBound(start, end, (int)cps.size());
  QString out;
  for (int i = start; i < end; ++i) out += QString::fromUcs4(&cps[i], 1);
  return out;
}
}  // namespace
QString MainWindow::previewSelectionText() const {
  if (currentPreviewPage_ < 0 ||
      currentPreviewPage_ >= (int)pages_.size() || previewSelLine_ < 0 ||
      previewSelLine_ >= (int)pages_[currentPreviewPage_].lines.size())
    return QString();
  const QString line = QString::fromUtf8(
      pages_[currentPreviewPage_].lines[previewSelLine_]);
  return previewSelWholeLine_
             ? line
             : codepointSlice(line, previewSelChar_, previewSelChar_ + 1);
}
bool MainWindow::selectPreviewText(int lineIdx, int charIdx, bool wholeLine) {
  if (currentPreviewPage_ < 0 ||
      currentPreviewPage_ >= (int)pages_.size())
    return false;
  const auto& page = pages_[currentPreviewPage_];
  if (lineIdx < 0 || lineIdx >= (int)page.lines.size()) return false;
  const int count = (int)QString::fromUtf8(page.lines[lineIdx])
                        .toUcs4().size();
  if (count == 0) return false;
  previewSelLine_ = lineIdx;
  previewSelChar_ = qBound(0, charIdx, count - 1);
  previewSelWholeLine_ = wholeLine;
  refreshPreviewEditPanel();
  refreshPreviewCanvas();
  return true;
}
void MainWindow::refreshPreviewEditPanel() {
  auto* sel = findChild<QLabel*>(QStringLiteral("previewEditSelection"));
  if (!sel) return;
  const QString text = previewSelectionText();
  sel->setText(text.isEmpty()
      ? QStringLiteral("未选中：点预览中的字；Shift+点选整句")
      : QStringLiteral("已选中第 %1 页第 %2 行%3：%4")
            .arg(currentPreviewPage_ + 1).arg(previewSelLine_ + 1)
            .arg(previewSelWholeLine_
                     ? QStringLiteral("整句")
                     : QStringLiteral("第 %1 字").arg(previewSelChar_ + 1),
                 text));
  if (auto* whole = findChild<QCheckBox*>(
          QStringLiteral("previewEditWholeLine"))) {
    QSignalBlocker block(whole);
    whole->setChecked(previewSelWholeLine_);
  }
  auto setEdit = [this](const char* n, const QString& v) {
    if (auto* e = findChild<QLineEdit*>(QLatin1String(n))) e->setText(v);
  };
  auto setSpin = [this](const char* n, double v) {
    if (auto* e = findChild<QDoubleSpinBox*>(QLatin1String(n)))
      e->setValue(v);
  };
  auto setCheck = [this](const char* n, bool v) {
    if (auto* e = findChild<QCheckBox*>(QLatin1String(n))) e->setChecked(v);
  };
  setEdit("previewEditText", text);
  setEdit("previewEditFont", fontFamily_);
  setEdit("previewEditColor", textColorHex_);
  setSpin("previewEditScale", zhBaseSize_);
  setSpin("previewEditOffsetX", 0); setSpin("previewEditOffsetY", 0);
  setCheck("previewEditBold", bold_);
  setCheck("previewEditItalic", italic_);
  setEdit("previewEditStrokeColor", QString::fromUtf8(adv_.strokeColor));
  setSpin("previewEditStrokeWidth", adv_.strokeOn ? adv_.strokeWidth : 0);
  setCheck("previewEditShadowOn", adv_.shadowOn);
  setEdit("previewEditShadowColor", QString::fromUtf8(adv_.shadowColor));
  setSpin("previewEditShadowAngle", adv_.shadowAngle);
  setSpin("previewEditShadowOffset", adv_.shadowOffset);
  setSpin("previewEditShadowRadius", adv_.shadowRadius);
  setSpin("previewEditShadowOpacity", adv_.shadowOpacity);
  setCheck("previewEditGradientOn", adv_.textGradOn);
  setEdit("previewEditGradientFrom", QString::fromUtf8(adv_.textGradFrom));
  setEdit("previewEditGradientTo", QString::fromUtf8(adv_.textGradTo));
  setSpin("previewEditGradientAngle", adv_.textGradAngle);
  if (auto* c = findChild<QComboBox*>(
          QStringLiteral("previewEditTransform")))
    c->setCurrentIndex(qBound(0, (int)adv_.textTransform, 3));
  setSpin("previewEditCharSpacing", adv_.charSpacing);
  setSpin("previewEditLineHeight", lineHeight_);
  if (currentPreviewPage_ < 0 ||
      currentPreviewPage_ >= (int)pages_.size() || previewSelLine_ < 0)
    return;
  const auto& page = pages_[currentPreviewPage_];
  if (previewSelLine_ >= (int)page.charFormats.size()) return;
  const auto& fmts = page.charFormats[previewSelLine_];
  if (previewSelChar_ < 0 || previewSelChar_ >= (int)fmts.size() ||
      !fmts[previewSelChar_])
    return;
  const auto& f = *fmts[previewSelChar_];
  if (f.fontFamily) setEdit("previewEditFont", QString::fromUtf8(*f.fontFamily));
  if (f.colorHex) setEdit("previewEditColor", QString::fromUtf8(*f.colorHex));
  if (f.sizeScale) setSpin("previewEditScale",
                               *f.sizeScale * zhBaseSize_);
  if (f.offsetX) setSpin("previewEditOffsetX", *f.offsetX);
  if (f.offsetY) setSpin("previewEditOffsetY", *f.offsetY);
  if (f.bold) setCheck("previewEditBold", *f.bold);
  if (f.italic) setCheck("previewEditItalic", *f.italic);
  if (f.strokeColorHex)
    setEdit("previewEditStrokeColor", QString::fromUtf8(*f.strokeColorHex));
  if (f.strokeWidth) setSpin("previewEditStrokeWidth", *f.strokeWidth);
  if (f.shadowOn) setCheck("previewEditShadowOn", *f.shadowOn);
  if (f.shadowColorHex)
    setEdit("previewEditShadowColor", QString::fromUtf8(*f.shadowColorHex));
  if (f.shadowAngle) setSpin("previewEditShadowAngle", *f.shadowAngle);
  if (f.shadowOffset) setSpin("previewEditShadowOffset", *f.shadowOffset);
  if (f.shadowRadius) setSpin("previewEditShadowRadius", *f.shadowRadius);
  if (f.shadowOpacity) setSpin("previewEditShadowOpacity", *f.shadowOpacity);
  if (f.gradientOn) setCheck("previewEditGradientOn", *f.gradientOn);
  if (f.gradientFromHex)
    setEdit("previewEditGradientFrom", QString::fromUtf8(*f.gradientFromHex));
  if (f.gradientToHex)
    setEdit("previewEditGradientTo", QString::fromUtf8(*f.gradientToHex));
  if (f.gradientAngle) setSpin("previewEditGradientAngle", *f.gradientAngle);
  if (f.textTransform)
    if (auto* c = findChild<QComboBox*>(
            QStringLiteral("previewEditTransform")))
      c->setCurrentIndex(qBound(0, *f.textTransform, 3));
  if (f.charSpacing) setSpin("previewEditCharSpacing", *f.charSpacing);
  if (f.lineHeight) setSpin("previewEditLineHeight", *f.lineHeight);
}
bool MainWindow::syncSongTextToInput() {
  if (titleEdit_) titleEdit_->setText(QString::fromUtf8(song_.title));
  if (artistEdit_) artistEdit_->setText(QString::fromUtf8(song_.artist));
  if (!input_) return false;
  QStringList blocks;
  for (const auto& sec : song_.sections) {
    QStringList lines;
    if (!sec.name.empty()) lines << QString::fromUtf8(sec.name);
    for (const auto& line : sec.lines)
      lines << QString::fromUtf8(line.text);
    blocks << lines.join(QLatin1Char('\n'));
  }
  input_->setPlainText(blocks.join(QStringLiteral("\n\n")));
  return true;
}
bool MainWindow::applyPreviewTextEdit(const QString& text,
                                      const lyriccore::CharFormat& fmt,
                                      bool wholeLine) {
  if (currentPreviewPage_ < 0 ||
      currentPreviewPage_ >= (int)pages_.size() || previewSelLine_ < 0)
    return false;
  const auto page = pages_[currentPreviewPage_];
  if (previewSelLine_ >= (int)page.lines.size()) return false;
  const int srcSec = previewSelLine_ < (int)page.sourceSections.size()
                         ? page.sourceSections[previewSelLine_] : -99;
  const int srcLine = previewSelLine_ < (int)page.sourceLines.size()
                          ? page.sourceLines[previewSelLine_] : -99;
  const QString oldLine = QString::fromUtf8(page.lines[previewSelLine_]);
  const int oldCount = (int)oldLine.toUcs4().size();
  const int start = wholeLine ? 0 : qBound(0, previewSelChar_, oldCount - 1);
  const int end = wholeLine ? oldCount : start + 1;
  const QString newLine = codepointSlice(oldLine, 0, start) + text +
                          codepointSlice(oldLine, end, oldCount);
  if (newLine.trimmed().isEmpty()) {
    setError(QStringLiteral("预览编辑文本不能为空。"));
    return false;
  }
  const int newCount = (int)newLine.toUcs4().size();
  const int insertCount = (int)text.toUcs4().size();
  auto spliceFormats = [&](std::vector<std::optional<lyriccore::CharFormat>>& fmts) {
    std::vector<std::optional<lyriccore::CharFormat>> out(
        (size_t)newCount, std::nullopt);
    for (int i = 0; i < start && i < (int)fmts.size(); ++i) out[i] = fmts[i];
    for (int i = end; i < oldCount && i < (int)fmts.size(); ++i)
      out[start + insertCount + (i - end)] = fmts[i];
    fmts = out;
  };
  if (page.isTitlePage) {
    const bool artist = srcLine == 1;
    auto& target = artist ? song_.artist : song_.title;
    auto& fmts = artist ? song_.artistCharFormats : song_.titleCharFormats;
    spliceFormats(fmts);
    target = newLine.toStdString();
    if (!lyriccore::applyTitleCharFormat(song_, artist, start,
                                         start + insertCount, fmt))
      return false;
  } else {
    if (srcSec < 0 || srcSec >= (int)song_.sections.size() || srcLine < 0 ||
        srcLine >= (int)song_.sections[srcSec].lines.size()) {
      setError(QStringLiteral("该行是段落名或来源已变化，不能在预览里改。"));
      return false;
    }
    auto& line = song_.sections[srcSec].lines[srcLine];
    spliceFormats(line.charFormats);
    line.text = newLine.toStdString();
    if (!lyriccore::applyCharFormat(song_, srcSec, srcLine, start,
                                    start + insertCount, fmt))
      return false;
  }
  previewSelWholeLine_ = wholeLine;
  syncSongTextToInput();
  const int keepPage = currentPreviewPage_;
  repaginate();
  if (keepPage >= 0 && keepPage < (int)pages_.size())
    selectPreviewPage(keepPage);
  refreshPreviewEditPanel();
  refreshPreviewCanvas();
  scheduleAutoSave();
  showStatus(QStringLiteral("预览编辑已应用，预览与导出一致。"));
  return true;
}
bool MainWindow::clearPreviewTextFormat(bool wholeLine) {
  if (currentPreviewPage_ < 0 ||
      currentPreviewPage_ >= (int)pages_.size() || previewSelLine_ < 0)
    return false;
  const auto page = pages_[currentPreviewPage_];
  if (previewSelLine_ >= (int)page.lines.size()) return false;
  const int srcSec = previewSelLine_ < (int)page.sourceSections.size()
                         ? page.sourceSections[previewSelLine_] : -99;
  const int srcLine = previewSelLine_ < (int)page.sourceLines.size()
                          ? page.sourceLines[previewSelLine_] : -99;
  const int count = (int)QString::fromUtf8(page.lines[previewSelLine_])
                        .toUcs4().size();
  const int start = wholeLine ? 0 : qBound(0, previewSelChar_, count - 1);
  const int end = wholeLine ? count : start + 1;
  auto clearRange = [&](std::vector<std::optional<lyriccore::CharFormat>>& fmts) {
    if ((int)fmts.size() != count) fmts.assign((size_t)count, std::nullopt);
    for (int i = start; i < end; ++i) fmts[i].reset();
  };
  if (page.isTitlePage) {
    clearRange(srcLine == 1 ? song_.artistCharFormats
                            : song_.titleCharFormats);
  } else {
    if (srcSec < 0 || srcSec >= (int)song_.sections.size() || srcLine < 0 ||
        srcLine >= (int)song_.sections[srcSec].lines.size())
      return false;
    clearRange(song_.sections[srcSec].lines[srcLine].charFormats);
  }
  const int keepPage = currentPreviewPage_;
  repaginate();
  if (keepPage >= 0 && keepPage < (int)pages_.size())
    selectPreviewPage(keepPage);
  refreshPreviewEditPanel();
  showStatus(QStringLiteral("已清除选中格式。"));
  return true;
}
