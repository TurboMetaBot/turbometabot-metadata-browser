#pragma once

#include "tmbi/MetadataModel.h"
#include "tmbi/ReviewAttention.h"

#include <QAbstractTableModel>
#include <QPixmap>
#include <QVector>

/**
	Table model for uninstalled package assets (sidecar thumbnails by absolute path).
	Column 0 drives tile IconMode; all columns drive list/explorer view (TMBI-94).
	Never mutate structure while a view is bound — swap a fresh model onto the view
	(PLUGIN_LIFETIME §6.4 / Browser rev 102–105). Draft field patches for chrome
	refresh may emit dataChanged only.
*/
class InjectorAssetGalleryModel : public QAbstractTableModel
{
	Q_OBJECT

public:
	enum Column {
		NameColumn = 0,
		PathColumn,
		ModifiedColumn,
		CreatedColumn,
		SizeColumn,
		ContentTypeColumn,
		DufTypeColumn,
		CompatibilityBaseColumn,
		AttentionColumn,
		ColumnCount
	};

	enum Roles {
		RelativePathRole = Qt::UserRole + 1,
		AbsolutePathRole,
		ContentTypeRole,
		DufTypeRole,
		ThumbnailPathRole,
		HasThumbnailRole,
		/** Full sidecar pixmap — NOT Qt::DecorationRole (that inflates QTreeView row height). */
		ThumbnailPixmapRole,
		ConfidenceRole,
		CompatibilityBaseRole,
		AttentionSeverityRole,
		AttentionReasonsRole,
		/** Typed value for QSortFilterProxyModel (qint64 ms / bytes / severity int / string). */
		SortRole
	};

	explicit InjectorAssetGalleryModel(QObject* parent = nullptr);

	void setAttentionRules(const tmbi::ReviewAttentionRules& rules);
	const tmbi::ReviewAttentionRules& attentionRules() const { return m_attentionRules; }

	void setAssets(const QVector<tmbi::AssetDraft>& assets);
	/** Patch one row's draft (e.g. after local edits) and refresh attention chrome. */
	bool updateAsset(const tmbi::AssetDraft& asset);

	int rowCount(const QModelIndex& parent = QModelIndex()) const override;
	int columnCount(const QModelIndex& parent = QModelIndex()) const override;
	QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
	QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
	QHash<int, QByteArray> roleNames() const override;

	const tmbi::AssetDraft* assetAt(int row) const;
	const tmbi::AssetDraft* assetForPath(const QString& relativePath) const;

private:
	struct Row {
		tmbi::AssetDraft draft;
		QPixmap pixmap; // may be null → delegate draws placeholder
		qint64 modifiedMs = 0;
		qint64 createdMs = 0;
		qint64 sizeBytes = -1;
	};
	QVector<Row> m_rows;
	tmbi::ReviewAttentionRules m_attentionRules = tmbi::defaultReviewAttentionRules();

	static QString formatSize(qint64 bytes);
	static QString formatTime(qint64 ms);
};
