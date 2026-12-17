// 翻译·拼音页 + 翻译接线（[translate] 2026-12-16 补齐真实接线）：
// 目标语言下拉（Electron AI_LANG_NAMES 14 种）真正贯通 translateCurrent；
// 译文先呈现到译文区（可编辑），用户点「填入译文行」才写
// Line.translation，原文永不静默覆盖；可选 API 密钥密码框输入、
// 只存 QSettings 独立键 tqQtTranslateApiKey（不进 settings snapshot/
// KV 落盘白名单、不写日志、不回显明文）；无密钥走无密钥机翻
// （Google gtx 直连优先、MyMemory 兜底，见 translate_client）；
// 备用线路基址注入点默认空（生产路由未定案不填）。
#include "mainwindow_internal.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>
#include "translate_client.hpp"

namespace {
// 密钥独立键：与 core settings 的密钥拒绝落盘口径一致——snapshot/KV
// 白名单永不含此键，app 层只经此 QSettings 键本地保存。
constexpr const char* kTranslateApiKeySettingsKey = "tqQtTranslateApiKey";
constexpr const char* kTranslateBackupSettingsKey = "tqQtTranslateBackupApi";
}  // namespace

QString MainWindow::translateSettingsIniPath() const {
  QString dir = settingsDir_;
  if (dir.isEmpty())
    dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  return dir + QStringLiteral("/settings.ini");
}

namespace {
QString providerKeySettingsKey(const QString& providerId) {
  // gemini 沿用旧键（0.1/0.2 已存密钥不丢），其余按提供方分键，
  // 对齐 Electron storageKey 分开保存口径。
  if (providerId.isEmpty() || providerId == QStringLiteral("gemini"))
    return QStringLiteral("tqQtTranslateApiKey");
  return QStringLiteral("tqQtTranslateApiKey.") + providerId;
}
}  // namespace
void MainWindow::loadTranslateApiKeyOnce() {
  translateKeyLoaded_ = true;
  QSettings st(translateSettingsIniPath(), QSettings::IniFormat);
  translateApiKey_ =
      st.value(providerKeySettingsKey(aiProviderId_)).toString();
  refreshTranslateKeyState();
}
bool MainWindow::setAiProvider(const QString& id) {
  const auto* provider = TranslateClient::aiProviderById(id);
  if (!provider) return false;
  aiProviderId_ = id;
  if (!provider->models.contains(aiModel_))
    aiModel_ = provider->models.isEmpty() ? QString()
                                          : provider->models.first();
  aiEndpointOverride_.clear();
  loadTranslateApiKeyOnce();
  if (aiProviderCombo_) {
    const int idx = aiProviderCombo_->findData(id);
    if (idx >= 0) {
      aiProviderCombo_->blockSignals(true);
      aiProviderCombo_->setCurrentIndex(idx);
      aiProviderCombo_->blockSignals(false);
    }
  }
  if (aiModelCombo_) {
    aiModelCombo_->blockSignals(true);
    aiModelCombo_->clear();
    aiModelCombo_->addItems(provider->models);
    aiModelCombo_->setCurrentText(aiModel_);
    aiModelCombo_->blockSignals(false);
  }
  if (aiEndpointEdit_) {
    aiEndpointEdit_->blockSignals(true);
    aiEndpointEdit_->clear();
    aiEndpointEdit_->setPlaceholderText(provider->endpoint);
    aiEndpointEdit_->blockSignals(false);
  }
  scheduleAutoSave();
  return true;
}
bool MainWindow::setAiModel(const QString& model) {
  if (model.trimmed().isEmpty()) return false;
  aiModel_ = model.trimmed();  // 允许自定义模型名（豆包接入点等）
  if (aiModelCombo_) aiModelCombo_->setCurrentText(aiModel_);
  scheduleAutoSave();
  return true;
}
void MainWindow::setAiEndpointOverride(const QString& endpoint) {
  aiEndpointOverride_ = endpoint.trimmed();
  if (aiEndpointEdit_) aiEndpointEdit_->setText(aiEndpointOverride_);
  scheduleAutoSave();
}
QString MainWindow::aiEndpoint() const {
  if (!aiEndpointOverride_.trimmed().isEmpty())
    return aiEndpointOverride_.trimmed();
  if (!translateDirectUrl_.trimmed().isEmpty())
    return translateDirectUrl_.trimmed();  // 测试注入优先
  const auto* provider = TranslateClient::aiProviderById(aiProviderId_);
  return provider ? provider->endpoint : QString();
}

