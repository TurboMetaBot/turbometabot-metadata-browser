#pragma once

#include <QString>
#include <QStringList>

/**
	CompatibilityBase hierarchy for authoring Compatibilities[] and looking up installed paths
	(TMBI-119). Default browse uses stock Compatibilities.xml plus active-session bases
	(fast). Optional CMS refresh walks "tblCompatibilityBase" with a connect timeout
	and parent-chain path build (no per-row AssetMgr calls). The process-lifetime cache
	contains installed/stock paths only; active-session bases are kept separately.
	Paths are Support-form with leading slash.
*/
namespace InjectorCompatibilityPaths {

enum class Source {
	None = 0,
	Cms,
	StockXml,
	Mixed
};

void sortPaths(QStringList* paths);
QString toSupportPath(QString path);

bool hasCachedPaths();
const QStringList& cachedPaths();
Source cachedSource();
QString cachedStatusDetail();

/** Cache hit, else load stock XML, then return its union with active-session bases. */
QStringList compatibilityPaths();

/** Reload stock XML into the installed-path cache. Fast. */
QStringList refreshCompatibilityPaths();

/**
	Reload stock, then attempt CMS merge (connect timeout; parent-chain paths only).
	Use from an explicit Refresh action — not on first Browse open.
*/
QStringList refreshCompatibilityPathsIncludingCms();

void clearCompatibilityPathCache();

/** Package-minted CompatibilityBase paths from the active draft (Support form). */
void setSessionMintedBases(const QStringList& paths);
QStringList sessionMintedBases();

/** Candidate stock XML locations (for diagnostics). */
QStringList stockXmlSearchPaths();

} // namespace InjectorCompatibilityPaths
