// 0.4.0 收尾批：高级设置入口（描边/阴影/渐变/字距/段距/边距/大小写/
// 歌名页单独字体/形状/逐行显示/下一句/段落名颜色快捷键/.pro 转场媒体
// 滚动/CCLI）、逐页主题、导入 .pro/.proTheme、导出 .probundle、语义
// 错字建议、设置预设、预览背景视频、演示窗、右键菜单与无障碍。
// 高级设置状态住 lyriccore::Settings adv_（67 字段口径与预设共用），
// 转场/滚动/CCLI/下一句等 67 字段外项存 adv_.extra 原始 JSON 保真。
#include "mainwindow_internal.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMediaPlayer>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSpinBox>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QVideoFrame>
#include <QVideoSink>
#include "preview_canvas.hpp"
#include "lyriccore/extras040.hpp"
#include "lyriccore/paginate.hpp"
#include "lyriccore/pro_export.hpp"
#include "lyriccore/theme.hpp"
#include "lyriccore/library_ops.hpp"

namespace {
using lyriccore::JsonValue;
double extraNum(const lyriccore::Settings& s, const char* k, double dflt) {
  if (auto* v = s.extra.find(k); v && v->isNumber()) return v->numberValue;
  return dflt;
}
std::string extraStr(const lyriccore::Settings& s, const char* k,
                     const std::string& dflt = "") {
  if (auto* v = s.extra.find(k); v && v->isString()) return v->stringValue;
  return dflt;
}
bool extraBool(const lyriccore::Settings& s, const char* k, bool dflt) {
  if (auto* v = s.extra.find(k); v && v->isBool()) return v->boolValue;
  return dflt;
}
lyriccore::Rgb rgbOf(const std::string& hex) { return lyriccore::hexToRgb(hex); }
}  // namespace

const lyriccore::ThemeStyle* MainWindow::resolveTheme(const QString& id) const {
  if (auto* t = lyriccore::themeById(id.toUtf8().toStdString())) return t;
  for (const auto& t : importedThemes_)
    if (t.id == id.toUtf8().toStdString()) return &t;
  return nullptr;
}

void MainWindow::applyAdvToProOptions(lyriccore::ProOptions& opt) const {
  const auto& a = adv_;
  opt.charSpacing = a.charSpacing;
  opt.paraSpacing = a.paraSpacing;
  opt.marginL = a.marginL; opt.marginT = a.marginT;
  opt.marginR = a.marginR; opt.marginB = a.marginB;
  opt.textTransform = (int)a.textTransform;
  opt.titleSizeScale = extraNum(a, "tqQtTitleSizeScale", 1.0);
  if (a.strokeOn) {
    opt.strokeWidthAt720 = a.strokeWidth;
    opt.strokeColor = rgbOf(a.strokeColor);
  }
  if (a.shadowOn) {
    lyriccore::TextShadow sh;
    sh.angle = a.shadowAngle; sh.offset = a.shadowOffset;
    sh.radius = a.shadowRadius; sh.opacity = a.shadowOpacity;
    sh.color = rgbOf(a.shadowColor);
    opt.shadow = sh;
  }
  if (a.textGradOn) {
    lyriccore::TextGradient g;
    g.start = rgbOf(a.textGradFrom); g.end = rgbOf(a.textGradTo);
    g.angle = a.textGradAngle;
    opt.gradient = g;
  }
  // 歌名页单独字体/颜色/粗斜/对齐（titleStyle 覆盖入口）
  if (extraBool(a, "tqQtTitleSeparate", false)) {
    opt.titleStyle.fontName = a.titleFontKey;
    opt.titleStyle.fontFamily = a.titleFontKey;
    opt.titleStyle.color = rgbOf(a.titleColor);
    opt.titleStyle.bold = a.titleBold;
    opt.titleStyle.italic = a.titleItalic;
    opt.titleStyle.align = a.titleAlign == "left"
        ? lyriccore::TextAlign::Left
        : a.titleAlign == "right" ? lyriccore::TextAlign::Right
                                  : lyriccore::TextAlign::Center;
  }
  opt.shape.kind = a.shapeKind;
  opt.shape.fill = rgbOf(a.shapeFill);
  opt.shape.fillAlpha = a.shapeFillAlpha;
  opt.shape.strokeOn = a.shapeStrokeOn;
  opt.shape.strokeW = a.shapeStrokeW;
  opt.shape.strokeColor = rgbOf(a.shapeStrokeColor);
  opt.shape.strokeStyle = (int)a.strokeStyle;
  opt.shape.pos = a.shapePos;
  opt.shape.round = a.shapeRound;
  opt.shape.sides = (int)a.shapeSides;
  opt.shape.w = a.shapeW.value_or(0);
  opt.shape.h = a.shapeH.value_or(0);
  opt.revealMode = a.revealMode;
  opt.showNextLine = extraBool(a, "tqQtNextLine", false);
  for (const auto& [k, v] : a.labelColors.objectValue)
    if (v.isString()) opt.labelColors[k] = rgbOf(v.stringValue);
  for (const auto& [k, v] : a.labelHotKeys.objectValue)
    if (v.isString()) opt.labelHotKeys[k] = v.stringValue;
  // 转场/滚动（extra）
  const int tr = (int)extraNum(a, "tqQtTransition", 0);
  opt.transition = tr == 1 ? lyriccore::TransitionKind::Door
      : tr == 2 ? lyriccore::TransitionKind::Amoeba
      : tr == 3 ? lyriccore::TransitionKind::KaleidoscopeWipe
      : tr == 4 ? lyriccore::TransitionKind::FlyIn
                : lyriccore::TransitionKind::None;
  opt.transitionDuration = extraNum(a, "tqQtTransitionDuration", 1.0);
  if (extraBool(a, "tqQtScrollerOn", false)) {
    opt.textScroller.enabled = true;
    opt.textScroller.rate = extraNum(a, "tqQtScrollerRate", 0.15);
    opt.textScroller.repeat = extraBool(a, "tqQtScrollerRepeat", true);
    opt.textScroller.fadeLeft = extraNum(a, "tqQtScrollerFade", 0.087);
    opt.textScroller.fadeRight = opt.textScroller.fadeLeft;
  }
  opt.ccli.author = extraStr(a, "tqQtCcliAuthor");
  opt.ccli.artist = extraStr(a, "tqQtCcliArtist");
  opt.ccli.songTitle = extraStr(a, "tqQtCcliTitle");
  opt.ccli.publisher = extraStr(a, "tqQtCcliPublisher");
  opt.ccli.year = (int)extraNum(a, "tqQtCcliYear", 0);
  opt.ccli.number = (int)extraNum(a, "tqQtCcliNumber", 0);
  // 逐页主题
  for (const auto& [idx, id] : pageThemes_) {
    lyriccore::PageStyleOverride po;
    po.themeId = id.toUtf8().toStdString();
    if (auto* t = resolveTheme(id)) {
      po.fontName = t->fontName;
      po.fontFamily = t->fontFamily;
      po.color = t->color();
      po.gradient = t->gradient;
      po.strokeColor = t->strokeColor();
      po.strokeWidthAt720 = t->size > 0 ? 100.0 * t->strokeWidth / t->size : 0;
      po.bold = t->bold;
      po.italic = t->italic;
      po.align = t->align;
      po.lineHeight = t->lineHeight;
      if (t->hasShadow) po.shadow = t->textShadow();
    }
    opt.pageStyles[idx] = po;
  }
  // 背景视频每页挂载（引用本体路径；>100MB 仍只写引用，probundle 不进包）
  if (!previewBgVideoPath_.isEmpty()) {
    lyriccore::MediaRef media;
    media.kind = lyriccore::MediaRef::Kind::Video;
    media.absolutePath = previewBgVideoPath_.toUtf8().toStdString();
    media.displayName =
        QFileInfo(previewBgVideoPath_).completeBaseName().toUtf8().toStdString();
    opt.backgroundMedia = media;
  }
  const QString titleMedia = QString::fromUtf8(
      extraStr(a, "tqQtTitleMediaPath"));
  if (!titleMedia.isEmpty()) {
    lyriccore::MediaRef media;
    media.kind = titleMedia.endsWith(QStringLiteral(".mp3"), Qt::CaseInsensitive) ||
                         titleMedia.endsWith(QStringLiteral(".wav"), Qt::CaseInsensitive)
                     ? lyriccore::MediaRef::Kind::Audio
                     : lyriccore::MediaRef::Kind::Video;
    media.absolutePath = titleMedia.toUtf8().toStdString();
    media.displayName =
        QFileInfo(titleMedia).completeBaseName().toUtf8().toStdString();
    opt.media = media;
  }
}

