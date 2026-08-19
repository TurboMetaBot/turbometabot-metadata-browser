#include "tcpconstants.h"
#include "tcpbrowserinstanceregistry.h"
#include "tcpcmsdatabasequery.h"
#include "tcpdiagtrace.h"
#include "tcpfigurefilter.h"
#include "tcposegallerywidget.h"
#include "tcpposesort.h"

#include <QAbstractItemView>
#include <QAction>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QEventLoop>
#include <functional>
#include <QHash>
#include <QListView>
#include <QMenu>
#include <QPointer>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSet>
#include <QShowEvent>
#include <QModelIndex>
#include <QScrollArea>
#include <QSize>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariant>
#include <QWidget>

#include "dzabstractassetcontainer.h"
#include "dzapp.h"
#include "dzasset.h"
#include "dzassetitemmodel.h"
#include "dzassetmgr.h"
#include "dzcategoryassetcontainer.h"
#include "dzfigure.h"
#include "dznode.h"
#include "dzscene.h"
#include "dzskeleton.h"
#include "dzuri.h"
#include "dztoplevelassetcontainer.h"
#include "dzsearchcontainerhandle.h"
#include "dzscripthandle.h"

class TurboMetaBotGalleryWidget;

namespace {

constexpr const char* kTcpBrowserLogCategory = "TurboMetaBot";

void tcpBrowserLog( const QString& line )
{
	if( !dzApp ){
		return;
	}
	dzApp->log( QStringLiteral( "[PoseBrowser] %1" ).arg( line ), kTcpBrowserLogCategory );
}

struct CompatFilterStats {
	int examined{ 0 };
	int poseWithId{ 0 };
	int poseWithoutId{ 0 };
	int matched{ 0 };
	QStringList sampleNoId;
	QStringList samplePoseIds;
};

struct FigureCompatContext {
	QList<qint64>   matchIds;
	QStringList     matchPaths;
	TcpCmsCompatFilterExpansion compatExpansion{
		TcpCmsCompatFilterExpansion::Hierarchy };

	bool isValid() const
	{
		return !matchIds.isEmpty();
	}

	bool hasSearchPaths() const
	{
		return !matchPaths.isEmpty();
	}
};

QString describeCompatTargetIds( const QList<qint64>& ids )
{
	DzAssetMgr* assetMgr = dzApp ? dzApp->getAssetMgr() : nullptr;
	QStringList parts;
	for( qint64 id : ids ){
		const QString base = assetMgr ? assetMgr->getCompatibilityBase( id ) : QString();
		if( base.isEmpty() ){
			parts.append( QStringLiteral( "ID %1" ).arg( id ) );
		} else {
			parts.append( QStringLiteral( "ID %1 (%2)" ).arg( id ).arg( base ) );
		}
	}
	return parts.join( QStringLiteral( ", " ) );
}

void recordCompatFilterSample(
	CompatFilterStats& stats, DzAsset* asset, qint64 poseId, bool matched )
{
	if( !asset ){
		return;
	}

	++stats.examined;
	if( poseId ){
		++stats.poseWithId;
	} else {
		++stats.poseWithoutId;
		if( stats.sampleNoId.size() < 5 ){
			const QString relPath = asset->getRelativeFilePath();
			const QString base = asset->getCompatibilityBase();
			stats.sampleNoId.append(
				base.isEmpty() ?
					relPath :
					QStringLiteral( "%1 [compatBase=%2]" ).arg( relPath, base ) );
		}
	}

	if( matched ){
		++stats.matched;
	}

	if( poseId && stats.samplePoseIds.size() < 8 ){
		const QString relPath = asset->getRelativeFilePath();
		const QString base = asset->getCompatibilityBase();
		const QString direct = asset->getCompatibilityBaseID() ?
			QStringLiteral( "direct" ) : QStringLiteral( "resolved" );
		stats.samplePoseIds.append(
			QStringLiteral( "%1 -> ID %2 (%3, %4)" )
				.arg( relPath )
				.arg( poseId )
				.arg( direct )
				.arg( base.isEmpty() ? QStringLiteral( "?" ) : base ) );
	}
}

void logCompatFilterStats(
	const CompatFilterStats& stats, const FigureCompatContext& ctx, int dufCollected )
{
	if( ctx.matchIds.isEmpty() ){
		tcpBrowserLog(
			QStringLiteral( "[scan] compat filter: no target CMS IDs — all %1 pose(s) excluded" )
				.arg( dufCollected ) );
		return;
	}

	tcpBrowserLog(
		QStringLiteral(
			"[scan] compat filter summary: targets=[%1] | duf=%2 | withCMSid=%3 | noCMSid=%4 | matched=%5" )
			.arg( describeCompatTargetIds( ctx.matchIds ) )
			.arg( dufCollected )
			.arg( stats.poseWithId )
			.arg( stats.poseWithoutId )
			.arg( stats.matched ) );

	if( !stats.sampleNoId.isEmpty() ){
		tcpBrowserLog(
			QStringLiteral( "[scan] compat filter samples (no CMS ID): %1" )
				.arg( stats.sampleNoId.join( QStringLiteral( " | " ) ) ) );
	}

	if( !stats.samplePoseIds.isEmpty() ){
		tcpBrowserLog(
			QStringLiteral( "[scan] compat filter samples (pose IDs): %1" )
				.arg( stats.samplePoseIds.join( QStringLiteral( " | " ) ) ) );
	}
}

class LiveGalleryScanRollback {
public:
	explicit LiveGalleryScanRollback( std::function<void()> rollbackFn )
		: m_rollback( std::move( rollbackFn ) )
	{
	}

	void commit()
	{
		m_committed = true;
	}

	~LiveGalleryScanRollback()
	{
		if( !m_committed && m_rollback ){
			m_rollback();
		}
	}

private:
	std::function<void()> m_rollback;
	bool                  m_committed{ false };
};

class TcpPoseGalleryListView : public QListView {
public:
	explicit TcpPoseGalleryListView( TurboMetaBotGalleryWidget* owner, QWidget* parent = nullptr )
		: QListView( parent )
		, m_owner( owner )
	{
	}

	void relayoutItems()
	{
		setResizeMode( QListView::Adjust );
		doItemsLayout();
	}

protected:
	void resizeEvent( QResizeEvent* event ) override
	{
		QListView::resizeEvent( event );
		doItemsLayout();
	}

	void showEvent( QShowEvent* event ) override
	{
		QListView::showEvent( event );
		doItemsLayout();
	}

