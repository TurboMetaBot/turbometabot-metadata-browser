#include "tmbi/Telemetry.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#include <QTextStream>
#include <QUuid>

namespace tmbi {
namespace {

QMutex g_appendMutex;

QString digest(const QString& value)
{
	return QString::fromLatin1(
		QCryptographicHash::hash(value.toUtf8(), QCryptographicHash::Sha256).toHex().left(16));
}

} // namespace

QString telemetryLogDirectory()
{
	return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
		   + QStringLiteral("/TurboMetaBot/Injector/logs");
}

QString prepareTelemetryLog(const QString& prefix,
							 qint64 maxBytes,
							 int maxFiles,
							 const QString& directoryOverride)
{
	const QString dirPath = directoryOverride.isEmpty() ? telemetryLogDirectory()
													 : directoryOverride;
	QDir dir(dirPath);
	if (!dir.exists() && !QDir().mkpath(dirPath)) {
		return {};
	}

	const QString baseName = QStringLiteral("%1-%2.log")
								 .arg(prefix, QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd")));
	const QString basePath = dir.filePath(baseName);
	if (maxBytes > 0 && QFileInfo(basePath).size() >= maxBytes) {
		const int rolls = qMax(1, maxFiles - 1);
		QFile::remove(basePath + QStringLiteral(".%1").arg(rolls));
		for (int i = rolls - 1; i >= 1; --i) {
			QFile::rename(basePath + QStringLiteral(".%1").arg(i),
						  basePath + QStringLiteral(".%1").arg(i + 1));
		}
		QFile::rename(basePath, basePath + QStringLiteral(".1"));
	}

	const QFileInfoList candidates = dir.entryInfoList(
		{QStringLiteral("%1-*.log*").arg(prefix)}, QDir::Files, QDir::Time);
	for (int i = qMax(1, maxFiles); i < candidates.size(); ++i) {
		QFile::remove(candidates.at(i).absoluteFilePath());
	}
	return basePath;
}

bool appendTelemetryLine(const QString& path, const QString& line, QString* errorOut)
{
	if (path.isEmpty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("diagnostic log path is empty");
		}
		return false;
	}
	QMutexLocker lock(&g_appendMutex);
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
		if (errorOut) {
			*errorOut = file.errorString();
		}
		return false;
	}
	QTextStream out(&file);
	out << line << '\n';
	return out.status() == QTextStream::Ok;
}

QString telemetryTimestampUtc()
{
	return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
}

QString telemetryCorrelationId(const QString& prefix)
{
	return prefix + QLatin1Char('-')
		   + QUuid::createUuid().toString(QUuid::WithoutBraces).toLower();
}

QString telemetrySafeSummary(const QString& value)
{
	return QStringLiteral("len=%1 sha256=%2").arg(value.size()).arg(digest(value));
}

QString telemetryStableId(const QString& kind, const QString& value)
{
	return QStringLiteral("%1:%2").arg(kind, digest(value));
}

} // namespace tmbi
