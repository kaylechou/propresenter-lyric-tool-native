// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include <QLineEdit>
#include <QListWidget>
#include <QCheckBox>
#include <QDialog>
#include <QDir>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <algorithm>
#include "preview_canvas.hpp"

void MainWindow::setSettingsDir(const QString& dirPath) {
  settingsDir_ = dirPath;
}
bool MainWindow::saveSettingsNow() {
  QString dir = settingsDir_;
  if (dir.isEmpty())
    dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  QDir().mkpath(dir);
  QSettings st(dir + QStringLiteral("/settings.ini"), QSettings::IniFormat);
  st.setValue(QStringLiteral("tqUiLang"), uiLang_);
  st.setValue(QStringLiteral("tqTitleSlideOn"), titlePage_ ? "1" : "0");
  st.setValue(QStringLiteral("tqQtUiTheme"), uiTheme_);
  st.setValue(QStringLiteral("tqQtThemeId"), themeId_);
  st.setValue(QStringLiteral("tqQtFontFamily"), fontFamily_);
  st.setValue(QStringLiteral("tqQtZhBaseSize"), zhBaseSize_);
  st.setValue(QStringLiteral("tqQtToneOn"),
              toneCheck_ && toneCheck_->isChecked() ? "1" : "0");
  st.setValue(QStringLiteral("tqQtPinyinOn"),
              pinyinCheck_ && pinyinCheck_->isChecked() ? "1" : "0");
  st.setValue(QStringLiteral("tqQtTitleFollows"), titleFollows_ ? "1" : "0");
  st.setValue(QStringLiteral("tqQtDecoration"), decorationKind());
  st.setValue(QStringLiteral("tqQtMaxChars"), maxChars_);
  st.setValue(QStringLiteral("tqQtMaxLines"), maxLines_);
  // 画布记录：未设置时不写（且清掉旧键），保证首启判定不被默认占位污染。
  if (canvasConfigured_) {
    st.setValue(QStringLiteral("tqQtCanvasW"), canvas_.width);
    st.setValue(QStringLiteral("tqQtCanvasH"), canvas_.height);
  } else {
    st.remove(QStringLiteral("tqQtCanvasW"));
    st.remove(QStringLiteral("tqQtCanvasH"));
  }
  st.setValue(QStringLiteral("tqExportFolderPath"), dir);
  // 0.4.0：高级设置/预设/逐页主题/背景视频/导入主题
  st.setValue(QStringLiteral("tqQtAdvSettings"),
              QString::fromUtf8(adv_.serialize(-1)));
  st.setValue(QStringLiteral("tqSettingsPresets"),
              QString::fromUtf8(lyriccore::serializePresets(presets_, -1)));
  st.setValue(QStringLiteral("tqQtNewSongPreset"), newSongPreset_);
  {
    QStringList pts;
    for (const auto& [idx, id] : pageThemes_)
      pts << QString::number(idx) + "=" + id;
    st.setValue(QStringLiteral("tqQtPageThemes"), pts);
  }
  st.setValue(QStringLiteral("tqQtPreviewBgVideo"), previewBgVideoPath_);
  {
    lyriccore::JsonValue arr = lyriccore::JsonValue::makeArray();
    for (const auto& t : importedThemes_) {
      lyriccore::JsonValue o = lyriccore::JsonValue::makeObject();
      o.set("id", lyriccore::JsonValue(t.id));
      o.set("name", lyriccore::JsonValue(t.name));
      o.set("fontFamily", lyriccore::JsonValue(t.fontFamily));
      o.set("size", lyriccore::JsonValue(t.size));
      o.set("colorHex", lyriccore::JsonValue(t.colorHex));
      o.set("bold", lyriccore::JsonValue(t.bold));
      o.set("italic", lyriccore::JsonValue(t.italic));
      o.set("strokeWidth", lyriccore::JsonValue(t.strokeWidth));
      o.set("strokeColorHex", lyriccore::JsonValue(t.strokeColorHex));
      arr.arrayValue.push_back(o);
    }
    st.setValue(QStringLiteral("tqQtImportedThemes"),
                QString::fromUtf8(lyriccore::stringifyJson(arr, -1)));
  }
  // 0.2.0：最近文件/预览背景/窗口状态记忆
  st.setValue(QStringLiteral("tqQtRecentFiles"), recentFiles_);
  st.setValue(QStringLiteral("tqQtAiProvider"), aiProviderId_);
  st.setValue(QStringLiteral("tqQtAiModel"), aiModel_);
  st.setValue(QStringLiteral("tqQtAiEndpoint"), aiEndpointOverride_);
  st.setValue(QStringLiteral("tqQtPreviewBg"), previewBgPath_);
  st.setValue(QStringLiteral("tqQtWinGeometry"),
              QString::fromLatin1(saveGeometry().toBase64()));
  st.setValue(QStringLiteral("tqQtWinState"),
              QString::fromLatin1(saveState().toBase64()));
  st.setValue(QStringLiteral("tqQtWinW"), width());
  st.setValue(QStringLiteral("tqQtWinH"), height());
  st.setValue(QStringLiteral("tqQtWinMax"), isMaximized() ? "1" : "0");
  st.sync();
  // 本地 JSON：歌库 + 样式模板（tqSectionStyleTemplates 形状）
  QFile lf(dir + QStringLiteral("/library.json"));
  if (lf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    const std::string json = lyriccore::serializeLibrary(library_, "");
    lf.write(json.data(), (qint64)json.size());
  }
  lyriccore::JsonValue arr = lyriccore::JsonValue::makeArray();
  for (const auto& t : templates_) {
    lyriccore::JsonValue style = lyriccore::JsonValue::makeObject();
    auto putS = [&](const char* k, const std::optional<std::string>& v){
      style.set(k, v ? lyriccore::JsonValue(*v) : lyriccore::JsonValue()); };
    auto putN = [&](const char* k, const std::optional<double>& v){
      style.set(k, v ? lyriccore::JsonValue(*v) : lyriccore::JsonValue()); };
    auto putB = [&](const char* k, const std::optional<bool>& v){
      style.set(k, v ? lyriccore::JsonValue(*v) : lyriccore::JsonValue()); };
    putS("font", t.font); putN("size", t.size); putS("color", t.color);
    putB("bold", t.bold); putB("italic", t.italic); putS("align", t.align);
    putN("lh", t.lh); putN("strokeW", t.strokeW);
    putS("strokeColor", t.strokeColor);
    if (t.shadowJson) {
      auto v = lyriccore::parseJson(*t.shadowJson);
      style.set("shadow", v ? *v : lyriccore::JsonValue());
    } else style.set("shadow", lyriccore::JsonValue());
    lyriccore::JsonValue o = lyriccore::JsonValue::makeObject();
    o.set("id", lyriccore::JsonValue(t.id));
    o.set("name", lyriccore::JsonValue(t.name));
    o.set("style", style);
    arr.arrayValue.push_back(o);
  }
  QFile tf(dir + QStringLiteral("/templates.json"));
  if (tf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    const std::string json = lyriccore::stringifyJson(arr, 2);
    tf.write(json.data(), (qint64)json.size());
  }
  return st.status() == QSettings::NoError;
}
bool MainWindow::loadSettingsNow() {
  QString dir = settingsDir_;
  if (dir.isEmpty()) {
    dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    // 0.1.2 改名迁移：0.1.0 数据在同级 ProPagesToolNative/，
    // 新目录无 settings.ini 时拷入设置/歌库/模板，旧目录保留不删。
    if (!QFile::exists(dir + QStringLiteral("/settings.ini"))) {
      const QString oldDir = QFileInfo(dir).absolutePath() +
                             QStringLiteral("/ProPagesToolNative");
      if (QFile::exists(oldDir + QStringLiteral("/settings.ini"))) {
        QDir().mkpath(dir);
        for (const char* f : {"settings.ini", "library.json", "templates.json"}) {
          const QString src = oldDir + QLatin1Char('/') + QLatin1String(f);
          const QString dst = dir + QLatin1Char('/') + QLatin1String(f);
          if (QFile::exists(src) && !QFile::exists(dst)) QFile::copy(src, dst);
        }
      }
    }
  }
  QSettings st(dir + QStringLiteral("/settings.ini"), QSettings::IniFormat);
  if (st.contains(QStringLiteral("tqUiLang")))
    setUiLangCode(st.value(QStringLiteral("tqUiLang")).toString());
  titlePage_ = st.value(QStringLiteral("tqTitleSlideOn"), "1").toString() != "0";
  if (st.contains(QStringLiteral("tqQtUiTheme")))
    setUiThemeId(st.value(QStringLiteral("tqQtUiTheme")).toString());
  themeId_ = st.value(QStringLiteral("tqQtThemeId"), themeId_).toString();
  setFontFamily(st.value(QStringLiteral("tqQtFontFamily"), fontFamily_).toString());
  setZhBaseSize(st.value(QStringLiteral("tqQtZhBaseSize"), zhBaseSize_).toDouble());
  if (toneCheck_)
    toneCheck_->setChecked(
        st.value(QStringLiteral("tqQtToneOn"), "1").toString() != "0");
  if (pinyinCheck_)
    pinyinCheck_->setChecked(
        st.value(QStringLiteral("tqQtPinyinOn"), "1").toString() != "0");
  setTitleFollowsSongRule(
      st.value(QStringLiteral("tqQtTitleFollows"), "1").toString() != "0");
  setDecorationKind(st.value(QStringLiteral("tqQtDecoration"),
                             decorationKind()).toInt());
  if (st.contains(QStringLiteral("tqQtAiProvider")))
    setAiProvider(st.value(QStringLiteral("tqQtAiProvider")).toString());
  if (st.contains(QStringLiteral("tqQtAiModel")))
    setAiModel(st.value(QStringLiteral("tqQtAiModel")).toString());
  aiEndpointOverride_ =
      st.value(QStringLiteral("tqQtAiEndpoint")).toString().trimmed();
  if (aiEndpointEdit_) aiEndpointEdit_->setText(aiEndpointOverride_);
  // 画布记录：两键齐全且过 core 校验才算已设置，否则首启走向导。
  canvasConfigured_ = false;
  if (st.contains(QStringLiteral("tqQtCanvasW")) &&
      st.contains(QStringLiteral("tqQtCanvasH"))) {
    const auto parsed = lyriccore::parseCanvasSize(
        st.value(QStringLiteral("tqQtCanvasW")).toString().toStdString() +
        "x" +
        st.value(QStringLiteral("tqQtCanvasH")).toString().toStdString());
    if (parsed) { canvas_ = *parsed; canvasConfigured_ = true; }
  }
  refreshCanvasUi();
  maxChars_ = st.value(QStringLiteral("tqQtMaxChars"), maxChars_).toInt();
  maxLines_ = st.value(QStringLiteral("tqQtMaxLines"), maxLines_).toInt();
  QFile lf(dir + QStringLiteral("/library.json"));
  if (lf.open(QIODevice::ReadOnly)) {
    auto r = lyriccore::parseImport(
        QString::fromUtf8(lf.readAll()).toUtf8().toStdString());
    if (r.ok) library_ = r.library;
  }
  QFile tf(dir + QStringLiteral("/templates.json"));
  if (tf.open(QIODevice::ReadOnly)) {
    auto v = lyriccore::parseJson(
        QString::fromUtf8(tf.readAll()).toUtf8().toStdString());
    templates_.clear();
    if (v && v->isArray()) {
      for (const auto& item : v->arrayValue) {
        if (!item.isObject()) continue;
        lyriccore::SectionStyleTemplate t;
        if (auto* x = item.find("id"); x && x->isString()) t.id = x->stringValue;
        if (auto* x = item.find("name"); x && x->isString())
          t.name = x->stringValue;
        if (auto* stl = item.find("style"); stl && stl->isObject()) {
          auto getS = [&](const char* k, std::optional<std::string>& dst){
            if (auto* x = stl->find(k); x && x->isString()) dst = x->stringValue; };
          auto getN = [&](const char* k, std::optional<double>& dst){
            if (auto* x = stl->find(k); x && x->isNumber()) dst = x->numberValue; };
          auto getB = [&](const char* k, std::optional<bool>& dst){
            if (auto* x = stl->find(k); x && x->isBool()) dst = x->boolValue; };
          getS("font", t.font); getN("size", t.size); getS("color", t.color);
          getB("bold", t.bold); getB("italic", t.italic);
          getS("align", t.align); getN("lh", t.lh);
          getN("strokeW", t.strokeW); getS("strokeColor", t.strokeColor);
          if (auto* x = stl->find("shadow"); x && x->isObject())
            t.shadowJson = lyriccore::stringifyJson(*x, -1);
        }
        if (!t.name.empty()) templates_.push_back(t);
      }
    }
    if (templateList_) {
      templateList_->clear();
      for (auto& t : templates_)
        templateList_->addItem(QString::fromUtf8(t.name));
    }
  }
  // 0.2.0：最近文件/预览背景/窗口状态恢复；载入完成即启用自动落盘
  recentFiles_ = st.value(QStringLiteral("tqQtRecentFiles")).toStringList();
  rebuildRecentMenu();
  previewBgPath_ =
      st.value(QStringLiteral("tqQtPreviewBg")).toString();
  if (!previewBgPath_.isEmpty() && previewCanvas_)
    previewCanvas_->setBackgroundImage(previewBgPath_);
  const QByteArray geo = QByteArray::fromBase64(
      st.value(QStringLiteral("tqQtWinGeometry")).toString().toLatin1());
  if (!geo.isEmpty()) restoreGeometry(geo);
  const QByteArray wst = QByteArray::fromBase64(
      st.value(QStringLiteral("tqQtWinState")).toString().toLatin1());
  if (!wst.isEmpty()) restoreState(wst);
  // 显式宽高兜底（offscreen/无边框环境 saveGeometry 不可靠时仍恢复）
  const int winW = st.value(QStringLiteral("tqQtWinW"), 0).toInt();
  const int winH = st.value(QStringLiteral("tqQtWinH"), 0).toInt();
  if (winW >= 640 && winH >= 480) resize(winW, winH);
  if (st.value(QStringLiteral("tqQtWinMax")).toString() == "1")
    setWindowState(windowState() | Qt::WindowMaximized);
  // 0.4.0 恢复
  if (st.contains(QStringLiteral("tqQtAdvSettings"))) {
    if (auto s = lyriccore::Settings::parse(
            st.value(QStringLiteral("tqQtAdvSettings")).toString()
                .toUtf8().toStdString()))
      adv_ = *s;
  }
  presets_ = lyriccore::parsePresets(
      st.value(QStringLiteral("tqSettingsPresets")).toString()
          .toUtf8().toStdString());
  newSongPreset_ = st.value(QStringLiteral("tqQtNewSongPreset")).toString();
  pageThemes_.clear();
  for (const QString& pt :
       st.value(QStringLiteral("tqQtPageThemes")).toStringList()) {
    const int eq = pt.indexOf('=');
    if (eq > 0) pageThemes_[pt.left(eq).toInt()] = pt.mid(eq + 1);
  }
  if (auto v = lyriccore::parseJson(
          st.value(QStringLiteral("tqQtImportedThemes")).toString()
              .toUtf8().toStdString());
      v && v->isArray()) {
    importedThemes_.clear();
    for (const auto& item : v->arrayValue) {
      if (!item.isObject()) continue;
      lyriccore::ThemeStyle t;
      auto gs = [&](const char* k, std::string& dst) {
        if (auto* x = item.find(k); x && x->isString()) dst = x->stringValue;
      };
      auto gn = [&](const char* k, double& dst) {
        if (auto* x = item.find(k); x && x->isNumber()) dst = x->numberValue;
      };
      auto gb = [&](const char* k, bool& dst) {
        if (auto* x = item.find(k); x && x->isBool()) dst = x->boolValue;
      };
      gs("id", t.id); gs("name", t.name); gs("fontFamily", t.fontFamily);
      t.fontName = t.fontFamily;
      gn("size", t.size); gs("colorHex", t.colorHex);
      gb("bold", t.bold); gb("italic", t.italic);
      gn("strokeWidth", t.strokeWidth); gs("strokeColorHex", t.strokeColorHex);
      t.hasShadow = false;
      if (!t.id.empty()) {
        importedThemes_.push_back(t);
        if (themeList_) {
          auto* it = new QListWidgetItem(QString::fromUtf8(t.name), themeList_);
          it->setData(Qt::UserRole, QString::fromUtf8(t.id));
        }
      }
    }
  }
  {
    const QString bgv =
        st.value(QStringLiteral("tqQtPreviewBgVideo")).toString();
    if (!bgv.isEmpty() && QFile::exists(bgv))
      setPreviewBackgroundVideo(bgv);
  }
  refreshLibraryUi();
  refreshPreviewCanvas();
  autoSaveEnabled_ = true;
  return true;
}


