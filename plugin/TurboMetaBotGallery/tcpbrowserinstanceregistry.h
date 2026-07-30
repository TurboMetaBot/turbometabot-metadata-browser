#pragma once

#include <QList>
#include <QObject>
#include <QStringList>

class QCloseEvent;
class QTimer;
class TurboMetaBotBrowserDialog;

/** True when Daz Studio (this process) owns the OS foreground window (rev 128+). */
bool tcpIsHostApplicationForeground();

/**
	Tracks live TurboMetaBot browser dialogs for multi-instance spawn (API rev 89+).
**/
class TcpBrowserInstanceRegistry : public QObject {
	Q_OBJECT

public:
	static TcpBrowserInstanceRegistry& instance();

	void registerDialog( TurboMetaBotBrowserDialog* dialog, bool isScriptBridgePrimary );
	void unregisterDialog( TurboMetaBotBrowserDialog* dialog );

	int allocateSpawnInstanceNumber();
	void enterMultiInstanceMode();
	bool isMultiInstanceMode() const { return m_multiInstanceMode; }
	int liveCount() const { return m_dialogs.size(); }
	bool isApplicationShuttingDown() const { return m_applicationShuttingDown; }

	TurboMetaBotBrowserDialog* primaryDialog() const { return m_primary; }
	const QList<TurboMetaBotBrowserDialog*>& liveDialogs() const { return m_dialogs; }
	bool focusFirstLiveBrowser();
	void refreshInstancePresentation();

	void pruneStaleDialogs();
	bool isActiveBrowserInstance( const TurboMetaBotBrowserDialog* dialog ) const;

	/** Pause live gallery binding on other windows during a scan (rev 90+). */
	void beginGalleryScan( TurboMetaBotBrowserDialog* scanningDialog );
	void endGalleryScan( TurboMetaBotBrowserDialog* scanningDialog );

	/** Process-wide category path cache (rev 116+). Cleared when last dialog closes. */
	bool hasCachedCategoryPaths() const { return !m_cachedCategoryPaths.isEmpty(); }
	const QStringList& cachedCategoryPaths() const { return m_cachedCategoryPaths; }
	void storeCategoryPaths( const QStringList& paths );
	void clearCategoryTreeCache();

	/** Suppress debounced foreground refresh while window flags are being changed. */
	void suspendHostForegroundRefresh();
	void resumeHostForegroundRefresh();
	void scheduleHostForegroundRefresh();

public Q_SLOTS:
	void prepareAllForApplicationShutdown();

private Q_SLOTS:
	void markApplicationShuttingDown();
	void finishApplicationShutdown();

protected:
	bool eventFilter( QObject* watched, QEvent* event ) override;

private:
	explicit TcpBrowserInstanceRegistry( QObject* parent = nullptr );

	void installApplicationLifetimeHooks();
	void refreshHostForegroundState();
	void suppressBrowsersForMainMinimize();
	void restoreBrowsersAfterMainMinimize();
	void syncCompactDialogsTopmost( bool hostActive );
	void lowerVisibleBrowserDialogsForBackground();
	QList<TurboMetaBotBrowserDialog*> collectAllBrowserDialogs() const;
	void destroyBrowserDialogs( const QList<TurboMetaBotBrowserDialog*>& dialogs );

	QList<TurboMetaBotBrowserDialog*> m_dialogs;
	TurboMetaBotBrowserDialog*        m_primary{ nullptr };
	int                               m_nextSpawnNumber{ 2 };
	bool                              m_multiInstanceMode{ false };
	bool                              m_applicationShuttingDown{ false };
	bool                              m_shutdownFinishStarted{ false };
	int                               m_activeGalleryScanCount{ 0 };
	bool                              m_hostWindowActive{ false };
	bool                              m_mainWindowAvailable{ true };
	QTimer*                           m_hostForegroundRefreshTimer{ nullptr };
	int                               m_hostForegroundRefreshSuspended{ 0 };
	bool                              m_hostForegroundRefreshPending{ false };
	QStringList                       m_cachedCategoryPaths;
	static bool                       s_applicationHooksInstalled;
};