void MainWindow::applyAdvToPptxOptions(lyriccore::PptxOptions& opt) const {
  const auto& a = adv_;
  opt.charSpacing = a.charSpacing;
  opt.paraSpacing = a.paraSpacing;
  opt.marginL = a.marginL; opt.marginT = a.marginT;
  opt.marginR = a.marginR; opt.marginB = a.marginB;
  opt.textTransform = (int)a.textTransform;
  opt.titleSizeScale = extraNum(a, "tqQtTitleSizeScale", 1.0);
  if (a.strokeOn) {
    opt.strokeWidthPt = a.strokeWidth / 10.0;
    opt.strokeColor = rgbOf(a.strokeColor);
  }
  if (a.shadowOn) {
    lyriccore::TextShadow sh;
    sh.angle = a.shadowAngle; sh.offset = a.shadowOffset;
    sh.radius = a.shadowRadius; sh.opacity = a.shadowOpacity;
    sh.color = rgbOf(a.shadowColor);
    opt.shadow = sh;
  }
  if (a.textGradOn) {
    lyriccore::TextGradient g;
    g.start = rgbOf(a.textGradFrom); g.end = rgbOf(a.textGradTo);
    g.angle = a.textGradAngle;
    opt.gradient = g;
  }
  opt.shape.kind = a.shapeKind;
  opt.shape.fill = rgbOf(a.shapeFill);
  opt.shape.fillAlpha = a.shapeFillAlpha;
  opt.shape.strokeOn = a.shapeStrokeOn;
  opt.shape.strokeW = a.shapeStrokeW;
  opt.shape.strokeColor = rgbOf(a.shapeStrokeColor);
  opt.shape.strokeStyle = (int)a.strokeStyle;
  opt.shape.pos = a.shapePos;
  opt.shape.round = a.shapeRound;
  opt.shape.sides = (int)a.shapeSides;
  opt.shape.w = a.shapeW.value_or(0);
  opt.shape.h = a.shapeH.value_or(0);
  opt.showNextLine = extraBool(a, "tqQtNextLine", false);
  for (const auto& [idx, id] : pageThemes_) {
    lyriccore::PageStyleOverride po;
    po.themeId = id.toUtf8().toStdString();
    if (auto* t = resolveTheme(id)) {
      po.fontFamily = t->fontFamily;
      po.color = t->color();
      po.gradient = t->gradient;
      po.strokeColor = t->strokeColor();
      po.strokeWidthAt720 = t->size > 0 ? 100.0 * t->strokeWidth / t->size : 0;
      po.bold = t->bold;
      po.italic = t->italic;
      if (t->hasShadow) po.shadow = t->textShadow();
    }
    opt.pageStyles[idx] = po;
  }
  // 背景图进 pptx（预览背景图字节）
  if (!previewBgPath_.isEmpty()) {
    QFile f(previewBgPath_);
    const QString ext = QFileInfo(previewBgPath_).suffix().toLower();
    if (f.open(QIODevice::ReadOnly) &&
        (ext == "png" || ext == "jpg" || ext == "jpeg")) {
      const QByteArray bytes = f.readAll();
      opt.backgroundImage.assign(bytes.begin(), bytes.end());
      opt.backgroundImageExt = ext == "jpeg" ? "jpg" : ext.toStdString();
    }
  }
}

void MainWindow::applyAdvancedToExports() {
  refreshPreviewCanvas();
  scheduleAutoSave();
}

