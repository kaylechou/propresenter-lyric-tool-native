#pragma once
// 共享字体下拉（beta.8 歌名字体可选）：每项以自身字体预览 +
// 样字、常显拖动条、弹出层高度钳制，与字体页主下拉同口径。
#include <QAbstractItemView>
#include <QComboBox>
#include <QEvent>
#include <QFont>
#include <QHash>
#include <QListView>
#include <QStyledItemDelegate>
#include <functional>
#include <QSignalBlocker>
#include "lyriccore/font_names.hpp"
namespace fontcombo {
class FontItemDelegate : public QStyledItemDelegate {
 public:
  using QStyledItemDelegate::QStyledItemDelegate;
  void paint(QPainter* painter, const QStyleOptionViewItem& option,
             const QModelIndex& index) const override {
    QStyleOptionViewItem opt = option;
    const QString fam = index.data(Qt::UserRole).toString();
    if (!fam.isEmpty()) {
      opt.font = cachedFont(fam);
      if (!opt.text.contains(QStringLiteral("歌词赞美")))
        opt.text += QStringLiteral(" · 歌词赞美 Aa 123");
    }
    QStyledItemDelegate::paint(painter, opt, index);
  }
  QSize sizeHint(const QStyleOptionViewItem& option,
                 const QModelIndex& index) const override {
    QSize s = QStyledItemDelegate::sizeHint(option, index);
    s.setHeight(26);
    return s;
  }

 private:
  QFont cachedFont(const QString& fam) const {
    auto it = cache_.find(fam);
    if (it != cache_.end()) return it.value();
    if (cache_.size() >= 256) cache_.clear();
    QFont f;
    f.setFamily(fam);
    f.setPixelSize(15);
    cache_.insert(fam, f);
    return f;
  }
  mutable QHash<QString, QFont> cache_;
};
class PopupFilter : public QObject {
 public:
  std::function<void()> onShow;
  bool eventFilter(QObject*, QEvent* e) override {
    if (e->type() == QEvent::Show && onShow) onShow();
    return false;
  }
};
// 装 QListView（常显滚动条）+ delegate；顺序同字体页（setView 后
// 再设滚动条策略与 delegate，否则被重置）。
inline QListView* setupView(QComboBox* combo, const QString& viewName) {
  combo->setEditable(false);
  combo->setSizeAdjustPolicy(
      QComboBox::AdjustToMinimumContentsLengthWithIcon);
  combo->setMinimumContentsLength(24);
  combo->setMaxVisibleItems(18);
  auto* view = new QListView(combo);
  view->setObjectName(viewName);
  combo->setView(view);
  view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
  view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  view->setVerticalScrollMode(QAbstractItemView::ScrollPerItem);
  view->setUniformItemSizes(true);
  view->setMaximumHeight(18 * 26 + 8);
  combo->setItemDelegate(new FontItemDelegate(combo));
  return view;
}
// 填充字体下拉（审计5 共用）：系统枚举全量、显示名+family data、
// 当前字体不在表内时保留占位项不静默跳第一项。emptyText 非空时
// 首项为「继承/不指定」(data 空)。
inline void fillFamilies(QComboBox* combo, const QStringList& families,
                         const QString& current,
                         const QString& emptyText = QString()) {
  if (!combo) return;
  QSignalBlocker block(combo);
  combo->clear();
  if (!emptyText.isEmpty()) combo->addItem(emptyText, QString());
  for (const QString& fam : families) {
    const QString disp = QString::fromUtf8(
        lyriccore::fontDisplayName(fam.toUtf8().toStdString()));
    combo->addItem(disp, fam);
    combo->setItemData(combo->count() - 1, fam, Qt::ToolTipRole);
  }
  int idx = combo->findData(current);
  if (idx < 0 && !current.isEmpty()) {
    combo->insertItem(emptyText.isEmpty() ? 0 : 1,
                      QString::fromUtf8(lyriccore::fontDisplayName(
                          current.toUtf8().toStdString())),
                      current);
    idx = combo->findData(current);
  }
  combo->setCurrentIndex(idx >= 0 ? idx : 0);
}
inline void syncFamily(QComboBox* combo, const QString& family) {
  if (!combo) return;
  const int idx = combo->findData(family);
  if (idx >= 0 && idx != combo->currentIndex()) {
    QSignalBlocker block(combo);
    combo->setCurrentIndex(idx);
  }
}
// 绝对字号预设（720 高基准，审计5：下拉/滑杆可选、内部换算倍率）
inline const double* sizePresets(int& count) {
  static const double k[] = {36, 48, 60, 72, 84, 92, 100, 110,
                             120, 140, 160, 180, 200, 240, 300};
  count = (int)(sizeof(k) / sizeof(k[0]));
  return k;
}
inline void fillSizes(QComboBox* combo, double currentAbs) {
  if (!combo) return;
  QSignalBlocker block(combo);
  combo->clear();
  int n = 0;
  const double* k = sizePresets(n);
  for (int i = 0; i < n; ++i)
    combo->addItem(QString::number(k[i], 'f', 0), k[i]);
  int idx = -1;
  for (int i = 0; i < combo->count(); ++i)
    if (qFuzzyCompare(combo->itemData(i).toDouble(), currentAbs)) idx = i;
  if (idx < 0) {
    combo->insertItem(
        0, QString::number(currentAbs, 'f',
                           currentAbs == (int)currentAbs ? 0 : 1),
        currentAbs);
    idx = 0;
  }
  combo->setCurrentIndex(idx);
}
}  // namespace fontcombo
