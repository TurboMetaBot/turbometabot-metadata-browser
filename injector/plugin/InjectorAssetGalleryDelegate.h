#pragma once

#include <QStyledItemDelegate>

/** Icon tile painter: thumbnail or placeholder, filename, ContentType overlay,
	attention chrome, and unmistakable multi-select chrome (DesignContract §1.1). */
class InjectorAssetGalleryDelegate : public QStyledItemDelegate
{
	Q_OBJECT

public:
	explicit InjectorAssetGalleryDelegate(QObject* parent = nullptr);

	void paint(QPainter* painter,
			   const QStyleOptionViewItem& option,
			   const QModelIndex& index) const override;
	QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;

	void setTileSize(int pixels);
	int tileSize() const { return m_tileSize; }

private:
	int m_tileSize = 128;
};