	void contextMenuEvent( QContextMenuEvent* event ) override
	{
		if( m_owner && event ){
			m_owner->showGalleryContextMenu( event->pos() );
		}
	}

private:
	TurboMetaBotGalleryWidget* m_owner{ nullptr };
};

QObject* unwrapScriptObject( QObject* obj )
{
	if( !obj ){
		return nullptr;
	}

	DzScriptHandle handle( QVariant::fromValue( obj ) );
	if( handle.isValid() ){
		if( QObject* unwrapped = handle.getObject() ){
			return unwrapped;
		}
	}

	return obj;
}

QObject* unwrapScriptObject( const QVariant& var )
{
	if( !var.isValid() || var.isNull() ){
		return nullptr;
	}

	DzScriptHandle handle( var );
	if( handle.isValid() ){
		if( QObject* unwrapped = handle.getObject() ){
			return unwrapped;
		}
	}

	if( QObject* obj = qvariant_cast<QObject*>( var ) ){
		return obj;
	}

	return var.value<QObject*>();
}

QWidget* resolveWidgetParent( QObject* obj )
{
	obj = unwrapScriptObject( obj );
	if( !obj ){
		return nullptr;
	}
	if( obj->isWidgetType() ){
		return static_cast<QWidget*>( obj );
	}
	return qobject_cast<QWidget*>( obj );
}

DzAbstractAssetContainerHandle findChildContainerByName(
	const DzAbstractAssetContainerHandle& parent,
	const QString& childName )
{
	if( !parent ){
		return {};
	}

	const QString want = childName.trimmed();
	const int childCount = parent->getNumChildContainers();
	for( int i = 0; i < childCount; ++i ){
		DzAbstractAssetContainerHandle childHandle = parent->getChildContainer( i );
		if( !childHandle ){
			continue;
		}
		if( childHandle->getContainerName().compare( want, Qt::CaseInsensitive ) == 0 ){
			return childHandle;
		}
	}
	return {};
}

DzAbstractAssetContainerHandle resolveCategoryContainerHandle( const QString& categoryPath )
{
	DzAssetMgr* assetMgr = dzApp ? dzApp->getAssetMgr() : nullptr;
	if( !assetMgr ){
		return {};
	}

	DzCategoryAssetContainerHandle rootHandle = assetMgr->getCategories();
	if( !rootHandle ){
		return {};
	}

DzAbstractAssetContainerHandle node( rootHandle.get() );
	node = findChildContainerByName( node, tcpDefaultCategoryRoot() );
	if( !node ){
		return {};
	}

	QString normalized = categoryPath.trimmed();
	normalized.replace( QLatin1Char( '\\' ), QLatin1Char( '/' ) );
	while( normalized.startsWith( QLatin1Char( '/' ) ) ){
		normalized = normalized.mid( 1 );
	}

	if( normalized.compare( tcpDefaultCategoryRoot(), Qt::CaseInsensitive ) == 0 ){
		return node;
	}

	const QString prefix = tcpDefaultCategoryPathPrefix();
	if( !normalized.startsWith( prefix, Qt::CaseInsensitive ) ){
		return {};
	}

	const QStringList segments = normalized.mid( prefix.length() ).split(
		QLatin1Char( '/' ), Qt::SkipEmptyParts );
	for( const QString& segment : segments ){
		node = findChildContainerByName( node, segment );
		if( !node ){
			return {};
		}
	}
	return node;
}

DzAsset* assetFromVariant( const QVariant& value )
{
	if( auto* asset = qvariant_cast<DzAsset*>( value ) ){
		return asset;
	}

	DzScriptHandle handle( value );
	if( handle.isValid() ){
		return qobject_cast<DzAsset*>( handle.getObject() );
	}

	if( QObject* obj = qvariant_cast<QObject*>( value ) ){
		return qobject_cast<DzAsset*>( obj );
	}

	return nullptr;
}

struct ScanCollectResult {
	QList<DzAssetHandle> assetHandles;
	QStringList          orderedRelPaths;
	QSet<QString>        seenRelPaths;
	QHash<QString, QString> tileLabelsByPath;
	int                  totalAssetsSeen{ 0 };
};

bool insertCachedAsset( DzSearchContainer* container, const DzAssetHandle& assetHandle );

QString normalizeScanRelPath( QString path );
QString scanPathLookupKey( const QString& relPathRaw );

QHash<QString, DzAssetHandle> assetHandlesByRelPath( const QList<DzAssetHandle>& handles )
{
	QHash<QString, DzAssetHandle> byPath;
	for( const DzAssetHandle& assetHandle : handles ){
		DzAsset* asset = assetHandle.get();
		if( !asset ){
			continue;
		}
		const QString relPath = asset->getRelativeFilePath().trimmed();
		if( relPath.isEmpty() ){
			continue;
		}
		byPath.insert( scanPathLookupKey( relPath ), assetHandle );
	}
	return byPath;
}

QStringList relPathsFromAssetHandles( const QList<DzAssetHandle>& handles )
{
	QStringList paths;
	paths.reserve( handles.size() );
	QSet<QString> seen;
	for( const DzAssetHandle& assetHandle : handles ){
		DzAsset* asset = assetHandle.get();
		if( !asset ){
			continue;
		}
		const QString relPath = asset->getRelativeFilePath().trimmed();
		if( relPath.isEmpty() || seen.contains( relPath ) ){
			continue;
		}
		seen.insert( relPath );
		paths.append( relPath );
	}
	return paths;
}

void applySqlOrderedRelPathsToCollectResult(
	ScanCollectResult& result, const QStringList& sqlOrderedPaths )
{
	if( sqlOrderedPaths.isEmpty() ){
		return;
	}

	const QHash<QString, DzAssetHandle> byPath = assetHandlesByRelPath( result.assetHandles );
	result.orderedRelPaths = sqlOrderedPaths;
	result.assetHandles.clear();
	result.assetHandles.reserve( sqlOrderedPaths.size() );
	for( const QString& relPath : sqlOrderedPaths ){
		const DzAssetHandle assetHandle = byPath.value( scanPathLookupKey( relPath ) );
		if( !assetHandle.get() ){
			continue;
		}
		result.assetHandles.append( assetHandle );
	}
}

bool applyGallerySortOrderViaCmsDatabase(
	ScanCollectResult& result,
	TcpPoseGallerySortMode sortMode,
	bool sortAscending )
{
	DzAssetMgr* assetMgr = dzApp ? dzApp->getAssetMgr() : nullptr;
	if( !assetMgr ){
		return false;
	}

	QStringList paths = result.orderedRelPaths;
	if( paths.isEmpty() ){
		paths = relPathsFromAssetHandles( result.assetHandles );
	}
	if( paths.isEmpty() ){
		return false;
	}

	if( !orderRelPathsViaCmsDatabase( assetMgr, paths, nullptr, sortMode, sortAscending ) ){
		return false;
	}

	applySqlOrderedRelPathsToCollectResult( result, paths );
	return true;
}

QString normalizeScanRelPath( QString path )
{
	path = path.trimmed();
	path.replace( QLatin1Char( '\\' ), QLatin1Char( '/' ) );
	return path;
}

QString scanPathLookupKey( const QString& relPathRaw )
{
	return normalizeScanRelPath( relPathRaw ).toLower();
}

bool isIncompleteFilterExpression( const QString& filter )
{
	const QString trimmed = filter.trimmed();
	if( trimmed.isEmpty() ){
		return false;
	}
	return trimmed.endsWith( QStringLiteral( "&&" ) ) ||
		trimmed.endsWith( QStringLiteral( "||" ) ) ||
		trimmed.endsWith( QLatin1Char( '&' ) ) ||
		trimmed.endsWith( QLatin1Char( '|' ) );
}

bool labelMatchesAndGroup( const QString& tileLabel, const QString& andGroup )
{
	const QString group = andGroup.trimmed();
	if( group.isEmpty() ){
		return false;
	}

	const QStringList andTerms = group.split(
		QStringLiteral( "&&" ), Qt::SkipEmptyParts );
	if( andTerms.isEmpty() ){
		return tileLabel.contains( group, Qt::CaseInsensitive );
	}

	for( const QString& termRaw : andTerms ){
		const QString term = termRaw.trimmed();
		if( term.isEmpty() ){
			continue;
		}
		if( !tileLabel.contains( term, Qt::CaseInsensitive ) ){
			return false;
		}
	}
	return true;
}

bool poseTileLabelMatchesFilter( const QString& tileLabel, const QString& filter )
{
	if( filter.isEmpty() || tileLabel.isEmpty() ){
		return false;
	}

	const QStringList orGroups = filter.split(
		QStringLiteral( "||" ), Qt::SkipEmptyParts );
	if( orGroups.isEmpty() ){
		return labelMatchesAndGroup( tileLabel, filter );
	}

	for( const QString& orGroup : orGroups ){
		if( labelMatchesAndGroup( tileLabel, orGroup ) ){
			return true;
		}
	}
	return false;
}

QString poseTileLabel( DzAsset* asset )
{
	if( !asset ){
		return {};
	}
	const QString display = asset->getDisplayName().trimmed();
	if( !display.isEmpty() ){
		return display;
	}
	const QString label = asset->getAssetLabel().trimmed();
	if( !label.isEmpty() ){
		return label;
	}
	return asset->getAssetName().trimmed();
}

DzAssetHandle resolveAssetHandleForScanPath(
	const QString& relPathRaw,
	QHash<QString, DzAssetHandle>& handlesByPath,
	DzAssetMgr* assetMgr,
	bool writeCache )
{
	const QString relPath = normalizeScanRelPath( relPathRaw );
	if( relPath.isEmpty() ){
		return {};
	}
	const QString key = scanPathLookupKey( relPath );

	DzAssetHandle assetHandle = handlesByPath.value( key );
	if( assetHandle.get() ){
		return assetHandle;
	}
	if( !assetMgr ){
		return {};
	}

	QStringList tryPaths;
	tryPaths << relPath;
	const QString trimmedRaw = relPathRaw.trimmed();
	if( !trimmedRaw.isEmpty() && trimmedRaw != relPath ){
		tryPaths << trimmedRaw;
	}
	const QString lowerPath = relPath.toLower();
	if( lowerPath != relPath ){
		tryPaths << lowerPath;
	}

	for( const QString& tryPath : tryPaths ){
		const QVariantList found = assetMgr->findAssetsForFile( tryPath, true, true );
		for( const QVariant& entry : found ){
			DzAsset* asset = assetFromVariant( entry );
			if( !asset ){
				continue;
			}
			assetHandle = DzAssetHandle( asset );
			if( writeCache ){
				handlesByPath.insert( key, assetHandle );
				const QString assetPath = normalizeScanRelPath( asset->getRelativeFilePath() );
				if( !assetPath.isEmpty() ){
					handlesByPath.insert( scanPathLookupKey( assetPath ), assetHandle );
				}
			}
			return assetHandle;
		}
	}
	return {};
}

int insertAssetsIntoSearchContainerInPathOrder(
	DzSearchContainer* searchContainer,
	const QStringList& orderedRelPaths,
	QHash<QString, DzAssetHandle>& handlesByPath,
	DzAssetMgr* assetMgr,
	bool cacheResolvedUnderOrderedPath,
	QHash<QString, QString>* tileLabelsByPath )
{
	if( !searchContainer || orderedRelPaths.isEmpty() ){
		return 0;
	}

	int inserted = 0;
	for( const QString& relPathRaw : orderedRelPaths ){
		const QString relPath = normalizeScanRelPath( relPathRaw );
		if( relPath.isEmpty() ){
			continue;
		}

		DzAssetHandle assetHandle = resolveAssetHandleForScanPath(
			relPathRaw,
			handlesByPath,
			assetMgr,
			cacheResolvedUnderOrderedPath );
		if( !assetHandle.get() ){
			continue;
		}

		if( tileLabelsByPath ){
			const QString labelKey = scanPathLookupKey( relPath );
			const QString tileLabel = poseTileLabel( assetHandle.get() );
			if( !tileLabel.isEmpty() ){
				tileLabelsByPath->insert( labelKey, tileLabel );
			}
		}

		if( insertCachedAsset( searchContainer, assetHandle ) ){
			++inserted;
		}
	}
	return inserted;
}

void addCompatId( FigureCompatContext& ctx, qint64 id )
{
	if( id && !ctx.matchIds.contains( id ) ){
		ctx.matchIds.append( id );
	}
}

QString normalizeCompatBasePath( QString path )
{
	path = path.trimmed();
	if( path.isEmpty() ){
		return {};
	}
	path.replace( QLatin1Char( '\\' ), QLatin1Char( '/' ) );
	while( path.endsWith( QLatin1Char( '/' ) ) ){
		path.chop( 1 );
	}
	if( !path.startsWith( QLatin1Char( '/' ) ) ){
		path.prepend( QLatin1Char( '/' ) );
	}
	return path;
}

void addCompatPath( FigureCompatContext& ctx, const QString& path )
{
	const QString normalized = normalizeCompatBasePath( path );
	if( normalized.isEmpty() || ctx.matchPaths.contains( normalized ) ){
		return;
	}
	ctx.matchPaths.append( normalized );
}

DzFigure* findParentFigure( DzNode* node )
{
	for( DzNode* cur = node; cur; cur = cur->getNodeParent() ){
		if( DzFigure* fig = qobject_cast<DzFigure*>( cur ) ){
			return fig;
		}
	}
	return nullptr;
}

bool selectionUsesFigureCompatHierarchy( DzNode* node )
{
	if( !node ){
		return true;
	}
	if( qobject_cast<DzFigure*>( node ) ){
		return true;
	}

	const DzFigure* fig = findParentFigure( node );
	if( !fig ){
		return true;
	}

	DzSkeleton* nodeSkel = node->getSkeleton();
	if( !nodeSkel ){
		return false;
	}

	DzSkeleton* figSkel = fig->getSkeleton();
	if( !figSkel ){
		figSkel = const_cast<DzFigure*>( fig );
	}
	return nodeSkel == figSkel;
}

bool buildFigureCompatContextFromIds(
	FigureCompatContext& ctx, const QList<qint64>& ids, const QStringList& paths )
{
	ctx.matchIds.clear();
	ctx.matchPaths.clear();
	ctx.compatExpansion = TcpCmsCompatFilterExpansion::Hierarchy;
	for( qint64 id : ids ){
		addCompatId( ctx, id );
	}
	for( const QString& path : paths ){
		addCompatPath( ctx, path );
	}
	return ctx.isValid();
}

bool buildFigureCompatContext( FigureCompatContext& ctx, DzNode* node, DzAssetMgr* assetMgr )
{
	if( !node || !assetMgr ){
		return false;
	}

	ctx.matchIds.clear();
	ctx.matchPaths.clear();
	ctx.compatExpansion = selectionUsesFigureCompatHierarchy( node ) ?
		TcpCmsCompatFilterExpansion::Hierarchy :
		TcpCmsCompatFilterExpansion::ExactSeeds;

	const DzUri uri = node->getAssetUri();
	const QString uriText = uri.toString();
	if( !uriText.isEmpty() ){
		const qint64 baseId = assetMgr->getCompatibilityBaseForNodeUri( uriText );
		addCompatId( ctx, baseId );
	}

	const QString basePath = assetMgr->getCompatibilityBasePathForNode( node );
	if( !basePath.isEmpty() ){
		addCompatPath( ctx, basePath );
		if( !ctx.isValid() ){
			addCompatId( ctx, TcpFigureFilter::resolveCompatibilityBaseId( basePath ) );
		}
	}

	return ctx.isValid() && ctx.hasSearchPaths();
}

bool mergeFigureCompatContext(
	FigureCompatContext&       ctx,
	const FigureCompatContext& addition )
{
	if( !addition.isValid() ){
		return false;
	}

	for( qint64 id : addition.matchIds ){
		addCompatId( ctx, id );
	}
	for( const QString& path : addition.matchPaths ){
		addCompatPath( ctx, path );
	}
	return true;
}

bool buildFigureCompatContextFromSceneSelection(
	FigureCompatContext& ctx,
	DzAssetMgr*          assetMgr )
{
	if( !assetMgr ){
		return false;
	}

	DzScene* scene = dzScene;
	if( !scene ){
		return false;
	}

	ctx.matchIds.clear();
	ctx.matchPaths.clear();

	DzNodeList nodes = scene->getSelectedNodeList();
	if( nodes.isEmpty() ){
		if( DzNode* primary = scene->getPrimarySelection() ){
			nodes.append( primary );
		}
	}

	if( nodes.isEmpty() ){
		return false;
	}

	bool allHierarchy = true;
	for( DzNode* node : nodes ){
		if( !node ){
			continue;
		}

		FigureCompatContext one;
		if( !buildFigureCompatContext( one, node, assetMgr ) ){
			continue;
		}
		mergeFigureCompatContext( ctx, one );
		if( one.compatExpansion == TcpCmsCompatFilterExpansion::ExactSeeds ){
			allHierarchy = false;
		}
	}

	ctx.compatExpansion = allHierarchy ?
		TcpCmsCompatFilterExpansion::Hierarchy :
		TcpCmsCompatFilterExpansion::ExactSeeds;

	return ctx.isValid() && ctx.hasSearchPaths();
}

void collectDufPosesFromContainer(
	const DzAbstractAssetContainerHandle& container,
	ScanCollectResult& result,
	int depthRemaining,
	const TcpCategoryScanProgressFn& onProgress,
	int& lastProgressAt )
{
	if( !container || !DzAbstractAssetContainer::assetContainerValid( container.get() ) ){
		return;
	}

	container->updateAssets();

	constexpr int kMaxAssetIndexScan = 500000;
	for( int i = 0; i < kMaxAssetIndexScan; ++i ){
		const DzAssetHandle assetHandle = container->getAsset( i );
		if( !assetHandle ){
			break;
		}

		++result.totalAssetsSeen;
		DzAsset* asset = assetHandle.get();
		if( !asset ){
			continue;
		}

		const QString relPath = asset->getRelativeFilePath();
		if( relPath.isEmpty() ){
			continue;
		}
		if( result.seenRelPaths.contains( relPath ) ){
			continue;
		}
		result.seenRelPaths.insert( relPath );
		result.assetHandles.append( assetHandle );

		if( onProgress && result.totalAssetsSeen - lastProgressAt >= 32 ){
			lastProgressAt = result.totalAssetsSeen;
			onProgress(
				result.totalAssetsSeen,
				0,
				QObject::tr( "Collecting assets... %1 examined, %2 matched" )
					.arg( result.totalAssetsSeen )
					.arg( result.assetHandles.size() ) );
			QCoreApplication::processEvents( QEventLoop::ExcludeUserInputEvents );
		}
	}

	if( depthRemaining <= 0 ){
		return;
	}

	const int childCount = container->getNumChildContainers();
	for( int childIndex = 0; childIndex < childCount; ++childIndex ){
		collectDufPosesFromContainer(
			container->getChildContainer( childIndex ),
			result,
			depthRemaining - 1,
			onProgress,
			lastProgressAt );
	}
}

void collectDescendantCategoryPaths(
	const DzAbstractAssetContainerHandle& container,
	const QString& pathPrefix,
	QStringList& out,
	int depthRemaining )
{
	if( !container || depthRemaining <= 0 ){
		return;
	}

	const int childCount = container->getNumChildContainers();
	for( int childIndex = 0; childIndex < childCount; ++childIndex ){
		DzAbstractAssetContainerHandle childHandle = container->getChildContainer( childIndex );
		if( !childHandle ){
			continue;
		}
		const QString childName = childHandle->getContainerName().trimmed();
		if( childName.isEmpty() ){
			continue;
		}
		const QString childPath = pathPrefix + QLatin1Char( '/' ) + childName;
		if( !out.contains( childPath ) ){
			out.append( childPath );
		}
		collectDescendantCategoryPaths(
			childHandle, childPath, out, depthRemaining - 1 );
	}
}

QStringList buildSearchCategoryPaths(
	const QString& categoryPath,
	bool includeSubcategories,
	const DzAbstractAssetContainerHandle& categoryRoot,
	const QStringList& knownCategoryPaths )
{
	QStringList categories;
	const QString normalized = categoryPath.trimmed();
	if( normalized.isEmpty() ){
		return categories;
	}

	categories.append( normalized );
	if( includeSubcategories ){
		if( categoryRoot.get() &&
			DzAbstractAssetContainer::assetContainerValid( categoryRoot.get() ) ){
			collectDescendantCategoryPaths( categoryRoot, normalized, categories, 64 );
		}

		if( !knownCategoryPaths.isEmpty() ){
			const QString prefix = normalized + QLatin1Char( '/' );
			for( const QString& path : knownCategoryPaths ){
				const QString trimmed = path.trimmed();
				if( trimmed.isEmpty() || categories.contains( trimmed ) ){
					continue;
				}
				if( trimmed.startsWith( prefix, Qt::CaseInsensitive ) ){
					categories.append( trimmed );
				}
			}
		}
	}
	return categories;
}

bool collectDufPosesFromRelPaths(
	DzAssetMgr* assetMgr,
	const QStringList& relPaths,
	ScanCollectResult& result,
	const TcpCategoryScanProgressFn& onProgress )
{
	if( !assetMgr || relPaths.isEmpty() ){
		return false;
	}

	int resolved = 0;
	for( const QString& relPathRaw : relPaths ){
		const QString relPath = relPathRaw.trimmed();
		if( relPath.isEmpty() ){
			continue;
		}

		++result.totalAssetsSeen;
		if( result.seenRelPaths.contains( relPath ) ){
			continue;
		}

		const QVariantList found = assetMgr->findAssetsForFile( relPath, true, true );
		DzAsset* asset = nullptr;
		for( const QVariant& entry : found ){
			asset = assetFromVariant( entry );
			if( asset ){
				break;
			}
		}
		if( !asset ){
			continue;
		}

		result.seenRelPaths.insert( relPath );
		result.assetHandles.append( DzAssetHandle( asset ) );
		const QString labelKey = scanPathLookupKey( relPath );
		const QString assetLabel = poseTileLabel( asset );
		if( !assetLabel.isEmpty() ){
			result.tileLabelsByPath.insert( labelKey, assetLabel );
		}
		++resolved;

		if( onProgress && resolved % 64 == 0 ){
			onProgress(
				resolved,
				0,
				QObject::tr( "Resolving CMS assets... %1 duf file(s)" ).arg( resolved ) );
			QCoreApplication::processEvents( QEventLoop::ExcludeUserInputEvents );
		}
	}

	result.orderedRelPaths = relPaths;
	return resolved > 0;
}

bool collectPosesViaCmsDatabase(
	DzAssetMgr* assetMgr,
	const QStringList& categories,
	bool includeSubcategories,
	const QList<qint64>& compatibilityBaseIds,
	ScanCollectResult& result,
	TcpPoseGallerySortMode sortMode,
	bool sortAscending,
	const TcpCategoryScanProgressFn& onProgress,
	TcpCmsTierBContentScope contentScope,
	TcpCmsCompatFilterExpansion compatExpansion )
{
	QStringList relPaths;
	QString error;
	if( !collectPoseRelPathsViaCmsDatabase(
			assetMgr,
			categories,
			includeSubcategories,
			compatibilityBaseIds,
			relPaths,
			&error,
			onProgress,
			&result.tileLabelsByPath,
			sortMode,
			sortAscending,
			contentScope,
			compatExpansion ) ){
		tcpBrowserLog(
			QStringLiteral( "[scan] CMS DB query failed: %1" ).arg( error ) );
		return false;
	}

	tcpBrowserLog(
		QStringLiteral( "[scan] CMS DB query: %1 rel path(s), %2 tile label(s) from CMS" )
			.arg( relPaths.size() )
			.arg( result.tileLabelsByPath.size() ) );
	tcpBrowserLog(
		QStringLiteral( "[scan] CMS DB sort: %1 (%2)" )
			.arg( tcpPoseGallerySortModeLogLabel( sortMode ) )
			.arg( sortAscending ? QStringLiteral( "asc" ) : QStringLiteral( "desc" ) ) );

	result.orderedRelPaths = relPaths;

	if( relPaths.isEmpty() ){
		return true;
	}

	if( onProgress && !relPaths.isEmpty() ){
		onProgress(
			relPaths.size(),
			0,
			QObject::tr( "Found %1 duf file(s) in CMS." ).arg( relPaths.size() ) );
		QCoreApplication::processEvents( QEventLoop::ExcludeUserInputEvents );
	}

	if( onProgress ){
		onProgress(
			0,
			0,
			QObject::tr( "Resolving %1 CMS path(s) to gallery assets..." ).arg( relPaths.size() ) );
		QCoreApplication::processEvents( QEventLoop::ExcludeUserInputEvents );
	}

	const bool resolvedOk = collectDufPosesFromRelPaths( assetMgr, relPaths, result, onProgress );
	if( !resolvedOk && !relPaths.isEmpty() ){
		tcpBrowserLog(
			QStringLiteral(
				"[scan] CMS DB returned %1 path(s) but AssetMgr resolved 0 gallery asset(s)" )
				.arg( relPaths.size() ) );
	}
	return true;
}

bool runTierBCategoryScan(
	DzAssetMgr* assetMgr,
	const QStringList& categoryPaths,
	bool includeSubcategories,
	const QList<qint64>& compatibilityBaseIds,
	ScanCollectResult& collected,
	TcpPoseGallerySortMode sortMode,
	bool sortAscending,
	const TcpCategoryScanProgressFn& onProgress,
	TcpCmsCompatFilterExpansion compatExpansion )
{
	if( !assetMgr || categoryPaths.isEmpty() ){
		return false;
	}
	return collectPosesViaCmsDatabase(
		assetMgr,
		categoryPaths,
		includeSubcategories,
		compatibilityBaseIds,
		collected,
		sortMode,
		sortAscending,
		onProgress,
		TcpCmsTierBContentScope::CategoryContent,
		compatExpansion );
}

bool insertCachedAsset( DzSearchContainer* container, const DzAssetHandle& assetHandle )
{
	if( !container || !assetHandle ){
		return false;
	}
	return container->insertAsset( static_cast<DzAssetPtr>( assetHandle ) );
}

/** Populated containers must not be cleared synchronously — CTD at very large populations even detached. */
/** insertAsset() tiles are not rebuildable — clearRebuildableAssets() is a no-op. */

} // namespace