QDialog* MainWindow::createAdvancedSettingsDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("advancedSettingsDialog"));
  dialog->setWindowTitle(QStringLiteral("高级设置（描边/阴影/渐变/形状/转场…）"));
  dialog->resize(640, 760);
  auto* outer = new QVBoxLayout(dialog);
  auto* scroll = new QScrollArea(dialog);
  scroll->setWidgetResizable(true);
  auto* body = new QWidget(scroll);
  auto* form = new QFormLayout(body);
  scroll->setWidget(body);
  outer->addWidget(scroll, 1);
  auto& a = adv_;
  auto dbl = [&](const char* name, double v, double lo, double hi,
                 double step = 1.0) {
    auto* sp = new QDoubleSpinBox(body);
    sp->setObjectName(QLatin1String(name));
    sp->setRange(lo, hi); sp->setSingleStep(step); sp->setValue(v);
    return sp;
  };
  auto chk = [&](const char* name, const QString& label, bool v) {
    auto* c = new QCheckBox(label, body);
    c->setObjectName(QLatin1String(name)); c->setChecked(v);
    return c;
  };
  auto edit = [&](const char* name, const std::string& v) {
    auto* e = new QLineEdit(QString::fromUtf8(v), body);
    e->setObjectName(QLatin1String(name));
    return e;
  };
  auto combo = [&](const char* name, const QStringList& items, int cur) {
    auto* c = new QComboBox(body);
    c->setObjectName(QLatin1String(name));
    c->addItems(items); c->setCurrentIndex(qBound(0, cur, (int)items.size() - 1));
    return c;
  };
  // 描边/阴影/渐变
  auto* strokeOn = chk("advStrokeOn", QStringLiteral("启用描边"), a.strokeOn);
  auto* strokeW = dbl("advStrokeW", a.strokeWidth, 0, 40, 0.5);
  auto* strokeColor = edit("advStrokeColor", a.strokeColor);
  auto* shadowOn = chk("advShadowOn", QStringLiteral("启用阴影"), a.shadowOn);
  auto* shadowAngle = dbl("advShadowAngle", a.shadowAngle, 0, 360, 5);
  auto* shadowOffset = dbl("advShadowOffset", a.shadowOffset, 0, 60);
  auto* shadowRadius = dbl("advShadowRadius", a.shadowRadius, 0, 60);
  auto* shadowOpacity = dbl("advShadowOpacity", a.shadowOpacity, 0, 1, 0.05);
  auto* shadowColor = edit("advShadowColor", a.shadowColor);
  auto* gradOn = chk("advGradOn", QStringLiteral("文字渐变"), a.textGradOn);
  auto* gradFrom = edit("advGradFrom", a.textGradFrom);
  auto* gradTo = edit("advGradTo", a.textGradTo);
  auto* gradAngle = dbl("advGradAngle", a.textGradAngle, 0, 360, 5);
  form->addRow(strokeOn, strokeW);
  form->addRow(QStringLiteral("描边颜色 #rrggbb"), strokeColor);
  form->addRow(shadowOn, shadowAngle);
  form->addRow(QStringLiteral("阴影偏移/半径"), shadowOffset);
  form->addRow(QString(), shadowRadius);
  form->addRow(QStringLiteral("阴影不透明度/颜色"), shadowOpacity);
  form->addRow(QString(), shadowColor);
  form->addRow(gradOn, gradAngle);
  form->addRow(QStringLiteral("渐变起色/止色"), gradFrom);
  form->addRow(QString(), gradTo);
  // 字距/段距/边距/大小写
  auto* charSpacing = dbl("advCharSpacing", a.charSpacing, -20, 60, 0.5);
  auto* paraSpacing = dbl("advParaSpacing", a.paraSpacing, -40, 120);
  auto* marginL = dbl("advMarginL", a.marginL, 0, 400);
  auto* marginT = dbl("advMarginT", a.marginT, 0, 300);
  auto* marginR = dbl("advMarginR", a.marginR, 0, 400);
  auto* marginB = dbl("advMarginB", a.marginB, 0, 300);
  auto* transform = combo("advTextTransform",
      {QStringLiteral("不转换"), QStringLiteral("全大写"),
       QStringLiteral("全小写"), QStringLiteral("首字母大写")},
      (int)a.textTransform);
  form->addRow(QStringLiteral("字距"), charSpacing);
  form->addRow(QStringLiteral("段距（行间额外）"), paraSpacing);
  form->addRow(QStringLiteral("边距 左/上"), marginL);
  form->addRow(QString(), marginT);
  form->addRow(QStringLiteral("边距 右/下"), marginR);
  form->addRow(QString(), marginB);
  form->addRow(QStringLiteral("大小写转换"), transform);
  // 歌名页单独
  auto* titleSep = chk("advTitleSeparate",
      QStringLiteral("歌名页单独字体/颜色"), extraBool(a, "tqQtTitleSeparate", false));
  auto* titleFont = edit("advTitleFont", a.titleFontKey);
  auto* titleColor = edit("advTitleColor", a.titleColor);
  auto* titleScale = dbl("advTitleScale",
      extraNum(a, "tqQtTitleSizeScale", 1.0), 0.4, 2.5, 0.05);
  auto* titleBold = chk("advTitleBold", QStringLiteral("歌名粗体"), a.titleBold);
  auto* titleItalic = chk("advTitleItalic", QStringLiteral("歌名斜体"), a.titleItalic);
  form->addRow(titleSep, titleScale);
  form->addRow(QStringLiteral("歌名字体/颜色"), titleFont);
  form->addRow(QString(), titleColor);
  form->addRow(titleBold, titleItalic);
  // 形状/逐行/下一句
  const QStringList shapeKinds = {"none","rect","round","ellipse","triangle",
      "rtriangle","diamond","star","polygon","arrow"};
  auto* shapeKind = combo("advShapeKind",
      {QStringLiteral("无形状"), QStringLiteral("矩形"), QStringLiteral("圆角矩形"),
       QStringLiteral("椭圆"), QStringLiteral("三角形"), QStringLiteral("直角三角形"),
       QStringLiteral("菱形"), QStringLiteral("星形"), QStringLiteral("多边形"),
       QStringLiteral("箭头")},
      qMax(0, (int)shapeKinds.indexOf(QString::fromUtf8(a.shapeKind))));
  auto* shapeFill = edit("advShapeFill", a.shapeFill);
  auto* shapeAlpha = dbl("advShapeAlpha", a.shapeFillAlpha, 0, 1, 0.05);
  auto* shapeStrokeOn = chk("advShapeStrokeOn", QStringLiteral("形状描边"), a.shapeStrokeOn);
  auto* shapeStrokeW = dbl("advShapeStrokeW", a.shapeStrokeW, 0, 30, 0.5);
  auto* shapeStrokeColor = edit("advShapeStrokeColor", a.shapeStrokeColor);
  auto* shapeStyle = combo("advShapeStyle",
      {QStringLiteral("实线"), QStringLiteral("方虚线"),
       QStringLiteral("短虚线"), QStringLiteral("长虚线")}, (int)a.strokeStyle);
  const QStringList shapePosList = {"text","full","bottom","top"};
  auto* shapePos = combo("advShapePos",
      {QStringLiteral("贴合文本块"), QStringLiteral("全屏"),
       QStringLiteral("底部条"), QStringLiteral("顶部条")},
      qMax(0, (int)shapePosList.indexOf(QString::fromUtf8(a.shapePos))));
  auto* reveal = combo("advRevealMode",
      {QStringLiteral("整页显示"), QStringLiteral("逐行显示"),
       QStringLiteral("逐词滚动")},
      a.revealMode == "line" ? 1 : a.revealMode == "word" ? 2 : 0);
  auto* nextLine = chk("advNextLine", QStringLiteral("页底显示下一句"),
                       extraBool(a, "tqQtNextLine", false));
  form->addRow(QStringLiteral("背景形状"), shapeKind);
  form->addRow(QStringLiteral("形状填充色/不透明度"), shapeFill);
  form->addRow(QString(), shapeAlpha);
  form->addRow(shapeStrokeOn, shapeStrokeW);
  form->addRow(QStringLiteral("形状描边色/线型"), shapeStrokeColor);
  form->addRow(QString(), shapeStyle);
  form->addRow(QStringLiteral("形状位置"), shapePos);
  form->addRow(QStringLiteral("逐行显示"), reveal);
  form->addRow(nextLine);
  // 段落名颜色/快捷键（每行 段落名=#rrggbb 或 段落名=A）
  auto* labelColors = new QPlainTextEdit(body);
  labelColors->setObjectName(QStringLiteral("advLabelColors"));
  {
    QStringList lines;
    for (const auto& [k, v] : a.labelColors.objectValue)
      if (v.isString())
        lines << QString::fromUtf8(k) + "=" + QString::fromUtf8(v.stringValue);
    labelColors->setPlainText(lines.join('\n'));
  }
  auto* labelKeys = new QPlainTextEdit(body);
  labelKeys->setObjectName(QStringLiteral("advLabelHotKeys"));
  {
    QStringList lines;
    for (const auto& [k, v] : a.labelHotKeys.objectValue)
      if (v.isString())
        lines << QString::fromUtf8(k) + "=" + QString::fromUtf8(v.stringValue);
    labelKeys->setPlainText(lines.join('\n'));
  }
  form->addRow(QStringLiteral("段落名颜色（每行 主歌=#ff0000）"), labelColors);
  form->addRow(QStringLiteral("段落名快捷键（每行 主歌=A）"), labelKeys);
  // 转场/媒体/滚动
  auto* transition = combo("advTransition",
      {QStringLiteral("无转场"), QStringLiteral("Door"),
       QStringLiteral("Amoeba"), QStringLiteral("Kaleidoscope Wipe"),
       QStringLiteral("Fly In")},
      (int)extraNum(a, "tqQtTransition", 0));
  auto* transitionDur = dbl("advTransitionDur",
      extraNum(a, "tqQtTransitionDuration", 1.0), 0.1, 10, 0.1);
  auto* titleMedia = edit("advTitleMedia", extraStr(a, "tqQtTitleMediaPath"));
  auto* scrollerOn = chk("advScrollerOn", QStringLiteral("滚动文本"),
                         extraBool(a, "tqQtScrollerOn", false));
  auto* scrollerRate = dbl("advScrollerRate",
      extraNum(a, "tqQtScrollerRate", 0.15), 0.01, 3, 0.01);
  form->addRow(QStringLiteral("歌名页转场/时长(秒)"), transition);
  form->addRow(QString(), transitionDur);
  form->addRow(QStringLiteral("歌名页媒体路径（视频/音频）"), titleMedia);
  form->addRow(scrollerOn, scrollerRate);
  // CCLI
  auto* ccliAuthor = edit("advCcliAuthor", extraStr(a, "tqQtCcliAuthor"));
  auto* ccliArtist = edit("advCcliArtist", extraStr(a, "tqQtCcliArtist"));
  auto* ccliTitle = edit("advCcliTitle", extraStr(a, "tqQtCcliTitle"));
  auto* ccliPublisher = edit("advCcliPublisher", extraStr(a, "tqQtCcliPublisher"));
  auto* ccliYear = dbl("advCcliYear", extraNum(a, "tqQtCcliYear", 0), 0, 2100);
  auto* ccliNumber = dbl("advCcliNumber", extraNum(a, "tqQtCcliNumber", 0), 0, 99999999);
  form->addRow(QStringLiteral("CCLI 作者/艺人"), ccliAuthor);
  form->addRow(QString(), ccliArtist);
  form->addRow(QStringLiteral("CCLI 歌名/出版方"), ccliTitle);
  form->addRow(QString(), ccliPublisher);
  form->addRow(QStringLiteral("CCLI 年份/编号"), ccliYear);
  form->addRow(QString(), ccliNumber);
  auto* btnRow = new QHBoxLayout();
  auto* ok = new QPushButton(QStringLiteral("保存高级设置"), dialog);
  ok->setObjectName(QStringLiteral("advOk"));
  auto* cancel = new QPushButton(QStringLiteral("取消"), dialog);
  cancel->setObjectName(QStringLiteral("advCancel"));
  btnRow->addStretch(); btnRow->addWidget(cancel); btnRow->addWidget(ok);
  outer->addLayout(btnRow);
  connect(cancel, &QPushButton::clicked, dialog, &QDialog::reject);
  connect(ok, &QPushButton::clicked, dialog, [=, this] {
    auto& s = adv_;
    s.strokeOn = strokeOn->isChecked();
    s.strokeWidth = strokeW->value();
    s.strokeColor = strokeColor->text().trimmed().toUtf8().toStdString();
    s.shadowOn = shadowOn->isChecked();
    s.shadowAngle = shadowAngle->value();
    s.shadowOffset = shadowOffset->value();
    s.shadowRadius = shadowRadius->value();
    s.shadowOpacity = shadowOpacity->value();
    s.shadowColor = shadowColor->text().trimmed().toUtf8().toStdString();
    s.textGradOn = gradOn->isChecked();
    s.textGradFrom = gradFrom->text().trimmed().toUtf8().toStdString();
    s.textGradTo = gradTo->text().trimmed().toUtf8().toStdString();
    s.textGradAngle = gradAngle->value();
    s.charSpacing = charSpacing->value();
    s.paraSpacing = paraSpacing->value();
    s.marginL = marginL->value(); s.marginT = marginT->value();
    s.marginR = marginR->value(); s.marginB = marginB->value();
    s.textTransform = transform->currentIndex();
    s.extra.set("tqQtTitleSeparate", JsonValue(titleSep->isChecked()));
    s.titleFontKey = titleFont->text().trimmed().toUtf8().toStdString();
    s.titleColor = titleColor->text().trimmed().toUtf8().toStdString();
    s.extra.set("tqQtTitleSizeScale", JsonValue(titleScale->value()));
    s.titleBold = titleBold->isChecked();
    s.titleItalic = titleItalic->isChecked();
    s.shapeKind = shapeKinds[shapeKind->currentIndex()].toStdString();
    s.shapeFill = shapeFill->text().trimmed().toUtf8().toStdString();
    s.shapeFillAlpha = shapeAlpha->value();
    s.shapeStrokeOn = shapeStrokeOn->isChecked();
    s.shapeStrokeW = shapeStrokeW->value();
    s.shapeStrokeColor = shapeStrokeColor->text().trimmed().toUtf8().toStdString();
    s.strokeStyle = shapeStyle->currentIndex();
    s.shapePos = shapePosList[shapePos->currentIndex()].toStdString();
    s.revealMode = reveal->currentIndex() == 1 ? "line"
                   : reveal->currentIndex() == 2 ? "word" : "none";
    s.extra.set("tqQtNextLine", JsonValue(nextLine->isChecked()));
    auto parseMap = [](const QString& text) {
      JsonValue obj = JsonValue::makeObject();
      for (const QString& line : text.split('\n')) {
        const int eq = line.indexOf('=');
        if (eq <= 0) continue;
        obj.set(line.left(eq).trimmed().toUtf8().toStdString(),
                JsonValue(line.mid(eq + 1).trimmed().toUtf8().toStdString()));
      }
      return obj;
    };
    s.labelColors = parseMap(labelColors->toPlainText());
    s.labelHotKeys = parseMap(labelKeys->toPlainText());
    s.extra.set("tqQtTransition", JsonValue(transition->currentIndex()));
    s.extra.set("tqQtTransitionDuration", JsonValue(transitionDur->value()));
    s.extra.set("tqQtTitleMediaPath",
                JsonValue(titleMedia->text().trimmed().toUtf8().toStdString()));
    s.extra.set("tqQtScrollerOn", JsonValue(scrollerOn->isChecked()));
    s.extra.set("tqQtScrollerRate", JsonValue(scrollerRate->value()));
    s.extra.set("tqQtCcliAuthor",
                JsonValue(ccliAuthor->text().trimmed().toUtf8().toStdString()));
    s.extra.set("tqQtCcliArtist",
                JsonValue(ccliArtist->text().trimmed().toUtf8().toStdString()));
    s.extra.set("tqQtCcliTitle",
                JsonValue(ccliTitle->text().trimmed().toUtf8().toStdString()));
    s.extra.set("tqQtCcliPublisher",
                JsonValue(ccliPublisher->text().trimmed().toUtf8().toStdString()));
    s.extra.set("tqQtCcliYear", JsonValue(ccliYear->value()));
    s.extra.set("tqQtCcliNumber", JsonValue(ccliNumber->value()));
    applyAdvancedToExports();
    showStatus(QStringLiteral("高级设置已保存，导出与预览已按新设置。"));
    dialog->accept();
  });
  return dialog;
}

