#pragma once

#include <QDialog>
#include <QStringList>

#include "dzasset.h"
#include "tcpfigurefilter.h"

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QCloseEvent;
class QEvent;
class QMouseEvent;
class QMoveEvent;
class QHideEvent;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QScrollArea;
class QShowEvent;
class QStandardItemModel;
class QTimer;
class QToolButton;
class QTreeView;
class QVBoxLayout;
class TurboMetaBotGalleryWidget;

/**
	Plugin-owned modeless metadata browser.

	Primary window is opened from TurboMetaBot.dsa via launchPrimaryBrowser(); additional
	windows spawn in-process via New Instance (C++ only).
**/
class TurboMetaBotBrowserDialog : public QDialog {
	Q_OBJECT

public:
	explicit TurboMetaBotBrowserDialog(
		QWidget* parent = nullptr,
		bool     wireScriptBridge = false );
	~TurboMetaBotBrowserDialog() override;

	/** Registry / spawn (API rev 89+). */
	void assignInstanceNumber( int instanceNumber );
	void updateInstancePresentation();
	void shutdownBrowserWindow();
	void suspendBackgroundGallery();
	void resumeBackgroundGallery();
	/** Compact mode only: StaysOnTopHint when Daz is active, drop when backgrounded (rev 115+). */
	void syncCompactTopmostForHostActive( bool hostActive );
	bool isCompactMode() const { return m_compactCollapsed; }
	void sendBrowserToBackground();
	void suppressForMainWindowMinimize();
	void restoreAfterMainWindowMinimize();

	/** [DiagTrace] snapshot for crash logs (rev 91+). */
	QString diagnosticTraceContext() const;
	bool isActiveBrowserInstance() const;

	Q_INVOKABLE void showBrowser();
	Q_INVOKABLE void hideBrowser();

	Q_INVOKABLE bool bindSearchContainer( QObject* container );
	Q_INVOKABLE void clearGallery();
	Q_INVOKABLE bool setItemsPerPage( int itemsPerPage );
	Q_INVOKABLE int getItemsPerPage() const;
	Q_INVOKABLE int getBoundAssetCount() const;
	Q_INVOKABLE int getModelRowCount() const;
	Q_INVOKABLE int getPluginApiRevision() const;
	Q_INVOKABLE static int productApiRevision();
	/** Process-wide [DiagTrace] logging; default off (API rev 148+). */
	Q_INVOKABLE static void setDiagnosticTraceEnabled( bool enabled );
	Q_INVOKABLE static bool diagnosticTraceEnabled();
	/** Overlay Tier B PostgreSQL host. Empty host restores Daz DSN + local cluster behavior. */
	Q_INVOKABLE static void setCmsDatabaseOverride(
		const QString& host,
		int port,
		const QString& database,
		const QString& user,
		const QString& password,
		const QString& connectOptions );
	Q_INVOKABLE void applyCmsDatabaseOverride(
		const QString& host,
		int port,
		const QString& database,
		const QString& user,
		const QString& password,
		const QString& connectOptions );
	Q_INVOKABLE static bool launchPrimaryBrowser( const QString& figureListConfigPath );
	Q_INVOKABLE static bool focusPrimaryBrowserIfOpen();
	/** Instance entry for QtScript when static methods are unavailable (API rev 110+). */
	Q_INVOKABLE bool openPrimaryBrowser( const QString& figureListConfigPath );

	Q_INVOKABLE void setStatusText( const QString& text );
	Q_INVOKABLE void appendLog( const QString& line );
	Q_INVOKABLE void clearLog();

	Q_INVOKABLE void clearCategoryTree();
	Q_INVOKABLE void addCategoryPath( const QString& path );
	Q_INVOKABLE void addCategoryPaths( const QStringList& paths );
	/** Paths loaded into the native category tree (rev 70+). */
	Q_INVOKABLE QStringList getCategoryPaths() const;

	Q_INVOKABLE QString getSelectedCategoryPath() const;
	Q_INVOKABLE bool getIncludeSubcategories() const;
	/** 0 = no filtering, 1 = selected figure, 2 = figure list. */
	Q_INVOKABLE int getFigureFilterMode() const;
	/** True when figure filter mode is not "none" (backward compatible). */
	Q_INVOKABLE bool getMatchFigureFilter() const;
	Q_INVOKABLE void setFigureListConfigPath( const QString& path );
	Q_INVOKABLE QString getFigureListConfigPath() const;

