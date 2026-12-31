// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include <QLineEdit>
#include <QListWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSignalBlocker>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSaveFile>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <algorithm>
#include "preview_canvas.hpp"
#include "secret_store.hpp"
#include "translate_client.hpp"
#include <cmath>
#include <tuple>

namespace {
// P0-C（2026-12-21 审计 G3/G5）：歌库/模板 JSON 损坏时先把原文件改名
// 备份保留（绝不静默变空后被自动保存覆盖销毁），返回备份路径；
// 改名失败再试复制；都失败返回空，调用方须拦住后续覆盖写。
QString backupCorruptFile(const QString& path) {
  const QString stamp =
      QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
  QString backup = path + QStringLiteral(".corrupt-") + stamp +
                   QStringLiteral(".bak");
  for (int i = 1; QFile::exists(backup); ++i)
    backup = path + QStringLiteral(".corrupt-") + stamp +
             QStringLiteral("-") + QString::number(i) +
             QStringLiteral(".bak");
  if (QFile::rename(path, backup)) return backup;
  if (QFile::copy(path, backup)) return backup;
  return QString();
}
// 原子写：临时文件写满校验后 rename 替换，崩溃/断电不截断原文件
// （旧实现 Truncate 原地覆盖，写一半即全丢且下次载入静默变空）。
bool writeFileAtomic(const QString& path, const std::string& data) {
  QSaveFile f(path);
  if (!f.open(QIODevice::WriteOnly)) return false;
  if (f.write(data.data(), (qint64)data.size()) != (qint64)data.size()) {
    f.cancelWriting();
    return false;
  }
  return f.commit();
}
}  // namespace


// ---- 批3B：设置 67 字段单一来源（审计 G2/G6）----
// adv_ 为唯一权威，UI 成员为镜像。此前 16 字段（fontKey/fontScale/
// fontPt/lineSpacingPct/canvasSize/titlePt/useTranslate/usePinyin/
// transLangs/pyStyle/pyTone/targetPlatform/nxSizeMode/nxRatioA/
// nxRatioB/nxSizePt）存进 adv_/预设却从不读，界面用另一套状态，
// 预设改这些字段应用后毫无变化。现保存/存预设前 syncAdvFromUi、
// 载入/应用预设后 syncUiFromAdv，两向全字段同步；无 UI 对应字段
// （pageBy/mode/labelAsTag/描边阴影形状等高级项/pyStyle/
// targetPlatform）本就只住 adv_ 并被分页/导出直接读，保持单一来源。
namespace {
// Electron fontKey <-> Qt 字体族名。未知 key 原样作族名（往返不丢），
// 未知族名原样作 key。
const std::pair<const char*, const char*> kFontKeyMap[] = {
    {"yahei", "Microsoft YaHei"}, {"songti", "SimSun"},
    {"heiti", "SimHei"},          {"kaiti", "KaiTi"},
    {"fangsong", "FangSong"},     {"dengxian", "DengXian"},
    {"jhenghei", "Microsoft JhengHei"}, {"mingliu", "MingLiU"},
    {"arial", "Arial"},
};
QString familyForFontKey(const std::string& key) {
  for (const auto& [k, fam] : kFontKeyMap)
    if (key == k) return QString::fromUtf8(fam);
  return QString::fromUtf8(key);
}
std::string fontKeyForFamily(const QString& family) {
  for (const auto& [k, fam] : kFontKeyMap)
    if (family == QString::fromUtf8(fam)) return k;
  return family.toUtf8().toStdString();
}
bool nearEq(double a, double b) { return std::abs(a - b) < 1e-9; }
double extraNumOf(const lyriccore::Settings& s, const char* k, double dflt) {
  if (auto* v = s.extra.find(k); v && v->isNumber()) return v->numberValue;
  return dflt;
}
}  // namespace

