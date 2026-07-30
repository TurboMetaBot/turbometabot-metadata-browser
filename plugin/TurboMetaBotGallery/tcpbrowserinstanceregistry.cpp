#include "tcpbrowserinstanceregistry.h"

#include "tcpdiagtrace.h"

#include "tcposebrowserdialog.h"

#include "dzapp.h"
#include "dzmainwindow.h"

#include <QCoreApplication>
#include <QEvent>
#include <QEventLoop>
#include <QGuiApplication>
#include <QApplication>
#include <QTimer>

#ifdef Q_OS_WIN
#include <Windows.h>
#endif



bool TcpBrowserInstanceRegistry::s_applicationHooksInstalled = false;



TcpBrowserInstanceRegistry& TcpBrowserInstanceRegistry::instance()

{

	static TcpBrowserInstanceRegistry s_registry;

	return s_registry;

}



TcpBrowserInstanceRegistry::TcpBrowserInstanceRegistry( QObject* parent )

	: QObject( parent )

{

}



namespace {

bool isTurboMetaBotBrowserWindow( const QWidget* window )
{
	return window && qobject_cast<const TurboMetaBotBrowserDialog*>( window ) != nullptr;
}

bool isDazMainHostFocusWindow( const QWidget* window )
{
	if( !window || isTurboMetaBotBrowserWindow( window ) ){
		return false;
	}

	DzMainWindow* mainWin = dzApp ? dzApp->getInterface() : nullptr;
	if( !mainWin ){
		return false;
	}

	if( window == mainWin ){
		return true;
	}

	for( const QWidget* widget = window; widget; widget = widget->parentWidget() ){
		if( widget == mainWin ){
			return true;
		}
	}

	return false;
}

bool isHostApplicationForegroundImpl()
{
#ifdef Q_OS_WIN
	const HWND foreground = GetForegroundWindow();
	if( !foreground ){
		return false;
	}

	DWORD foregroundPid = 0;
	GetWindowThreadProcessId( foreground, &foregroundPid );
	return foregroundPid == GetCurrentProcessId();
#else
	const Qt::ApplicationState appState = QGuiApplication::applicationState();
	if( appState != Qt::ApplicationActive ){
		if( appState == Qt::ApplicationInactive ){
			return isDazMainHostFocusWindow( QApplication::activeWindow() );
		}
		return false;
	}

	QWidget* active = QApplication::activeWindow();
	if( isTurboMetaBotBrowserWindow( active ) ){
		return true;
	}
	if( isDazMainHostFocusWindow( active ) ){
		return true;
	}
	return isDazMainHostFocusWindow( QApplication::focusWidget() );
#endif
}

} // namespace

bool tcpIsHostApplicationForeground()
{
	return isHostApplicationForegroundImpl();
}



void TcpBrowserInstanceRegistry::installApplicationLifetimeHooks()

{

	if( s_applicationHooksInstalled || !dzApp ){

		return;

	}



	s_applicationHooksInstalled = true;

	connect(
		dzApp,
		SIGNAL( closing() ),
		this,
		SLOT( markApplicationShuttingDown() ),
		Qt::DirectConnection );

	connect(
		dzApp,
		SIGNAL( closing() ),
		this,
		SLOT( finishApplicationShutdown() ),
		Qt::QueuedConnection );

	if( QCoreApplication* app = QCoreApplication::instance() ){
		connect(
			app,
			&QCoreApplication::aboutToQuit,
			this,
			&TcpBrowserInstanceRegistry::markApplicationShuttingDown,
			Qt::DirectConnection );
		connect(
			app,
			&QCoreApplication::aboutToQuit,
			this,
			&TcpBrowserInstanceRegistry::finishApplicationShutdown,
			Qt::QueuedConnection );
	}

	if( QGuiApplication* guiApp = qobject_cast<QGuiApplication*>( QCoreApplication::instance() ) ){
		connect(
			guiApp,
			&QGuiApplication::applicationStateChanged,
			this,
			[this]( Qt::ApplicationState /*state*/ ) {
				scheduleHostForegroundRefresh();
			},
			Qt::QueuedConnection );
	}

	if( DzMainWindow* mainWin = dzApp->getInterface() ){
		mainWin->installEventFilter( this );

		connect(
			mainWin,
			&QObject::destroyed,
			this,
			&TcpBrowserInstanceRegistry::markApplicationShuttingDown,
			Qt::DirectConnection );
		connect(
			mainWin,
			&QObject::destroyed,
			this,
			&TcpBrowserInstanceRegistry::finishApplicationShutdown,
			Qt::QueuedConnection );
	}
}



