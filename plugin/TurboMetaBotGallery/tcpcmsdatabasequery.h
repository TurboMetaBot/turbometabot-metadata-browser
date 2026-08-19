#pragma once

#include <functional>

#include <QHash>
#include <QList>
#include <QStringList>

#include "tcpposesort.h"

class DzAssetMgr;

using TcpCategoryScanProgressFn = std::function<void( int current, int maximum, const QString& status )>;

/** Process-wide Tier B PostgreSQL overlay from TurboMetaBot.dsa. Empty host clears the overlay. */
void tcpSetCmsDatabaseOverride(
	const QString& host,
	int port,
	const QString& database,
	const QString& user,
	const QString& password,
	const QString& connectOptions );
void tcpClearCmsDatabaseOverride();
bool tcpCmsDatabaseOverrideActive();

/** Tier B category query scope (PostgreSQL CMS). Probes may use PoseDufOnly; product scans use CategoryContent. */
enum class TcpCmsTierBContentScope {
	PoseDufOnly,
	CategoryContent,
};

/** How compat seed IDs expand in Tier B SQL (figure/bone vs wardrobe/prop scene selection). */
enum class TcpCmsCompatFilterExpansion {
	Hierarchy,
	ExactSeeds,
};

/** Query installed user-facing content paths in CMS categories. compatibilityBaseIds empty = no figure filter. */
bool collectPoseRelPathsViaCmsDatabase(
	DzAssetMgr* assetMgr,
	const QStringList& categoryPaths,
	bool includeSubcategories,
	const QList<qint64>& compatibilityBaseIds,
	QStringList& relPathsOut,
	QString* errorOut = nullptr,
	const TcpCategoryScanProgressFn& onProgress = {},
	QHash<QString, QString>* cmsTileLabelsByPathOut = nullptr,
	TcpPoseGallerySortMode sortMode = TcpPoseGallerySortMode::Filename,
	bool sortAscending = true,
	TcpCmsTierBContentScope contentScope = TcpCmsTierBContentScope::CategoryContent,
	TcpCmsCompatFilterExpansion compatExpansion = TcpCmsCompatFilterExpansion::Hierarchy );

/** Re-order an existing path list using CMS SQL ORDER BY (no C++ sort). */
bool orderRelPathsViaCmsDatabase(
	DzAssetMgr* assetMgr,
	QStringList& relPathsInOut,
	QString* errorOut = nullptr,
	TcpPoseGallerySortMode sortMode = TcpPoseGallerySortMode::Filename,
	bool sortAscending = true );

/** ORDER BY clause appended to Tier B pose path queries (gallery display order). */
QString cmsPoseScanOrderBySqlClause();

/** Introspect local CMS PostgreSQL (read-only). Writes UTF-8 report; empty path → Documents default. */
bool runCmsDatabaseSchemaProbe(
	DzAssetMgr* assetMgr,
	const QString& outputFilePath,
	QString* errorOut = nullptr );
