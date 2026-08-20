#include "InjectorAssetGalleryModel.h"

#include "tmbi/ReviewAttention.h"

#include <QColor>
#include <QDateTime>
#include <QFileInfo>
#include <QImageReader>
#include <QLocale>

InjectorAssetGalleryModel::InjectorAssetGalleryModel(QObject* parent)
	: QAbstractTableModel(parent)
{
}

void InjectorAssetGalleryModel::setAttentionRules(const tmbi::ReviewAttentionRules& rules)
{
	m_attentionRules = rules;
	if (!m_rows.isEmpty()) {
		const QModelIndex topLeft = index(0, 0);
		const QModelIndex bottomRight = index(m_rows.size() - 1, ColumnCount - 1);
		emit dataChanged(topLeft, bottomRight);
	}
}

void InjectorAssetGalleryModel::setAssets(const QVector<tmbi::AssetDraft>& assets)
{
	beginResetModel();
	m_rows.clear();
	m_rows.reserve(assets.size());
	for (const tmbi::AssetDraft& asset : assets) {
		Row row;
		row.draft = asset;
		const QFileInfo fileInfo(asset.absolutePath);
		if (fileInfo.exists()) {
			row.modifiedMs = fileInfo.lastModified().toMSecsSinceEpoch();
			const QDateTime born = fileInfo.birthTime();
			row.createdMs = born.isValid() ? born.toMSecsSinceEpoch() : 0;
			row.sizeBytes = fileInfo.size();
		}
		// Decode off-thread work belongs later; for MVP load here with no processEvents().
		if (!asset.thumbnailPath.isEmpty() && QFileInfo::exists(asset.thumbnailPath)) {
			QImageReader reader(asset.thumbnailPath);
			reader.setAutoTransform(true);
			const QImage image = reader.read();
			if (!image.isNull()) {
				row.pixmap = QPixmap::fromImage(image);
			}
		}
		m_rows.append(row);
	}
	endResetModel();
}

bool InjectorAssetGalleryModel::updateAsset(const tmbi::AssetDraft& asset)
{
	for (int row = 0; row < m_rows.size(); ++row) {
		if (m_rows.at(row).draft.relativePath != asset.relativePath) {
			continue;
		}
		m_rows[row].draft = asset;
		const QModelIndex left = index(row, 0);
		const QModelIndex right = index(row, ColumnCount - 1);
		emit dataChanged(left, right);
		return true;
	}
	return false;
}

int InjectorAssetGalleryModel::rowCount(const QModelIndex& parent) const
{
	if (parent.isValid()) {
		return 0;
	}
	return m_rows.size();
}

int InjectorAssetGalleryModel::columnCount(const QModelIndex& parent) const
{
	if (parent.isValid()) {
		return 0;
	}
	return ColumnCount;
}

QString InjectorAssetGalleryModel::formatSize(qint64 bytes)
{
	if (bytes < 0) {
		return QStringLiteral("—");
	}
	return QLocale::system().formattedDataSize(bytes);
}

QString InjectorAssetGalleryModel::formatTime(qint64 ms)
{
	if (ms <= 0) {
		return QStringLiteral("—");
	}
	return QLocale::system().toString(QDateTime::fromMSecsSinceEpoch(ms), QLocale::ShortFormat);
}

QVariant InjectorAssetGalleryModel::headerData(int section, Qt::Orientation orientation, int role) const
{
	if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
		return {};
	}
	switch (section) {
	case NameColumn:
		return QStringLiteral("Name");
	case PathColumn:
		return QStringLiteral("Path");
	case ModifiedColumn:
		return QStringLiteral("Modified");
	case CreatedColumn:
		return QStringLiteral("Created");
	case SizeColumn:
		return QStringLiteral("Size");
	case ContentTypeColumn:
		return QStringLiteral("ContentType");
	case DufTypeColumn:
		return QStringLiteral("DUF File Type");
	case CompatibilityBaseColumn:
		return QStringLiteral("CompatibilityBase");
	case AttentionColumn:
		return QStringLiteral("Attention");
	default:
		return {};
	}
}