bool TcpBrowserInstanceRegistry::eventFilter( QObject* watched, QEvent* event )

{

	if( !event ){

		return QObject::eventFilter( watched, event );

	}



	if( event->type() == QEvent::Close ){

		if( DzMainWindow* mainWin = dzApp ? dzApp->getInterface() : nullptr ){

			if( watched == mainWin ){

				prepareAllForApplicationShutdown();

			}

		}

	} else if(

		event->type() == QEvent::WindowActivate ||

		event->type() == QEvent::WindowDeactivate ){

		if( DzMainWindow* mainWin = dzApp ? dzApp->getInterface() : nullptr ){

			if( watched == mainWin ){

				scheduleHostForegroundRefresh();

			}

		}



		if( event->type() == QEvent::WindowDeactivate &&

			qobject_cast<TurboMetaBotBrowserDialog*>( watched ) ){

			scheduleHostForegroundRefresh();

		}

	} else if( event->type() == QEvent::WindowStateChange ){

		if( DzMainWindow* mainWin = dzApp ? dzApp->getInterface() : nullptr ){

			if( watched == mainWin ){

				scheduleHostForegroundRefresh();

			}

		}

	}



	return QObject::eventFilter( watched, event );

}



void TcpBrowserInstanceRegistry::registerDialog(

	TurboMetaBotBrowserDialog* dialog,

	bool                       isScriptBridgePrimary )

{

	if( !dialog || m_dialogs.contains( dialog ) ){

		return;

	}



	installApplicationLifetimeHooks();



	m_dialogs.append( dialog );

	dialog->installEventFilter( this );

	if( isScriptBridgePrimary || !m_primary ){

		m_primary = dialog;

	}



	refreshHostForegroundState();

}



void TcpBrowserInstanceRegistry::unregisterDialog( TurboMetaBotBrowserDialog* dialog )

{

	if( !dialog ){

		return;

	}



	m_dialogs.removeAll( dialog );

	dialog->removeEventFilter( this );

	if( m_primary == dialog ){

		m_primary = m_dialogs.isEmpty() ? nullptr : m_dialogs.first();

	}



	if( m_dialogs.isEmpty() ){

		m_multiInstanceMode = false;

		m_nextSpawnNumber = 2;

		clearCategoryTreeCache();

	} else if( m_dialogs.size() == 1 ){

		m_multiInstanceMode = false;

		m_nextSpawnNumber = 2;

		if( TurboMetaBotBrowserDialog* last = m_dialogs.first() ){

			last->assignInstanceNumber( 0 );

		}

	}



	if( !m_applicationShuttingDown ){

		refreshInstancePresentation();

	}

}



int TcpBrowserInstanceRegistry::allocateSpawnInstanceNumber()

{

	return m_nextSpawnNumber++;

}



bool TcpBrowserInstanceRegistry::focusFirstLiveBrowser()

{

	pruneStaleDialogs();



	if( m_primary && isActiveBrowserInstance( m_primary ) ){

		m_primary->showBrowser();

		return true;

	}



	for( TurboMetaBotBrowserDialog* dialog : m_dialogs ){

		if( isActiveBrowserInstance( dialog ) ){

			dialog->showBrowser();

			return true;

		}

	}



	return false;

}