void MainWindow::syncAdvFromUi() {
  auto& a = adv_;
  a.perSlide = maxLines_;
  a.maxChars = maxChars_;
  // pageBy/mode/labelAsTag：拆页页控件直接写 adv_，此处不覆盖。
  a.fontKey = fontKeyForFamily(fontFamily_);
  // fontPt*fontScale = 720 基准歌词字号 zhBaseSize_。zh 未变时保留
  // 原 fontPt/fontScale 分解（预设往返逐字段不变），变了才重算 fontPt。
  if (!(a.fontScale > 0)) a.fontScale = 1;
  if (!nearEq(a.fontPt * a.fontScale, zhBaseSize_))
    a.fontPt = zhBaseSize_ / a.fontScale;
  a.lineHeight = lineHeight_;
  a.lineSpacingPct = lineHeight_ * 100.0;  // 与 lineHeight 同一概念派生
  charSpacing_ = a.charSpacing;  // 字距只住 adv_（高级对话框），成员仅镜像
  a.bold = bold_;
  a.italic = italic_;
  a.align = align_ == 0 ? "left" : align_ == 1 ? "right" : "center";
  a.textColor = textColorHex_.toUtf8().toStdString();
  // 未设置画布时 canvasSize 写空：否则 adv 默认 1920x1080 会在下次
  // 载入被当成用户已选画布，首启向导永不弹（单一来源的副作用防护）。
  a.canvasSize = canvasConfigured_
      ? std::to_string(canvas_.width) + "x" + std::to_string(canvas_.height)
      : std::string();
  a.titleSlideOn = titlePage_;
  // titlePt = 720 基准歌名 pt；导出歌名基准 单行120（zh=100 时）*scale，
  // scale 存 extra tqQtTitleSizeScale（高级对话框）。与现值一致时
  // 保留 titlePt 不变（往返稳定），不一致按 scale 重算。
  {
    const double scale = extraNumOf(a, "tqQtTitleSizeScale", 1.0);
    const double derived =
        lyriccore::kTitleZhSingleAt720 * zhBaseSize_ /
        lyriccore::kBaseZhSizeAt720 * scale;
    if (!nearEq(a.titlePt, derived) &&
        a.extra.find("tqQtTitleSizeScale"))
      a.titlePt = derived;
  }
  a.useTranslate = !englishCheck_ || englishCheck_->isChecked();
  a.usePinyin = pinyinCheck_ && pinyinCheck_->isChecked();
  a.pyTone = (toneCheck_ && toneCheck_->isChecked()) ? "symbol" : "none";
  // transLangs：首项 = 当前目标语言，其余保留（最多 4 语口径不截断
  // 已有项，只保证首项与界面一致）。
  {
    const std::string code = targetLang_.toUtf8().toStdString();
    std::vector<lyriccore::TransLang> langs;
    langs.push_back({code, TranslateClient::targetLangName(targetLang_)
                               .toUtf8().toStdString()});
    for (const auto& l : a.transLangs)
      if (l.code != code) langs.push_back(l);
    a.transLangs = std::move(langs);
  }
  // nx*：下一句字号 extra tqQtNextLineSize 为段落页控件镜像。
  // pt 模式 nxSizePt 即该字号；ratio 模式字号 = zh*nxRatioA/nxRatioB，
  // 控件改过（与比例算出不一致）才把比例归一为 size/zh : 1。
  {
    const double nxSize = extraNumOf(a, "tqQtNextLineSize", 36.0);
    if (a.nxSizeMode == "pt") {
      a.nxSizePt = nxSize;
    } else {
      a.nxSizeMode = "ratio";
      const double derived =
          a.nxRatioB != 0 ? zhBaseSize_ * a.nxRatioA / a.nxRatioB : nxSize;
      if (!nearEq(derived, nxSize) && zhBaseSize_ > 0 &&
          a.extra.find("tqQtNextLineSize")) {
        a.nxRatioA = nxSize / zhBaseSize_;
        a.nxRatioB = 1;
      }
    }
  }
  a.extra.set("tqQtAdvSynced", lyriccore::JsonValue(true));
  // 其余字段（paraSpacing/边距/描边/阴影/形状/渐变/titleFontKey/
  // titleColor/titleBold/titleItalic/titleAlign/labelColors/
  // labelHotKeys/pyStyle/targetPlatform 等）只住 adv_，高级对话框
  // 与导出直接读写，不在此覆盖。
}

