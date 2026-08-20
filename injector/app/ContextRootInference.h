#pragma once

#include "tmbi/MetadataModel.h"

#include <QHash>
#include <QSet>
#include <QStringList>

namespace tmbi {

/**
	Library paths (%-decoded) of every external DSF reference that resolves to an
	existing file inside the package Content root. External figure/spec references
	(installed in the CMS, not shipped by this package) are excluded, so the Scene ID
	gate and context-root inference only ever consider package-internal geometry.
*/
QSet<QString> packageInternalDsfRefs(const MetadataModel& draft);

/** True when the node's encoded DSF path resolves inside the package Content root. */
bool isPackageInternalDsfNode(const QSet<QString>& internalRefs,
							  const AssetDraft::SceneNodeEvidence& node);

/** True when the draft contains at least one package-internal geometry reference. */
bool hasPackageInternalGeometry(const MetadataModel& draft);

struct ContextRootInferenceResult
{
	int proposed = 0;
	int suppressedLoaders = 0;
	int reviewLoaders = 0;
	QStringList warnings;
};

struct SceneIdBaseCandidates
{
	QStringList bases;
	QHash<QString, QString> baseOwners;  // base path -> defining loader DUF
	QHash<QString, QString> loaderBases; // loader DUF -> its human-readable optional base
};

/**
	Build the non-emitting base choices shown by the Scene ID editor. Every
	geometry-loading DUF receives its own collision-free loader-derived choice,
	even when several DUFs instantiate the same Scene ID or share an existing REF.
*/
SceneIdBaseCandidates sceneIdBaseCandidates(const MetadataModel& draft);

/**
	Propose Filter-by-Context identities from DUF-instantiated hierarchy evidence.
	ContentType and package-wide DSF inventory are intentionally not inputs.
*/
ContextRootInferenceResult inferContextRoots(MetadataModel* draft);

/** Empty only when headless mode may safely accept the inferred mapping set. */
QStringList headlessContextReviewReasons(const MetadataModel& draft);

} // namespace tmbi