void TcpBrowserInstanceRegistry::enterMultiInstanceMode()

{

	if( m_multiInstanceMode ){

		return;

	}



	m_multiInstanceMode = true;



	if( m_primary ){

		m_primary->assignInstanceNumber( 1 );

	}



	refreshInstancePresentation();

}



void TcpBrowserInstanceRegistry::refreshInstancePresentation()

{

	for( TurboMetaBotBrowserDialog* dialog : m_dialogs ){

		if( dialog ){

			dialog->updateInstancePresentation();

		}

	}

}



QList<TurboMetaBotBrowserDialog*> TcpBrowserInstanceRegistry::collectAllBrowserDialogs() const

{

	QList<TurboMetaBotBrowserDialog*> live;



	for( TurboMetaBotBrowserDialog* dialog : m_dialogs ){

		if( isActiveBrowserInstance( dialog ) ){

			live.append( dialog );

		}

	}



	return live;

}



void TcpBrowserInstanceRegistry::storeCategoryPaths( const QStringList& paths )

{

	if( paths.isEmpty() ){

		return;

	}



	m_cachedCategoryPaths = paths;



	tcpDiagTrace(

		QStringLiteral( "registry.categoryCache.store" ),

		QStringLiteral( "paths=%1" ).arg( m_cachedCategoryPaths.size() ) );

}



void TcpBrowserInstanceRegistry::clearCategoryTreeCache()

{

	if( m_cachedCategoryPaths.isEmpty() ){

		return;

	}



	const int cleared = m_cachedCategoryPaths.size();

	m_cachedCategoryPaths.clear();



	tcpDiagTrace(

		QStringLiteral( "registry.categoryCache.clear" ),

		QStringLiteral( "paths=%1" ).arg( cleared ) );

}



void TcpBrowserInstanceRegistry::suspendHostForegroundRefresh()

{

	++m_hostForegroundRefreshSuspended;

}



void TcpBrowserInstanceRegistry::resumeHostForegroundRefresh()

{

	if( m_hostForegroundRefreshSuspended <= 0 ){

		return;

	}



	--m_hostForegroundRefreshSuspended;



	if( m_hostForegroundRefreshSuspended == 0 && m_hostForegroundRefreshPending ){

		m_hostForegroundRefreshPending = false;

		scheduleHostForegroundRefresh();

	}

}



void TcpBrowserInstanceRegistry::scheduleHostForegroundRefresh()

{

	if( m_applicationShuttingDown ){

		return;

	}



	if( m_hostForegroundRefreshSuspended > 0 ){

		m_hostForegroundRefreshPending = true;

		return;

	}



	if( !m_hostForegroundRefreshTimer ){

		m_hostForegroundRefreshTimer = new QTimer( this );

		m_hostForegroundRefreshTimer->setSingleShot( true );

		m_hostForegroundRefreshTimer->setInterval( 150 );

		connect(

			m_hostForegroundRefreshTimer,

			&QTimer::timeout,

			this,

			&TcpBrowserInstanceRegistry::refreshHostForegroundState );

	}



	m_hostForegroundRefreshTimer->start();

}



void TcpBrowserInstanceRegistry::refreshHostForegroundState()

