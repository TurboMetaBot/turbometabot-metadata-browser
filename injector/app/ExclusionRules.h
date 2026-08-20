#pragma once

#include <QString>
#include <QVariantMap>

namespace tmbi {

struct FeatureSet;
struct AssetDraft;

/**
	exclusions.yaml `match` block (INFERENCE_RULE_PACK §5).
	Keys AND together; values within a key OR.
*/
bool exclusionMatchBlock(const QVariantMap& match,
						 const QString& relativePath,
						 const QString& absolutePath,
						 const QStringList& pathSegments,
						 const QStringList& filenameTokens);

/** True when any exclusions.yaml rule's match hits this path. */
bool isExcludedByRulePack(const QVariantMap& exclusionsStage,
						  const QString& relativePath,
						  const QString& absolutePath);

} // namespace tmbi
