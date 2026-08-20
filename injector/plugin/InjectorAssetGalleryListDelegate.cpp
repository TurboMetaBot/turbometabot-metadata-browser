#include "InjectorAssetGalleryListDelegate.h"

#include "InjectorAssetGalleryModel.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QEvent>
#include <QHelpEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPolygon>
#include <QToolTip>

namespace {

constexpr int kIconPx = 16;
constexpr int kIconPad = 4;
constexpr int kRowH = 22;
/** Dark text on bright cyan selection (Darkside HighlightedText is light → unreadable). */
const QColor kSelectedText(12, 20, 30);

void drawThumbAffordance(QPainter* painter, const QRect& iconRect, bool hasThumb)
{
	painter->save();
	painter->setRenderHint(QPainter::Antialiasing, true);
	if (hasThumb) {
		painter->setPen(QPen(QColor(120, 170, 220), 1.2));
		painter->setBrush(QColor(40, 55, 75));
		painter->drawRoundedRect(iconRect.adjusted(0, 0, -1, -1), 2, 2);
		const QRect mountain(iconRect.left() + 2, iconRect.center().y(), iconRect.width() - 5,
							 iconRect.height() / 2 - 2);
		painter->setBrush(QColor(150, 190, 230));
		painter->setPen(Qt::NoPen);
		QPolygon peak;
		peak << QPoint(mountain.left(), mountain.bottom())
			 << QPoint(mountain.left() + mountain.width() / 3, mountain.top() + 1)
			 << QPoint(mountain.left() + mountain.width() * 2 / 3, mountain.bottom() - 2)
			 << QPoint(mountain.right(), mountain.top() + 3)
			 << QPoint(mountain.right(), mountain.bottom());
		painter->drawPolygon(peak);
		painter->setBrush(QColor(230, 200, 80));
		painter->drawEllipse(QPoint(iconRect.right() - 5, iconRect.top() + 4), 2, 2);
	} else {
		painter->setPen(QPen(QColor(90, 90, 90), 1));
		painter->setBrush(QColor(48, 48, 48));
		painter->drawRoundedRect(iconRect.adjusted(0, 0, -1, -1), 2, 2);
		painter->setPen(QColor(120, 120, 120));
		painter->drawText(iconRect, Qt::AlignCenter, QStringLiteral("·"));
	}
	painter->restore();
}

} // namespace

InjectorAssetGalleryListDelegate::InjectorAssetGalleryListDelegate(QObject* parent)
	: QStyledItemDelegate(parent)
{
}

InjectorAssetGalleryListDelegate::~InjectorAssetGalleryListDelegate()
{
	hideThumbTip();
}

void InjectorAssetGalleryListDelegate::hideThumbTip() const
{
	if (m_tipView && m_tipView->viewport()) {
		m_tipView->viewport()->removeEventFilter(const_cast<InjectorAssetGalleryListDelegate*>(this));
	}
	m_tipView.clear();
	m_tipIndex = QPersistentModelIndex();
	if (m_thumbTip) {
		m_thumbTip->hide();
		m_thumbTip->deleteLater();
		m_thumbTip.clear();
	}
	QToolTip::hideText();
}

bool InjectorAssetGalleryListDelegate::isOverThumbIcon(QAbstractItemView* view,
													   const QModelIndex& index,
													   const QPoint& pos) const
{
	if (!view || !index.isValid()
		|| index.column() != InjectorAssetGalleryModel::NameColumn) {
		return false;
	}
	const QRect rowRect = view->visualRect(index);
	const QRect iconHit(rowRect.left(), rowRect.top(), kIconPx + kIconPad * 3, rowRect.height());
	return iconHit.contains(pos);
}

void InjectorAssetGalleryListDelegate::ensureViewportFilter(QAbstractItemView* view) const
{
	if (!view || !view->viewport()) {
		return;
	}
	view->viewport()->installEventFilter(const_cast<InjectorAssetGalleryListDelegate*>(this));
	m_tipView = view;
}

QSize InjectorAssetGalleryListDelegate::sizeHint(const QStyleOptionViewItem& option,
												 const QModelIndex& index) const
{
	Q_UNUSED(option);
	Q_UNUSED(index);
	return QSize(120, kRowH);
}

