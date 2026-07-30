#include "tcpdiagtrace.h"

#include "tcpbrowserinstanceregistry.h"
#include "tcposebrowserdialog.h"
#include "tcposegallerywidget.h"

#include "dzapp.h"

#include <QCoreApplication>
#include <QEventLoop>

namespace {

constexpr const char* kTcpDiagLogCategory = "TurboMetaBot";

bool g_tcpDiagTraceEnabled = false;

void writeDiagTrace( const QString& line )
{
	if( !g_tcpDiagTraceEnabled || !dzApp ){
		return;
	}
	dzApp->log(
		QStringLiteral( "[DiagTrace] %1" ).arg( line ),
		QString::fromLatin1( kTcpDiagLogCategory ) );
}

} // namespace

void tcpDiagTraceSetEnabled( bool enabled )
{
	g_tcpDiagTraceEnabled = enabled;
	if( enabled && dzApp ){
		dzApp->log(
			QStringLiteral( "[DiagTrace] diagnostic trace enabled" ),
			QString::fromLatin1( kTcpDiagLogCategory ) );
	}
}

bool tcpDiagTraceIsEnabled()
{
	return g_tcpDiagTraceEnabled;
}

void tcpDiagTrace( const QString& event, const QString& detail )
{
	if( !g_tcpDiagTraceEnabled ){
		return;
	}
	if( detail.isEmpty() ){
		writeDiagTrace( event );
		return;
	}
	writeDiagTrace( QStringLiteral( "%1 | %2" ).arg( event, detail ) );
}

QString tcpDiagGalleryContext( const TurboMetaBotGalleryWidget* gallery )
{
	if( !gallery ){
		return QStringLiteral( "gallery=null" );
	}
	return gallery->diagnosticTraceContext();
}

QString tcpDiagDialogContext( const TurboMetaBotBrowserDialog* dialog )
{
	if( !dialog ){
		return QStringLiteral( "dialog=null" );
	}
	return dialog->diagnosticTraceContext();
}

void tcpDiagTraceGallery(
	const TurboMetaBotGalleryWidget* gallery,
	const QString&                   event,
	const QString&                   detail )
{
	if( !g_tcpDiagTraceEnabled ){
		return;
	}
	const QString ctx = tcpDiagGalleryContext( gallery );
	if( detail.isEmpty() ){
		writeDiagTrace( QStringLiteral( "%1 | %2" ).arg( event, ctx ) );
		return;
	}
	writeDiagTrace( QStringLiteral( "%1 | %2 | %3" ).arg( event, ctx, detail ) );
}

void tcpDiagTraceDialog(
	const TurboMetaBotBrowserDialog* dialog,
	const QString&                   event,
	const QString&                   detail )
{
	if( !g_tcpDiagTraceEnabled ){
		return;
	}
	const QString ctx = tcpDiagDialogContext( dialog );
	if( detail.isEmpty() ){
		writeDiagTrace( QStringLiteral( "%1 | %2" ).arg( event, ctx ) );
		return;
	}
	writeDiagTrace( QStringLiteral( "%1 | %2 | %3" ).arg( event, ctx, detail ) );
}

void tcpDiagTraceGalleryStep(
	const TurboMetaBotGalleryWidget* gallery,
	const QString&                   operation,
	bool                             before,
	const QString&                   detail )
{
	if( !g_tcpDiagTraceEnabled ){
		return;
	}
	const QString event = before ?
		QStringLiteral( "sdk.before.%1" ).arg( operation ) :
		QStringLiteral( "sdk.after.%1" ).arg( operation );
	tcpDiagTraceGallery( gallery, event, detail );
	if( before && QCoreApplication::instance() ){
		QCoreApplication::processEvents( QEventLoop::ExcludeUserInputEvents );
	}
}
