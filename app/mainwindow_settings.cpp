// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include <QListWidget>
#include <QCheckBox>
#include <QDir>
#include <QSettings>
#include <QStandardPaths>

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
  st.setValue(QStringLiteral("tqExportFolderPath"), dir);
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
    style.set("shadow", lyriccore::JsonValue());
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
  if (dir.isEmpty())
    dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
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
  refreshLibraryUi();
  return true;
}