void MainWindow::refreshTranslateKeyState() {
  if (!translateKeyState_) return;
  // 只报有无，永不回显明文。
  translateKeyState_->setText(uiTr(hasTranslateApiKey()
                                       ? QStringLiteral("qt.translateKeySet")
                                       : QStringLiteral("qt.translateKeyUnset")));
}

bool MainWindow::saveTranslateApiKey(const QString& key) {
  const QString path = translateSettingsIniPath();
  QDir().mkpath(QFileInfo(path).absolutePath());
  QSettings st(path, QSettings::IniFormat);
  if (key.trimmed().isEmpty()) {
    st.remove(providerKeySettingsKey(aiProviderId_));
    translateApiKey_.clear();
  } else {
    st.setValue(providerKeySettingsKey(aiProviderId_), key.trimmed());
    translateApiKey_ = key.trimmed();
  }
  st.sync();
  translateKeyLoaded_ = true;
  // 本地文件收紧权限（best-effort；QSettings 本身非加密保险库，
  // 文案与 CHANGELOG 如实说明，不假装加密）。
  QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  refreshTranslateKeyState();
  return st.status() == QSettings::NoError;
}

QString MainWindow::translateBackupBase() const {
  const QString env =
      qEnvironmentVariable("LYRICTOOL_TRANSLATE_BACKUP_API").trimmed();
  if (!env.isEmpty()) return env;
  if (!translateFallbackUrl_.trimmed().isEmpty())
    return translateFallbackUrl_.trimmed();
  QSettings st(translateSettingsIniPath(), QSettings::IniFormat);
  return st.value(QString::fromUtf8(kTranslateBackupSettingsKey))
      .toString()
      .trimmed();  // 默认空：生产路由未定案不填
}

bool MainWindow::setTargetLangCode(const QString& code) {
  if (!TranslateClient::isSupportedTargetLang(code)) return false;
  targetLang_ = code;
  if (targetLangCombo_) {
    const int idx = targetLangCombo_->findData(code);
    if (idx >= 0 && idx != targetLangCombo_->currentIndex()) {
      targetLangCombo_->blockSignals(true);
      targetLangCombo_->setCurrentIndex(idx);
      targetLangCombo_->blockSignals(false);
    }
  }
  return true;
}