bool MainWindow::setPageTheme(int pageIdx, const QString& themeId) {
  if (pageIdx < 0) return false;
  if (themeId.isEmpty()) pageThemes_.erase(pageIdx);
  else pageThemes_[pageIdx] = themeId;
  refreshPreviewCanvas();
  scheduleAutoSave();
  return true;
}
QString MainWindow::pageThemeId(int pageIdx) const {
  auto it = pageThemes_.find(pageIdx);
  return it == pageThemes_.end() ? QString() : it->second;
}

bool MainWindow::importProFile(const QString& path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) {
    setError(QStringLiteral("无法读取文件：%1").arg(path));
    return false;
  }
  const QByteArray bytes = f.readAll();
  auto r = lyriccore::parseProImport(
      std::vector<uint8_t>(bytes.begin(), bytes.end()));
  if (r.pages.empty()) {
    setError(QStringLiteral("这个 .pro 里没有读到歌词页。"));
    return false;
  }
  if (!r.name.empty()) titleEdit_->setText(QString::fromUtf8(r.name));
  else titleEdit_->setText(QFileInfo(path).completeBaseName());
  if (!r.artist.empty()) artistEdit_->setText(QString::fromUtf8(r.artist));
  QStringList blocks;
  for (const auto& page : r.pages) {
    QStringList lines;
    if (!page.label.empty())
      lines << QString::fromUtf8(page.label);
    for (const auto& ln : page.lines) lines << QString::fromUtf8(ln);
    blocks << lines.join('\n');
  }
  input_->setPlainText(blocks.join(QStringLiteral("\n\n")));
  pages_.clear();
  recordRecentFile(path);
  showStatus(QStringLiteral("已导入 .pro（%1 页），请核对后清理并分页。")
                 .arg((int)r.pages.size()));
  return true;
}

