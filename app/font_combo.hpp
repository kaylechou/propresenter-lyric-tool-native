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
}  // namespace fontcombo