QWidget* MainWindow::buildTranslatePage(QWidget* stack) {
  auto* page = new QWidget(stack);
  auto* pl = new QVBoxLayout(page);
  englishCheck_ = new QCheckBox(QStringLiteral("英文译文行"), page);
  englishCheck_->setObjectName("englishCheck");
  englishCheck_->setChecked(true);
  auto* note = new QLabel(QStringLiteral(
      "拼音逐字一一对应（必须），带音调可选（导入页开关，默认带调）；"
      "翻译直连优先、备用线路兜底，未配置密钥时走无密钥机翻。"),
      page);
  note->setObjectName("translateNote");
  note->setWordWrap(true);

  auto* langLabel = new QLabel(QStringLiteral("目标语言"), page);
  langLabel->setObjectName("targetLangLabel");
  targetLangCombo_ = new QComboBox(page);
  targetLangCombo_->setObjectName("targetLangCombo");
  for (const auto& kv : TranslateClient::targetLanguages()) {
    targetLangCombo_->addItem(
        QStringLiteral("%1 (%2)").arg(kv.second, kv.first), kv.first);
  }
  targetLangCombo_->setCurrentIndex(
      targetLangCombo_->findData(targetLang_));
  connect(targetLangCombo_, &QComboBox::currentIndexChanged, this,
          [this](int idx) {
            if (idx >= 0)
              targetLang_ = targetLangCombo_->itemData(idx).toString();
          });

  translateBtn_ = new QPushButton(QStringLiteral("翻译当前歌词"), page);
  translateBtn_->setObjectName("translateBtn");
  connect(translateBtn_, &QPushButton::clicked, this,
          [this] { translateCurrent(); });

  auto* resultLabel = new QLabel(QStringLiteral("译文（可编辑，确认后再填入）"), page);
  resultLabel->setObjectName("translateResultLabel");
  translateResult_ = new QPlainTextEdit(page);
  translateResult_->setObjectName("translateResult");
  translateResult_->setPlaceholderText(
      QStringLiteral("译文将显示在这里，不会直接覆盖原文"));
  applyTranslationBtn_ = new QPushButton(QStringLiteral("填入译文行"), page);
  applyTranslationBtn_->setObjectName("applyTranslationBtn");
  applyTranslationBtn_->setEnabled(false);
  connect(applyTranslationBtn_, &QPushButton::clicked, this,
          [this] { applyTranslationToLines(); });
  connect(translateResult_, &QPlainTextEdit::textChanged, this, [this] {
    lastTranslatedText_ = translateResult_->toPlainText();
    if (applyTranslationBtn_)
      applyTranslationBtn_->setEnabled(
          !lastTranslatedText_.trimmed().isEmpty());
  });

  auto* providerLabel = new QLabel(
      QStringLiteral("AI 提供方 / 模型（无密钥自动降级机翻）"), page);
  providerLabel->setObjectName("aiProviderLabel");
  aiProviderCombo_ = new QComboBox(page);
  aiProviderCombo_->setObjectName("aiProviderCombo");
  for (const auto& provider : TranslateClient::aiProviders())
    aiProviderCombo_->addItem(provider.name, provider.id);
  aiModelCombo_ = new QComboBox(page);
  aiModelCombo_->setObjectName("aiModelCombo");
  aiModelCombo_->setEditable(true);  // 自定义模型名可填
  aiEndpointEdit_ = new QLineEdit(page);
  aiEndpointEdit_->setObjectName("aiEndpointEdit");
  aiEndpointEdit_->setPlaceholderText(
      QStringLiteral("默认端点（留空用提供方默认，可改）"));
  connect(aiProviderCombo_, &QComboBox::currentIndexChanged, this,
          [this](int idx) {
            if (idx >= 0)
              setAiProvider(aiProviderCombo_->itemData(idx).toString());
          });
  connect(aiModelCombo_, &QComboBox::currentTextChanged, this,
          [this](const QString& text) {
            if (!text.trimmed().isEmpty()) aiModel_ = text.trimmed();
          });
  connect(aiEndpointEdit_, &QLineEdit::textChanged, this,
          [this](const QString& text) {
            aiEndpointOverride_ = text.trimmed();
          });
  setAiProvider(aiProviderId_);
  auto* keyLabel = new QLabel(
      QStringLiteral("可选 API 密钥（留空走无密钥机翻）"), page);
  keyLabel->setObjectName("translateKeyLabel");
  translateApiKeyEdit_ = new QLineEdit(page);
  translateApiKeyEdit_->setObjectName("translateApiKeyEdit");
  translateApiKeyEdit_->setEchoMode(QLineEdit::Password);
  translateApiKeyEdit_->setPlaceholderText(
      QStringLiteral("输入后保存到本地，不回显"));
  auto* keyRow = new QHBoxLayout();
  auto* saveKeyBtn = new QPushButton(QStringLiteral("保存密钥"), page);
  saveKeyBtn->setObjectName("saveTranslateKeyBtn");
  auto* clearKeyBtn = new QPushButton(QStringLiteral("清除密钥"), page);
  clearKeyBtn->setObjectName("clearTranslateKeyBtn");
  translateKeyState_ = new QLabel(page);
  translateKeyState_->setObjectName("translateKeyState");
  connect(saveKeyBtn, &QPushButton::clicked, this, [this] {
    const QString key = translateApiKeyEdit_->text();
    translateApiKeyEdit_->clear();  // 不回显明文
    if (key.trimmed().isEmpty()) {
      showStatusKey(QStringLiteral("qt.translateKeyEmpty"));
      return;
    }
    showStatusKey(saveTranslateApiKey(key)
                      ? QStringLiteral("qt.translateKeySaved")
                      : QStringLiteral("qt.translateKeySaveFailed"));
  });
  connect(clearKeyBtn, &QPushButton::clicked, this, [this] {
    translateApiKeyEdit_->clear();
    saveTranslateApiKey(QString());
    showStatusKey(QStringLiteral("qt.translateKeyCleared"));
  });
  keyRow->addWidget(saveKeyBtn);
  keyRow->addWidget(clearKeyBtn);
  keyRow->addWidget(translateKeyState_);
  keyRow->addStretch();
  refreshTranslateKeyState();

  pl->addWidget(englishCheck_);
  pl->addWidget(note);
  pl->addWidget(langLabel);
  pl->addWidget(targetLangCombo_);
  pl->addWidget(translateBtn_);
  pl->addWidget(resultLabel);
  pl->addWidget(translateResult_);
  pl->addWidget(applyTranslationBtn_);
  pl->addWidget(providerLabel);
  pl->addWidget(aiProviderCombo_);
  pl->addWidget(aiModelCombo_);
  pl->addWidget(aiEndpointEdit_);
  pl->addWidget(keyLabel);
  pl->addWidget(translateApiKeyEdit_);
  pl->addLayout(keyRow);
  pl->addStretch();
  return page;
}