QVariant InjectorAssetGalleryModel::data(const QModelIndex& index, int role) const
{
	if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size()) {
		return {};
	}
	const Row& row = m_rows.at(index.row());
	const int col = index.column();

	if (role == Qt::DecorationRole) {
		// Never expose full thumbs here. QTreeView/QStyle measure DecorationRole into row
		// height whenever the Name column is on-screen (list spacing bug).
		return {};
	}
	if (role == Qt::SizeHintRole) {
		// Compact explorer rows; tiles ignore this via their own sizeHint.
		return QSize(0, 22);
	}

	if (role == Qt::ForegroundRole && col == AttentionColumn) {
		const auto severity = tmbi::evaluateAssetAttention(row.draft, m_attentionRules).severity;
		if (severity == tmbi::AttentionSeverity::Red) {
			return QColor(220, 50, 50);
		}
		if (severity == tmbi::AttentionSeverity::Yellow) {
			return QColor(200, 160, 20);
		}
		return {};
	}

	if (role == Qt::ToolTipRole) {
		const tmbi::AttentionFinding att =
			tmbi::evaluateAssetAttention(row.draft, m_attentionRules);
		if (att.severity == tmbi::AttentionSeverity::None) {
			return row.draft.relativePath;
		}
		return QStringLiteral("%1\n[%2] %3")
			.arg(row.draft.relativePath,
				 tmbi::attentionSeverityLabel(att.severity),
				 att.reasons.join(QStringLiteral("; ")));
	}

	if (role == SortRole) {
		switch (col) {
		case NameColumn:
			return QFileInfo(row.draft.relativePath).fileName().toLower();
		case PathColumn:
			return row.draft.relativePath.toLower();
		case ModifiedColumn:
			return row.modifiedMs;
		case CreatedColumn:
			return row.createdMs;
		case SizeColumn:
			return row.sizeBytes;
		case ContentTypeColumn:
			return row.draft.contentType.toLower();
		case DufTypeColumn:
			return row.draft.dufType.toLower();
		case CompatibilityBaseColumn:
			return row.draft.compatibilityBase.toLower();
		case AttentionColumn: {
			// Ascending = red → yellow → clear (TMBI-124). Enum is None=0, Yellow=1, Red=2.
			const int severity = static_cast<int>(
				tmbi::evaluateAssetAttention(row.draft, m_attentionRules).severity);
			return 2 - severity;
		}
		default:
			return {};
		}
	}

	if (role == RelativePathRole) {
		return row.draft.relativePath;
	}
	if (role == AbsolutePathRole) {
		return row.draft.absolutePath;
	}
	if (role == ContentTypeRole) {
		return row.draft.contentType;
	}
	if (role == DufTypeRole) {
		return row.draft.dufType;
	}
	if (role == ThumbnailPathRole) {
		return row.draft.thumbnailPath;
	}
	if (role == HasThumbnailRole) {
		return !row.pixmap.isNull();
	}
	if (role == ThumbnailPixmapRole) {
		return QVariant::fromValue(row.pixmap);
	}
	if (role == ConfidenceRole) {
		return row.draft.confidence;
	}
	if (role == CompatibilityBaseRole) {
		return row.draft.compatibilityBase;
	}
	if (role == AttentionSeverityRole) {
		return static_cast<int>(
			tmbi::evaluateAssetAttention(row.draft, m_attentionRules).severity);
	}
	if (role == AttentionReasonsRole) {
		return tmbi::evaluateAssetAttention(row.draft, m_attentionRules).reasons;
	}

	if (role != Qt::DisplayRole && role != Qt::EditRole) {
		return {};
	}

	switch (col) {
	case NameColumn:
		return QFileInfo(row.draft.relativePath).fileName();
	case PathColumn:
		return row.draft.relativePath;
	case ModifiedColumn:
		return formatTime(row.modifiedMs);
	case CreatedColumn:
		return formatTime(row.createdMs);
	case SizeColumn:
		return formatSize(row.sizeBytes);
	case ContentTypeColumn:
		return row.draft.contentType;
	case DufTypeColumn:
		return row.draft.dufType;
	case CompatibilityBaseColumn:
		return row.draft.compatibilityBase;
	case AttentionColumn: {
		const auto severity = tmbi::evaluateAssetAttention(row.draft, m_attentionRules).severity;
		if (severity == tmbi::AttentionSeverity::None) {
			return QStringLiteral("—");
		}
		return tmbi::attentionSeverityLabel(severity);
	}
	default:
		return {};
	}
}

QHash<int, QByteArray> InjectorAssetGalleryModel::roleNames() const
{
	return {
		{Qt::DisplayRole, "display"},
		{RelativePathRole, "relativePath"},
		{AbsolutePathRole, "absolutePath"},
		{ContentTypeRole, "contentType"},
		{DufTypeRole, "dufType"},
		{ThumbnailPathRole, "thumbnailPath"},
		{HasThumbnailRole, "hasThumbnail"},
		{ThumbnailPixmapRole, "thumbnailPixmap"},
		{ConfidenceRole, "confidence"},
		{CompatibilityBaseRole, "compatibilityBase"},
		{AttentionSeverityRole, "attentionSeverity"},
		{AttentionReasonsRole, "attentionReasons"},
		{SortRole, "sort"},
	};
}

const tmbi::AssetDraft* InjectorAssetGalleryModel::assetAt(int row) const
{
	if (row < 0 || row >= m_rows.size()) {
		return nullptr;
	}
	return &m_rows.at(row).draft;
}

const tmbi::AssetDraft* InjectorAssetGalleryModel::assetForPath(const QString& relativePath) const
{
	if (relativePath.isEmpty()) {
		return nullptr;
	}
	for (const Row& row : m_rows) {
		if (row.draft.relativePath == relativePath) {
			return &row.draft;
		}
	}
	return nullptr;
}