void InjectorAssetGalleryListDelegate::paint(QPainter* painter,
											 const QStyleOptionViewItem& option,
											 const QModelIndex& index) const
{
	QStyleOptionViewItem opt = option;
	initStyleOption(&opt, index);
	opt.icon = QIcon();
	opt.decorationSize = QSize(0, 0);
	opt.features &= ~QStyleOptionViewItem::HasDecoration;

	const bool selected = opt.state & QStyle::State_Selected;
	QStyle* style = opt.widget ? opt.widget->style() : QApplication::style();
	style->drawPrimitive(QStyle::PE_PanelItemViewItem, &opt, painter, opt.widget);

	// Always paint text ourselves when selected — Darkside ignores HighlightedText palette tweaks.
	const QColor textColor =
		selected ? kSelectedText : opt.palette.color(QPalette::Text);

	if (index.column() == InjectorAssetGalleryModel::NameColumn) {
		const bool hasThumb = index.data(InjectorAssetGalleryModel::HasThumbnailRole).toBool();
		const QRect textRect = opt.rect.adjusted(kIconPx + kIconPad * 2, 0, -4, 0);
		const QRect iconRect(opt.rect.left() + kIconPad,
							 opt.rect.center().y() - kIconPx / 2,
							 kIconPx,
							 kIconPx);
		drawThumbAffordance(painter, iconRect, hasThumb);
		painter->setPen(textColor);
		painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, opt.text);
		return;
	}

	if (!selected) {
		QStyledItemDelegate::paint(painter, opt, index);
		return;
	}

	painter->setPen(textColor);
	painter->drawText(opt.rect.adjusted(4, 0, -4, 0),
					  Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
					  opt.text);
}

bool InjectorAssetGalleryListDelegate::eventFilter(QObject* watched, QEvent* event)
{
	if (!m_tipView || !m_tipView->viewport() || watched != m_tipView->viewport()) {
		return QStyledItemDelegate::eventFilter(watched, event);
	}

	switch (event->type()) {
	case QEvent::Leave:
	case QEvent::HoverLeave:
		hideThumbTip();
		break;
	case QEvent::MouseMove: {
		const auto* me = static_cast<QMouseEvent*>(event);
		if (!m_tipIndex.isValid()
			|| !isOverThumbIcon(m_tipView, m_tipIndex, me->position().toPoint())) {
			hideThumbTip();
		}
		break;
	}
	case QEvent::Wheel:
	case QEvent::FocusOut:
		hideThumbTip();
		break;
	default:
		break;
	}
	return QStyledItemDelegate::eventFilter(watched, event);
}

bool InjectorAssetGalleryListDelegate::helpEvent(QHelpEvent* event,
												 QAbstractItemView* view,
												 const QStyleOptionViewItem& option,
												 const QModelIndex& index)
{
	Q_UNUSED(option);
	if (!event || !view || !index.isValid()) {
		return false;
	}

	if (event->type() != QEvent::ToolTip) {
		return QStyledItemDelegate::helpEvent(event, view, option, index);
	}

	const QPixmap pix =
		index.data(InjectorAssetGalleryModel::ThumbnailPixmapRole).value<QPixmap>();
	const bool hasThumb = index.data(InjectorAssetGalleryModel::HasThumbnailRole).toBool();

	if (index.column() != InjectorAssetGalleryModel::NameColumn || !hasThumb || pix.isNull()
		|| !isOverThumbIcon(view, index, event->pos())) {
		hideThumbTip();
		const QString tip = index.data(Qt::ToolTipRole).toString();
		if (!tip.isEmpty()) {
			QToolTip::showText(event->globalPos(), tip, view);
			return true;
		}
		return false;
	}

	QToolTip::hideText();
	if (!m_thumbTip) {
		m_thumbTip =
			new QLabel(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
		m_thumbTip->setObjectName(QStringLiteral("InjectorGalleryThumbTip"));
		m_thumbTip->setAttribute(Qt::WA_ShowWithoutActivating);
		m_thumbTip->setAttribute(Qt::WA_TransparentForMouseEvents, true);
		m_thumbTip->setStyleSheet(
			QStringLiteral("QLabel#InjectorGalleryThumbTip {"
						   "  background: #202020;"
						   "  border: 1px solid #5a9fd4;"
						   "  padding: 4px;"
						   "}"));
	}

	const QPixmap scaled = pix.scaled(192, 192, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	m_thumbTip->setPixmap(scaled);
	m_thumbTip->adjustSize();
	m_thumbTip->move(event->globalPos() + QPoint(16, 16));
	m_thumbTip->show();

	m_tipIndex = index;
	ensureViewportFilter(view);
	return true;
}
