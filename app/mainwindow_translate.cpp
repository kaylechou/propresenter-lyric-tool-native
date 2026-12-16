// 补丁 C（2026-12-16）：mainwindow 按 9 模块分文件实现同一类，行为不变；
// 共享状态集中在 mainwindow.hpp，本文件只实现本模块 builder + 方法。
#include "mainwindow_internal.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include "translate_client.hpp"

QWidget* MainWindow::buildTranslatePage(QWidget* stack) {
// 翻译·拼音页：拼音/带调/英文开关 + 翻译入口
auto* page = new QWidget(stack); auto* pl = new QVBoxLayout(page);
englishCheck_ = new QCheckBox(QStringLiteral("英文译文行"), page);
englishCheck_->setObjectName("englishCheck"); englishCheck_->setChecked(true);
auto* note = new QLabel(QStringLiteral(
  "拼音逐字一一对应（必须），带音调可选（导入页开关，默认带调）；"
  "翻译直连优先、备用线路兜底，未配置密钥时优雅降级。"), page);
note->setObjectName("translateNote");
note->setWordWrap(true);
auto* trBtn = new QPushButton(QStringLiteral("翻译当前歌词"), page);
trBtn->setObjectName("translateBtn");
connect(trBtn, &QPushButton::clicked, this, [this]{ translateCurrent(); });
pl->addWidget(englishCheck_); pl->addWidget(note); pl->addWidget(trBtn);
auto* langCombo = new QComboBox(page); langCombo->setObjectName("targetLangCombo");
langCombo->addItems({QStringLiteral("en"), QStringLiteral("ja"),
                     QStringLiteral("ko"), QStringLiteral("zh-TW")});
connect(langCombo, &QComboBox::currentTextChanged, this,
        [this](const QString& t){ targetLang_ = t; });
pl->addWidget(langCombo);
pl->addStretch();
return page;
}

bool MainWindow::translateCurrent() {
  // 直连优先、备用线路兜底、401 不回退（translate_client）；无密钥
  // 优雅降级：finished(ok=false) 说明未配置，不死等。
  if (!translateClient_) {
    translateClient_ = new TranslateClient(this);
    connect(translateClient_, &TranslateClient::finished, this,
            [this](bool ok, const QString& translated, const QString& err) {
      if (ok) {
        translateStatusSrc_ = StatusSource{QStringLiteral("qt.translateDone"), {}, QString()};
      } else if (err.isEmpty()) {
        translateStatusSrc_ = StatusSource{QStringLiteral("qt.translateNoKey"), {}, QString()};
      } else {
        translateStatusSrc_ = StatusSource{QString(), {}, err};  // 动态文案
      }
      translateStatus_ = renderSource(translateStatusSrc_);
      lastStatusSrc_ = translateStatusSrc_;
      status_->setText(translateStatus_);
      emit statusMessage(translateStatus_);
      (void)translated;
    });
  }
  QString text;
  for (const auto& sec : song_.sections)
    for (const auto& ln : sec.lines) text += QString::fromUtf8(ln.text) + '\n';
  if (text.trimmed().isEmpty()) {
    translateStatusSrc_ = StatusSource{QStringLiteral("qt.noLyricsTranslate"), {}, QString()};
    translateStatus_ = renderSource(translateStatusSrc_);
    status_->setText(translateStatus_);
    return false;
  }
  translateClient_->translate(text, QStringLiteral("en"));
  return true;
}

void MainWindow::setTranslateEndpoints(const QString& directUrl,
                                       const QString& fallbackUrl,
                                       const QString& apiKey,
                                       const QString& model) {
  if (!translateClient_) translateClient_ = new TranslateClient(this);
  TranslateClient::Config cfg = translateClient_->config();
  cfg.directBaseUrl = QUrl(directUrl);
  cfg.fallbackBaseUrl = QUrl(fallbackUrl);
  cfg.apiKey = apiKey;
  cfg.model = model;
  translateClient_->setConfig(cfg);
}