void MainWindow::syncUiFromAdv(const QStringList& presentFields) {
  const auto& a = adv_;
  auto has = [&](const char* f) {
    return presentFields.isEmpty() ||
           presentFields.contains(QString::fromUtf8(f));
  };
  if (has("perSlide")) maxLines_ = qBound(1, (int)std::lround(a.perSlide), 8);
  if (has("maxChars")) maxChars_ = qBound(4, (int)std::lround(a.maxChars), 200);
  if (has("titleSlideOn")) titlePage_ = a.titleSlideOn;
  if (has("fontKey") && !a.fontKey.empty())
    setFontFamily(familyForFontKey(a.fontKey));
  if (has("fontPt") || has("fontScale")) {
    const double scale = a.fontScale > 0 ? a.fontScale : 1;
    setZhBaseSize(qBound(20.0, a.fontPt * scale, 200.0));
  }
  if (has("lineHeight") || has("lineSpacingPct")) {
    // 部分预设只写 lineSpacingPct 时以它为准；全量/两者都有以
    // lineHeight 为准（Qt 有效值），pct 随保存派生回写。
    const bool pctOnly = !presentFields.isEmpty() &&
                         has("lineSpacingPct") && !has("lineHeight");
    lineHeight_ = qBound(0.5, pctOnly ? a.lineSpacingPct / 100.0
                                      : a.lineHeight, 3.0);
  }
  if (has("charSpacing")) charSpacing_ = a.charSpacing;
  if (has("bold")) bold_ = a.bold;
  if (has("italic")) italic_ = a.italic;
  if (has("align"))
    align_ = a.align == "left" ? 0 : a.align == "right" ? 1 : 2;
  if (has("textColor") && !a.textColor.empty())
    textColorHex_ = QString::fromUtf8(a.textColor);
  if (has("canvasSize")) {
    if (auto parsed = lyriccore::parseCanvasSize(a.canvasSize)) {
      canvas_ = *parsed;
      canvasConfigured_ = true;
      refreshCanvasUi();
    }
  }
  if (!presentFields.isEmpty() && has("titlePt") && zhBaseSize_ > 0) {
    // titlePt -> 歌名倍率 extra（导出/预览读 extra）。仅当 titlePt
    // 与当前倍率算出的不一致时才改倍率，避免全量载入时把用户在
    // 高级对话框设的倍率用旧 titlePt 冲掉——但应用预设时
    // presentFields 含 titlePt 且预设未带 extra 倍率，此时必须生效：
    // 以「倍率算出值与 titlePt 差 >0.5pt」判定。
    const double scale = extraNumOf(a, "tqQtTitleSizeScale", 1.0);
    const double derived =
        lyriccore::kTitleZhSingleAt720 * zhBaseSize_ /
        lyriccore::kBaseZhSizeAt720 * scale;
    if (std::abs(derived - a.titlePt) > 0.5)
      adv_.extra.set(
          "tqQtTitleSizeScale",
          lyriccore::JsonValue(
              a.titlePt * lyriccore::kBaseZhSizeAt720 /
              (lyriccore::kTitleZhSingleAt720 * zhBaseSize_)));
  }
  if (has("useTranslate") && englishCheck_) {
    QSignalBlocker block(englishCheck_);
    englishCheck_->setChecked(a.useTranslate);
  }
  if (has("usePinyin") && pinyinCheck_) {
    QSignalBlocker block(pinyinCheck_);
    pinyinCheck_->setChecked(a.usePinyin);
  }
  if (has("pyTone") && toneCheck_) {
    QSignalBlocker block(toneCheck_);
    toneCheck_->setChecked(a.pyTone != "none");
  }
  if (toneCheck_ && pinyinCheck_)
    toneCheck_->setEnabled(pinyinCheck_->isChecked());
  if (has("transLangs") && !a.transLangs.empty())
    setTargetLangCode(QString::fromUtf8(a.transLangs.front().code));
  if (!presentFields.isEmpty() &&
      (has("nxSizeMode") || has("nxRatioA") || has("nxRatioB") ||
       has("nxSizePt"))) {
    double nxSize = 36.0;
    if (a.nxSizeMode == "pt" && a.nxSizePt) nxSize = *a.nxSizePt;
    else if (a.nxRatioB != 0) nxSize = zhBaseSize_ * a.nxRatioA / a.nxRatioB;
    adv_.extra.set("tqQtNextLineSize",
                   lyriccore::JsonValue(qBound(12.0, nxSize, 96.0)));
  }
  // 控件镜像刷新（objectName 查找，阻断信号防回写循环）。
  auto setSpin = [this](const char* name, int v) {
    if (auto* sp = findChild<QSpinBox*>(QString::fromUtf8(name))) {
      QSignalBlocker block(sp);
      sp->setValue(v);
    }
  };
  auto setDSpin = [this](const char* name, double v) {
    if (auto* sp = findChild<QDoubleSpinBox*>(QString::fromUtf8(name))) {
      QSignalBlocker block(sp);
      sp->setValue(v);
    }
  };
  auto setCheck = [this](const char* name, bool on) {
    if (auto* c = findChild<QCheckBox*>(QString::fromUtf8(name))) {
      QSignalBlocker block(c);
      c->setChecked(on);
    }
  };
  auto setCombo = [this](const char* name, int idx) {
    if (auto* c = findChild<QComboBox*>(QString::fromUtf8(name))) {
      QSignalBlocker block(c);
      c->setCurrentIndex(qBound(0, idx, c->count() - 1));
    }
  };
  setSpin("maxCharsSpin", maxChars_);
  setSpin("maxLinesSpin", maxLines_);
  setCheck("titlePageCheck", titlePage_);
  setCombo("pageByCombo", a.pageBy == "lines" ? 1 : a.pageBy == "chars" ? 2 : 0);
  setCombo("paginateModeCombo", a.mode == "flow" ? 1 : 0);
  setCheck("labelAsTagCheck", a.labelAsTag);
  setCheck("boldCheck", bold_);
  setCheck("italicCheck", italic_);
  setCombo("alignCombo", align_);
  setDSpin("lineHeightSpin", lineHeight_);
  if (auto* e = findChild<QLineEdit*>(QStringLiteral("textColorEdit"))) {
    QSignalBlocker block(e);
    e->setText(textColorHex_);
  }
  if (auto* sp = findChild<QSpinBox*>(QStringLiteral("nextLineSizeSpin"))) {
    QSignalBlocker block(sp);
    sp->setValue((int)std::lround(extraNumOf(a, "tqQtNextLineSize", 36.0)));
  }
  refreshFontPreview();
  refreshSplitPreview();
}