	/** Run read-only CMS PostgreSQL schema probe; empty path → default under Documents. API rev 58+. */
	Q_INVOKABLE bool writeCmsDatabaseSchemaProbe( const QString& outputFilePath );

	/** Dev builds only: show probe toolbar + log (see tcpbuildconfig.h). No-op in release builds. */
	Q_INVOKABLE void setDeveloperMode( bool enabled );

	Q_INVOKABLE bool applySelectedPose();
	/** Premier Pose Convertor — convert cross-figure pose and merge to scene selection. */
	Q_INVOKABLE bool convertAndApplySelectedPose();
	/** Navigate Content Library to the selected asset. */
	Q_INVOKABLE bool showSelectedAssetInContentLibrary();

	/** Native bind — no QtScript per-asset calls (avoids native-this warnings). */
	Q_INVOKABLE int bindCategoryPathSubset( const QString& categoryPath, int maxAssets );
	Q_INVOKABLE int bindPoseRelPaths( const QStringList& relPaths );

Q_SIGNALS:
	void clicked( DzAsset* asset );
	void doubleClicked( DzAsset* asset );
	void categoryPathSelected( const QString& path );

	void findCategoriesRequested();
	void scanCategoryRequested();
	void browserClosing();

	void probeTypeCheckRequested();

protected:
	void closeEvent( QCloseEvent* event ) override;
	void changeEvent( QEvent* event ) override;
	void moveEvent( QMoveEvent* event ) override;
	void resizeEvent( QResizeEvent* event ) override;
	QSize minimumSizeHint() const override;
	void showEvent( QShowEvent* event ) override;
	void hideEvent( QHideEvent* event ) override;
	bool eventFilter( QObject* watched, QEvent* event ) override;
#if defined( Q_OS_WIN )
	bool nativeEvent( const QByteArray& eventType, void* message, qintptr* result ) override;
#endif

private Q_SLOTS:
	void onGalleryClicked( DzAsset* asset );
	void onGalleryDoubleClicked( DzAsset* asset );
	void onGalleryConvertRequested( DzAsset* asset );
	void onGalleryShowInContentLibraryRequested( DzAsset* asset );
	void onApplyClicked();
	void onCloseClicked();
	void onMinimizeClicked();
	void onSpawnInstanceClicked();
	void onInstanceLabelChanged( const QString& text );
	void onScanCategoryClicked();
	void onCategoryTreeClicked( const QModelIndex& index );
	void onPoseFilterChanged( const QString& text );
	void applyPendingPoseFilter();
	void onSortDirectionClicked();
	void updateSortDirectionButton();
	int getGallerySortMode() const;
	void onProbeTypeCheckClicked();
	void prepareForApplicationShutdown();

private:
	void rebuildCategoryTree();
	void requestBrowserClose();
	int populateCategoriesFromAssetMgr();
	void unwireExternalCallbacks();
	void bringBrowserToFront();
	void passFocusToDazMainWindow();
	Qt::WindowFlags defaultBrowserWindowFlags() const;
	void applyBrowserWindowFlags( Qt::WindowFlags flags, bool reshowIfWasVisible = true );
	void enterCompactMode();
	void exitCompactMode();
	Qt::WindowFlags compactBrowserWindowFlags( bool stayAboveHost ) const;
	void applyCompactStayAboveHost( bool stayAboveHost );
	bool compactWindowHasTopmostFlag();
	void dismissCompactModeForShutdown();
	void forceHideForApplicationExit();
	void importCategoryPaths( const QStringList& paths );
	void applyCompactGeometry();
	void captureSavedWindowGeometry();
	QPoint compactWindowScreenOrigin();
	void applyCompactWindowScreenOrigin( const QPoint& screenOrigin );
	void finalizeCompactPlacement( const QPoint& screenOrigin );
	void updateCompactChrome();
	QString fullWindowTitle() const;
	QString instanceLabelText() const;
	void loadCategoriesFromAssetMgr();
	void scheduleCategoryLoadIfNeeded();
	void sortStoredCategoryPaths();
	void reportScanProgress( int current, int maximum, const QString& status );
	void setScanUiActive( bool active );
	void clearPoseFilterField();
	void prepareForCategoryScan( bool leaveGalleryQuiesced = false );
	void executeCategoryScanBind();
	bool canResortExistingCategoryScan() const;
	void executeCategoryResortRebind();
	void reloadFigureListFromConfig();
	void rebuildFigureListCheckboxes();
	void updateFigureListPanelState();
	void beginCategoryScanScope();
	void endCategoryScanScope();
	void completeCategoryScanAfterBind( int bound, bool filterActive );
	QList<qint64> getCheckedFigureListIds() const;
	QStringList getCheckedFigureListPaths() const;
	QString figureFilterModeLabel() const;

