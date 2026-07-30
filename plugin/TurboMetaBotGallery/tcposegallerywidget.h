#pragma once



#include <QObject>

#include <QPoint>

#include <QScopedPointer>

#include <QWidget>

#include "dzassethandle.h"

#include "dztypes.h"



#include "tcpcategoryscanrequest.h"



class DzAssetItemModel;

class DzSearchContainer;

class QListView;



/**

	Script-constructible tiled CMS pose gallery.



	Replaces DzAssetView for TurboMetaBot.dsa when the plugin is loaded.

	Does not call AssetMgr::setShowLargeIcons or setMaxItemsPerPage.

**/

class TurboMetaBotGalleryWidget : public QWidget {

	Q_OBJECT



public:

	explicit TurboMetaBotGalleryWidget( QWidget* parent = nullptr );

	~TurboMetaBotGalleryWidget() override;



	// --- Script API (Q_INVOKABLE) ---



	/** Bind filtered DzSearchContainer (same object passed to DzAssetView::setContainer). */

	Q_INVOKABLE bool bindSearchContainer( QObject* container );



	/** Build + bind in native C++ (no QtScript asset iteration — avoids native-this warnings). */

	Q_INVOKABLE int bindCategoryPathSubset( const QString& categoryPath, int maxAssets );

	/** Full category scan; maxAssets <= 0 means no cap. Returns -2 if selected-figure filter on with no scene selection. */

	Q_INVOKABLE int bindCategoryPathScan(

		const QString& categoryPath, bool includeSubcategories, int maxAssets, bool filterToSelectedFigure );

	int bindCategoryPathScan( const TcpCategoryScanRequest& request );

	Q_INVOKABLE int bindPoseRelPaths( const QStringList& relPaths );



	/** Re-order cached scan paths via CMS SQL (no rescan). Returns path count or -1. */

	Q_INVOKABLE int resortScannedPoses( int gallerySortMode, bool sortAscending );



	/** Clear model / view. */

	Q_INVOKABLE void clearGallery();



	/** Detach gallery assets before window teardown (applicationExit skips CMS clears). */

	void clearGalleryForShutdown( bool applicationExit = false );



	/** Per-model page size (not AssetMgr). Default 10000. Must be > 0. */

	Q_INVOKABLE int getItemsPerPage() const;

	Q_INVOKABLE bool setItemsPerPage( int itemsPerPage );



	/** Icon tile size in pixels (default 128). */

	Q_INVOKABLE int getIconSize() const;

	Q_INVOKABLE void setIconSize( int pixels );



	/** Diagnostics for script probes. */

	Q_INVOKABLE int getBoundAssetCount() const;

	Q_INVOKABLE int getModelRowCount() const;

	/** CMS compatibility base IDs for current scene selection (selected-figure filter). */

	QList<qint64> selectedFigureCompatIdsForScan() const;

	Q_INVOKABLE int getPluginApiRevision() const;



	/** Force icon grid to reflow (e.g. after dialog resize / focus restore). */

	Q_INVOKABLE void reflowGalleryLayout();



	/** Gallery tile context menu (internal list view). */

	void showGalleryContextMenu( const QPoint& viewportPos );



	/** Filter tiles from the last category scan by tile label (display name) substring. */

	Q_INVOKABLE int applyPoseTextFilter( const QString& needle );

	/** Rebind the gallery to an ordered path list using cached scan handles. */

	Q_INVOKABLE int rebindGalleryToScannedPaths( const QStringList& relPaths );

	Q_INVOKABLE int getScannedPoseCount() const;

	Q_INVOKABLE QStringList getScannedRelPaths() const;



	/** Release prior scan data before binding a new category (call from Scan Category). */

	Q_INVOKABLE void prepareForCategoryScan( bool leaveGalleryQuiesced = false );



	/** Detach live model/container binding (compact mode / peer scan — rev 90+). */

	void suspendLiveGalleryBinding();

	void resumeLiveGalleryBinding();

	/** Scroll the tile grid to the selected bound asset (rev 112+). */

	void scrollToBoundSelection();

	/** Selected tile in the currently bound gallery (rev 111+). */

	DzAsset* selectedBoundAsset() const;



	/** [DiagTrace] snapshot for crash logs (rev 91+). */

	QString diagnosticTraceContext() const;



	void setGalleryListUpdatesEnabled( bool enabled );



	/** Script cannot call QWidget::setGeometry — use this instead. */

	/** Pass DzDialog or any native child on that dialog (e.g. DzPushButton). */

	Q_INVOKABLE bool attachToDialog( QObject* dialogOrChild );

	/** Preferred embed path: DzScrollArea / QScrollArea.setWidget( gallery ). */

	Q_INVOKABLE bool embedInScrollHost( QObject* scrollHost );

	Q_INVOKABLE bool isEmbedded() const;

	Q_INVOKABLE void setGalleryGeometry( int x, int y, int width, int height );

	Q_INVOKABLE void showGallery();

	Q_INVOKABLE void hideGallery();



Q_SIGNALS:

	/** Mirrors DzAssetView — arg is DzAsset / DzAssetHandle in script. */

	void clicked( DzAsset* asset );

	void doubleClicked( DzAsset* asset );

	/** Right-click context menu — Premier Pose Convertor path. */

	void convertRequested( DzAsset* asset );

	void showInContentLibraryRequested( DzAsset* asset );



protected:

	void resizeEvent( QResizeEvent* event ) override;



private Q_SLOTS:

	void onViewClicked( const QModelIndex& index );

	void onViewDoubleClicked( const QModelIndex& index );



private:

	void buildUi();

	void configureListView();

	void refreshModel();

	bool applyContainer( QObject* container );

	bool bindOwnedContainer( DzSearchContainer* container, bool clearPreviousAssets = true );

	void releaseOwnedContainer( bool detachOnly = false );

	int rebindScannedAssetsForPaths( const QStringList& relPaths );

	void rememberScannedAsset( const QString& relPath, const DzAssetHandle& assetHandle );

	void clearScannedAssetCache();

	DzSearchContainer* ensureSearchContainer();

	void detachGalleryModelFromContainer();

	bool assignGalleryModelContainer( DzSearchContainer* container );

	DzSearchContainer* retireAndEnsureFreshSearchContainer();

	void resetGalleryAssetModelForLargeRescan();

	void swapLiveAssetModelForTeardown( const QString& reason );

	void restoreGalleryListAfterScanPrep();

	void releaseRetiredAssetModel( DzAssetItemModel* model, const QString& reason );

	/** Refcount-correct release; returns false (and logs the holder count) if still referenced. */
	bool releaseSearchContainer( DzSearchContainer* container, const QString& reason, int assetHint = -1 );

	void clearOwnedSearchContainerAssets();

	void retirePopulatedOwnedSearchContainer();

	int estimatedOwnedContainerAssetCount() const;

	void abandonSearchContainerAfterFailedBind( DzSearchContainer* container );

	void saveBoundViewState();

	void restoreBoundViewState();

	QModelIndex indexForBoundRelPath( const QString& relPath ) const;

	DzAsset* assetAtModelRow( int row ) const;

	DzSearchContainer* acquireSearchContainerForBind();

	void destroyExtraSearchContainer( DzSearchContainer* container );

	void purgeExtraSearchContainers();

	bool rollbackLiveGalleryBinding( DzSearchContainer* container );

	bool shouldAbortActiveScan() const;



	struct Data;

	QScopedPointer<Data> m_data;

};



/** Default items shown in one scrollable page (product mandate: >= 1000). */

constexpr int kTcpDefaultItemsPerPage = 10000;

constexpr int kTcpDefaultIconSize = 128;


