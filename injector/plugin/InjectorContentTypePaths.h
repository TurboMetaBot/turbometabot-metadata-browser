#pragma once

#include <QString>
#include <QStringList>

/**
	Smart Content ContentType paths for picker/autocomplete (TMBI-122 / TMBI-126).
	Stock file is an editable one-path-per-line list curated from Injector discovery
	samples — not a blind CDDS ContentTypes.txt dump. Paths have no leading slash
	(e.g. Follower/Wardrobe/Shirt).
*/
namespace InjectorContentTypePaths {

void sortPaths(QStringList* paths);

bool hasCachedPaths();
const QStringList& cachedPaths();

/** Cache hit, else load stock. */
QStringList contentTypePaths();

/** Force reload stock into cache. */
QStringList refreshContentTypePaths();

void clearContentTypePathCache();

QStringList stockFileSearchPaths();

/** Persist an operator-authored ContentType and refresh the process cache. */
bool addUserContentTypePath(const QString& path);

} // namespace InjectorContentTypePaths