struct TurboMetaBotGalleryWidget::Data {
	TcpPoseGalleryListView* listView{ nullptr };
	DzAssetItemModel*       assetModel{ nullptr };
	QVBoxLayout*            layout{ nullptr };
	DzSearchContainer*      ownedSearchContainer{ nullptr };
	int                     lastBoundGalleryPopulation{ 0 };
	bool                    listHiddenForScanPrep{ false };
	QStringList             scannedRelPaths;
	QStringList             boundRelPaths;
	QHash<QString, DzAssetHandle> scannedAssetHandlesByPath;
	QHash<QString, QString> scannedTileLabelsByPath;
	QString                 suspendSelectedRelPath;
	int                     iconSize{ kTcpDefaultIconSize };
	bool                    filterRebindInProgress{ false };
	int                     liveBindingSuspendCount{ 0 };
	bool                    galleryShutdownComplete{ false };
	/** Models already through releaseRetiredAssetModel (still alive until deleteLater). */
	QSet<quintptr>          releasedAssetModelIds;
};

TurboMetaBotGalleryWidget::TurboMetaBotGalleryWidget( QWidget* parent )
	: QWidget( parent )
	, m_data( new Data )
{
	setWindowFlags( Qt::Widget );
	setObjectName( QStringLiteral( "TurboMetaBotGalleryWidget" ) );
	setMinimumWidth( 0 );
	setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Expanding );
	buildUi();
}

TurboMetaBotGalleryWidget::~TurboMetaBotGalleryWidget()
{
	if( !m_data->galleryShutdownComplete ){
		releaseOwnedContainer( true );
	}
}

void TurboMetaBotGalleryWidget::resizeEvent( QResizeEvent* event )
{
	QWidget::resizeEvent( event );
	reflowGalleryLayout();
}

void TurboMetaBotGalleryWidget::buildUi()
{
	m_data->layout = new QVBoxLayout( this );
	m_data->layout->setContentsMargins( 0, 0, 0, 0 );
	m_data->layout->setSpacing( 0 );

	m_data->listView = new TcpPoseGalleryListView( this, this );
	m_data->listView->setObjectName( QStringLiteral( "TcpPoseGalleryListView" ) );
	m_data->layout->addWidget( m_data->listView );

	m_data->assetModel = new DzAssetItemModel( this );
	m_data->assetModel->setItemsPerPage( kTcpDefaultItemsPerPage );
	m_data->assetModel->setShowAssetToolTip( true );

	m_data->listView->setModel( m_data->assetModel );
	configureListView();

	connect( m_data->listView, &QListView::clicked,
		this, &TurboMetaBotGalleryWidget::onViewClicked );
	connect( m_data->listView, &QListView::doubleClicked,
		this, &TurboMetaBotGalleryWidget::onViewDoubleClicked );
}

void TurboMetaBotGalleryWidget::configureListView()
{
	if( !m_data->listView ){
		return;
	}

	QListView* lv = m_data->listView;
	lv->setViewMode( QListView::IconMode );
	lv->setResizeMode( QListView::Adjust );
	lv->setWrapping( true );
	lv->setUniformItemSizes( true );
	lv->setSpacing( 4 );
	lv->setWordWrap( true );
	lv->setSelectionMode( QAbstractItemView::SingleSelection );
	lv->setMovement( QListView::Static );
	lv->setIconSize( QSize( m_data->iconSize, m_data->iconSize ) );
	lv->setGridSize( QSize( m_data->iconSize + 16, m_data->iconSize + 36 ) );
	lv->setMinimumWidth( 0 );
	lv->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
}

void TurboMetaBotGalleryWidget::releaseOwnedContainer( bool detachOnly )
{
	detachGalleryModelFromContainer();
	DzSearchContainer* container = m_data->ownedSearchContainer;
	m_data->ownedSearchContainer = nullptr;
	if( detachOnly || m_data->galleryShutdownComplete || !container ){
		return;
	}
	releaseSearchContainer(
		container,
		QStringLiteral( "releaseOwned" ),
		estimatedOwnedContainerAssetCount() );
}

