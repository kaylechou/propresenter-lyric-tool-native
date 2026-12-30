#pragma once
// 共享色板（beta.8 用户新规：所有颜色改色板可选——预设色板 +
// 自定义取色 + hex 保留）。每个颜色入口统一：色板下拉（首项
// 自定义…打开取色器）+ hex 输入框；选预设/取色都回写 hex 框并
// 触发其 textChanged，既有状态路径不变。
#include <QColor>
#include <QColorDialog>
#include <QComboBox>
#include <QIcon>
#include <QLineEdit>
#include <QPixmap>
#include <QSignalBlocker>
#include <QString>
namespace colorpalette {
inline const char* const* presets(int& count) {
  static const char* k[] = {
      "#ffffff", "#000000", "#ffd54f", "#ffecb3", "#ade7ff", "#0078cc",
      "#e6801a", "#cc004f", "#d93373", "#33b34d", "#6666e6", "#4d99e6",
      "#9933b3", "#e64d1a", "#e6b31a", "#335577", "#00bfa5", "#5e35b1",
      "#c62828", "#006400", "#808080", "#f5f5f5", "#1a237e", "#4a148c"};
  count = (int)(sizeof(k) / sizeof(k[0]));
  return k;
}
inline QIcon iconFor(const QString& hex) {
  QPixmap pm(28, 16);
  pm.fill(QColor(hex));
  return QIcon(pm);
}
inline void fill(QComboBox* combo, const QString& customText) {
  combo->clear();
  combo->addItem(customText, QString());
  int n = 0;
  const char* const* k = presets(n);
  for (int i = 0; i < n; ++i) {
    const QString hex = QString::fromUtf8(k[i]);
    combo->addItem(iconFor(hex), hex, hex);
  }
  combo->setMaximumWidth(140);
}
inline void sync(QComboBox* combo, const QString& hex) {
  if (!combo) return;
  QSignalBlocker block(combo);
  const QColor c(hex.trimmed());
  const int i = c.isValid() ? combo->findData(c.name()) : -1;
  combo->setCurrentIndex(i >= 0 ? i : 0);
}
// 建色板下拉并与 hex 框双向同步。parent 决定取色对话框父窗。
inline QComboBox* makeForHex(QWidget* parent, const QString& objectName,
                             QLineEdit* hexEdit, const QString& customText) {
  auto* combo = new QComboBox(parent);
  combo->setObjectName(objectName);
  fill(combo, customText);
  sync(combo, hexEdit ? hexEdit->text() : QString());
  QObject::connect(
      combo, &QComboBox::activated, combo,
      [combo, hexEdit, parent](int idx) {
        if (!hexEdit || idx < 0) return;
        const QString data = combo->itemData(idx).toString();
        if (!data.isEmpty()) {
          hexEdit->setText(data);
          return;
        }
        const QColor cur(hexEdit->text().trimmed());
        const QColor picked = QColorDialog::getColor(
            cur.isValid() ? cur : QColor(Qt::white), parent);
        if (picked.isValid()) hexEdit->setText(picked.name());
        sync(combo, hexEdit->text());
      });
  if (hexEdit)
    QObject::connect(hexEdit, &QLineEdit::textChanged, combo,
                     [combo](const QString& t) { sync(combo, t); });
  return combo;
}
}  // namespace colorpalette
