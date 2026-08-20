#pragma once

#include "FeatureSet.h"
#include "RulePackLoader.h"
#include "tmbi/MetadataModel.h"

namespace tmbi {

struct InferenceResult
{
	bool ok = true;
	QString error;
	QStringList warnings;
	int assetsInferred = 0;
	int contentTypesSet = 0;
	int categoriesAppended = 0;
	int compatAppended = 0;
	int basesMinted = 0;
	int siblingAssigns = 0;
	int objectCompats = 0;
	int conflictsRecorded = 0;
};

/**
	Full inference (non-interactive):
	  content_type + compatibility (+ sibling/post passes)
	  → auto-propose Scene ID pairs
	  → categories + hierarchical mat fan-out
	  → stock figure ObjectCompats
*/
InferenceResult runInference(MetadataModel* draft,
							 const QVector<FeatureSet>& featureSets,
							 const RulePack& pack);

/**
	Phase 1 — stop before categories / Scene ID finalize.
	Runs exclusions, content_type, compatibility (+ sibling/wearables/parent/cross-figure).
	Writes product mesh↔base ObjectCompat proposals onto draft (needsReview when weak/tied).
	Returns true in outNeedsSceneIdGate when there is at least one product pair to confirm.
*/
InferenceResult runInferenceThroughCompat(MetadataModel* draft,
										  const QVector<FeatureSet>& featureSets,
										  const RulePack& pack,
										  bool* outNeedsSceneIdGate = nullptr);

/**
	Phase 2 — after operator confirms Scene ID pairs (or CLI auto-accept).
	Runs categories (+ token tables), hierarchical Iray mat fan-out, then stock ObjectCompats.
	Preserves existing draft.objectCompatibilities() (product pairs from phase 1 / editor).
*/
InferenceResult runInferenceAfterSceneGate(MetadataModel* draft,
										   const QVector<FeatureSet>& featureSets,
										   const RulePack& pack);

/** Distinct minted CompatibilityBase paths (for Scene ID editor dropdowns). */
QStringList mintedCompatibilityBases(const MetadataModel& draft);

} // namespace tmbi
