#include "InjectorAssetGalleryDelegate.h"

#include "InjectorAssetGalleryModel.h"

#include "tmbi/ReviewAttention.h"

#include <QPainter>

InjectorAssetGalleryDelegate::InjectorAssetGalleryDelegate(QObject* parent)
	: QStyledItemDelegate(parent)
{
}

void InjectorAssetGalleryDelegate::setTileSize(int pixels)
{
	m_tileSize = qMax(64, pixels);
}

QSize InjectorAssetGalleryDelegate::sizeHint(const QStyleOptionViewItem&,
											 const QModelIndex&) const
{
	// Tile + caption band.
	return QSize(m_tileSize + 16, m_tileSize + 40);
}

void InjectorAssetGalleryDelegate::paint(QPainter* painter,
										 const QStyleOptionViewItem& option,
										 const QModelIndex& index) const
{
	painter->save();
	painter->setRenderHint(QPainter::Antialiasing, true);

	const QRect tile = option.rect.adjusted(4, 4, -4, -24);
	const bool selected = option.state & QStyle::State_Selected;
	const bool hasThumb = index.data(InjectorAssetGalleryModel::HasThumbnailRole).toBool();
	const QPixmap pix = index.data(InjectorAssetGalleryModel::ThumbnailPixmapRole).value<QPixmap>();
	const QString name = index.data(Qt::DisplayRole).toString();
	const QString contentType = index.data(InjectorAssetGalleryModel::ContentTypeRole).toString();
	const auto severity = static_cast<tmbi::AttentionSeverity>(
		index.data(InjectorAssetGalleryModel::AttentionSeverityRole).toInt());

	// Selection / attention cell chrome (DesignContract §1.1 + TMBI-128).
	if (severity == tmbi::AttentionSeverity::Yellow) {
		painter->fillRect(option.rect, QColor(210, 170, 30, 90));
	} else if (severity == tmbi::AttentionSeverity::Red) {
		painter->fillRect(option.rect, QColor(200, 40, 40, 70));
	} else if (!selected) {
		painter->fillRect(option.rect, Qt::transparent);
	}
	if (selected) {
		const int selAlpha = (severity == tmbi::AttentionSeverity::None) ? 110 : 70;
		painter->fillRect(option.rect, QColor(30, 110, 180, selAlpha));
		painter->setPen(QPen(QColor(70, 190, 255), 3));
		painter->setBrush(Qt::NoBrush);
		painter->drawRoundedRect(option.rect.adjusted(1, 1, -1, -1), 4, 4);
	}

	QColor borderColor(70, 70, 70);
	int borderWidth = 1;
	if (severity == tmbi::AttentionSeverity::Red) {
		borderColor = QColor(200, 40, 40);
		borderWidth = 3;
	} else if (severity == tmbi::AttentionSeverity::Yellow) {
		borderColor = QColor(210, 170, 30);
		borderWidth = 3;
	} else if (selected) {
		borderColor = QColor(90, 190, 255);
		borderWidth = 3;
	}

	painter->setPen(QPen(borderColor, borderWidth));
	if (severity == tmbi::AttentionSeverity::Yellow) {
		painter->setBrush(QColor(72, 58, 12));
	} else if (severity == tmbi::AttentionSeverity::Red) {
		painter->setBrush(QColor(56, 18, 18));
	} else {
		painter->setBrush(QColor(32, 32, 32));
	}
	painter->drawRect(tile);

	if (severity == tmbi::AttentionSeverity::Red || severity == tmbi::AttentionSeverity::Yellow) {
		const QColor marker = (severity == tmbi::AttentionSeverity::Red)
								  ? QColor(220, 50, 50)
								  : QColor(230, 190, 40);
		const QRect corner(tile.right() - 14, tile.top() + 4, 10, 10);
		painter->setPen(Qt::NoPen);
		painter->setBrush(marker);
		painter->drawEllipse(corner);
	}

	if (hasThumb && !pix.isNull()) {
		const QPixmap scaled =
			pix.scaled(tile.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
		const QRect target(tile.center().x() - scaled.width() / 2,
						   tile.center().y() - scaled.height() / 2,
						   scaled.width(),
						   scaled.height());
		painter->drawPixmap(target, scaled);
	} else {
		painter->fillRect(tile.adjusted(1, 1, -1, -1), QColor(48, 48, 48));
		painter->setPen(QColor(160, 160, 160));
		painter->drawText(tile, Qt::AlignCenter, QStringLiteral("no image"));
	}

	if (selected) {
		// Checkmark badge — readable in tile and list modes once list lands (TMBI-94).
		const int s = 18;
		const QRect badge(tile.right() - s - 4, tile.bottom() - s - 4, s, s);
		painter->setPen(Qt::NoPen);
		painter->setBrush(QColor(40, 140, 230));
		painter->drawEllipse(badge);
		painter->setPen(QPen(Qt::white, 2));
		const QPoint a(badge.left() + 4, badge.center().y() + 1);
		const QPoint b(badge.center().x() - 1, badge.bottom() - 5);
		const QPoint c(badge.right() - 4, badge.top() + 4);
		painter->drawLine(a, b);
		painter->drawLine(b, c);
	}

	if (!contentType.isEmpty()) {
		const QString badge = contentType.section(QLatin1Char('/'), -1);
		const QFontMetrics fm(painter->font());
		const int bw = fm.horizontalAdvance(badge) + 8;
		const int bh = fm.height() + 4;
		const QRect badgeRect(tile.left() + 4, tile.top() + 4, bw, bh);
		painter->fillRect(badgeRect, QColor(0, 0, 0, 180));
		painter->setPen(Qt::white);
		painter->drawText(badgeRect, Qt::AlignCenter, badge);
	}

	const QRect caption(option.rect.left() + 4,
						tile.bottom() + 2,
						option.rect.width() - 8,
						option.rect.bottom() - tile.bottom() - 2);
	painter->setPen(selected ? QColor(200, 230, 255) : option.palette.color(QPalette::Text));
	painter->drawText(caption,
					  Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
					  name);

	painter->restore();
}