void MainWindow::ensureTranslateClient() {
  if (translateClient_) return;
  translateClient_ = new TranslateClient(this);
  connect(translateClient_, &TranslateClient::finished, this,
          [this](bool ok, const QString& translated, const QString& err) {
            translateInFlight_ = false;
            if (translateBtn_) translateBtn_->setEnabled(true);
            if (ok) {
              lastTranslatedText_ = translated;
              if (translateResult_)
                translateResult_->setPlainText(translated);
              if (applyTranslationBtn_)
                applyTranslationBtn_->setEnabled(true);
              translateStatusSrc_ = StatusSource{
                  QStringLiteral("qt.translateDoneLang"),
                  {TranslateClient::targetLangName(pendingTargetLang_)},
                  QString()};
            } else if (err.isEmpty()) {
              translateStatusSrc_ = StatusSource{
                  QStringLiteral("qt.translateNoKey"), {}, QString()};
            } else {
              translateStatusSrc_ = StatusSource{QString(), {}, err};
            }
            translateStatus_ = renderSource(translateStatusSrc_);
            lastStatusSrc_ = translateStatusSrc_;
            endOpProgress(ok, translateStatus_);
            emit statusMessage(translateStatus_);
          });
}

bool MainWindow::translateCurrent() {
  if (translateInFlight_) {
    showStatusKey(QStringLiteral("qt.translateBusy"));
    return false;
  }
  QStringList lines;
  for (const auto& sec : song_.sections)
    for (const auto& ln : sec.lines)
      lines << QString::fromUtf8(ln.text);
  if (lines.join(QString()).trimmed().isEmpty()) {
    translateStatusSrc_ = StatusSource{
        QStringLiteral("qt.noLyricsTranslate"), {}, QString()};
    translateStatus_ = renderSource(translateStatusSrc_);
    setStatusLabel(translateStatus_);
    return false;
  }
  loadTranslateApiKeyOnce();
  ensureTranslateClient();
  TranslateClient::Config cfg;
  cfg.directBaseUrl = QUrl(aiEndpoint());
  cfg.fallbackBaseUrl = QUrl(translateBackupBase());  // 默认空
  cfg.apiKey = translateApiKey_;
  cfg.model = !translateModel_.trimmed().isEmpty() ? translateModel_
                                                   : aiModel_;
  if (const auto* provider =
          TranslateClient::aiProviderById(aiProviderId_))
    cfg.authStyle = provider->authStyle;
  cfg.machineDirectBaseUrl = QUrl(translateMachineDirectUrl_);
  cfg.machineFallbackBaseUrl = QUrl(translateMachineFallbackUrl_);
  cfg.allowMachineFallback = true;  // 无密钥优雅降级走无密钥机翻
  translateClient_->setConfig(cfg);
  pendingTargetLang_ = targetLang_;  // 所选目标语言真正贯通
  translateInFlight_ = true;
  if (translateBtn_) translateBtn_->setEnabled(false);
  beginOpProgress(uiTr(QStringLiteral("qt.progressPipeline"))
                      .arg(uiTr(QStringLiteral("qt.translateWorking"))
                               .arg(TranslateClient::targetLangName(
                                   pendingTargetLang_))));
  showStatusKey(QStringLiteral("qt.translateWorking"),
                {TranslateClient::targetLangName(pendingTargetLang_)});
  translateStatusSrc_ = lastStatusSrc_;
  translateStatus_ = statusText();
  translateClient_->translate(lines.join(QLatin1Char('\n')),
                              pendingTargetLang_);
  return true;
}

