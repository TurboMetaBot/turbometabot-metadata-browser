#pragma once

#include <QString>
#include <QStringList>

/**
	Common Smart Content category paths for Browse + autocomplete (TMBI-125).
	Stock file is an editable one-path-per-line list (CDDS-shaped), curated from
	Injector discovery samples — not AssetMgr/CMS and not a blind CDDS copy.
	Paths are Support-form with a leading slash: /Default/...
*/
namespace InjectorCategoryPaths {

/** Alphanumeric sort (numeric-aware, case-insensitive). */
void sortPaths(QStringList* paths);

/** Normalize to Support form: forward slashes, single leading '/', Default root. */
QString toSupportPath(QString path);

bool hasCachedDefaultCategoryPaths();
const QStringList& cachedDefaultCategoryPaths();

/** Cache hit, else load stock Categories.txt. */
QStringList defaultCategoryPaths();

/** Force reload stock into cache. */
QStringList refreshDefaultCategoryPaths();

void clearDefaultCategoryPathCache();

/** Candidate stock file locations (for diagnostics / deploy). */
QStringList stockFileSearchPaths();

/** Persist a valid operator-authored path and refresh the process cache. */
bool addUserCategoryPath(const QString& path);

} // namespace InjectorCategoryPaths