void MainWindow::migratePlaintextSecrets(const QString& iniPath) {
  // 翻译九家（gemini 沿用无后缀旧键）+ GitHub PAT + Musixmatch
  // 密钥：旧明文逐键迁移
  // 到 secret_store 保护格式并清除 ini 明文。失败键保留原文件并
  // 点名提示，不静默（密钥不丢、也不假装已保护）。
  QStringList failed;
  for (const auto& provider : TranslateClient::aiProviders()) {
    const QString key = provider.id == QStringLiteral("gemini")
        ? QStringLiteral("tqQtTranslateApiKey")
        : QStringLiteral("tqQtTranslateApiKey.") + provider.id;
    if (!secretstore::migrateSecret(
            iniPath, key, QStringLiteral("translate.") + provider.id))
      failed << provider.id;
  }
  if (!secretstore::migrateSecret(iniPath, QStringLiteral("tqQtGhPat"),
                                  QStringLiteral("github.pat")))
    failed << QStringLiteral("GitHub PAT");
  if (!secretstore::migrateSecret(
          iniPath, QStringLiteral("tqQtMusixmatchKey"),
          QStringLiteral("musixmatch.key")))
    failed << QStringLiteral("Musixmatch 密钥");
  if (!failed.isEmpty())
    setError(QStringLiteral(
        "以下密钥未能迁移到安全存储，原文件已保留未改动：%1。"
        "请检查系统钥匙串/DPAPI 后重启再试。")
        .arg(failed.join(QStringLiteral("、"))));
}