bool MainWindow::applyTranslationToLines() {
  const QString text = translateResult_
                           ? translateResult_->toPlainText()
                           : lastTranslatedText_;
  QStringList translated = text.split(QLatin1Char('\n'));
  while (!translated.isEmpty() && translated.last().trimmed().isEmpty())
    translated.removeLast();
  int total = 0;
  for (const auto& sec : song_.sections)
    total += static_cast<int>(sec.lines.size());
  if (total == 0 || translated.size() != total) {
    // 行数不一致不猜测对齐、不覆盖：译文留在译文区供用户改齐再填。
    showStatusKey(QStringLiteral("qt.translateApplyMismatch"),
                  {QString::number(translated.size()),
                   QString::number(total)});
    translateStatusSrc_ = lastStatusSrc_;
    translateStatus_ = statusText();
    return false;
  }
  const bool english = pendingTargetLang_ == QStringLiteral("en") ||
                       (pendingTargetLang_.isEmpty() &&
                        targetLang_ == QStringLiteral("en"));
  int i = 0;
  for (auto& sec : song_.sections) {
    for (auto& ln : sec.lines) {
      QString t = translated.at(i++).trimmed();
      if (english && !t.isEmpty()) {
        // 英文首字母大写（用户铁律；数据模型注释同口径）。
        for (int c = 0; c < t.size(); ++c) {
          if (t.at(c).isLetter()) {
            t[c] = t.at(c).toUpper();
            break;
          }
        }
      }
      ln.translation = t.toUtf8().toStdString();  // 只写译文行，原文不动
    }
  }
  if (englishCheck_) englishCheck_->setChecked(true);
  repaginate();  // 译文经 paginate 平行透传进预览/导出
  showStatusKey(QStringLiteral("qt.translateApplied"),
                {QString::number(total)});
  translateStatusSrc_ = lastStatusSrc_;
  translateStatus_ = statusText();
  return true;
}

void MainWindow::setTranslateEndpoints(const QString& directUrl,
                                       const QString& fallbackUrl,
                                       const QString& apiKey,
                                       const QString& model) {
  translateDirectUrl_ = directUrl;
  translateFallbackUrl_ = fallbackUrl;
  if (!apiKey.trimmed().isEmpty()) {
    translateApiKey_ = apiKey.trimmed();
    translateKeyLoaded_ = true;  // 注入密钥不落盘、不回显
    refreshTranslateKeyState();
  }
  translateModel_ = model;
}

void MainWindow::setTranslateMachineEndpoints(const QString& directUrl,
                                              const QString& fallbackUrl) {
  translateMachineDirectUrl_ = directUrl;
  translateMachineFallbackUrl_ = fallbackUrl;
}
