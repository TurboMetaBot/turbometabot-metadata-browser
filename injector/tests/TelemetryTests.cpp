#include "tmbi/Telemetry.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <cstdio>

namespace {

bool require(bool condition, const char* message)
{
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s\n", message);
	}
	return condition;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir temp;
	if (!require(temp.isValid(), "temporary directory")) {
		return 1;
	}

	const QString first = tmbi::prepareTelemetryLog(
		QStringLiteral("test-telemetry"), 32, 3, temp.path());
	if (!require(!first.isEmpty(), "prepare active log")) {
		return 1;
	}
	if (!require(tmbi::appendTelemetryLine(first, QString(64, QLatin1Char('x'))),
				 "append active log")) {
		return 1;
	}
	const QString second = tmbi::prepareTelemetryLog(
		QStringLiteral("test-telemetry"), 32, 3, temp.path());
	if (!require(second == first, "rotation keeps active path")) {
		return 1;
	}
	if (!require(QFile::exists(first + QStringLiteral(".1")), "oversized log rotated")) {
		return 1;
	}

	for (int i = 0; i < 6; ++i) {
		tmbi::appendTelemetryLine(first, QString(64, QLatin1Char('a' + i)));
		tmbi::prepareTelemetryLog(QStringLiteral("test-telemetry"), 32, 3, temp.path());
	}
	const QStringList retained = QDir(temp.path()).entryList(
		{QStringLiteral("test-telemetry-*.log*")}, QDir::Files);
	if (!require(retained.size() <= 3, "retention is bounded")) {
		return 1;
	}

	const QString secret = QStringLiteral("C:/Users/example/Private Product/asset.duf");
	const QString summary = tmbi::telemetrySafeSummary(secret);
	if (!require(!summary.contains(secret) && summary.contains(QStringLiteral("sha256=")),
				 "safe summary redacts source")) {
		return 1;
	}
	const QString stable1 = tmbi::telemetryStableId(QStringLiteral("asset"), secret);
	const QString stable2 = tmbi::telemetryStableId(QStringLiteral("asset"), secret);
	if (!require(stable1 == stable2 && !stable1.contains(secret), "stable redacted asset id")) {
		return 1;
	}
	if (!require(!tmbi::appendTelemetryLine(QString(), QStringLiteral("disabled")),
				 "empty path disables writes safely")) {
		return 1;
	}

	std::printf("PASS: telemetry privacy, rotation, retention, and disabled sink\n");
	return 0;
}
