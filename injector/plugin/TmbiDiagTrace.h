#pragma once

#include <QString>

class InjectorReviewDialog;

/**
	Plugin telemetry (Daz Studio log, category TurboMetaBotInjector).

	Two tiers (Browser pattern):
	- Always-on [TMBI] product/IPC breadcrumbs — save, connect, errors.
	- Always-on [TMBI Lifetime] — create / register / shutdown / model swap
	  (logged from registry/dialog directly).
	- Gated [DiagTrace] — verbose IPC/detail; enable via InjectorReview.dsa.
*/
void tmbiDiagTraceSetEnabled(bool enabled);
bool tmbiDiagTraceIsEnabled();
QString tmbiDiagnosticLogPath();

/** Always-on product/IPC line. Grep: [TMBI] */
void tmbiProductLog(const QString& event, const QString& detail = QString());

void tmbiDiagTrace(const QString& event, const QString& detail = QString());

/** Gated local-file event. detail must contain identifiers/counts or safe summaries only. */
void tmbiTelemetryLog(const QString& event, const QString& safeDetail = QString());

void tmbiDiagTraceDialog(const InjectorReviewDialog* dialog,
						 const QString& event,
						 const QString& detail = QString());