bool TurboMetaBotGalleryWidget::bindOwnedContainer(
	DzSearchContainer* container, bool clearPreviousAssets )
{
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "bindOwnedContainer.begin" ),
		QStringLiteral( "container=%1 clearPrev=%2" )
			.arg( quintptr( container ), 0, 16 )
			.arg( clearPreviousAssets ? QStringLiteral( "yes" ) : QStringLiteral( "no" ) ) );

	if( !container || !m_data->assetModel ){
		tcpDiagTraceGallery( this, QStringLiteral( "bindOwnedContainer.abort.invalid" ) );
		return false;
	}

	DzSearchContainer* superseded = nullptr;
	if( m_data->ownedSearchContainer && m_data->ownedSearchContainer != container ){
		superseded = m_data->ownedSearchContainer;
		if( clearPreviousAssets ){
			tcpDiagTraceGallery( this, QStringLiteral( "bindOwnedContainer.discardPrevious" ) );
		} else {
			tcpDiagTraceGallery(
				this,
				QStringLiteral( "bindOwnedContainer.supersedePrevious" ),
				QStringLiteral( "container=%1" )
					.arg( quintptr( superseded ), 0, 16 ) );
		}
	}

	const int modelPopulation = qMax(
		getModelRowCount(),
		qMax( estimatedOwnedContainerAssetCount(), superseded ? 1 : 0 ) );
	if( modelPopulation <= kTcpSearchContainerInPlaceClearMaxAssets ){
		detachGalleryModelFromContainer();
	} else {
		tcpDiagTraceGallery(
			this,
			QStringLiteral( "bindOwnedContainer.skipDetach" ),
			QStringLiteral( "population=%1 rows=%2" )
				.arg( modelPopulation )
				.arg( getModelRowCount() ) );
	}

	if( container->parent() != this ){
		container->setParent( this );
	}
	m_data->ownedSearchContainer = container;
	tcpDiagTraceGallery( this, QStringLiteral( "bindOwnedContainer.setContainer.before" ) );
	tcpDiagTraceGalleryStep(
		this,
		QStringLiteral( "bindOwnedContainer.setContainer" ),
		true,
		QStringLiteral( "container=%1 rows=%2 population=%3" )
			.arg( quintptr( container ), 0, 16 )
			.arg( getModelRowCount() )
			.arg( modelPopulation ) );
	m_data->assetModel->setContainer( DzAbstractAssetContainerPtr( container ) );
	tcpDiagTraceGalleryStep(
		this,
		QStringLiteral( "bindOwnedContainer.setContainer" ),
		false,
		QStringLiteral( "rows=%1" ).arg( getModelRowCount() ) );
	tcpDiagTraceGallery( this, QStringLiteral( "bindOwnedContainer.setContainer.after" ) );
	refreshModel();
	if( superseded ){
		destroyExtraSearchContainer( superseded );
	}
	tcpDiagTraceGallery( this, QStringLiteral( "bindOwnedContainer.done" ) );
	return true;
}

bool TurboMetaBotGalleryWidget::applyContainer( QObject* containerObj )
{
	if( !containerObj || !m_data->assetModel ){
		return false;
	}

	containerObj = unwrapScriptObject( containerObj );

	// Script DzSearchContainer — same object used by DzAssetView::setContainer().
	if( auto* searchContainer = qobject_cast<DzSearchContainer*>( containerObj ) ){
		return bindOwnedContainer( searchContainer );
	}

	return false;
}

void TurboMetaBotGalleryWidget::reflowGalleryLayout()
{
	if( m_data->listView ){
		m_data->listView->relayoutItems();
	}
}

int TurboMetaBotGalleryWidget::getScannedPoseCount() const
{
	return m_data->scannedRelPaths.size();
}

QStringList TurboMetaBotGalleryWidget::getScannedRelPaths() const
{
	return m_data->scannedRelPaths;
}

int TurboMetaBotGalleryWidget::resortScannedPoses( int gallerySortMode, bool sortAscending )
{
	if( m_data->scannedRelPaths.isEmpty() ){
		return 0;
	}

	DzAssetMgr* assetMgr = dzApp ? dzApp->getAssetMgr() : nullptr;
	if( !assetMgr ){
		return -1;
	}

	const TcpPoseGallerySortMode sortMode =
		tcpPoseGallerySortModeFromInt( gallerySortMode );
	QStringList order = m_data->scannedRelPaths;
	QString error;
	if( !orderRelPathsViaCmsDatabase( assetMgr, order, &error, sortMode, sortAscending ) ){
		tcpBrowserLog(
			QStringLiteral( "[sort] CMS reorder failed: %1" ).arg( error ) );
		return -1;
	}

	m_data->scannedRelPaths = order;
	tcpBrowserLog(
		QStringLiteral( "[sort] reordered %1 path(s) by %2 %3" )
			.arg( order.size() )
			.arg( tcpPoseGallerySortModeLogLabel( sortMode ) )
			.arg( sortAscending ? QStringLiteral( "asc" ) : QStringLiteral( "desc" ) ) );
	return order.size();
}

void TurboMetaBotGalleryWidget::clearScannedAssetCache()
{
	m_data->scannedRelPaths.clear();
	m_data->scannedRelPaths.squeeze();
	m_data->boundRelPaths.clear();
	m_data->boundRelPaths.squeeze();
	m_data->scannedAssetHandlesByPath.clear();
	m_data->scannedAssetHandlesByPath.squeeze();
	m_data->scannedTileLabelsByPath.clear();
	m_data->scannedTileLabelsByPath.squeeze();
}

DzAsset* TurboMetaBotGalleryWidget::assetAtModelRow( int row ) const
{
	if( !m_data->assetModel || row < 0 ){
		return nullptr;
	}
	const QModelIndex index = m_data->assetModel->index( row, 0 );
	if( !index.isValid() ){
		return nullptr;
	}
	return m_data->assetModel->getAsset( index );
}

void TurboMetaBotGalleryWidget::saveBoundViewState()
{
	m_data->suspendSelectedRelPath.clear();

	if( !m_data->listView ){
		return;
	}

	const QModelIndex current = m_data->listView->currentIndex();
	if( current.isValid() ){
		if( DzAsset* asset = m_data->assetModel ?
			m_data->assetModel->getAsset( current ) :
			nullptr ){
			m_data->suspendSelectedRelPath = asset->getRelativeFilePath();
		}
	}
}

QModelIndex TurboMetaBotGalleryWidget::indexForBoundRelPath( const QString& relPath ) const
{
	if( relPath.isEmpty() || !m_data->assetModel ){
		return QModelIndex();
	}

	const QString selectedKey = scanPathLookupKey( relPath );
	const int rowCount = m_data->assetModel->rowCount( QModelIndex() );
	for( int row = 0; row < rowCount; ++row ){
		if( DzAsset* asset = assetAtModelRow( row ) ){
			if( scanPathLookupKey( asset->getRelativeFilePath() ) == selectedKey ){
				return m_data->assetModel->index( row, 0 );
			}
		}
	}
	return QModelIndex();
}

void TurboMetaBotGalleryWidget::restoreBoundViewState()
{
	if( !m_data->listView || !m_data->assetModel ){
		return;
	}

	if( m_data->suspendSelectedRelPath.isEmpty() ){
		return;
	}

	const QModelIndex targetIndex =
		indexForBoundRelPath( m_data->suspendSelectedRelPath );
	if( targetIndex.isValid() ){
		m_data->listView->setCurrentIndex( targetIndex );
	}
}

void TurboMetaBotGalleryWidget::scrollToBoundSelection()
{
	if( !m_data->listView || !m_data->assetModel ){
		return;
	}

	QModelIndex targetIndex = m_data->listView->currentIndex();
	if( !targetIndex.isValid() && !m_data->suspendSelectedRelPath.isEmpty() ){
		targetIndex = indexForBoundRelPath( m_data->suspendSelectedRelPath );
		if( targetIndex.isValid() ){
			m_data->listView->setCurrentIndex( targetIndex );
		}
	}

	if( !targetIndex.isValid() ){
		return;
	}

	m_data->listView->scrollTo(
		targetIndex,
		QAbstractItemView::PositionAtCenter );
}

DzAsset* TurboMetaBotGalleryWidget::selectedBoundAsset() const
{
	if( !m_data->listView || !m_data->assetModel ){
		return nullptr;
	}

	const QModelIndex current = m_data->listView->currentIndex();
	if( !current.isValid() ){
		return nullptr;
	}
	return m_data->assetModel->getAsset( current );
}

void TurboMetaBotGalleryWidget::detachGalleryModelFromContainer()
{
	if( !m_data->assetModel ){
		return;
	}

	const int populatedEstimate = qMax(
		getModelRowCount(),
		estimatedOwnedContainerAssetCount() );
	if( populatedEstimate > kTcpSearchContainerInPlaceClearMaxAssets ){
		tcpDiagTraceGallery(
			this,
			QStringLiteral( "detach.skipPopulated" ),
			QStringLiteral( "estimated=%1 rows=%2" )
				.arg( populatedEstimate )
				.arg( getModelRowCount() ) );
		return;
	}

	tcpDiagTraceGalleryStep(
		this,
		QStringLiteral( "setContainerNull" ),
		true,
		QStringLiteral( "estimated=%1 rows=%2" )
			.arg( populatedEstimate )
			.arg( getModelRowCount() ) );
	m_data->assetModel->setContainer( DzAbstractAssetContainerPtr() );
	tcpDiagTraceGalleryStep( this, QStringLiteral( "setContainerNull" ), false );
}

bool TurboMetaBotGalleryWidget::assignGalleryModelContainer( DzSearchContainer* container )
{
	if( !m_data->assetModel || !container ){
		return false;
	}

	tcpDiagTraceGalleryStep(
		this,
		QStringLiteral( "setContainerDirect" ),
		true,
		QStringLiteral( "container=%1 rows=%2" )
			.arg( quintptr( container ), 0, 16 )
			.arg( getModelRowCount() ) );
	m_data->assetModel->setContainer( DzAbstractAssetContainerPtr( container ) );
	tcpDiagTraceGalleryStep(
		this,
		QStringLiteral( "setContainerDirect" ),
		false,
		QStringLiteral( "rows=%1" ).arg( getModelRowCount() ) );
	return true;
}

void TurboMetaBotGalleryWidget::releaseRetiredAssetModel(
	DzAssetItemModel* model, const QString& reason )
{
	if( !model || model == m_data->assetModel ){
		return;
	}

	const quintptr modelId = quintptr( model );
	if( m_data->releasedAssetModelIds.contains( modelId ) ){
		// Already cleared + deleteLater()'d; findChildren still sees it until the
		// event loop runs. Silent skip keeps shutdown logs from implying a second unref.
		return;
	}
	m_data->releasedAssetModelIds.insert( modelId );

	// DzAssetItemModel holds its container in a DzTSharedPointer, so binding it took
	// a reference. Clearing the container here drops that reference synchronously;
	// the model is already off the view, so the reset costs nothing.
	// Clearing the container may destroy it synchronously when this model held the
	// last reference. Drop our raw pointer before unref so we never double-release.
	QPointer<DzAbstractAssetContainer> bound( model->getContainer().get() );
	if( bound && bound.data() == m_data->ownedSearchContainer ){
		m_data->ownedSearchContainer = nullptr;
	}
	const quintptr boundId = quintptr( bound.data() );
	const int rows = model->rowCount( QModelIndex() );
	const int refsBefore = bound ? bound->getRefCount() : 0;

	model->setContainer( DzAbstractAssetContainerPtr() );

	const QString refsAfter = bound ?
		QString::number( bound->getRefCount() ) :
		QStringLiteral( "destroyed" );
	const QString summary =
		QStringLiteral( "model=%1 rows=%2 reason=%3 container=%4 refs=%5->%6" )
			.arg( modelId, 0, 16 )
			.arg( rows )
			.arg( reason )
			.arg( boundId, 0, 16 )
			.arg( refsBefore )
			.arg( refsAfter );
	tcpBrowserLog( QStringLiteral( "[scan] release %1" ).arg( summary ) );
	tcpDiagTraceGallery( this, QStringLiteral( "model.release" ), summary );

	model->deleteLater();
}

bool TurboMetaBotGalleryWidget::releaseSearchContainer(
	DzSearchContainer* container, const QString& reason, int assetHint )
{
	if( !container ){
		return true;
	}

	if( container == m_data->ownedSearchContainer ){
		m_data->ownedSearchContainer = nullptr;
	}

	QPointer<DzSearchContainer> guard( container );
	const quintptr containerId = quintptr( container );
	const int assets = assetHint >= 0 ?
		qMax( container->getNumAssets(), assetHint ) :
		container->getNumAssets();
	const int refsBefore = container->getRefCount();

	// DzSearchContainer is a DzBase on the Reference Counting Model: it deletes
	// itself at zero and its destructor is protected, so deleteLater()/delete are
	// both wrong. deleteIfNotReferenced() is a no-op while a reference is held, so
	// a container that survives this call proves someone else still holds one.
	container->deleteIfNotReferenced();

	const bool destroyed = guard.isNull();
	const QString summary =
		QStringLiteral( "container=%1 assets=%2 reason=%3 refs=%4 result=%5" )
			.arg( containerId, 0, 16 )
			.arg( assets )
			.arg( reason )
			.arg( refsBefore )
			.arg( destroyed ?
				QStringLiteral( "destroyed" ) :
				QStringLiteral( "retained(refs=%1)" ).arg( guard->getRefCount() ) );
	tcpBrowserLog( QStringLiteral( "[scan] release %1" ).arg( summary ) );
	tcpDiagTraceGallery( this, QStringLiteral( "container.release" ), summary );
	return destroyed;
}

