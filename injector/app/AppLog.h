#pragma once

#include <QString>

namespace tmbi {

/**
	Standalone-app telemetry. Survives process death — the Save crash left no
	trail because only QLabels existed. Grep for "[TMBI App]".

	Log file: %LOCALAPPDATA%/TurboMetaBot/Injector/logs/tmbi-app-YYYYMMDD.log
	Each line is flushed immediately so the last event before a crash is on disk.
*/
void appLogInit();
QString appLogPath();
QString appLogDirectory();

void appLog(const QString& event, const QString& detail = QString());
void appLogWarn(const QString& event, const QString& detail = QString());
void appLogError(const QString& event, const QString& detail = QString());

} // namespace tmbi