// ---- 画布屏幕（2026-12-16 首次设置向导 + 设置入口同一对话框）----
void MainWindow::refreshCanvasUi() {
  if (!canvasLabel_) return;
  canvasLabel_->setText(canvasConfigured_
      ? uiTr(QStringLiteral("qt.canvasCurrent"))
            .arg(canvas_.width).arg(canvas_.height)
      : uiTr(QStringLiteral("qt.canvasUnset")));
}
bool MainWindow::setCanvasSize(int width, int height) {
  if (!lyriccore::isValidCanvasSize(width, height)) return false;
  canvas_ = lyriccore::CanvasSize{width, height};
  canvasConfigured_ = true;
  refreshCanvasUi();
  // 预览/分页校验/装饰按新画布重算（分页字数/行数不变，整块入画布
  // 校验与装饰几何随画布）；导出在构造 options 时读 canvas_。
  if (!song_.sections.empty()) repaginate();
  else refreshPreview();
  scheduleAutoSave();
  return true;
}
QDialog* MainWindow::createCanvasSetupDialog() {
  auto* dialog = new QDialog(this);
  dialog->setObjectName(QStringLiteral("canvasSetupDialog"));
  dialog->setWindowTitle(uiTr(canvasConfigured_
      ? QStringLiteral("qt.canvasSettingsTitle")
      : QStringLiteral("qt.canvasWizardTitle")));
  dialog->setModal(true);
  auto* layout = new QVBoxLayout(dialog);
  auto* desc = new QLabel(dialog);
  desc->setObjectName(QStringLiteral("canvasDesc"));
  desc->setWordWrap(true);
  // 文案数字取代码实际基准：zhBaseSize_ 为 720 高口径（默认 84），
  // 1080 高按高比例即 zhBaseSize_*1.5（默认 126）。
  desc->setText(uiTr(QStringLiteral("qt.canvasDesc"))
      .arg(QString::number(zhBaseSize_, 'f', 0),
           QString::number(lyriccore::zhSizeAtCanvas(zhBaseSize_, 1080),
                           'f', 0)));
  layout->addWidget(desc);
  auto* presetLabel = new QLabel(uiTr(QStringLiteral("qt.canvasPresetLabel")),
                                 dialog);
  layout->addWidget(presetLabel);
  std::vector<QRadioButton*> presets;
  const auto& presetSizes = lyriccore::canvasPresets();
  for (size_t i = 0; i < presetSizes.size(); ++i) {
    const auto& c = presetSizes[i];
    QString text = QStringLiteral("%1 \u00d7 %2").arg(c.width).arg(c.height);
    if (c.width * 3 == c.height * 4) text += QStringLiteral(" (4:3)");
    auto* radio = new QRadioButton(text, dialog);
    radio->setObjectName(QStringLiteral("canvasPreset%1").arg((int)i));
    radio->setChecked(canvasConfigured_ && canvas_ == c);
    layout->addWidget(radio);
    presets.push_back(radio);
  }
  if (!canvasConfigured_) presets[0]->setChecked(true);
  auto* customRadio = new QRadioButton(
      uiTr(QStringLiteral("qt.canvasCustom")), dialog);
  customRadio->setObjectName(QStringLiteral("canvasCustomRadio"));
  const bool isPreset = std::any_of(presetSizes.begin(), presetSizes.end(),
      [this](const lyriccore::CanvasSize& c) { return c == canvas_; });
  if (canvasConfigured_ && !isPreset) customRadio->setChecked(true);
  layout->addWidget(customRadio);
  auto* customRow = new QHBoxLayout();
  auto* wSpin = new QSpinBox(dialog);
  wSpin->setObjectName(QStringLiteral("canvasCustomW"));
  wSpin->setRange(lyriccore::kCanvasMinW, lyriccore::kCanvasMaxW);
  wSpin->setValue(canvas_.width);
  wSpin->setSuffix(QStringLiteral(" px"));
  wSpin->setMaximumWidth(170);
  auto* hSpin = new QSpinBox(dialog);
  hSpin->setObjectName(QStringLiteral("canvasCustomH"));
  hSpin->setRange(lyriccore::kCanvasMinH, lyriccore::kCanvasMaxH);
  hSpin->setValue(canvas_.height);
  hSpin->setSuffix(QStringLiteral(" px"));
  hSpin->setMaximumWidth(170);
  {
    auto* wl = new QLabel(uiTr(QStringLiteral("qt.canvasWidth")), dialog);
    wl->setObjectName(QStringLiteral("canvasWidthLabel"));
    customRow->addWidget(wl);
  }
  customRow->addWidget(wSpin);
  {
    auto* hl = new QLabel(uiTr(QStringLiteral("qt.canvasHeight")), dialog);
    hl->setObjectName(QStringLiteral("canvasHeightLabel"));
    customRow->addWidget(hl);
  }
  customRow->addWidget(hSpin);
  customRow->addStretch();
  layout->addLayout(customRow);
  auto* error = new QLabel(dialog);
  error->setObjectName(QStringLiteral("canvasError"));
  error->setWordWrap(true);
  error->setVisible(false);
  layout->addWidget(error);
  auto* btnRow = new QHBoxLayout();
  auto* okBtn = new QPushButton(uiTr(QStringLiteral("qt.canvasOk")), dialog);
  okBtn->setObjectName(QStringLiteral("canvasOk"));
  auto* cancelBtn = new QPushButton(
      uiTr(QStringLiteral("qt.canvasCancel")), dialog);
  cancelBtn->setObjectName(QStringLiteral("canvasCancel"));
  btnRow->addStretch();
  btnRow->addWidget(cancelBtn);
  btnRow->addWidget(okBtn);
  layout->addLayout(btnRow);
  connect(cancelBtn, &QPushButton::clicked, dialog, &QDialog::reject);
  connect(okBtn, &QPushButton::clicked, dialog,
          [this, dialog, presets, presetSizes, customRadio, wSpin, hSpin,
           error] {
    lyriccore::CanvasSize chosen = canvas_;
    if (customRadio->isChecked()) {
      chosen = lyriccore::CanvasSize{wSpin->value(), hSpin->value()};
      if (!lyriccore::isValidCanvasSize(chosen)) {
        error->setText(uiTr(QStringLiteral("qt.canvasInvalid"))
            .arg(lyriccore::kCanvasMinW).arg(lyriccore::kCanvasMaxW)
            .arg(lyriccore::kCanvasMinH).arg(lyriccore::kCanvasMaxH));
        error->setVisible(true);
        return;  // 不关对话框，用户改到合理范围再保存
      }
    } else {
      for (size_t i = 0; i < presets.size(); ++i)
        if (presets[i]->isChecked()) chosen = presetSizes[i];
    }
    if (!setCanvasSize(chosen.width, chosen.height)) return;
    saveSettingsNow();  // 选择即落盘（tqQtCanvasW/H），下次启动不弹
    showStatusKey(QStringLiteral("qt.canvasSaved"),
                  {QString::number(chosen.width),
                   QString::number(chosen.height)});
    dialog->accept();
  });
  return dialog;
}
bool MainWindow::maybeShowCanvasSetup() {
  if (canvasConfigured_) return true;  // 已有设置不弹向导
  QDialog* dialog = createCanvasSetupDialog();
  dialog->exec();
  const bool done = canvasConfigured_;
  delete dialog;
  return done;
}
void MainWindow::openCanvasSettings() {
  QDialog* dialog = createCanvasSetupDialog();
  dialog->exec();
  delete dialog;
}