void MainWindow::setSettingsDir(const QString& dirPath) {
  settingsDir_ = dirPath;
}
bool MainWindow::saveSettingsNow() {
  QString dir = settingsDir_;
  if (dir.isEmpty())
    dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  QDir().mkpath(dir);
  // 单一来源：落盘前 UI 镜像全字段写回 adv_，tqQtAdvSettings 与
  // 各 tqQt* 镜像键同源一致，不再双轨漂移。
  syncAdvFromUi();
  migratePlaintextSecrets(dir + QStringLiteral("/settings.ini"));
  QSettings st(dir + QStringLiteral("/settings.ini"), QSettings::IniFormat);
  st.setValue(QStringLiteral("tqUiLang"), uiLang_);
  st.setValue(QStringLiteral("tqTitleSlideOn"), titlePage_ ? "1" : "0");
  st.setValue(QStringLiteral("tqQtUiTheme"), uiTheme_);
  st.setValue(QStringLiteral("tqQtThemeId"), themeId_);
  st.setValue(QStringLiteral("tqQtFontFamily"), fontFamily_);
  {
    QStringList manual;
    if (manual_.font) manual << QStringLiteral("font");
    if (manual_.color) manual << QStringLiteral("color");
    if (manual_.bold) manual << QStringLiteral("bold");
    if (manual_.italic) manual << QStringLiteral("italic");
    if (manual_.align) manual << QStringLiteral("align");
    if (manual_.lineHeight) manual << QStringLiteral("lineHeight");
    st.setValue(QStringLiteral("tqQtManualStyleOverrides"), manual);
  }
  st.setValue(QStringLiteral("tqQtZhBaseSize"), zhBaseSize_);
  st.setValue(QStringLiteral("tqQtToneOn"),
              toneCheck_ && toneCheck_->isChecked() ? "1" : "0");
  st.setValue(QStringLiteral("tqQtPinyinOn"),
              pinyinCheck_ && pinyinCheck_->isChecked() ? "1" : "0");
  st.setValue(QStringLiteral("tqQtTitleFollows"), titleFollows_ ? "1" : "0");
  st.setValue(QStringLiteral("tqQtLabelLang"), labelLang_);
  st.setValue(QStringLiteral("tqQtLabelBg"), labelBgHex_);
  st.setValue(QStringLiteral("tqQtLabelText"), labelTextHex_);
  {
    QStringList cls;
    for (const auto& [k, v] : labelClassHex_)
      cls << k + QLatin1Char('=') + v;
    st.setValue(QStringLiteral("tqQtLabelClassColors"), cls.join(';'));
  }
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
  // P0-C（审计 G4）：tqExportFolderPath 是用户选的导出目录记忆，
  // 此处绝不写入——旧实现每次保存都覆写成设置目录，记忆永远存不住。
  // 写入只在歌库页选导出文件夹时（mainwindow_library.cpp），
  // QSettings 同文件其它键在 sync 时原样保留。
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
      // 复审计 G35：此前只存 9 字段，align/lineHeight/shadow/gradient/
      // fontName/psName/src 重启即丢、hasShadow 恒 false，导入主题
      // 重启后不是同一个主题。全字段存，旧存档缺字段走默认值兼容。
      o.set("src", lyriccore::JsonValue(t.src));
      o.set("fontName", lyriccore::JsonValue(t.fontName));
      o.set("psName", lyriccore::JsonValue(t.psName));
      o.set("align", lyriccore::JsonValue(
          std::string(t.align == lyriccore::TextAlign::Left ? "left"
                      : t.align == lyriccore::TextAlign::Right ? "right"
                                                                : "center")));
      o.set("lineHeight", lyriccore::JsonValue(t.lineHeight));
      o.set("hasShadow", lyriccore::JsonValue(t.hasShadow));
      {
        lyriccore::JsonValue sh = lyriccore::JsonValue::makeObject();
        sh.set("angle", lyriccore::JsonValue(t.shadow.angle));
        sh.set("offset", lyriccore::JsonValue(t.shadow.offset));
        sh.set("radius", lyriccore::JsonValue(t.shadow.radius));
        sh.set("opacity", lyriccore::JsonValue(t.shadow.opacity));
        sh.set("colorHex", lyriccore::JsonValue(t.shadow.colorHex));
        o.set("shadow", sh);
      }
      if (t.gradient) {
        lyriccore::JsonValue g = lyriccore::JsonValue::makeObject();
        g.set("start", lyriccore::JsonValue(
                           "#" + lyriccore::rgbToHex(t.gradient->start)));
        g.set("end", lyriccore::JsonValue(
                         "#" + lyriccore::rgbToHex(t.gradient->end)));
        g.set("angle", lyriccore::JsonValue(t.gradient->angle));
        o.set("gradient", g);
      }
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
  // 本地 JSON：歌库 + 样式模板（tqSectionStyleTemplates 形状）。
  // 原子写+失败上报；载入时发现损坏且备份失败的文件（property 标记）
  // 跳过覆盖写，保住可手工修复的原文件（审计 G3/G5）。
  bool jsonOk = true;
  if (property("tqLibraryWriteBlocked").toBool()) {
    jsonOk = false;
  } else if (!writeFileAtomic(dir + QStringLiteral("/library.json"),
                              lyriccore::serializeLibrary(library_, ""))) {
    jsonOk = false;
    setError(QStringLiteral("歌库保存失败（library.json 写不进去），"
                            "请检查磁盘空间与目录权限。"));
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
  if (property("tqTemplatesWriteBlocked").toBool()) {
    jsonOk = false;
  } else if (!writeFileAtomic(dir + QStringLiteral("/templates.json"),
                              lyriccore::stringifyJson(arr, 2))) {
    jsonOk = false;
    setError(QStringLiteral("样式模板保存失败（templates.json 写不进去），"
                            "请检查磁盘空间与目录权限。"));
  }
  return st.status() == QSettings::NoError && jsonOk;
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
  migratePlaintextSecrets(dir + QStringLiteral("/settings.ini"));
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
  labelLang_ = st.value(QStringLiteral("tqQtLabelLang"), labelLang_).toString();
  labelBgHex_ = st.value(QStringLiteral("tqQtLabelBg"), labelBgHex_).toString();
  labelTextHex_ =
      st.value(QStringLiteral("tqQtLabelText"), labelTextHex_).toString();
  labelClassHex_.clear();
  for (const QString& part :
       st.value(QStringLiteral("tqQtLabelClassColors")).toString().split(
           ';', Qt::SkipEmptyParts)) {
    const int eq = part.indexOf('=');
    if (eq > 0 && QColor(part.mid(eq + 1)).isValid())
      labelClassHex_[part.left(eq)] = QColor(part.mid(eq + 1)).name();
  }
  // 旧设置迁移（beta.7）：无类色记录且旧单一背景色被改过（非默认
  // #335577）时，把它留作 other（未知段落）回退，各段落类走差异化
  // 默认色；旧设置原样载入不丢色。
  if (labelClassHex_.empty() &&
      labelBgHex_.trimmed().toLower() != QStringLiteral("#335577") &&
      QColor(labelBgHex_).isValid())
    labelClassHex_[QStringLiteral("other")] = QColor(labelBgHex_).name();
  if (auto it = labelClassHex_.find(QStringLiteral("other"));
      it != labelClassHex_.end())
    labelBgHex_ = it->second;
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
  // P0-C（审计 G5）：歌库/模板 JSON 损坏绝不静默变空——原文件先改名
  // 备份保留并在载入末尾明确提示；备份失败则标记拦住后续自动保存
  // 覆盖（saveSettingsNow 查 property），可手工修复的数据不销毁。
  QStringList corruptWarnings;
  {
    const QString libPath = dir + QStringLiteral("/library.json");
    QFile lf(libPath);
    if (lf.exists()) {
      bool loaded = false;
      if (lf.open(QIODevice::ReadOnly)) {
        auto r = lyriccore::parseImport(
            QString::fromUtf8(lf.readAll()).toUtf8().toStdString());
        lf.close();
        if (r.ok) {
          library_ = r.library;
          loaded = true;
        }
      }
      if (loaded) {
        setProperty("tqLibraryWriteBlocked", false);
      } else {
        const QString backup = backupCorruptFile(libPath);
        if (!backup.isEmpty()) {
          setProperty("tqLibraryWriteBlocked", false);
          corruptWarnings << QStringLiteral(
              "歌库文件已损坏，无法载入；原文件已备份保留为 %1，"
              "当前歌库为空（新保存不会动备份文件）。").arg(backup);
        } else {
          setProperty("tqLibraryWriteBlocked", true);
          corruptWarnings << QStringLiteral(
              "歌库文件已损坏且备份失败（%1）；为防覆盖销毁，"
              "已暂停歌库自动保存，请先手工复制该文件再处理。")
              .arg(libPath);
        }
      }
    }
  }
  {
    const QString tplPath = dir + QStringLiteral("/templates.json");
    QFile tf(tplPath);
    if (tf.exists()) {
      std::optional<lyriccore::JsonValue> v;
      if (tf.open(QIODevice::ReadOnly)) {
        v = lyriccore::parseJson(
            QString::fromUtf8(tf.readAll()).toUtf8().toStdString());
        tf.close();
      }
      if (v && v->isArray()) {
        setProperty("tqTemplatesWriteBlocked", false);
        templates_.clear();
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
      } else {
        // 损坏：不 clear 现有模板（旧实现先 clear 再被自动保存覆盖成空）
        const QString backup = backupCorruptFile(tplPath);
        if (!backup.isEmpty()) {
          setProperty("tqTemplatesWriteBlocked", false);
          corruptWarnings << QStringLiteral(
              "样式模板文件已损坏，无法载入；原文件已备份保留为 %1，"
              "当前模板为空（新保存不会动备份文件）。").arg(backup);
        } else {
          setProperty("tqTemplatesWriteBlocked", true);
          corruptWarnings << QStringLiteral(
              "样式模板文件已损坏且备份失败（%1）；为防覆盖销毁，"
              "已暂停模板自动保存，请先手工复制该文件再处理。")
              .arg(tplPath);
        }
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
  {
    // 单一来源载入判定：adv 带 tqQtAdvSynced 标记（新版保存过）时
    // adv_ 为权威、全字段推回 UI；旧版 ini 无标记时 adv 的 16 双轨
    // 字段是陈旧默认值，UI 镜像键（字体/字号/拼音/画布等用户实际
    // 在用的值）为准写回 adv_ 并打标记，下次保存起 adv 权威。
    const bool advSynced = adv_.extra.find("tqQtAdvSynced") &&
                           adv_.extra.find("tqQtAdvSynced")->isBool() &&
                           adv_.extra.find("tqQtAdvSynced")->boolValue;
    if (advSynced) {
      QStringList all;
      for (const auto& f : lyriccore::settingsFieldNames())
        all << QString::fromUtf8(f);
      syncUiFromAdv(all);
    } else {
      syncAdvFromUi();
    }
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
      // 复审计 G35 全字段读回；旧存档无这些键时保持旧行为
      // （hasShadow=false、align 居中、lineHeight=1）。
      gs("src", t.src); gs("fontName", t.fontName); gs("psName", t.psName);
      {
        std::string al;
        gs("align", al);
        t.align = al == "left" ? lyriccore::TextAlign::Left
                  : al == "right" ? lyriccore::TextAlign::Right
                                  : lyriccore::TextAlign::Center;
      }
      gn("lineHeight", t.lineHeight);
      t.hasShadow = false;
      gb("hasShadow", t.hasShadow);
      if (auto* sh = item.find("shadow"); sh && sh->isObject()) {
        auto sn = [&](const char* k, double& dst) {
          if (auto* x = sh->find(k); x && x->isNumber()) dst = x->numberValue;
        };
        sn("angle", t.shadow.angle); sn("offset", t.shadow.offset);
        sn("radius", t.shadow.radius); sn("opacity", t.shadow.opacity);
        if (auto* x = sh->find("colorHex"); x && x->isString())
          t.shadow.colorHex = x->stringValue;
      }
      if (auto* g = item.find("gradient"); g && g->isObject()) {
        lyriccore::TextGradient grad;
        if (auto* x = g->find("start"); x && x->isString())
          grad.start = lyriccore::hexToRgb(x->stringValue);
        if (auto* x = g->find("end"); x && x->isString())
          grad.end = lyriccore::hexToRgb(x->stringValue);
        if (auto* x = g->find("angle"); x && x->isNumber())
          grad.angle = x->numberValue;
        t.gradient = grad;
      }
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
  {
    const QStringList manual =
        st.value(QStringLiteral("tqQtManualStyleOverrides")).toStringList();
    manual_.font = manual.contains(QStringLiteral("font"));
    manual_.color = manual.contains(QStringLiteral("color"));
    manual_.bold = manual.contains(QStringLiteral("bold"));
    manual_.italic = manual.contains(QStringLiteral("italic"));
    manual_.align = manual.contains(QStringLiteral("align"));
    manual_.lineHeight = manual.contains(QStringLiteral("lineHeight"));
    if (auto* combo = findChild<QComboBox*>(
            QStringLiteral("nextLinePosCombo"))) {
      QString pos = QStringLiteral("bottom");
      if (auto* v = adv_.extra.find("tqQtNextLinePos");
          v && v->isString())
        pos = QString::fromUtf8(
            lyriccore::normalizeNextLinePos(v->stringValue));
      const int idx = combo->findData(pos);
      if (idx >= 0) {
        QSignalBlocker block(combo);
        combo->setCurrentIndex(idx);
      }
    }
    if (auto* check = findChild<QCheckBox*>(
            QStringLiteral("nextLineCheck"))) {
      QSignalBlocker block(check);
      if (auto* v = adv_.extra.find("tqQtNextLine");
          v && v->isBool())
        check->setChecked(v->boolValue);
    }
  }
  // B路真机审计：段落标签语言/背景/文字色载入后回填段落页控件
  // （此前只恢复成员， combo/色值框/色块/预览色块仍是默认值，
  // 界面与实际导出不一致，用户一改就覆盖恢复值）。
  if (auto* combo = findChild<QComboBox*>(QStringLiteral("labelLangCombo"))) {
    const int idx = combo->findData(labelLang_);
    if (idx >= 0) {
      QSignalBlocker block(combo);
      combo->setCurrentIndex(idx);
    }
  }
  std::vector<std::tuple<QString, QString, QString>> labelSwatches = {
      {QStringLiteral("labelBgSwatch"),
       QStringLiteral("labelBgSwatchHexEdit"), labelBgHex_},
      {QStringLiteral("labelTextSwatch"),
       QStringLiteral("labelTextSwatchHexEdit"), labelTextHex_}};
  for (const auto& [clsId, base] :
       {std::pair{QStringLiteral("verse"), QStringLiteral("labelClassVerse")},
        {QStringLiteral("prechorus"), QStringLiteral("labelClassPrechorus")},
        {QStringLiteral("chorus"), QStringLiteral("labelClassChorus")},
        {QStringLiteral("postchorus"),
         QStringLiteral("labelClassPostchorus")},
        {QStringLiteral("bridge"), QStringLiteral("labelClassBridge")},
        {QStringLiteral("intro"), QStringLiteral("labelClassIntro")},
        {QStringLiteral("interlude"), QStringLiteral("labelClassInterlude")},
        {QStringLiteral("outro"), QStringLiteral("labelClassOutro")},
        {QStringLiteral("rap"), QStringLiteral("labelClassRap")},
        {QStringLiteral("solo"), QStringLiteral("labelClassSolo")}})
    labelSwatches.emplace_back(base + QStringLiteral("Swatch"),
                               base + QStringLiteral("SwatchHexEdit"),
                               labelClassHexFor(clsId));
  for (const auto& [swatchName, hexName, value] : labelSwatches) {
    if (auto* hex = findChild<QLineEdit*>(hexName)) {
      QSignalBlocker block(hex);
      hex->setText(value);
      hex->setStyleSheet(QString());
    }
    if (auto* sw = findChild<QPushButton*>(swatchName)) {
      const QColor c(value);
      sw->setStyleSheet(
          QStringLiteral("background:%1;border:1px solid #888;"
                         "border-radius:6px;min-width:36px;max-width:36px;"
                         "min-height:28px;max-height:28px")
              .arg(c.isValid() ? c.name() : QStringLiteral("#ffffff")));
    }
  }
  // 色板下拉与恢复色同步（预设命中选预设，否则停在「自定义…」）
  for (const auto& [swatchName, hexName, value] : labelSwatches) {
    QString paletteName = swatchName;
    paletteName.replace(QStringLiteral("Swatch"), QStringLiteral("Palette"));
    if (auto* combo = findChild<QComboBox*>(paletteName)) {
      QSignalBlocker block(combo);
      const int i = combo->findData(QColor(value).name());
      combo->setCurrentIndex(i >= 0 ? i : 0);
    }
  }
  // 快捷键下拉按 adv_ 恢复值回填
  for (const auto& [clsId, base] :
       {std::pair{QStringLiteral("verse"), QStringLiteral("labelClassVerse")},
        {QStringLiteral("prechorus"), QStringLiteral("labelClassPrechorus")},
        {QStringLiteral("chorus"), QStringLiteral("labelClassChorus")},
        {QStringLiteral("postchorus"),
         QStringLiteral("labelClassPostchorus")},
        {QStringLiteral("bridge"), QStringLiteral("labelClassBridge")},
        {QStringLiteral("intro"), QStringLiteral("labelClassIntro")},
        {QStringLiteral("interlude"), QStringLiteral("labelClassInterlude")},
        {QStringLiteral("outro"), QStringLiteral("labelClassOutro")},
        {QStringLiteral("rap"), QStringLiteral("labelClassRap")},
        {QStringLiteral("solo"), QStringLiteral("labelClassSolo")},
        {QStringLiteral("other"), QStringLiteral("labelBg")}}) {
    auto* combo = findChild<QComboBox*>(base + QStringLiteral("HotKey"));
    if (!combo) continue;
    QSignalBlocker block(combo);
    int idx = 0;
    if (auto* v = adv_.labelHotKeys.find(clsId.toStdString());
        v && v->isString()) {
      const QString up = QString::fromUtf8(v->stringValue).toUpper();
      const int i = combo->findData(
          up == QStringLiteral("NONE") ? QStringLiteral("none") : up);
      if (i >= 0) idx = i;
    }
    combo->setCurrentIndex(idx);
  }
  refreshSectionList();  // 标签预览色块按恢复值刷新
  refreshFontPreview();
  refreshLibraryUi();
  refreshPreviewCanvas();
  // P0-C（审计 G8）：草稿保存接线——scheduleDraftSave 此前全仓零调用，
  // draft.json 从未写出、崩溃恢复不存在。输入/歌名/歌手任一变更即
  // 防抖 800ms 存草稿（清空时 saveDraftNow 自行删草稿）；property
  // 守卫防 loadSettingsNow 重复调用时重复连接。
  if (input_ && !input_->property("tqDraftSaveWired").toBool()) {
    input_->setProperty("tqDraftSaveWired", true);
    connect(input_, &QPlainTextEdit::textChanged, this,
            [this] { scheduleDraftSave(); });
  }
  if (titleEdit_ && !titleEdit_->property("tqDraftSaveWired").toBool()) {
    titleEdit_->setProperty("tqDraftSaveWired", true);
    connect(titleEdit_, &QLineEdit::textChanged, this,
            [this](const QString&) { scheduleDraftSave(); });
  }
  if (artistEdit_ && !artistEdit_->property("tqDraftSaveWired").toBool()) {
    artistEdit_->setProperty("tqDraftSaveWired", true);
    connect(artistEdit_, &QLineEdit::textChanged, this,
            [this](const QString&) { scheduleDraftSave(); });
  }
  autoSaveEnabled_ = true;
  // 损坏提示放最后，避免被载入过程中的状态刷新盖掉。
  if (!corruptWarnings.isEmpty())
    setError(corruptWarnings.join(QLatin1Char('\n')));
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
  // 文案数字取代码实际基准：zhBaseSize_ 为 720 高口径（默认 100），
  // 1080 高按高比例即 zhBaseSize_*1.5（默认 150）。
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
  // 批4-A/E12 选预设时自定义宽高禁用（此前可改但不生效）。
  auto syncCustomEnabled = [customRadio, wSpin, hSpin] {
    const bool on = customRadio->isChecked();
    wSpin->setEnabled(on);
    hSpin->setEnabled(on);
  };
  connect(customRadio, &QRadioButton::toggled, dialog,
          [syncCustomEnabled](bool) { syncCustomEnabled(); });
  for (auto* r : presets)
    connect(r, &QRadioButton::toggled, dialog,
            [syncCustomEnabled](bool) { syncCustomEnabled(); });
  syncCustomEnabled();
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
