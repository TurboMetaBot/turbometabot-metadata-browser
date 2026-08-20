#pragma once

#include "RulePackLoader.h"
#include "tmbi/MetadataModel.h"

#include <QString>

namespace tmbi {

struct InventoryResult
{
	bool ok = false;
	QString error;
	QString contentRoot; // absolute path to normalized Content/
	MetadataModel draft;
	int excludedCount = 0;
};

/**
	Walk normalized Content/: candidate presets (.duf/.dsa/.dsf) minus exclusions.yaml.
	(.djl Daz JSON Links are Content Library files only — not Smart Content Assets.)
*/
InventoryResult inventoryContentRoot(const QString& contentRoot,
									 const QString& sourceZip,
									 const QString& sessionId,
									 const RulePack& pack);

} // namespace tmbi