{

	if( m_applicationShuttingDown ){

		return;

	}



	DzMainWindow* mainWin = dzApp ? dzApp->getInterface() : nullptr;

	const bool mainAvailable =

		mainWin && mainWin->isVisible() && !mainWin->isMinimized();



	if( mainAvailable != m_mainWindowAvailable ){

		m_mainWindowAvailable = mainAvailable;



		tcpDiagTrace(

			QStringLiteral( "registry.mainWindow" ),

			mainAvailable ? QStringLiteral( "available" ) : QStringLiteral( "minimized" ) );



		if( mainAvailable ){

			restoreBrowsersAfterMainMinimize();

		} else {

			suppressBrowsersForMainMinimize();

		}

	}



	// Use the OS foreground process on Windows. Qt ApplicationActive stays true while
	// compact StaysOnTop floaters exist, which caused background/active oscillation (rev 127).
	bool hostActive = false;

	if( mainAvailable ){

		hostActive = tcpIsHostApplicationForeground();

	}



	if( m_hostWindowActive == hostActive ){

		return;

	}



	m_hostWindowActive = hostActive;



	tcpDiagTrace(

		QStringLiteral( "registry.hostForeground" ),

		hostActive ? QStringLiteral( "active" ) : QStringLiteral( "background" ) );



	syncCompactDialogsTopmost( hostActive );

	if( !hostActive ){

		lowerVisibleBrowserDialogsForBackground();

	}

}



void TcpBrowserInstanceRegistry::suppressBrowsersForMainMinimize()

{

	for( TurboMetaBotBrowserDialog* dialog : m_dialogs ){

		if( isActiveBrowserInstance( dialog ) ){

			dialog->suppressForMainWindowMinimize();

		}

	}

}



void TcpBrowserInstanceRegistry::restoreBrowsersAfterMainMinimize()

{

	for( TurboMetaBotBrowserDialog* dialog : m_dialogs ){

		if( isActiveBrowserInstance( dialog ) ){

			dialog->restoreAfterMainWindowMinimize();

		}

	}

}



void TcpBrowserInstanceRegistry::lowerVisibleBrowserDialogsForBackground()

{

	for( TurboMetaBotBrowserDialog* dialog : m_dialogs ){

		if( isActiveBrowserInstance( dialog ) ){

			dialog->sendBrowserToBackground();

		}

	}

}



void TcpBrowserInstanceRegistry::syncCompactDialogsTopmost( bool hostActive )

{

	if( m_applicationShuttingDown ){

		return;

	}



	for( TurboMetaBotBrowserDialog* dialog : m_dialogs ){

		if( isActiveBrowserInstance( dialog ) ){

			dialog->syncCompactTopmostForHostActive( hostActive );

		}

	}

}



void TcpBrowserInstanceRegistry::destroyBrowserDialogs(

	const QList<TurboMetaBotBrowserDialog*>& dialogs )

{

	for( TurboMetaBotBrowserDialog* dialog : dialogs ){

		if( !dialog ){

			continue;

		}

		tcpDiagTrace(

			QStringLiteral( "registry.shutdown.delete" ),

			QStringLiteral( "dlg=%1" ).arg( quintptr( dialog ), 0, 16 ) );

		delete dialog;

	}

}



void TcpBrowserInstanceRegistry::markApplicationShuttingDown()
{
	m_applicationShuttingDown = true;
}

void TcpBrowserInstanceRegistry::prepareAllForApplicationShutdown()
{
	markApplicationShuttingDown();
	finishApplicationShutdown();
}

void TcpBrowserInstanceRegistry::finishApplicationShutdown()
{
	if( !m_applicationShuttingDown || m_shutdownFinishStarted ){
		return;
	}

	if( m_activeGalleryScanCount > 0 ){
		QTimer::singleShot( 0, this, &TcpBrowserInstanceRegistry::finishApplicationShutdown );
		return;
	}

	m_shutdownFinishStarted = true;

	pruneStaleDialogs();

	const QList<TurboMetaBotBrowserDialog*> dialogs = collectAllBrowserDialogs();

	tcpDiagTrace(
		QStringLiteral( "registry.shutdown.begin" ),
		QStringLiteral( "tracked=%1 collected=%2" )
			.arg( m_dialogs.size() )
			.arg( dialogs.size() ) );

	for( TurboMetaBotBrowserDialog* dialog : dialogs ){
		if( dialog ){
			dialog->shutdownBrowserWindow();
		}
	}

	m_dialogs.clear();
	m_primary = nullptr;
	clearCategoryTreeCache();

	destroyBrowserDialogs( dialogs );

	if( QCoreApplication* app = QCoreApplication::instance() ){
		app->processEvents( QEventLoop::ExcludeUserInputEvents );
	}

	tcpDiagTrace(
		QStringLiteral( "registry.shutdown.done" ),
		QStringLiteral( "tracked=%1" ).arg( m_dialogs.size() ) );
}