bool MainWindow::importProThemeFile(const QString& path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) {
    setError(QStringLiteral("无法读取文件：%1").arg(path));
    return false;
  }
  const QByteArray bytes = f.readAll();
  auto r = lyriccore::parseProThemeImport(
      std::vector<uint8_t>(bytes.begin(), bytes.end()));
  if (r.styles.empty()) {
    setError(QStringLiteral("这个主题文件里没有读到文字样式。"));
    return false;
  }
  int added = 0;
  for (auto style : r.styles) {
    if (style.id.empty())
      style.id = "imported-" + std::to_string(importedThemes_.size() + 1);
    importedThemes_.erase(
        std::remove_if(importedThemes_.begin(), importedThemes_.end(),
                       [&](const lyriccore::ThemeStyle& t) {
                         return t.id == style.id;
                       }),
        importedThemes_.end());
    importedThemes_.push_back(style);
    ++added;
    if (themeList_) {
      auto* it = new QListWidgetItem(QString::fromUtf8(style.name), themeList_);
      it->setData(Qt::UserRole, QString::fromUtf8(style.id));
    }
  }
  scheduleAutoSave();
  showStatus(QStringLiteral("已导入主题样式 %1 个，可在样式页选用。").arg(added));
  return true;
}

bool MainWindow::exportProBundleTo(const QString& path) {
  if (pages_.empty() && !runPipeline()) return false;
  lyriccore::ProOptions opt;
  opt.setCanvas(canvas_);
  opt.fontName = fontFamily_.toUtf8().toStdString();
  opt.fontFamily = opt.fontName;
  opt.baseZhSizeAt720 = zhBaseSize_;
  opt.decoration = decoration_;
  opt.titleFollowsSongRule = titleFollows_;
  if (auto* t = resolveTheme(themeId_)) lyriccore::applyTheme(*t, opt);
  if (fontPageTouched_) {
    opt.fontName = fontFamily_.toUtf8().toStdString();
    opt.fontFamily = opt.fontName;
    opt.color = lyriccore::hexToRgb(textColorHex_.toUtf8().toStdString());
    opt.bold = bold_; opt.italic = italic_;
    opt.align = static_cast<lyriccore::TextAlign>(align_);
    opt.lineHeight = lineHeight_;
  }
  applyAdvToProOptions(opt);
  opt.withPinyin = pinyinCheck_->isChecked();
  opt.pinyinWithTone = toneCheck_->isChecked();
  opt.withEnglish = !englishCheck_ || englishCheck_->isChecked();
  const auto proBytes = lyriccore::exportPro(song_, pages_, opt);
  if (proBytes.empty()) {
    setError(QStringLiteral(".pro 生成失败。"));
    return false;
  }
  std::vector<uint8_t> mediaBytes, posterBytes;
  std::string mediaName, posterName;
  if (!previewBgVideoPath_.isEmpty()) {
    QFile mf(previewBgVideoPath_);
    const qint64 size = mf.size();
    if (size > 0 && size <= 100LL * 1024 * 1024 &&
        mf.open(QIODevice::ReadOnly)) {
      const QByteArray b = mf.readAll();
      mediaBytes.assign(b.begin(), b.end());
      mediaName = QFileInfo(previewBgVideoPath_).fileName().toUtf8().toStdString();
    } else if (size > 100LL * 1024 * 1024) {
      showStatus(QStringLiteral(
          "背景视频超过 100MB，未装入 .probundle（.pro 内仍保留引用）。"));
    }
  }
  const auto bundle = lyriccore::buildProBundle(
      song_.title.empty() ? titleEdit_->text().toUtf8().toStdString()
                          : song_.title,
      proBytes, mediaName, mediaBytes, posterName, posterBytes);
  const int wr = mwdetail::writeFileBytes(path, bundle.data(),
                                          (qint64)bundle.size());
  if (wr != 0) {
    setError(QStringLiteral("无法写入：%1").arg(path));
    return false;
  }
  recordRecentFile(path);
  showStatus(QStringLiteral("已导出 .probundle：%1").arg(path));
  return true;
}

