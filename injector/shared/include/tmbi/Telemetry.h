#pragma once

#include <QString>

namespace tmbi {

/** Shared, privacy-safe helpers for app/plugin diagnostic telemetry (TMBI-156). */
QString telemetryLogDirectory();

/**
	Prepare a bounded local log. If the active file exceeds maxBytes it is rolled
	to .1, older rolls are shifted, and files outside maxFiles are removed.
	The directory override exists for deterministic tests.
*/
QString prepareTelemetryLog(const QString& prefix,
							 qint64 maxBytes = 2 * 1024 * 1024,
							 int maxFiles = 7,
							 const QString& directoryOverride = QString());

/** Best-effort append. Failure is returned to diagnostics only and never throws. */
bool appendTelemetryLine(const QString& path,
						 const QString& line,
						 QString* errorOut = nullptr);

QString telemetryTimestampUtc();
QString telemetryCorrelationId(const QString& prefix);

/** Never returns the source value; safe for metadata values and local paths. */
QString telemetrySafeSummary(const QString& value);

/** Stable within/across processes without disclosing the underlying identifier. */
QString telemetryStableId(const QString& kind, const QString& value);

} // namespace tmbi