void TcpBrowserInstanceRegistry::pruneStaleDialogs()

{

	const int before = m_dialogs.size();

	m_dialogs.erase(

		std::remove_if(

			m_dialogs.begin(),

			m_dialogs.end(),

			[this]( TurboMetaBotBrowserDialog* dialog ) {

				return !isActiveBrowserInstance( dialog );

			} ),

		m_dialogs.end() );



	if( m_primary && !m_dialogs.contains( m_primary ) ){

		m_primary = nullptr;

	}



	const int removed = before - m_dialogs.size();

	if( removed > 0 ){

		tcpDiagTrace(

			QStringLiteral( "registry.prune" ),

			QStringLiteral( "removed=%1 live=%2" ).arg( removed ).arg( m_dialogs.size() ) );

	}

}



bool TcpBrowserInstanceRegistry::isActiveBrowserInstance(

	const TurboMetaBotBrowserDialog* dialog ) const

{

	return dialog && dialog->isActiveBrowserInstance();

}



void TcpBrowserInstanceRegistry::beginGalleryScan(
	TurboMetaBotBrowserDialog* scanningDialog )
{
	if( m_applicationShuttingDown ){
		return;
	}

	++m_activeGalleryScanCount;

	pruneStaleDialogs();



	tcpDiagTrace(

		QStringLiteral( "registry.scan.begin" ),

		QStringLiteral( "scanner=%1 live=%2 multi=%3" )

			.arg( quintptr( scanningDialog ), 0, 16 )

			.arg( m_dialogs.size() )

			.arg( m_multiInstanceMode ? QStringLiteral( "yes" ) : QStringLiteral( "no" ) ) );



	for( TurboMetaBotBrowserDialog* dialog : m_dialogs ){

		if( !dialog || dialog == scanningDialog ){

			continue;

		}

		if( !isActiveBrowserInstance( dialog ) ){

			continue;

		}

		tcpDiagTraceDialog(

			dialog,

			QStringLiteral( "registry.scan.begin.peer" ),

			QStringLiteral( "scanner=%1" ).arg( quintptr( scanningDialog ), 0, 16 ) );

		dialog->suspendBackgroundGallery();

	}

}



void TcpBrowserInstanceRegistry::endGalleryScan(
	TurboMetaBotBrowserDialog* scanningDialog )
{
	if( m_activeGalleryScanCount > 0 ){
		--m_activeGalleryScanCount;
	}

	if( m_applicationShuttingDown ){
		if( m_activeGalleryScanCount == 0 && !m_shutdownFinishStarted ){
			QTimer::singleShot( 0, this, &TcpBrowserInstanceRegistry::finishApplicationShutdown );
		}
		return;
	}

	pruneStaleDialogs();



	tcpDiagTrace(

		QStringLiteral( "registry.scan.end" ),

		QStringLiteral( "scanner=%1 live=%2" )

			.arg( quintptr( scanningDialog ), 0, 16 )

			.arg( m_dialogs.size() ) );



	for( TurboMetaBotBrowserDialog* dialog : m_dialogs ){

		if( !dialog || dialog == scanningDialog ){

			continue;

		}

		if( !isActiveBrowserInstance( dialog ) ){

			continue;

		}

		tcpDiagTraceDialog(

			dialog,

			QStringLiteral( "registry.scan.end.peer" ),

			QStringLiteral( "scanner=%1" ).arg( quintptr( scanningDialog ), 0, 16 ) );

		dialog->resumeBackgroundGallery();

	}

}

