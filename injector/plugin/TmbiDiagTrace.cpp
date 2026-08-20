#include "TmbiDiagTrace.h"

#include "InjectorReviewDialog.h"

#include "tmbi/IpcConstants.h"
#include "tmbi/Telemetry.h"

#include "dzapp.h"

#include <QCoreApplication>
#include <QThread>

namespace {

constexpr const char* kDiagLogCategory = "TurboMetaBotInjector";

bool g_diagTraceEnabled = false;
QString g_diagnosticLogPath;

void writeDzLog(const QString& line)
{
	if (!dzApp) {
		return;
	}
	dzApp->log(line, QString::fromLatin1(kDiagLogCategory));
}

void writeDiagTrace(const QString& line)
{
	if (!g_diagTraceEnabled) {
		return;
	}
	writeDzLog(QStringLiteral("[DiagTrace] %1").arg(line));
}

void writeLocalTelemetry(const QString& event, const QString& safeDetail)
{
	if (!g_diagTraceEnabled || g_diagnosticLogPath.isEmpty()) {
		return;
	}
	const QString context =
		QStringLiteral("process=plugin pid=%1 thread=%2 app_version=0.0.1 protocol=%3 schema=1")
			.arg(QCoreApplication::applicationPid())
			.arg(quintptr(QThread::currentThreadId()), 0, 16)
			.arg(tmbi::kProtocolVersion);
	const QString line = safeDetail.isEmpty()
		? QStringLiteral("%1 [TMBI Telemetry] %2 | %3")
			  .arg(tmbi::telemetryTimestampUtc(), event, context)
		: QStringLiteral("%1 [TMBI Telemetry] %2 | %3 %4")
			  .arg(tmbi::telemetryTimestampUtc(), event, context, safeDetail);
	QString ignored;
	tmbi::appendTelemetryLine(g_diagnosticLogPath, line, &ignored);
}

} // namespace

void tmbiDiagTraceSetEnabled(bool enabled)
{
	g_diagTraceEnabled = enabled;
	if (enabled) {
		g_diagnosticLogPath = tmbi::prepareTelemetryLog(QStringLiteral("tmbi-plugin"));
		writeDzLog(QStringLiteral("[DiagTrace] injector diagnostic trace enabled"));
		writeLocalTelemetry(QStringLiteral("diagnostics.enabled"),
						QStringLiteral("log_ready=%1").arg(g_diagnosticLogPath.isEmpty() ? 0 : 1));
	}
}

bool tmbiDiagTraceIsEnabled()
{
	return g_diagTraceEnabled;
}

QString tmbiDiagnosticLogPath()
{
	return g_diagnosticLogPath;
}

void tmbiProductLog(const QString& event, const QString& detail)
{
	if (detail.isEmpty()) {
		writeDzLog(QStringLiteral("[TMBI] %1").arg(event));
		return;
	}
	writeDzLog(QStringLiteral("[TMBI] %1 | %2").arg(event, detail));
}

void tmbiDiagTrace(const QString& event, const QString& detail)
{
	if (!g_diagTraceEnabled) {
		return;
	}
	if (detail.isEmpty()) {
		writeDiagTrace(event);
		return;
	}
	writeDiagTrace(QStringLiteral("%1 | %2").arg(event, detail));
}

void tmbiTelemetryLog(const QString& event, const QString& safeDetail)
{
	writeLocalTelemetry(event, safeDetail);
}

void tmbiDiagTraceDialog(const InjectorReviewDialog* dialog,
						 const QString& event,
						 const QString& detail)
{
	if (!g_diagTraceEnabled) {
		return;
	}
	const QString ctx = dialog ? dialog->diagnosticTraceContext() : QStringLiteral("dlg=null");
	if (detail.isEmpty()) {
		writeDiagTrace(QStringLiteral("%1 | %2").arg(event, ctx));
		return;
	}
	writeDiagTrace(QStringLiteral("%1 | %2 | %3").arg(event, ctx, detail));
}
