#pragma once

#include "FeatureSet.h"

#include <QByteArray>
#include <QString>

namespace tmbi {

/**
	Read a .duf/.dsf file: gunzip when magic is 1F 8B, then parse JSON for
	asset_info.type, extras[].type, and scene.nodes[] load-graph evidence
	(TMBI-31 / TMBI-34 / TMBI-157).
	Failures are soft — FeatureSet.duf.error is set; ingest must not abort.
*/
DufFeatures readDufFeatures(const QString& absolutePath);

/** Inflate gzip payload or return raw bytes if not gzip. Soft-fail → empty + error. */
QByteArray inflateIfGzip(const QByteArray& input, bool* wasGzip, QString* errorOut);

} // namespace tmbi