// ---- 语义错字建议（只建议、不自动改）----
int MainWindow::runSemanticCheck() {
  semantic_ = lyriccore::semanticSuggestionsText(
      input_->toPlainText().toUtf8().toStdString());
  showStatus(semantic_.empty()
      ? QStringLiteral("语义检查完成：没有发现疑似错字。")
      : QStringLiteral("语义检查发现 %1 处疑似错字，只作建议、不会自动改。")
            .arg((int)semantic_.size()));
  return (int)semantic_.size();
}
bool MainWindow::acceptSemanticSuggestion(int idx) {
  if (idx < 0 || idx >= (int)semantic_.size()) return false;
  const auto sug = semantic_[(size_t)idx];
  QStringList lines = input_->toPlainText().split('\n');
  if (sug.line < 0 || sug.line >= lines.size()) return false;
  if (lines[sug.line] != QString::fromUtf8(sug.orig)) return false;
  lines[sug.line] = QString::fromUtf8(sug.suggestion);
  input_->setPlainText(lines.join('\n'));
  pages_.clear();
  semantic_.erase(semantic_.begin() + idx);
  return true;
}
bool MainWindow::ignoreSemanticSuggestion(int idx) {
  if (idx < 0 || idx >= (int)semantic_.size()) return false;
  semantic_.erase(semantic_.begin() + idx);
  return true;
}
QDialog* MainWindow::createSemanticDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("semanticDialog"));
  dialog->setWindowTitle(QStringLiteral("疑似错字建议（只建议，不自动改）"));
  dialog->resize(620, 440);
  auto* layout = new QVBoxLayout(dialog);
  auto* list = new QListWidget(dialog);
  list->setObjectName(QStringLiteral("semanticList"));
  auto refill = [this, list] {
    list->clear();
    for (const auto& s : semantic_)
      list->addItem(QStringLiteral("第%1行：「%2」→「%3」%4")
                        .arg(s.line + 1)
                        .arg(QString::fromUtf8(s.orig),
                             QString::fromUtf8(s.suggestion),
                             s.reason.empty()
                                 ? QString()
                                 : QStringLiteral("（%1）").arg(
                                       QString::fromUtf8(s.reason))));
  };
  refill();
  layout->addWidget(list, 1);
  auto* row = new QHBoxLayout();
  auto* accept = new QPushButton(QStringLiteral("接受所选"), dialog);
  accept->setObjectName(QStringLiteral("semanticAccept"));
  auto* ignore = new QPushButton(QStringLiteral("忽略所选"), dialog);
  ignore->setObjectName(QStringLiteral("semanticIgnore"));
  auto* acceptAll = new QPushButton(QStringLiteral("全部接受"), dialog);
  acceptAll->setObjectName(QStringLiteral("semanticAcceptAll"));
  auto* close = new QPushButton(QStringLiteral("关闭"), dialog);
  row->addWidget(accept); row->addWidget(ignore);
  row->addWidget(acceptAll); row->addStretch(); row->addWidget(close);
  layout->addLayout(row);
  connect(accept, &QPushButton::clicked, dialog,
          [this, list, refill] {
            if (acceptSemanticSuggestion(list->currentRow())) refill();
          });
  connect(ignore, &QPushButton::clicked, dialog,
          [this, list, refill] {
            if (ignoreSemanticSuggestion(list->currentRow())) refill();
          });
  connect(acceptAll, &QPushButton::clicked, dialog, [this, refill] {
    while (!semantic_.empty() && acceptSemanticSuggestion(0)) {}
    refill();
  });
  connect(close, &QPushButton::clicked, dialog, &QDialog::accept);
  return dialog;
}

// ---- 设置预设 ----
bool MainWindow::saveSettingsPreset(const QString& name) {
  if (name.trimmed().isEmpty()) return false;
  lyriccore::Settings snap = adv_;
  snap.maxChars = maxChars_;
  snap.perSlide = maxLines_;
  snap.titleSlideOn = titlePage_;
  snap.textColor = textColorHex_.toUtf8().toStdString();
  snap.bold = bold_; snap.italic = italic_;
  snap.lineHeight = lineHeight_;
  snap.align = align_ == 0 ? "left" : align_ == 1 ? "right" : "center";
  const std::string id = lyriccore::savePresetAs(
      presets_, name.trimmed().toUtf8().toStdString(), snap);
  if (id.empty()) return false;
  scheduleAutoSave();
  showStatus(QStringLiteral("设置预设已保存：%1").arg(name.trimmed()));
  return true;
}
bool MainWindow::applySettingsPreset(const QString& name) {
  for (const auto& p : presets_) {
    if (p.name != name.trimmed().toUtf8().toStdString()) continue;
    adv_ = p.typedSettings();
    maxChars_ = qBound(4, (int)adv_.maxChars, 200);
    maxLines_ = qBound(1, (int)adv_.perSlide, 8);
    titlePage_ = adv_.titleSlideOn;
    textColorHex_ = QString::fromUtf8(adv_.textColor);
    bold_ = adv_.bold; italic_ = adv_.italic;
    lineHeight_ = adv_.lineHeight;
    align_ = adv_.align == "left" ? 0 : adv_.align == "right" ? 1 : 2;
    if (!song_.sections.empty()) repaginate();
    refreshPreviewCanvas();
    scheduleAutoSave();
    showStatus(QStringLiteral("已应用设置预设：%1").arg(name.trimmed()));
    return true;
  }
  return false;
}
bool MainWindow::deleteSettingsPreset(const QString& name) {
  for (const auto& p : presets_) {
    if (p.name != name.trimmed().toUtf8().toStdString()) continue;
    const bool ok = lyriccore::removePreset(presets_, p.id);
    if (newSongPreset_ == name.trimmed()) newSongPreset_.clear();
    if (ok) scheduleAutoSave();
    return ok;
  }
  return false;
}
QStringList MainWindow::settingsPresetNames() const {
  QStringList out;
  for (const auto& p : presets_) out << QString::fromUtf8(p.name);
  return out;
}
bool MainWindow::setNewSongPreset(const QString& name) {
  if (!name.trimmed().isEmpty() &&
      !settingsPresetNames().contains(name.trimmed()))
    return false;
  newSongPreset_ = name.trimmed();
  scheduleAutoSave();
  return true;
}
QDialog* MainWindow::createPresetsDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("presetsDialog"));
  dialog->setWindowTitle(QStringLiteral("设置预设"));
  dialog->resize(520, 420);
  auto* layout = new QVBoxLayout(dialog);
  auto* list = new QListWidget(dialog);
  list->setObjectName(QStringLiteral("presetList"));
  auto refill = [this, list] {
    list->clear();
    for (const QString& n : settingsPresetNames())
      list->addItem(n + (n == newSongPreset_
                             ? QStringLiteral("（新歌默认）") : QString()));
  };
  refill();
  layout->addWidget(list, 1);
  auto* nameEdit = new QLineEdit(dialog);
  nameEdit->setObjectName(QStringLiteral("presetNameEdit"));
  nameEdit->setPlaceholderText(QStringLiteral("预设名"));
  layout->addWidget(nameEdit);
  auto* row = new QHBoxLayout();
  auto mk = [&](const char* obj, const QString& label, auto fn) {
    auto* b = new QPushButton(label, dialog);
    b->setObjectName(QLatin1String(obj));
    connect(b, &QPushButton::clicked, dialog, fn);
    row->addWidget(b);
  };
  mk("presetSave", QStringLiteral("保存当前为预设"), [this, nameEdit, refill] {
    if (saveSettingsPreset(nameEdit->text())) refill();
  });
  mk("presetApply", QStringLiteral("应用所选"), [this, list] {
    if (auto* it = list->currentItem())
      applySettingsPreset(it->text().remove(QStringLiteral("（新歌默认）")));
  });
  mk("presetDelete", QStringLiteral("删除所选"), [this, list, refill] {
    if (auto* it = list->currentItem())
      if (deleteSettingsPreset(
              it->text().remove(QStringLiteral("（新歌默认）"))))
        refill();
  });
  mk("presetNewSong", QStringLiteral("设为新歌默认"), [this, list, refill] {
    if (auto* it = list->currentItem())
      if (setNewSongPreset(
              it->text().remove(QStringLiteral("（新歌默认）"))))
        refill();
  });
  layout->addLayout(row);
  auto* hint = new QLabel(QStringLiteral(
      "新歌默认：载入示例/新建时沿用所选预设；未设则用当前设置。"), dialog);
  hint->setWordWrap(true);
  layout->addWidget(hint);
  return dialog;
}