DzSearchContainer* TurboMetaBotGalleryWidget::retireAndEnsureFreshSearchContainer()
{
	QPointer<DzSearchContainer> superseded( m_data->ownedSearchContainer );
	m_data->ownedSearchContainer = nullptr;
	tcpDiagTraceGalleryStep(
		this,
		QStringLiteral( "ensureSearchContainer" ),
		true,
		QStringLiteral( "superseded=%1" )
			.arg( quintptr( superseded.data() ), 0, 16 ) );
	DzSearchContainer* fresh = ensureSearchContainer();
	tcpDiagTraceGalleryStep(
		this,
		QStringLiteral( "ensureSearchContainer" ),
		false,
		QStringLiteral( "fresh=%1" ).arg( quintptr( fresh ), 0, 16 ) );
	if( superseded ){
		const int hint = qMax( m_data->lastBoundGalleryPopulation, 1 );
		if( superseded.isNull() ){
			tcpBrowserLog(
				QStringLiteral(
					"[scan] release container=%1 assets=%2 reason=largeRescan refs=0 result=destroyed (via model unref)" )
					.arg( quintptr( superseded.data() ), 0, 16 )
					.arg( hint ) );
			tcpDiagTraceGallery(
				this,
				QStringLiteral( "container.release" ),
				QStringLiteral( "container=%1 reason=largeRescan result=destroyedViaModelUnref" )
					.arg( quintptr( superseded.data() ), 0, 16 ) );
		} else {
			releaseSearchContainer(
				superseded.data(),
				QStringLiteral( "largeRescan" ),
				hint );
		}
		tcpDiagTraceGallery(
			this,
			QStringLiteral( "container.retireForRescan" ),
			QStringLiteral( "superseded=%1 fresh=%2 hint=%3" )
				.arg( quintptr( superseded.data() ), 0, 16 )
				.arg( quintptr( fresh ), 0, 16 )
				.arg( hint ) );
	}
	return fresh;
}

void TurboMetaBotGalleryWidget::resetGalleryAssetModelForLargeRescan()
{
	if( !m_data->assetModel || !m_data->listView ){
		return;
	}

	tcpDiagTraceGallery(
		this,
		QStringLiteral( "model.reset.begin" ),
		QStringLiteral( "priorRows=%1 hint=%2" )
			.arg( getModelRowCount() )
			.arg( m_data->lastBoundGalleryPopulation ) );

	DzAssetItemModel* oldModel = m_data->assetModel;
	const int pageSize = qMax(
		kTcpDefaultItemsPerPage,
		qMax( m_data->lastBoundGalleryPopulation, 1 ) );

	DzAssetItemModel* newModel = new DzAssetItemModel( this );
	newModel->setItemsPerPage( pageSize );
	newModel->setShowAssetToolTip( true );

	m_data->listView->blockSignals( true );
	tcpDiagTraceGalleryStep(
		this,
		QStringLiteral( "listView.setModel" ),
		true,
		QStringLiteral( "newModel=%1 oldModel=%2" )
			.arg( quintptr( newModel ), 0, 16 )
			.arg( quintptr( oldModel ), 0, 16 ) );
	m_data->listView->setModel( newModel );
	m_data->listView->blockSignals( false );
	tcpDiagTraceGalleryStep(
		this,
		QStringLiteral( "listView.setModel" ),
		false,
		QStringLiteral( "rows=%1" ).arg( getModelRowCount() ) );
	m_data->assetModel = newModel;

	releaseRetiredAssetModel( oldModel, QStringLiteral( "largeRescan" ) );

	tcpDiagTraceGallery(
		this,
		QStringLiteral( "model.reset.done" ),
		QStringLiteral( "rows=%1 pageSize=%2" )
			.arg( getModelRowCount() )
			.arg( pageSize ) );
}

void TurboMetaBotGalleryWidget::swapLiveAssetModelForTeardown( const QString& reason )
{
	if( !m_data->assetModel || !m_data->listView ){
		return;
	}

	const int populatedEstimate = qMax(
		getModelRowCount(),
		estimatedOwnedContainerAssetCount() );
	if( populatedEstimate <= kTcpSearchContainerInPlaceClearMaxAssets ){
		detachGalleryModelFromContainer();
		return;
	}

	tcpDiagTraceGallery(
		this,
		QStringLiteral( "shutdown.modelSwap.begin" ),
		QStringLiteral( "rows=%1 estimated=%2 reason=%3" )
			.arg( getModelRowCount() )
			.arg( populatedEstimate )
			.arg( reason ) );

	DzAssetItemModel* oldModel = m_data->assetModel;
	DzAssetItemModel* newModel = new DzAssetItemModel( this );
	newModel->setItemsPerPage( kTcpDefaultItemsPerPage );
	newModel->setShowAssetToolTip( true );

	m_data->listView->blockSignals( true );
	m_data->listView->setModel( newModel );
	m_data->listView->blockSignals( false );
	m_data->assetModel = newModel;

	releaseRetiredAssetModel( oldModel, reason );

	tcpDiagTraceGallery(
		this,
		QStringLiteral( "shutdown.modelSwap.done" ),
		QStringLiteral( "oldModel=%1 rows=%2" )
			.arg( quintptr( oldModel ), 0, 16 )
			.arg( getModelRowCount() ) );
}

void TurboMetaBotGalleryWidget::restoreGalleryListAfterScanPrep()
{
	if( m_data->listHiddenForScanPrep && m_data->listView ){
		tcpDiagTraceGalleryStep( this, QStringLiteral( "listView.show" ), true );
		m_data->listView->show();
		m_data->listHiddenForScanPrep = false;
		tcpDiagTraceGalleryStep( this, QStringLiteral( "listView.show" ), false );
		tcpDiagTraceGallery( this, QStringLiteral( "scan.prep.listShown" ) );
	}
}

void TurboMetaBotGalleryWidget::clearOwnedSearchContainerAssets()
{
	detachGalleryModelFromContainer();
	retirePopulatedOwnedSearchContainer();
}

int TurboMetaBotGalleryWidget::estimatedOwnedContainerAssetCount() const
{
	const int cacheCount = qMax(
		m_data->scannedRelPaths.size(),
		m_data->boundRelPaths.size() );
	const int modelRows = getModelRowCount();
	if( !m_data->ownedSearchContainer ){
		return qMax( cacheCount, modelRows );
	}

	// getNumAssets() can read 0 immediately after model detach while rebuildables remain.
	return qMax(
		m_data->ownedSearchContainer->getNumAssets(),
		qMax( cacheCount, modelRows ) );
}

void TurboMetaBotGalleryWidget::retirePopulatedOwnedSearchContainer()
{
	DzSearchContainer* container = m_data->ownedSearchContainer;
	if( !container ){
		return;
	}

	const int priorAssets = estimatedOwnedContainerAssetCount();
	m_data->ownedSearchContainer = nullptr;
	releaseSearchContainer(
		container,
		QStringLiteral( "retirePopulatedOwned" ),
		priorAssets );
}

void TurboMetaBotGalleryWidget::abandonSearchContainerAfterFailedBind(
	DzSearchContainer* container )
{
	if( !container ){
		return;
	}
	if( container == m_data->ownedSearchContainer ){
		retirePopulatedOwnedSearchContainer();
		ensureSearchContainer();
		return;
	}
	releaseSearchContainer( container, QStringLiteral( "failedBind" ) );
}

DzSearchContainer* TurboMetaBotGalleryWidget::acquireSearchContainerForBind()
{
	const int populatedEstimate = qMax(
		getModelRowCount(),
		qMax( estimatedOwnedContainerAssetCount(), m_data->lastBoundGalleryPopulation ) );
	if( populatedEstimate > kTcpSearchContainerInPlaceClearMaxAssets &&
		getModelRowCount() <= kTcpSearchContainerInPlaceClearMaxAssets ){
		return retireAndEnsureFreshSearchContainer();
	}

	detachGalleryModelFromContainer();
	retirePopulatedOwnedSearchContainer();
	return ensureSearchContainer();
}

void TurboMetaBotGalleryWidget::destroyExtraSearchContainer( DzSearchContainer* container )
{
	if( !container || container == m_data->ownedSearchContainer ){
		return;
	}

	tcpDiagTraceGallery(
		this,
		QStringLiteral( "container.destroyExtra" ),
		QStringLiteral( "container=%1 assets=%2" )
			.arg( quintptr( container ), 0, 16 )
			.arg( container->getNumAssets() ) );

	releaseSearchContainer( container, QStringLiteral( "destroyExtra" ) );
}

DzSearchContainer* TurboMetaBotGalleryWidget::ensureSearchContainer()
{
	if( !m_data->ownedSearchContainer ){
		const QString containerLabel = QStringLiteral( "TurboMetaBotGallery %1" )
			.arg( quintptr( this ), 0, 16 );
		m_data->ownedSearchContainer = new DzSearchContainer( containerLabel );
		m_data->ownedSearchContainer->setParent( this );
	}
	return m_data->ownedSearchContainer;
}

void TurboMetaBotGalleryWidget::suspendLiveGalleryBinding()
{
	const int nextCount = m_data->liveBindingSuspendCount + 1;
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "suspend.begin" ),
		QStringLiteral( "nextCount=%1 cached=%2" )
			.arg( nextCount )
			.arg( m_data->scannedRelPaths.size() ) );

	if( ++m_data->liveBindingSuspendCount > 1 ){
		tcpDiagTraceGallery(
			this,
			QStringLiteral( "suspend.noop.nested" ),
			QStringLiteral( "count=%1" ).arg( m_data->liveBindingSuspendCount ) );
		return;
	}

	saveBoundViewState();

	if( m_data->listView ){
		m_data->listView->setUpdatesEnabled( false );
	}
	detachGalleryModelFromContainer();
	tcpDiagTraceGallery( this, QStringLiteral( "suspend.done" ) );
}

void TurboMetaBotGalleryWidget::resumeLiveGalleryBinding()
{
	if( m_data->liveBindingSuspendCount <= 0 ){
		tcpDiagTraceGallery( this, QStringLiteral( "resume.noop.zero" ) );
		return;
	}

	const int nextCount = m_data->liveBindingSuspendCount - 1;
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "resume.begin" ),
		QStringLiteral( "nextCount=%1 cached=%2" )
			.arg( nextCount )
			.arg( m_data->scannedRelPaths.size() ) );

	if( --m_data->liveBindingSuspendCount > 0 ){
		tcpDiagTraceGallery(
			this,
			QStringLiteral( "resume.noop.nested" ),
			QStringLiteral( "count=%1" ).arg( m_data->liveBindingSuspendCount ) );
		return;
	}

	const QStringList pathsToBind = !m_data->boundRelPaths.isEmpty() ?
		m_data->boundRelPaths :
		m_data->scannedRelPaths;

	if( !pathsToBind.isEmpty() ){
		tcpDiagTraceGallery(
			this,
			QStringLiteral( "resume.rebind.begin" ),
			QStringLiteral( "paths=%1" ).arg( pathsToBind.size() ) );
		rebindScannedAssetsForPaths( pathsToBind );
		tcpDiagTraceGallery( this, QStringLiteral( "resume.rebind.done" ) );
	} else {
		tcpDiagTraceGallery( this, QStringLiteral( "resume.refreshModel" ) );
		refreshModel();
	}

	restoreBoundViewState();

	if( m_data->listView ){
		m_data->listView->setUpdatesEnabled( true );
	}
	tcpDiagTraceGallery( this, QStringLiteral( "resume.done" ) );
}

void TurboMetaBotGalleryWidget::purgeExtraSearchContainers()
{
	const QList<DzSearchContainer*> containers = findChildren<DzSearchContainer*>();
	DzSearchContainer* keep = m_data->ownedSearchContainer;
	int purged = 0;
	for( DzSearchContainer* container : containers ){
		if( !container || container == keep ){
			continue;
		}
		destroyExtraSearchContainer( container );
		++purged;
	}
	if( purged > 0 ){
		tcpBrowserLog(
			QStringLiteral( "[scan] purged %1 extra search container(s)" )
				.arg( purged ) );
	}
}

bool TurboMetaBotGalleryWidget::rollbackLiveGalleryBinding( DzSearchContainer* container )
{
	if( !container || !m_data->assetModel || m_data->galleryShutdownComplete ){
		return false;
	}

	tcpDiagTraceGallery(
		this,
		QStringLiteral( "scan.bind.rollback" ),
		QStringLiteral( "container=%1" ).arg( quintptr( container ), 0, 16 ) );

	setGalleryListUpdatesEnabled( true );
	if( m_data->listView && m_data->listView->model() != m_data->assetModel ){
		m_data->listView->setModel( m_data->assetModel );
	}
	return bindOwnedContainer( container, false );
}

