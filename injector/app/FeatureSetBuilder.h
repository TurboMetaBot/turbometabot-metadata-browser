#pragma once

#include "FeatureSet.h"
#include "RulePackLoader.h"
#include "tmbi/MetadataModel.h"

namespace tmbi {

/**
	Build per-asset FeatureSets after inventory (TMBI-34).
	Reads package Support/Manifest/Supplement (TMBI-31) and DUF JSON.
*/
FeatureBuildResult buildFeatureSets(const QString& extractRoot,
									const MetadataModel& draft,
									const RulePack& pack);

} // namespace tmbi
