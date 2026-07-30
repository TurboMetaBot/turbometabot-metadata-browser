#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

#include "tcpposesort.h"

using TcpCategoryScanProgressFn = std::function<void( int current, int maximum, const QString& status )>;

/** Parameters for native category scan (dialog → gallery widget). */
struct TcpCategoryScanRequest {
	QString categoryPath;
	bool includeSubcategories{ true };
	int maxAssets{ 0 };
	/** 0 = none, 1 = selected figure, 2 = figure list (OR across listCompatIds). */
	int figureFilterMode{ 0 };
	QList<qint64> listCompatIds;
	QStringList listCompatPaths;
	QStringList knownCategoryPaths;
	int gallerySortMode{ static_cast<int>( TcpPoseGallerySortMode::Filename ) };
	bool sortAscending{ true };
	TcpCategoryScanProgressFn onProgress;
};