bool TurboMetaBotGalleryWidget::shouldAbortActiveScan() const
{
	return TcpBrowserInstanceRegistry::instance().isApplicationShuttingDown();
}

void TurboMetaBotGalleryWidget::rememberScannedAsset(
	const QString& relPath, const DzAssetHandle& assetHandle )
{
	if( relPath.isEmpty() || !assetHandle ){
		return;
	}
	const QString key = scanPathLookupKey( relPath );
	if( key.isEmpty() ){
		return;
	}
	if( !m_data->scannedRelPaths.contains( relPath ) ){
		m_data->scannedRelPaths.append( relPath );
	}
	m_data->scannedAssetHandlesByPath.insert( key, assetHandle );
	const QString tileLabel = poseTileLabel( assetHandle.get() );
	if( !tileLabel.isEmpty() ){
		m_data->scannedTileLabelsByPath.insert( key, tileLabel );
	}
}

int TurboMetaBotGalleryWidget::rebindScannedAssetsForPaths( const QStringList& relPaths )
{
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "rebind.begin" ),
		QStringLiteral( "paths=%1" ).arg( relPaths.size() ) );

	if( m_data->filterRebindInProgress ){
		tcpDiagTraceGallery( this, QStringLiteral( "rebind.abort.inProgress" ) );
		return -1;
	}

	struct FilterRebindGuard {
		bool& flag;
		explicit FilterRebindGuard( bool& inProgress )
			: flag( inProgress )
		{
			flag = true;
		}
		~FilterRebindGuard()
		{
			flag = false;
		}
	} guard( m_data->filterRebindInProgress );

	if( relPaths.isEmpty() ){
		if( m_data->listView ){
			m_data->listView->setUpdatesEnabled( false );
		}
		DzSearchContainer* searchContainer = acquireSearchContainerForBind();
		tcpDiagTraceGallery(
			this,
			QStringLiteral( "rebind.empty.container.reuse" ),
			QStringLiteral( "container=%1" ).arg( quintptr( searchContainer ), 0, 16 ) );
		bindOwnedContainer( searchContainer, false );
		m_data->boundRelPaths.clear();
		tcpDiagTraceGallery( this, QStringLiteral( "rebind.done.empty" ) );
		return 0;
	}

	if( m_data->listView ){
		m_data->listView->setUpdatesEnabled( false );
	}

	// Container swap — never clearRebuildableAssets() on a populated container (rev 141+).
	DzSearchContainer* searchContainer = acquireSearchContainerForBind();
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "rebind.container.reuse" ),
		QStringLiteral( "container=%1" ).arg( quintptr( searchContainer ), 0, 16 ) );

	DzAssetMgr* assetMgr = dzApp ? dzApp->getAssetMgr() : nullptr;
	const int inserted = insertAssetsIntoSearchContainerInPathOrder(
		searchContainer,
		relPaths,
		m_data->scannedAssetHandlesByPath,
		assetMgr,
		true,
		&m_data->scannedTileLabelsByPath );
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "rebind.insert.after" ),
		QStringLiteral( "inserted=%1/%2" ).arg( inserted ).arg( relPaths.size() ) );

	if( inserted <= 0 ){
		abandonSearchContainerAfterFailedBind( searchContainer );
		tcpDiagTraceGallery( this, QStringLiteral( "rebind.done.inserted0" ) );
		return 0;
	}

	searchContainer->updateAssets();
	const int pageSize = qMax( kTcpDefaultItemsPerPage, inserted );
	setItemsPerPage( pageSize );
	tcpDiagTraceGallery( this, QStringLiteral( "rebind.bind.before" ) );
	if( !bindOwnedContainer( searchContainer, false ) ){
		tcpDiagTraceGallery( this, QStringLiteral( "rebind.done.bindFailed" ) );
		return -1;
	}
	m_data->boundRelPaths = relPaths;
	reflowGalleryLayout();
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "rebind.done" ),
		QStringLiteral( "inserted=%1" ).arg( inserted ) );
	return inserted;
}

int TurboMetaBotGalleryWidget::rebindGalleryToScannedPaths( const QStringList& relPaths )
{
	return rebindScannedAssetsForPaths( relPaths );
}

int TurboMetaBotGalleryWidget::applyPoseTextFilter( const QString& needle )
{
	if( m_data->scannedRelPaths.isEmpty() ){
		return 0;
	}

	const QString filter = needle.trimmed();
	if( filter.isEmpty() ){
		const int bound = rebindScannedAssetsForPaths( m_data->scannedRelPaths );
		setGalleryListUpdatesEnabled( true );
		tcpBrowserLog(
			QStringLiteral( "[filter] cleared: scanned=%1 bound=%2 handles=%3 labels=%4" )
				.arg( m_data->scannedRelPaths.size() )
				.arg( bound )
				.arg( m_data->scannedAssetHandlesByPath.size() )
				.arg( m_data->scannedTileLabelsByPath.size() ) );
		reflowGalleryLayout();
		return bound >= 0 ? bound : 0;
	}

	if( isIncompleteFilterExpression( filter ) ){
		tcpDiagTraceGallery(
			this,
			QStringLiteral( "filter.skip.incomplete" ),
			QStringLiteral( "needle=%1" ).arg( filter ) );
		return -2;
	}

	DzAssetMgr* assetMgr = dzApp ? dzApp->getAssetMgr() : nullptr;

	QStringList matched;
	matched.reserve( m_data->scannedRelPaths.size() );
	for( const QString& relPathRaw : m_data->scannedRelPaths ){
		const QString labelKey = scanPathLookupKey( relPathRaw );
		QString tileLabel = m_data->scannedTileLabelsByPath.value( labelKey );
		if( tileLabel.isEmpty() ){
			DzAssetHandle assetHandle = resolveAssetHandleForScanPath(
				relPathRaw,
				m_data->scannedAssetHandlesByPath,
				assetMgr,
				true );
			if( assetHandle.get() ){
				tileLabel = poseTileLabel( assetHandle.get() );
				if( !tileLabel.isEmpty() ){
					m_data->scannedTileLabelsByPath.insert( labelKey, tileLabel );
				}
			}
		}
		if( poseTileLabelMatchesFilter( tileLabel, filter ) ){
			matched.append( relPathRaw );
		}
	}

	const int bound = rebindScannedAssetsForPaths( matched );
	setGalleryListUpdatesEnabled( true );
	tcpBrowserLog(
		QStringLiteral( "[filter] needle=\"%1\" matched=%2 bound=%3 scanned=%4 labels=%5" )
			.arg( filter )
			.arg( matched.size() )
			.arg( bound )
			.arg( m_data->scannedRelPaths.size() )
			.arg( m_data->scannedTileLabelsByPath.size() ) );
	reflowGalleryLayout();
	return bound >= 0 ? bound : 0;
}

void TurboMetaBotGalleryWidget::prepareForCategoryScan( bool leaveGalleryQuiesced )
{
	tcpDiagTraceGallery( this, QStringLiteral( "scan.prep.begin" ) );

	m_data->lastBoundGalleryPopulation = qMax(
		m_data->scannedRelPaths.size(),
		qMax( m_data->boundRelPaths.size(), getModelRowCount() ) );
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "scan.prep.population" ),
		QStringLiteral( "cached=%1 bound=%2 rows=%3" )
			.arg( m_data->scannedRelPaths.size() )
			.arg( m_data->boundRelPaths.size() )
			.arg( getModelRowCount() ) );

	if( m_data->listView ){
		tcpDiagTraceGalleryStep(
			this,
			QStringLiteral( "listView.setUpdatesEnabled" ),
			true,
			QStringLiteral( "enabled=no population=%1" )
				.arg( m_data->lastBoundGalleryPopulation ) );
		m_data->listView->setUpdatesEnabled( false );
		tcpDiagTraceGalleryStep( this, QStringLiteral( "listView.setUpdatesEnabled" ), false );
		if( m_data->lastBoundGalleryPopulation > kTcpSearchContainerInPlaceClearMaxAssets ){
			tcpDiagTraceGalleryStep(
				this,
				QStringLiteral( "listView.hide" ),
				true,
				QStringLiteral( "population=%1" )
					.arg( m_data->lastBoundGalleryPopulation ) );
			m_data->listView->hide();
			m_data->listHiddenForScanPrep = true;
			tcpDiagTraceGalleryStep( this, QStringLiteral( "listView.hide" ), false );
			tcpDiagTraceGallery(
				this,
				QStringLiteral( "scan.prep.listHidden" ),
				QStringLiteral( "population=%1" )
					.arg( m_data->lastBoundGalleryPopulation ) );
		}
	}
	tcpDiagTraceGallery( this, QStringLiteral( "scan.prep.updatesOff" ) );

	// Do not rotate containers or replace DzAssetItemModel during prep — CTD at very large populations.
	// Container/model reset happens after CMS, once rows can be zeroed (rev 145+).
	if( m_data->lastBoundGalleryPopulation <= kTcpSearchContainerInPlaceClearMaxAssets ){
		detachGalleryModelFromContainer();
		retirePopulatedOwnedSearchContainer();
		ensureSearchContainer();
		tcpDiagTraceGallery(
			this,
			QStringLiteral( "scan.prep.containerRotated" ),
			QStringLiteral( "mode=inPlace estimated=%1" )
				.arg( m_data->lastBoundGalleryPopulation ) );
	} else {
		tcpDiagTraceGallery(
			this,
			QStringLiteral( "scan.prep.deferredReset" ),
			QStringLiteral( "population=%1" )
				.arg( m_data->lastBoundGalleryPopulation ) );
	}

	clearScannedAssetCache();
	purgeExtraSearchContainers();
	tcpDiagTraceGallery( this, QStringLiteral( "scan.prep.cacheCleared" ) );

	QCoreApplication::processEvents( QEventLoop::ExcludeUserInputEvents );
	tcpDiagTraceGallery( this, QStringLiteral( "scan.prep.eventsPumped" ) );

	if( leaveGalleryQuiesced ){
		tcpDiagTraceGallery( this, QStringLiteral( "scan.prep.quiesced" ) );
	} else {
		if( m_data->listView && m_data->assetModel &&
			m_data->listView->model() != m_data->assetModel ){
			m_data->listView->setModel( m_data->assetModel );
		}
		tcpDiagTraceGallery( this, QStringLiteral( "scan.prep.modelRelinked" ) );

		if( m_data->listView ){
			m_data->listView->clearSelection();
		}

		refreshModel();

		if( m_data->listView ){
			m_data->listView->setUpdatesEnabled( true );
		}
	}

	tcpDiagTraceGallery( this, QStringLiteral( "scan.prep.done" ) );
}

void TurboMetaBotGalleryWidget::refreshModel()
{
	if( !m_data->assetModel || m_data->liveBindingSuspendCount > 0 ){
		return;
	}
	m_data->assetModel->updateAssets();
	reflowGalleryLayout();
}

bool TurboMetaBotGalleryWidget::bindSearchContainer( QObject* container )
{
	return applyContainer( container );
}

void TurboMetaBotGalleryWidget::clearGallery()
{
	clearOwnedSearchContainerAssets();
	clearScannedAssetCache();
	if( !m_data->assetModel ){
		return;
	}
	refreshModel();
}

void TurboMetaBotGalleryWidget::clearGalleryForShutdown( bool applicationExit )
{
	if( m_data->galleryShutdownComplete ){
		return;
	}
	m_data->galleryShutdownComplete = true;

	m_data->liveBindingSuspendCount = 0;
	m_data->suspendSelectedRelPath.clear();
	m_data->boundRelPaths.clear();

	if( m_data->listView ){
		m_data->listView->setUpdatesEnabled( false );
		m_data->listView->clearSelection();
	}

	clearScannedAssetCache();

	const QString reason = applicationExit ?
		QStringLiteral( "applicationExit" ) :
		QStringLiteral( "windowClose" );

	// Swap/unref the live populated model first (may destroy its container via last ref).
	swapLiveAssetModelForTeardown( reason );

	QList< QPointer<DzSearchContainer> > containers;
	for( DzSearchContainer* container : findChildren<DzSearchContainer*>() ){
		containers.append( QPointer<DzSearchContainer>( container ) );
	}

	QList<DzAssetItemModel*> pendingModels;
	for( DzAssetItemModel* model : findChildren<DzAssetItemModel*>() ){
		if( !model || model == m_data->assetModel ){
			continue;
		}
		if( m_data->releasedAssetModelIds.contains( quintptr( model ) ) ){
			continue;
		}
		pendingModels.append( model );
	}

	m_data->ownedSearchContainer = nullptr;

	if( containers.isEmpty() && pendingModels.isEmpty() ){
		// Model swap (if any) already logged the real release. Empty probe dialogs and
		// post-swap findChildren leftovers should not claim a second release pass.
		tcpDiagTraceGallery(
			this,
			QStringLiteral( "shutdown.complete" ),
			QStringLiteral( "reason=%1 remaining=0" ).arg( reason ) );
		return;
	}

	tcpBrowserLog(
		QStringLiteral( "[scan] shutdown: releasing %1 container(s) %2 model(s) reason=%3" )
			.arg( containers.size() )
			.arg( pendingModels.size() )
			.arg( reason ) );

	// Models first: each holds a counted reference on its container, so a container
	// can only reach zero once every model bound to it has let go.
	for( DzAssetItemModel* model : pendingModels ){
		releaseRetiredAssetModel( model, reason );
	}
	for( const QPointer<DzSearchContainer>& container : containers ){
		if( container ){
			releaseSearchContainer( container.data(), reason );
		}
	}
}

