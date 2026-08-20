#pragma once

#include "RulePackLoader.h"

#include <QString>
#include <QStringList>

namespace tmbi {

struct LayoutNormalizeResult
{
	bool ok = false;
	QString error;
	QString contentRoot; // absolute …/Content
	QStringList warnings;
	QStringList moves;
};

/**
	Package-level layout stage (InferenceEngine / layout.yaml).

	Physically rearranges extractRoot into a DIM-shaped Content/ tree using
	rules loaded from the inference pack (no hardcoded alias lists).
*/
LayoutNormalizeResult normalizePackageLayout(const QString& extractRoot,
											 const LayoutRules& rules);

} // namespace tmbi