	TurboMetaBotGalleryWidget* m_gallery{ nullptr };
	QTreeView*                   m_categoryTree{ nullptr };
	QStandardItemModel*          m_categoryModel{ nullptr };
	QLineEdit*                   m_poseFilter{ nullptr };
	QTimer*                      m_poseFilterTimer{ nullptr };
	QString                      m_pendingPoseFilter;
	QCheckBox*                   m_chkSubcats{ nullptr };
	QRadioButton*                m_radioFilterNone{ nullptr };
	QRadioButton*                m_radioFilterSelected{ nullptr };
	QRadioButton*                m_radioFilterList{ nullptr };
	QButtonGroup*                m_figureFilterGroup{ nullptr };
	QToolButton*                 m_btnToggleFigureList{ nullptr };
	QScrollArea*                 m_figureListScroll{ nullptr };
	QWidget*                     m_figureListContainer{ nullptr };
	QVBoxLayout*                 m_figureListLayout{ nullptr };
	QList<QCheckBox*>            m_figureListChecks;
	QString                      m_figureListConfigPath;
	QString                      m_figureListLoadStatus;
	QList<TcpFigureListEntry>    m_figureListEntries;
	QPushButton*                 m_btnScanCategory{ nullptr };
	QComboBox*                   m_sortCombo{ nullptr };
	QToolButton*                 m_btnSortDirection{ nullptr };
	bool                         m_sortAscending{ true };
	QProgressBar*                m_scanProgress{ nullptr };
	QPushButton*                 m_btnApply{ nullptr };
	QPushButton*                 m_btnMinimize{ nullptr };
	QPushButton*                 m_btnSpawnInstance{ nullptr };
	QLineEdit*                   m_instanceLabelEdit{ nullptr };
	QPushButton*                 m_btnClose{ nullptr };
	QWidget*                     m_probePanel{ nullptr };
	QPushButton*                 m_btnProbeType{ nullptr };
	QPlainTextEdit*              m_logView{ nullptr };
	QToolButton*                 m_btnToggleLog{ nullptr };
	bool                         m_logExpanded{ true };
	class QLabel*                m_statusLabel{ nullptr };
	QWidget*                     m_fullUiHost{ nullptr };
	QWidget*                     m_compactHost{ nullptr };
	QLabel*                      m_compactLogo{ nullptr };
	QLabel*                      m_compactInstanceLabel{ nullptr };
	bool                         m_compactCollapsed{ false };
	bool                         m_compactTopmostForHost{ false };
	bool                         m_suppressedForMainMinimize{ false };
	bool                         m_restoringWindowGeometry{ false };
	int                          m_instanceNumber{ 0 };
	bool                         m_isScriptBridgePrimary{ false };
	QRect                        m_savedNormalGeometry;
	/** Compact floater screen origin (GetWindowRect top-left on Windows) + size. */
	QRect                        m_savedCompactGeometry;

	QStringList                  m_categoryPaths;
	QString                      m_selectedCategoryPath;
	DzAsset*                     m_selectedAsset{ nullptr };
	bool                         m_categoriesLoadPending{ false };
	bool                         m_convertHotkeyFilterInstalled{ false };
	bool                         m_categoryScanInProgress{ false };
	bool                         m_shuttingDown{ false };
	QString                      m_lastBoundCategoryPath;
	bool                         m_lastScanIncludeSubcats{ false };
	int                          m_lastScanFigureFilterMode{ 0 };
	QList<qint64>                m_lastScanListCompatIds;
	QList<qint64>                m_lastScanSelectedCompatIds;
};

constexpr int kTcpBrowserDialogWidth = 1080;
constexpr int kTcpBrowserDialogHeight = 780;
constexpr int kTcpMinBrowserDialogWidth = 128 + 16 + 32; // one gallery tile + grid padding + margins
constexpr int kTcpMinBrowserDialogHeight = 320;
constexpr int kTcpCompactLogoOuterSize = 120;
constexpr int kTcpCompactLabelStripHeight = 24;
constexpr int kTcpCompactChromeMargin = 4;
constexpr int kTcpCategoryTreeWidth = 260;
constexpr int kTcpCategoryTreeMinWidth = 120;
