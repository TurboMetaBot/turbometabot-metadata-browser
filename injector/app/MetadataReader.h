#pragma once

#include "FeatureSet.h"

#include <QString>

namespace tmbi {

/**
	Scan a normalized extract/content tree for existing Support / Manifest / Supplement
	(TMBI-31). Soft failures become warnings; never abort ingest.
*/
PackageMetadataHints readPackageMetadataHints(const QString& extractRoot,
											  const QString& contentRoot);

} // namespace tmbi
