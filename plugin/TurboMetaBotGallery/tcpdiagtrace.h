#pragma once

#include <QString>

class TurboMetaBotBrowserDialog;
class TurboMetaBotGalleryWidget;

/** Crash-investigation trace lines — grep Daz log for "[DiagTrace]". API rev 91+. */
/** Off by default; enable from TurboMetaBot.dsa via setDiagnosticTraceEnabled (rev 148+). */
void tcpDiagTraceSetEnabled( bool enabled );
bool tcpDiagTraceIsEnabled();

void tcpDiagTrace( const QString& event, const QString& detail = QString() );

QString tcpDiagGalleryContext( const TurboMetaBotGalleryWidget* gallery );
QString tcpDiagDialogContext( const TurboMetaBotBrowserDialog* dialog );

void tcpDiagTraceGallery(
	const TurboMetaBotGalleryWidget* gallery,
	const QString&                   event,
	const QString&                   detail = QString() );

void tcpDiagTraceDialog(
	const TurboMetaBotBrowserDialog* dialog,
	const QString&                   event,
	const QString&                   detail = QString() );

/** Log immediately before/after a native SDK call; flush log on \"before\" (rev 146+). */
void tcpDiagTraceGalleryStep(
	const TurboMetaBotGalleryWidget* gallery,
	const QString&                   operation,
	bool                             before,
	const QString&                   detail = QString() );
