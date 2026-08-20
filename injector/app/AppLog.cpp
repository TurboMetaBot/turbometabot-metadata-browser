#include "AppLog.h"

#include "tmbi/IpcConstants.h"
#include "tmbi/Telemetry.h"

#include <QCoreApplication>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>

#include <cstdio>

namespace tmbi {
namespace {

QMutex g_mutex;
QString g_logPath;
bool g_inited = false;

void writeLine(const QString& level, const QString& event, const QString& detail)
{
	QMutexLocker lock(&g_mutex);
	if (!g_inited) {
		return;
	}

	const QString stamp = telemetryTimestampUtc();
	const QString version = QCoreApplication::applicationVersion().isEmpty()
		? QStringLiteral("unknown")
		: QCoreApplication::applicationVersion();
	const QString context =
		QStringLiteral("process=app pid=%1 thread=%2 app_version=%3 protocol=%4 schema=1")
			.arg(QCoreApplication::applicationPid())
			.arg(quintptr(QThread::currentThreadId()), 0, 16)
			.arg(version)
			.arg(kProtocolVersion);
	const QString body = detail.isEmpty()
		? QStringLiteral("%1 [TMBI App] [%2] %3 | %4").arg(stamp, level, event, context)
		: QStringLiteral("%1 [TMBI App] [%2] %3 | %4 %5")
			  .arg(stamp, level, event, context, detail);

	// Best-effort stderr (visible when launched from a console).
	std::fprintf(stderr, "%s\n", qPrintable(body));
	std::fflush(stderr);

	QString error;
	if (!appendTelemetryLine(g_logPath, body, &error)) {
		std::fprintf(stderr, "[TMBI App] failed to open log file: %s\n", qPrintable(g_logPath));
	}
}

} // namespace

void appLogInit()
{
	QMutexLocker lock(&g_mutex);
	if (g_inited) {
		return;
	}
	g_logPath = prepareTelemetryLog(QStringLiteral("tmbi-app"));
	g_inited = true;
	lock.unlock();

	appLog(QStringLiteral("app.start"),
		   QStringLiteral("log=%1").arg(g_logPath));
}

QString appLogPath()
{
	QMutexLocker lock(&g_mutex);
	return g_logPath;
}

QString appLogDirectory()
{
	return telemetryLogDirectory();
}

void appLog(const QString& event, const QString& detail)
{
	writeLine(QStringLiteral("INFO"), event, detail);
}

void appLogWarn(const QString& event, const QString& detail)
{
	writeLine(QStringLiteral("WARN"), event, detail);
}

void appLogError(const QString& event, const QString& detail)
{
	writeLine(QStringLiteral("ERROR"), event, detail);
}

} // namespace tmbi