int TurboMetaBotGalleryWidget::bindCategoryPathSubset( const QString& categoryPath, int maxAssets )
{
	if( maxAssets <= 0 ){
		return -1;
	}

	const DzAbstractAssetContainerHandle category = resolveCategoryContainerHandle( categoryPath );
	if( !category ){
		return -1;
	}
	if( !DzAbstractAssetContainer::assetContainerValid( category.get() ) ){
		return -1;
	}

	clearOwnedSearchContainerAssets();
	clearScannedAssetCache();
	DzSearchContainer* searchContainer = ensureSearchContainer();

	int inserted = 0;
	category->updateAssets();

	constexpr int kMaxAssetIndexScan = 500000;
	for( int i = 0; inserted < maxAssets && i < kMaxAssetIndexScan; ++i ){
		DzAssetHandle assetHandle = category->getAsset( i );
		if( !assetHandle ){
			break;
		}

		DzAsset* asset = assetHandle.get();
		if( !asset ){
			continue;
		}

		const QString relPath = asset->getRelativeFilePath();
		if( relPath.isEmpty() ){
			continue;
		}

		rememberScannedAsset( relPath, assetHandle );
		searchContainer->insertAsset( asset );
		++inserted;
	}

	if( inserted <= 0 ){
		return 0;
	}

	searchContainer->updateAssets();
	const int pageSize = qMax( kTcpDefaultItemsPerPage, inserted );
	setItemsPerPage( pageSize );
	if( !bindOwnedContainer( searchContainer ) ){
		return -1;
	}
	m_data->boundRelPaths = m_data->scannedRelPaths;
	return inserted;
}

int TurboMetaBotGalleryWidget::bindCategoryPathScan(
	const QString& categoryPath, bool includeSubcategories, int maxAssets, bool filterToSelectedFigure )
{
	TcpCategoryScanRequest request;
	request.categoryPath = categoryPath;
	request.includeSubcategories = includeSubcategories;
	request.maxAssets = maxAssets;
	request.figureFilterMode = filterToSelectedFigure ? 1 : 0;
	return bindCategoryPathScan( request );
}

int TurboMetaBotGalleryWidget::bindCategoryPathScan( const TcpCategoryScanRequest& request )
{
	const TcpPoseGallerySortMode sortMode =
		tcpPoseGallerySortModeFromInt( request.gallerySortMode );

	tcpDiagTraceGallery(
		this,
		QStringLiteral( "scan.bind.begin" ),
		QStringLiteral( "category=%1 sort=%2 %3" )
			.arg( request.categoryPath )
			.arg( tcpPoseGallerySortModeLogLabel( sortMode ) )
			.arg( request.sortAscending ? QStringLiteral( "asc" ) : QStringLiteral( "desc" ) ) );

	if( m_data->listView && m_data->assetModel &&
		m_data->listView->model() != m_data->assetModel ){
		m_data->listView->setModel( m_data->assetModel );
		tcpDiagTraceGallery( this, QStringLiteral( "scan.bind.modelRelinked" ) );
	}

	DzAssetMgr* assetMgr = dzApp ? dzApp->getAssetMgr() : nullptr;
	if( !assetMgr ){
		return -1;
	}

	const QString categoryPath = request.categoryPath.trimmed();
	if( categoryPath.isEmpty() ||
		assetMgr->findCategoryID( categoryPath, false ) <= 0 ){
		return -1;
	}

	// Detach before CMS resolve/insert when replacing a live gallery — processEvents during
	// asset resolution must not repaint tiles on a bound container (CTD on 646+ assets).
	const bool replacingLiveGallery =
		m_data->ownedSearchContainer &&
		( getBoundAssetCount() > 0 || !m_data->scannedRelPaths.isEmpty() );
	// QPointer: largeRescan may destroy this container via model unref before we return.
	QPointer<DzSearchContainer> previousLiveContainer(
		replacingLiveGallery ? m_data->ownedSearchContainer : nullptr );
	LiveGalleryScanRollback liveGalleryRollback(
		replacingLiveGallery && previousLiveContainer ?
			[this, previousLiveContainer]() {
				if( previousLiveContainer.isNull() ){
					tcpDiagTraceGallery(
						this,
						QStringLiteral( "scan.bind.rollback.skipDestroyed" ) );
					return;
				}
				rollbackLiveGalleryBinding( previousLiveContainer.data() );
			} :
			std::function<void()>() );
	if( replacingLiveGallery ){
		tcpDiagTraceGallery( this, QStringLiteral( "scan.bind.prepLiveGallery" ) );
		setGalleryListUpdatesEnabled( false );
		const int populatedEstimate = qMax(
			getModelRowCount(),
			estimatedOwnedContainerAssetCount() );
		if( populatedEstimate <= kTcpSearchContainerInPlaceClearMaxAssets ){
			detachGalleryModelFromContainer();
		} else {
			tcpDiagTraceGallery(
				this,
				QStringLiteral( "scan.bind.prepLiveGallery.skipDetach" ),
				QStringLiteral( "estimated=%1 rows=%2" )
					.arg( populatedEstimate )
					.arg( getModelRowCount() ) );
		}
	}

	auto pumpScanEvents = [this]() -> bool {
		if( shouldAbortActiveScan() ){
			tcpDiagTraceGallery( this, QStringLiteral( "scan.bind.abort" ) );
			return true;
		}
		QCoreApplication::processEvents( QEventLoop::ExcludeUserInputEvents );
		if( shouldAbortActiveScan() ){
			tcpDiagTraceGallery( this, QStringLiteral( "scan.bind.abort.afterEvents" ) );
			return true;
		}
		return false;
	};

	if( shouldAbortActiveScan() ){
		return -1;
	}

	const DzAbstractAssetContainerHandle category =
		resolveCategoryContainerHandle( request.categoryPath );

	const bool applyFigureFilter =
		request.figureFilterMode == 1 || request.figureFilterMode == 2;

	FigureCompatContext filterCtx;
	if( request.figureFilterMode == 1 ){
		if( !buildFigureCompatContextFromSceneSelection( filterCtx, assetMgr ) ){
			return -2;
		}
	} else if( request.figureFilterMode == 2 ){
		buildFigureCompatContextFromIds(
			filterCtx, request.listCompatIds, request.listCompatPaths );
	}

	if( applyFigureFilter ){
		tcpBrowserLog(
			QStringLiteral( "[scan] compat filter targets: %1" )
				.arg( filterCtx.isValid() ?
					describeCompatTargetIds( filterCtx.matchIds ) :
					QStringLiteral( "(none — zero target CMS IDs)" ) ) );
		if( filterCtx.hasSearchPaths() ){
			tcpBrowserLog(
				QStringLiteral( "[scan] compat filter paths: %1" )
					.arg( filterCtx.matchPaths.join( QStringLiteral( ", " ) ) ) );
		}
		tcpBrowserLog(
			QStringLiteral( "[scan] compat filter expansion: %1" )
				.arg( filterCtx.compatExpansion == TcpCmsCompatFilterExpansion::Hierarchy ?
					QStringLiteral( "hierarchy (figure/bone selection)" ) :
					QStringLiteral( "exactSeeds (follower/prop selection)" ) ) );
	}

	ScanCollectResult collected;
	int examinedTotal = 0;
	const TcpCategoryScanProgressFn& onProgress = request.onProgress;

	if( applyFigureFilter ){
		if( !filterCtx.isValid() ){
			tcpBrowserLog(
				QStringLiteral( "[scan] aborted: figure filter on but no target figure(s) selected" ) );
			return 0;
		}
		if( !filterCtx.hasSearchPaths() ){
			tcpBrowserLog(
				QStringLiteral( "[scan] aborted: figure filter on but no compatibility base paths resolved" ) );
			return 0;
		}
	}

	const QStringList categories = buildSearchCategoryPaths(
		request.categoryPath,
		request.includeSubcategories,
		category,
		request.knownCategoryPaths );
	if( categories.isEmpty() ){
		return -1;
	}

	if( onProgress ){
		onProgress(
			0,
			0,
			applyFigureFilter ?
				tr( "CMS database query (figure filter)..." ) :
				tr( "CMS database query..." ) );
		tcpDiagTraceGallery( this, QStringLiteral( "scan.bind.processEvents.beforeCms" ) );
		if( pumpScanEvents() ){
			return -1;
		}
		tcpDiagTraceGallery( this, QStringLiteral( "scan.bind.processEvents.afterCms" ) );
	}

	if( shouldAbortActiveScan() ){
		return -1;
	}

	const QList<qint64> compatIds = applyFigureFilter ? filterCtx.matchIds : QList<qint64>();
	const TcpCmsCompatFilterExpansion compatExpansion = applyFigureFilter ?
		filterCtx.compatExpansion :
		TcpCmsCompatFilterExpansion::Hierarchy;
	const bool dbOk = runTierBCategoryScan(
		assetMgr,
		categories,
		request.includeSubcategories,
		compatIds,
		collected,
		sortMode,
		request.sortAscending,
		onProgress,
		compatExpansion );

	tcpDiagTraceGallery(
		this,
		QStringLiteral( "scan.bind.afterCms" ),
		QStringLiteral( "ok=%1 paths=%2 assets=%3" )
			.arg( dbOk ? QStringLiteral( "yes" ) : QStringLiteral( "no" ) )
			.arg( collected.orderedRelPaths.size() )
			.arg( collected.assetHandles.size() ) );

	if( !dbOk ){
		tcpBrowserLog(
			QStringLiteral(
				"[scan] CMS DB scan failed (Tier B only — no SDK container fallback)" ) );
		if( onProgress ){
			onProgress(
				0,
				0,
				tr( "Scan failed — CMS database query error (see log)." ) );
			if( pumpScanEvents() ){
				return -1;
			}
		}
		return -1;
	}

	if( shouldAbortActiveScan() ){
		return -1;
	}

	examinedTotal = collected.orderedRelPaths.isEmpty() ?
		collected.assetHandles.size() :
		collected.orderedRelPaths.size();
	tcpBrowserLog(
		QStringLiteral( "[scan] CMS DB summary: %1 path(s), %2 gallery asset(s)" )
			.arg( collected.orderedRelPaths.size() )
			.arg( collected.assetHandles.size() ) );

	if( !collected.assetHandles.isEmpty() && collected.orderedRelPaths.isEmpty() ){
		applyGallerySortOrderViaCmsDatabase( collected, sortMode, request.sortAscending );
	}

	if( collected.assetHandles.isEmpty() ){
		liveGalleryRollback.commit();
		if( replacingLiveGallery ){
			clearOwnedSearchContainerAssets();
		}
		clearScannedAssetCache();
		setGalleryListUpdatesEnabled( false );
		detachGalleryModelFromContainer();
		if( m_data->listView ){
			m_data->listView->clearSelection();
		}
		refreshModel();
		if( onProgress ){
			onProgress(
				0,
				0,
				tr( "Scan complete — no matching assets (examined %1)." )
					.arg( examinedTotal ) );
		}
		return 0;
	}

	if( shouldAbortActiveScan() ){
		return -1;
	}

	clearScannedAssetCache();

	const bool largeRescan =
		replacingLiveGallery &&
		m_data->lastBoundGalleryPopulation > kTcpSearchContainerInPlaceClearMaxAssets;
	DzSearchContainer* searchContainer = nullptr;
	if( largeRescan ){
		tcpDiagTraceGallery(
			this,
			QStringLiteral( "scan.bind.largeRescan.begin" ),
			QStringLiteral( "population=%1 rows=%2" )
				.arg( m_data->lastBoundGalleryPopulation )
				.arg( getModelRowCount() ) );
		// Model swap drops the last ref on previousLiveContainer. Disarm rollback
		// first — restoring a destroyed container is a use-after-free.
		liveGalleryRollback.commit();
		resetGalleryAssetModelForLargeRescan();
		searchContainer = retireAndEnsureFreshSearchContainer();
	} else {
		searchContainer = acquireSearchContainerForBind();
	}
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "scan.bind.container.reuse" ),
		QStringLiteral( "container=%1" ).arg( quintptr( searchContainer ), 0, 16 ) );

	if( m_data->listView ){
		m_data->listView->setUpdatesEnabled( false );
	}

	QStringList galleryOrder = collected.orderedRelPaths;
	if( galleryOrder.isEmpty() ){
		galleryOrder = relPathsFromAssetHandles( collected.assetHandles );
	}
	if( request.maxAssets > 0 && galleryOrder.size() > request.maxAssets ){
		galleryOrder = galleryOrder.mid( 0, request.maxAssets );
	}
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "scan.bind.beforeInsert" ),
		QStringLiteral( "order=%1 container=%2" )
			.arg( galleryOrder.size() )
			.arg( quintptr( searchContainer ), 0, 16 ) );
	m_data->scannedRelPaths = galleryOrder;
	m_data->scannedAssetHandlesByPath = assetHandlesByRelPath( collected.assetHandles );
	m_data->scannedTileLabelsByPath = collected.tileLabelsByPath;

	const int bindTotal = galleryOrder.size();
	const int inserted = insertAssetsIntoSearchContainerInPathOrder(
		searchContainer,
		galleryOrder,
		m_data->scannedAssetHandlesByPath,
		dzApp ? dzApp->getAssetMgr() : nullptr,
		true,
		&m_data->scannedTileLabelsByPath );
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "scan.bind.afterInsert" ),
		QStringLiteral( "inserted=%1/%2" ).arg( inserted ).arg( bindTotal ) );

	if( onProgress && inserted > 0 ){
		onProgress(
			inserted,
			bindTotal,
			tr( "Building gallery... %1 / %2 duf files" ).arg( inserted ).arg( bindTotal ) );
		tcpDiagTraceGallery( this, QStringLiteral( "scan.bind.processEvents.beforeBuildProgress" ) );
		if( pumpScanEvents() ){
			abandonSearchContainerAfterFailedBind( searchContainer );
			return -1;
		}
		tcpDiagTraceGallery( this, QStringLiteral( "scan.bind.processEvents.afterBuildProgress" ) );
	}

	collected.assetHandles.clear();
	collected.seenRelPaths.clear();
	collected.orderedRelPaths.clear();

	if( inserted <= 0 ){
		abandonSearchContainerAfterFailedBind( searchContainer );
		if( m_data->listView ){
			m_data->listView->setUpdatesEnabled( true );
		}
		return replacingLiveGallery ? -1 : 0;
	}

	if( onProgress ){
		onProgress(
			bindTotal,
			bindTotal,
			tr( "Finalizing gallery (%1 duf files)..." ).arg( inserted ) );
		tcpDiagTraceGallery( this, QStringLiteral( "scan.bind.processEvents.beforeFinalize" ) );
		if( pumpScanEvents() ){
			abandonSearchContainerAfterFailedBind( searchContainer );
			return -1;
		}
		tcpDiagTraceGallery( this, QStringLiteral( "scan.bind.processEvents.afterFinalize" ) );
	}

	if( shouldAbortActiveScan() ){
		abandonSearchContainerAfterFailedBind( searchContainer );
		return -1;
	}

	tcpDiagTraceGallery( this, QStringLiteral( "scan.bind.updateAssets.before" ) );
	searchContainer->updateAssets();
	tcpDiagTraceGallery( this, QStringLiteral( "scan.bind.updateAssets.after" ) );
	const int pageSize = qMax( kTcpDefaultItemsPerPage, inserted );
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "scan.bind.setItemsPerPage.before" ),
		QStringLiteral( "pageSize=%1" ).arg( pageSize ) );
	setItemsPerPage( pageSize );
	tcpDiagTraceGallery( this, QStringLiteral( "scan.bind.setItemsPerPage.after" ) );
	const bool bound = bindOwnedContainer( searchContainer, false );
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "scan.bind.bindOwnedContainer.after" ),
		QStringLiteral( "bound=%1" ).arg( bound ? QStringLiteral( "yes" ) : QStringLiteral( "no" ) ) );
	if( !bound ){
		tcpDiagTraceGallery( this, QStringLiteral( "scan.bind.return.failBind" ) );
		abandonSearchContainerAfterFailedBind( searchContainer );
		if( m_data->listView ){
			m_data->listView->setUpdatesEnabled( true );
		}
		return -1;
	}
	liveGalleryRollback.commit();
	m_data->boundRelPaths = galleryOrder;
	tcpBrowserLog(
		QStringLiteral(
			"[scan] cache after bind: handles=%1 labels=%2 paths=%3" )
			.arg( m_data->scannedAssetHandlesByPath.size() )
			.arg( m_data->scannedTileLabelsByPath.size() )
			.arg( m_data->scannedRelPaths.size() ) );
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "scan.bind.return.ok" ),
		QStringLiteral( "inserted=%1" ).arg( inserted ) );
	return inserted;
}