// ---- 预览背景视频（Qt Multimedia，循环播放帧进预览画布）----
bool MainWindow::setPreviewBackgroundVideo(const QString& path) {
  if (path.isEmpty()) {
    if (bgPlayer_) static_cast<QMediaPlayer*>(bgPlayer_)->stop();
    previewBgVideoPath_.clear();
    if (previewCanvas_) previewCanvas_->setBackgroundFrame(QPixmap());
    scheduleAutoSave();
    return true;
  }
  const QString ext = QFileInfo(path).suffix().toLower();
  if (ext != "mp4" && ext != "mov") {
    setError(QStringLiteral("背景视频只支持 MP4/MOV。"));
    return false;
  }
  if (!QFile::exists(path)) {
    setError(QStringLiteral("背景视频文件不存在：%1").arg(path));
    return false;
  }
  if (!bgPlayer_) {
    auto* player = new QMediaPlayer(this);
    auto* sink = new QVideoSink(this);
    player->setVideoSink(sink);
    player->setLoops(QMediaPlayer::Infinite);
    connect(sink, &QVideoSink::videoFrameChanged, this,
            [this](const QVideoFrame& frame) {
              if (!previewCanvas_ || !frame.isValid()) return;
              const QImage img = frame.toImage();
              if (!img.isNull())
                previewCanvas_->setBackgroundFrame(QPixmap::fromImage(img));
            });
    bgPlayer_ = player;
    bgVideoSink_ = sink;
  }
  auto* player = static_cast<QMediaPlayer*>(bgPlayer_);
  player->setSource(QUrl::fromLocalFile(path));
  player->play();
  previewBgVideoPath_ = path;
  scheduleAutoSave();
  showStatus(QFileInfo(path).size() > 100LL * 1024 * 1024
      ? QStringLiteral("背景视频已载入预览（超过 100MB，导出 .probundle 时不装入）。")
      : QStringLiteral("背景视频已载入预览，导出 .pro/.probundle 时随包。"));
  return true;
}
bool MainWindow::backgroundVideoPlaying() const {
  return bgPlayer_ &&
         static_cast<QMediaPlayer*>(bgPlayer_)->playbackState() ==
             QMediaPlayer::PlayingState;
}
void MainWindow::toggleBackgroundVideo() {
  if (!bgPlayer_) return;
  auto* player = static_cast<QMediaPlayer*>(bgPlayer_);
  if (player->playbackState() == QMediaPlayer::PlayingState) player->pause();
  else player->play();
}

// ---- 演示窗（操作端与输出分离，选屏幕全屏翻页）----
namespace {
class PresentWindow : public QWidget {
 public:
  MainWindow* owner = nullptr;
  PreviewCanvas* canvas = nullptr;
  explicit PresentWindow(QWidget* parent = nullptr) : QWidget(parent) {
    setObjectName(QStringLiteral("presentWindow"));
    setWindowTitle(QStringLiteral("演示"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    canvas = new PreviewCanvas(this);
    layout->addWidget(canvas);
    setFocusPolicy(Qt::StrongFocus);
  }
 protected:
  void keyPressEvent(QKeyEvent* e) override {
    if (!owner) return;
    if (e->key() == Qt::Key_Escape) owner->closePresentWindow();
    else if (e->key() == Qt::Key_Right || e->key() == Qt::Key_Space ||
             e->key() == Qt::Key_PageDown)
      owner->presentSetPage(owner->presentPage() + 1);
    else if (e->key() == Qt::Key_Left || e->key() == Qt::Key_PageUp)
      owner->presentSetPage(owner->presentPage() - 1);
    else QWidget::keyPressEvent(e);
  }
  void mousePressEvent(QMouseEvent*) override {
    if (owner) owner->presentSetPage(owner->presentPage() + 1);
  }
};
}  // namespace

bool MainWindow::presentToScreen(int screenIdx) {
  if (pages_.empty() && !runPipeline()) return false;
  if (!presentWindow_) {
    auto* w = new PresentWindow(nullptr);
    w->owner = this;
    presentWindow_ = w;
  }
  auto* w = static_cast<PresentWindow*>(presentWindow_);
  const auto screens = QGuiApplication::screens();
  QScreen* screen = (screenIdx >= 0 && screenIdx < screens.size())
                        ? screens[screenIdx]
                        : QGuiApplication::primaryScreen();
  if (screen) w->setGeometry(screen->geometry());
  presentPage_ = qBound(0, currentPreviewPage_, (int)pages_.size() - 1);
  refreshPresentWindow();
  w->showFullScreen();
  w->raise();
  w->setFocus();
  return true;
}
void MainWindow::presentSetPage(int idx) {
  if (pages_.empty()) return;
  presentPage_ = qBound(0, idx, (int)pages_.size() - 1);
  selectPreviewPage(presentPage_);  // 操作端同步页号
  refreshPresentWindow();
}
void MainWindow::refreshPresentWindow() {
  if (!presentWindow_ || presentPage_ < 0 ||
      presentPage_ >= (int)pages_.size())
    return;
  auto* w = static_cast<PresentWindow*>(presentWindow_);
  PreviewCanvas::Options opt;
  opt.withPinyin = pinyinCheck_ && pinyinCheck_->isChecked();
  opt.pinyinTone = toneCheck_ && toneCheck_->isChecked();
  opt.withEnglish = !englishCheck_ || englishCheck_->isChecked();
  opt.zhBaseSizeAt720 = zhBaseSize_;
  opt.fontFamily = fontFamily_;
  opt.textColorHex = textColorHex_;
  opt.bold = bold_; opt.italic = italic_; opt.align = align_;
  const QString ptid = pageThemeId(presentPage_);
  opt.themeId = ptid.isEmpty() ? themeId_ : ptid;
  opt.shapeKind = QString::fromUtf8(adv_.shapeKind);
  opt.shapeFill = QString::fromUtf8(adv_.shapeFill);
  opt.shapeFillAlpha = adv_.shapeFillAlpha;
  opt.shapeStrokeOn = adv_.shapeStrokeOn;
  opt.shapeStrokeW = adv_.shapeStrokeW;
  opt.shapeStrokeColor = QString::fromUtf8(adv_.shapeStrokeColor);
  opt.shapePos = QString::fromUtf8(adv_.shapePos);
  if (!previewBgPath_.isEmpty()) w->canvas->setBackgroundImage(previewBgPath_);
  w->canvas->setPage(&pages_[(size_t)presentPage_],
                     resolveTheme(opt.themeId), decoration_, canvas_, opt);
}
void MainWindow::closePresentWindow() {
  if (presentWindow_) {
    presentWindow_->close();
    presentWindow_->deleteLater();
    presentWindow_ = nullptr;
  }
  presentPage_ = -1;
}
QDialog* MainWindow::createPresentDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("presentDialog"));
  dialog->setWindowTitle(QStringLiteral("演示（输出屏幕）"));
  auto* layout = new QVBoxLayout(dialog);
  auto* label = new QLabel(QStringLiteral(
      "选择输出屏幕后全屏演示：→/空格/点击下一页，← 上一页，Esc 退出；"
      "操作端点选页面同步。"), dialog);
  label->setWordWrap(true);
  layout->addWidget(label);
  auto* screens = new QListWidget(dialog);
  screens->setObjectName(QStringLiteral("presentScreens"));
  const auto all = QGuiApplication::screens();
  for (int i = 0; i < all.size(); ++i)
    screens->addItem(QStringLiteral("%1（%2×%3）")
                         .arg(all[i]->name())
                         .arg(all[i]->geometry().width())
                         .arg(all[i]->geometry().height()));
  if (!all.isEmpty()) screens->setCurrentRow(all.size() > 1 ? 1 : 0);
  layout->addWidget(screens);
  auto* row = new QHBoxLayout();
  auto* start = new QPushButton(QStringLiteral("开始演示"), dialog);
  start->setObjectName(QStringLiteral("presentStart"));
  auto* cancel = new QPushButton(QStringLiteral("取消"), dialog);
  row->addStretch(); row->addWidget(cancel); row->addWidget(start);
  layout->addLayout(row);
  connect(cancel, &QPushButton::clicked, dialog, &QDialog::reject);
  connect(start, &QPushButton::clicked, dialog, [this, dialog, screens] {
    dialog->accept();
    presentToScreen(screens->currentRow());
  });
  return dialog;
}

