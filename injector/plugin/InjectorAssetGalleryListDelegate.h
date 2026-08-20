#pragma once

#include <QModelIndex>
#include <QPointer>
#include <QStyledItemDelegate>

class QAbstractItemView;
class QLabel;

/**
	Compact explorer-row delegate for list mode (TMBI-94).
	No full-size DecorationRole thumbs (those blow up row height).
	Name column shows a small image affordance; hover shows the real thumbnail.
*/
class InjectorAssetGalleryListDelegate : public QStyledItemDelegate
{
	Q_OBJECT

public:
	explicit InjectorAssetGalleryListDelegate(QObject* parent = nullptr);
	~InjectorAssetGalleryListDelegate() override;

	void paint(QPainter* painter,
			   const QStyleOptionViewItem& option,
			   const QModelIndex& index) const override;
	QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
	bool helpEvent(QHelpEvent* event,
				   QAbstractItemView* view,
				   const QStyleOptionViewItem& option,
				   const QModelIndex& index) override;

protected:
	bool eventFilter(QObject* watched, QEvent* event) override;

private:
	void hideThumbTip() const;
	bool isOverThumbIcon(QAbstractItemView* view, const QModelIndex& index, const QPoint& pos) const;
	void ensureViewportFilter(QAbstractItemView* view) const;

	mutable QPointer<QLabel> m_thumbTip;
	mutable QPointer<QAbstractItemView> m_tipView;
	mutable QPersistentModelIndex m_tipIndex;
};