int TurboMetaBotGalleryWidget::bindPoseRelPaths( const QStringList& relPaths )
{
	DzAssetMgr* assetMgr = dzApp ? dzApp->getAssetMgr() : nullptr;
	if( !assetMgr || relPaths.isEmpty() ){
		return -1;
	}

	QStringList galleryOrder = relPaths;
	orderRelPathsViaCmsDatabase( assetMgr, galleryOrder, nullptr );

	clearOwnedSearchContainerAssets();
	DzSearchContainer* searchContainer = ensureSearchContainer();

	QHash<QString, DzAssetHandle> handlesByPath;
	const int inserted = insertAssetsIntoSearchContainerInPathOrder(
		searchContainer, galleryOrder, handlesByPath, assetMgr, false, nullptr );

	if( inserted <= 0 ){
		return 0;
	}

	searchContainer->updateAssets();
	const int pageSize = qMax( kTcpDefaultItemsPerPage, inserted );
	setItemsPerPage( pageSize );
	if( !bindOwnedContainer( searchContainer ) ){
		return -1;
	}
	m_data->boundRelPaths = galleryOrder;
	m_data->scannedRelPaths = galleryOrder;

	return inserted;
}

int TurboMetaBotGalleryWidget::getItemsPerPage() const
{
	if( !m_data->assetModel ){
		return 0;
	}
	return m_data->assetModel->getItemsPerPage();
}

bool TurboMetaBotGalleryWidget::setItemsPerPage( int itemsPerPage )
{
	if( !m_data->assetModel || itemsPerPage <= 0 ){
		return false;
	}
	m_data->assetModel->setItemsPerPage( itemsPerPage );
	refreshModel();
	return true;
}

int TurboMetaBotGalleryWidget::getIconSize() const
{
	return m_data->iconSize;
}

void TurboMetaBotGalleryWidget::setIconSize( int pixels )
{
	if( pixels <= 0 ){
		return;
	}
	m_data->iconSize = pixels;
	configureListView();
}

int TurboMetaBotGalleryWidget::getBoundAssetCount() const
{
	if( !m_data->assetModel ){
		return 0;
	}
	return m_data->assetModel->getTotalNumberOfAssets();
}

int TurboMetaBotGalleryWidget::getModelRowCount() const
{
	if( !m_data->assetModel ){
		return 0;
	}
	return m_data->assetModel->rowCount( QModelIndex() );
}

QList<qint64> TurboMetaBotGalleryWidget::selectedFigureCompatIdsForScan() const
{
	FigureCompatContext ctx;
	DzAssetMgr* assetMgr = dzApp ? dzApp->getAssetMgr() : nullptr;
	if( !buildFigureCompatContextFromSceneSelection( ctx, assetMgr ) ){
		return {};
	}
	return ctx.matchIds;
}

int TurboMetaBotGalleryWidget::getPluginApiRevision() const
{
	return 159;
}

void TurboMetaBotGalleryWidget::setGalleryListUpdatesEnabled( bool enabled )
{
	if( enabled ){
		restoreGalleryListAfterScanPrep();
	}
	if( m_data->listView ){
		m_data->listView->setUpdatesEnabled( enabled );
	}
	tcpDiagTraceGallery(
		this,
		QStringLiteral( "listUpdates.set" ),
		enabled ? QStringLiteral( "on" ) : QStringLiteral( "off" ) );
}

QString TurboMetaBotGalleryWidget::diagnosticTraceContext() const
{
	const quintptr containerPtr = m_data->ownedSearchContainer ?
		quintptr( m_data->ownedSearchContainer ) :
		0;
	return QStringLiteral(
		"gallery=%1 suspend=%2 cached=%3 bound=%4 rows=%5 container=%6 rebind=%7 listUpdates=%8" )
		.arg( quintptr( this ), 0, 16 )
		.arg( m_data->liveBindingSuspendCount )
		.arg( m_data->scannedRelPaths.size() )
		.arg( getBoundAssetCount() )
		.arg( getModelRowCount() )
		.arg( containerPtr, 0, 16 )
		.arg( m_data->filterRebindInProgress ? QStringLiteral( "yes" ) : QStringLiteral( "no" ) )
		.arg( m_data->listView && m_data->listView->updatesEnabled() ?
			QStringLiteral( "on" ) : QStringLiteral( "off" ) );
}

bool TurboMetaBotGalleryWidget::embedInScrollHost( QObject* scrollHost )
{
	QObject* host = unwrapScriptObject( scrollHost );
	if( !host ){
		return false;
	}

	// QScrollArea::setWidget(QWidget*) — use for plugin galleries.
	if( QScrollArea* scrollArea = qobject_cast<QScrollArea*>( host ) ){
		setWindowFlags( Qt::Widget );
		scrollArea->setWidgetResizable( true );
		scrollArea->setWidget( this );
		return scrollArea->widget() == this;
	}

	// DzScrollArea::setWidget(DzWidget*) — plugin QWidget is not a DzWidget; skip.
	return false;
}

bool TurboMetaBotGalleryWidget::attachToDialog( QObject* dialogOrChild )
{
	if( !dialogOrChild ){
		return false;
	}

	QWidget* parentSurface = nullptr;

	if( auto* anchor = resolveWidgetParent( dialogOrChild ) ){
		parentSurface = anchor->parentWidget();
		if( !parentSurface ){
			parentSurface = anchor;
		}
	}

	if( !parentSurface ){
		parentSurface = resolveWidgetParent( dialogOrChild->parent() );
	}

	if( !parentSurface ){
		return false;
	}

	setParent( parentSurface );
	setWindowFlags( Qt::Widget );
	return true;
}

bool TurboMetaBotGalleryWidget::isEmbedded() const
{
	return parentWidget() != nullptr;
}

void TurboMetaBotGalleryWidget::setGalleryGeometry( int x, int y, int width, int height )
{
	if( width <= 0 || height <= 0 ){
		return;
	}
	setGeometry( x, y, width, height );
}

void TurboMetaBotGalleryWidget::showGallery()
{
	setWindowFlags( Qt::Widget );
	setVisible( true );
}

void TurboMetaBotGalleryWidget::hideGallery()
{
	hide();
}

void TurboMetaBotGalleryWidget::showGalleryContextMenu( const QPoint& viewportPos )
{
	if( !m_data->listView || !m_data->assetModel ){
		return;
	}

	const QModelIndex index = m_data->listView->indexAt( viewportPos );
	if( !index.isValid() ){
		return;
	}

	DzAsset* asset = m_data->assetModel->getAsset( index );
	if( !asset ){
		return;
	}

	QMenu menu( this );
	QAction* convertAction = menu.addAction(
		tr( "Convert && Apply" ) );
	convertAction->setToolTip(
		tr( "Convert pose for the selected figure and merge (Premier Pose Convertor)." ) );
	QAction* showInLibraryAction = menu.addAction(
		tr( "Show Asset in Content Library" ) );
	showInLibraryAction->setToolTip(
		tr( "Open the Content Library pane and select this asset." ) );

	const QAction* chosen = menu.exec(
		m_data->listView->viewport()->mapToGlobal( viewportPos ) );
	if( chosen == convertAction ){
		emit convertRequested( asset );
	} else if( chosen == showInLibraryAction ){
		emit showInContentLibraryRequested( asset );
	}
}

void TurboMetaBotGalleryWidget::onViewClicked( const QModelIndex& index )
{
	if( !index.isValid() || !m_data->assetModel ){
		return;
	}
	if( DzAsset* asset = m_data->assetModel->getAsset( index ) ){
		emit clicked( asset );
	}
}

void TurboMetaBotGalleryWidget::onViewDoubleClicked( const QModelIndex& index )
{
	if( !index.isValid() || !m_data->assetModel ){
		return;
	}
	if( DzAsset* asset = m_data->assetModel->getAsset( index ) ){
		emit doubleClicked( asset );
	}
}