// ---- 右键菜单 + 无障碍 ----
void MainWindow::setupContextMenusAndAccessibility() {
  setAccessibleName(QStringLiteral("Pro Pages tool 主窗口"));
  if (input_) {
    input_->setAccessibleName(QStringLiteral("歌词输入框"));
    input_->setAccessibleDescription(
        QStringLiteral("粘贴或输入歌词，段落名单独一行"));
  }
  if (preview_) {
    preview_->setAccessibleName(QStringLiteral("分页列表"));
    preview_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(preview_, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
              auto* item = preview_->itemAt(pos);
              if (!item) return;
              const int row = preview_->row(item);
              selectPreviewPage(row);
              QMenu menu(this);
              menu.addAction(QStringLiteral("放大查看"), this, [this, row] {
                createPreviewZoomDialog(row)->exec();
              });
              menu.addAction(QStringLiteral("从此页演示"), this, [this, row] {
                presentPage_ = row;
                createPresentDialog()->exec();
              });
              auto* themeMenu = menu.addMenu(QStringLiteral("本页主题"));
              themeMenu->addAction(QStringLiteral("跟随全歌"), this,
                                   [this, row] { setPageTheme(row, QString()); });
              for (const auto& t : lyriccore::builtinThemes()) {
                const QString id = QString::fromUtf8(t.id);
                themeMenu->addAction(QString::fromUtf8(t.name), this,
                                     [this, row, id] { setPageTheme(row, id); });
              }
              for (const auto& t : importedThemes_) {
                const QString id = QString::fromUtf8(t.id);
                themeMenu->addAction(QString::fromUtf8(t.name), this,
                                     [this, row, id] { setPageTheme(row, id); });
              }
              menu.addAction(QStringLiteral("复制分页文本"), this,
                             [this] { copyPagedText(); });
              menu.exec(preview_->mapToGlobal(pos));
            });
  }
  if (libraryList_) {
    libraryList_->setAccessibleName(QStringLiteral("歌库歌曲列表"));
    libraryList_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(libraryList_, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
              auto* item = libraryList_->itemAt(pos);
              if (!item) return;
              const int row = libraryList_->row(item);
              QMenu menu(this);
              menu.addAction(QStringLiteral("载入所选歌"), this,
                             [this, row] { loadLibrarySong(row); });
              auto* catMenu = menu.addMenu(QStringLiteral("归类到"));
              for (auto& e :
                   lyriccore::flattenCategoryTree(library_.categoryTree)) {
                const QString id = QString::fromUtf8(e.id);
                catMenu->addAction(QString::fromUtf8(e.path), this,
                                   [this, row, id] {
                                     setSongCategories(row, {id});
                                   });
              }
              catMenu->addAction(QStringLiteral("取消归类"), this,
                                 [this, row] { setSongCategories(row, {}); });
              menu.addAction(QStringLiteral("删除所选歌"), this,
                             [this, row] { deleteLibrarySong(row); });
              menu.exec(libraryList_->mapToGlobal(pos));
            });
  }
  if (sectionList_) {
    sectionList_->setAccessibleName(QStringLiteral("段落列表"));
    sectionList_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(sectionList_, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
              auto* item = sectionList_->itemAt(pos);
              if (!item) return;
              const int row = sectionList_->row(item);
              QMenu menu(this);
              menu.addAction(QStringLiteral("上移"), this,
                             [this, row] { moveSection(row, -1); });
              menu.addAction(QStringLiteral("下移"), this,
                             [this, row] { moveSection(row, 1); });
              menu.addAction(QStringLiteral("删除段落"), this,
                             [this, row] { removeSection(row); });
              menu.exec(sectionList_->mapToGlobal(pos));
            });
  }
  if (themeList_) themeList_->setAccessibleName(QStringLiteral("主题列表"));
  if (categoryTree_) categoryTree_->setAccessibleName(QStringLiteral("分类树"));
  if (previewCanvas_)
    previewCanvas_->setAccessibleName(QStringLiteral("分页预览画布"));
  // 键盘流程：主要按钮可聚焦（默认 Tab 顺序即控件创建顺序）
  for (auto* b : findChildren<QPushButton*>())
    if (b->accessibleName().isEmpty()) b->setAccessibleName(b->text());
}
