#include "tcpbrowserinstanceregistry.h"
#include "tcpconstants.h"
#include "tcpdiagtrace.h"
#include "tcposebrowserdialog.h"

#include "tcpcategoryscanrequest.h"
#include "tcpposesort.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QCollator>
#include <QComboBox>
#include <QCoreApplication>
#include <QEventLoop>
#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QLineEdit>
#include <QMetaObject>
#include <QMouseEvent>
#include <QMoveEvent>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QRadioButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QFrame>
#include <QVariant>
#include <QWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QShowEvent>
#include <QSplitter>
#include <QStandardItemModel>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

#ifdef Q_OS_WIN
#include <Windows.h>
#endif

#include <QGuiApplication>

#include "dzaction.h"
#include "dzactionmgr.h"
#include "dzapp.h"
#include "dzasset.h"
#include "dzassethandle.h"
#include "dzassetmgr.h"
#include "dzcallbackmgr.h"
#include "dzcontentmgr.h"
#include "dzmainwindow.h"
#include "dznode.h"
#include "dzpane.h"
#include "dzpanemgr.h"
#include "dzscene.h"

#include "tcposegallerywidget.h"
#include "tcpposesort.h"
#include "tcpcmsdatabasequery.h"
#include "tcpbuildconfig.h"

namespace {

constexpr int kCategoryPathRole = Qt::UserRole + 1;

QString normalizeRelPath( QString path )
{
	path = path.trimmed();
	path.replace( QLatin1Char( '\\' ), QLatin1Char( '/' ) );
	while( path.startsWith( QLatin1Char( '/' ) ) ){
		path = path.mid( 1 );
	}
	return path;
}

QString resolveContentOpenPath(
	DzContentMgr* contentMgr, DzAssetMgr* assetMgr, const QString& relPath )
{
	const QString norm = normalizeRelPath( relPath );
	if( norm.isEmpty() ){
		return {};
	}

	if( contentMgr ){
		const QString found = contentMgr->findFile( norm );
		if( !found.isEmpty() ){
			return found;
		}

		QString abs = contentMgr->getAbsolutePath( norm, false );
		if( !abs.isEmpty() ){
			return abs;
		}

		abs = contentMgr->getAbsolutePath( norm, true );
		if( !abs.isEmpty() ){
			return abs;
		}
	}

	const int slash = norm.lastIndexOf( QLatin1Char( '/' ) );
	const QString baseName = slash >= 0 ? norm.mid( slash + 1 ) : norm;
	if( assetMgr && !baseName.isEmpty() ){
		const QString byName = assetMgr->findAssetPathFromShortFilename( baseName );
		if( !byName.isEmpty() ){
			return byName;
		}
	}

	return norm;
}

QString resolvePoseOpenPath(
	DzAsset* asset, DzContentMgr* contentMgr, DzAssetMgr* assetMgr )
{
	if( !asset ){
		return {};
	}

	const QString relPath = normalizeRelPath( asset->getRelativeFilePath() );
	if( relPath.isEmpty() ){
		return {};
	}

	QString openPath = asset->getAsLocalFile();
	if( openPath.isEmpty() ){
		openPath = resolveContentOpenPath( contentMgr, assetMgr, relPath );
	}
	return openPath;
}

DzMainWindow* resolveDazMainWindow()
{
	if( !dzApp ){
		return nullptr;
	}
	return qobject_cast<DzMainWindow*>( dzApp->getInterface() );
}

bool paneHasSelectedAssets( QObject* pane )
{
	if( !pane ){
		return false;
	}

	QVariantList selectedAssets;
	if( !QMetaObject::invokeMethod(
			pane, "getSelectedAssets", Qt::DirectConnection,
			Q_RETURN_ARG( QVariantList, selectedAssets ) ) ){
		return false;
	}

	return !selectedAssets.isEmpty();
}

bool invokeBrowseToAsset( QObject* target, DzAsset* asset )
{
	if( !target || !asset ){
		return false;
	}

	const DzAssetHandle handle( asset );
	if( QMetaObject::invokeMethod(
			target, "browseToAsset", Qt::DirectConnection,
			Q_ARG( DzAssetHandle, handle ) ) ){
		return true;
	}

	return QMetaObject::invokeMethod(
		target, "browseToAsset", Qt::DirectConnection,
		Q_ARG( QObject*, asset ) );
}

bool syncPoseConvertorCmsSelection( DzAsset* asset, QString* errorOut )
{
	if( !asset ){
		if( errorOut ){
			*errorOut = QObject::tr( "No pose asset selected." );
		}
		return false;
	}

	if( normalizeRelPath( asset->getRelativeFilePath() ).isEmpty() ){
		if( errorOut ){
			*errorOut = QObject::tr( "Selected asset has no relative path." );
		}
		return false;
	}

	DzMainWindow* mainWindow = resolveDazMainWindow();
	DzPaneMgr* paneMgr = mainWindow ? mainWindow->getPaneMgr() : nullptr;
	DzPane* contentPane = paneMgr ?
		paneMgr->findPane( QStringLiteral( "DzContentLibraryPane" ) ) : nullptr;
	if( !contentPane ){
		if( errorOut ){
			*errorOut = QObject::tr( "Content Library pane unavailable." );
		}
		return false;
	}

	if( !invokeBrowseToAsset( contentPane, asset ) ||
		!paneHasSelectedAssets( contentPane ) ){
		if( errorOut ){
			*errorOut = QObject::tr(
				"Could not register pose with Content Library for conversion." );
		}
		return false;
	}

	QCoreApplication::processEvents( QEventLoop::ExcludeUserInputEvents );
	return true;
}

bool browseAssetInContentLibrary( DzAsset* asset, QString* errorOut )
{
	if( !asset ){
		if( errorOut ){
			*errorOut = QObject::tr( "No asset selected." );
		}
		return false;
	}

	if( normalizeRelPath( asset->getRelativeFilePath() ).isEmpty() ){
		if( errorOut ){
			*errorOut = QObject::tr( "Selected asset has no relative path." );
		}
		return false;
	}

	DzMainWindow* mainWindow = resolveDazMainWindow();
	DzPaneMgr* paneMgr = mainWindow ? mainWindow->getPaneMgr() : nullptr;
	DzPane* contentPane = paneMgr ?
		paneMgr->findPane( QStringLiteral( "DzContentLibraryPane" ) ) : nullptr;
	if( !contentPane ){
		if( errorOut ){
			*errorOut = QObject::tr( "Content Library pane unavailable." );
		}
		return false;
	}

	if( !invokeBrowseToAsset( contentPane, asset ) ){
		if( errorOut ){
			*errorOut = QObject::tr(
				"Could not show asset in Content Library." );
		}
		return false;
	}

	QCoreApplication::processEvents( QEventLoop::ExcludeUserInputEvents );
	return true;
}

bool triggerPoseConvertorMergeSelected( QString* errorOut )
{
	DzMainWindow* mainWindow = resolveDazMainWindow();
	DzActionMgr* actionMgr = mainWindow ? mainWindow->getActionMgr() : nullptr;
	if( !actionMgr ){
		if( errorOut ){
			*errorOut = QObject::tr( "ActionMgr unavailable." );
		}
		return false;
	}

	DzAction* convertAction = actionMgr->findAction(
		QStringLiteral( "DzPoseConvertorMergeSelectedAction" ) );
	if( !convertAction ){
		if( errorOut ){
			*errorOut = QObject::tr(
				"Pose Convertor unavailable (requires Daz Studio Premier)." );
		}
		return false;
	}

	convertAction->trigger();
	return true;
}

QWidget* resolveDazMainWindowWidget()
{
	return dzApp ? dzApp->getInterface() : nullptr;
}

QStandardItem* findOrCreateChild( QStandardItem* parent, const QString& label )
{
	if( !parent ){
		return nullptr;
	}
	for( int row = 0; row < parent->rowCount(); ++row ){
		if( QStandardItem* child = parent->child( row ) ){
			if( child->text().compare( label, Qt::CaseInsensitive ) == 0 ){
				return child;
			}
		}
	}
	auto* item = new QStandardItem( label );
	parent->appendRow( item );
	return item;
}

int categoryDataColumnIndex( const QVariantList& headerRow, const QStringList& candidates )
{
	for( int i = 0; i < headerRow.size(); ++i ){
		const QString header = headerRow.at( i ).toString().trimmed().toLower();
		for( const QString& candidate : candidates ){
			if( header == candidate ){
				return i;
			}
		}
	}
	return -1;
}

QString categoryDataRowCell( const QVariantList& row, int idx )
{
	if( idx < 0 || idx >= row.size() ){
		return {};
	}
	return row.at( idx ).toString().trimmed();
}

QString normalizeCategoryPath( QString path )
{
	path = path.trimmed();
	path.replace( QLatin1Char( '\\' ), QLatin1Char( '/' ) );
	while( path.startsWith( QLatin1Char( '/' ) ) ){
		path = path.mid( 1 );
	}
	return path;
}

QCollator categoryPathCollator()
{
	QCollator collator( QLocale::system() );
	collator.setNumericMode( true );
	collator.setCaseSensitivity( Qt::CaseInsensitive );
	return collator;
}

int compareCategoryLabels( const QString& left, const QString& right )
{
	static QCollator collator = categoryPathCollator();
	return collator.compare( left, right );
}

void sortCategoryPathsAlphaNumeric( QStringList& paths )
{
	std::sort( paths.begin(), paths.end(), []( const QString& a, const QString& b ) {
		return compareCategoryLabels( a, b ) < 0;
	} );
}

void sortCategoryTreeItemChildren( QStandardItem* item )
{
	if( !item ){
		return;
	}

	const int childCount = item->rowCount();
	if( childCount > 1 ){
		QList<QList<QStandardItem*>> rows;
		rows.reserve( childCount );
		for( int row = 0; row < childCount; ++row ){
			rows.append( item->takeRow( 0 ) );
		}
		std::sort( rows.begin(), rows.end(), []( const QList<QStandardItem*>& a, const QList<QStandardItem*>& b ) {
			const QString left = a.isEmpty() || !a.first() ? QString() : a.first()->text();
			const QString right = b.isEmpty() || !b.first() ? QString() : b.first()->text();
			return compareCategoryLabels( left, right ) < 0;
		} );
		for( const QList<QStandardItem*>& row : rows ){
			item->appendRow( row );
		}
	}

	for( int row = 0; row < item->rowCount(); ++row ){
		sortCategoryTreeItemChildren( item->child( row ) );
	}
}

} // namespace

namespace {

class TcpHorizontalClipRow : public QScrollArea
{
public:
	explicit TcpHorizontalClipRow( QWidget* parent = nullptr )
		: QScrollArea( parent )
	{
		setObjectName( QStringLiteral( "TcpHorizontalClipRow" ) );
		setFrameShape( QFrame::NoFrame );
		setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
		setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
		setWidgetResizable( false );
		setMinimumWidth( 0 );
		setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Fixed );
	}

	QSize minimumSizeHint() const override
	{
		const QSize hint = QScrollArea::minimumSizeHint();
		return QSize( 0, hint.height() );
	}
};

/** Hosts a fixed-width row; clips content that extends past a narrow window (no scroll bar). */
TcpHorizontalClipRow* makeHorizontalClipRow( QWidget* parent, QWidget* rowContent )
{
	rowContent->setSizePolicy( QSizePolicy::Fixed, QSizePolicy::Fixed );
	rowContent->adjustSize();
	const QSize rowSize = rowContent->sizeHint();

	auto* scroll = new TcpHorizontalClipRow( parent );
	scroll->setWidget( rowContent );
	rowContent->setFixedSize( rowSize );
	scroll->setFixedHeight( rowSize.height() );
	return scroll;
}

} // namespace

TurboMetaBotBrowserDialog::TurboMetaBotBrowserDialog(
	QWidget* parent,
	bool     wireScriptBridge )
	: QDialog( parent ? parent : resolveDazMainWindowWidget() )
	, m_isScriptBridgePrimary( wireScriptBridge )
{
	setObjectName( QStringLiteral( "TurboMetaBotBrowserDialog" ) );
	setWindowTitle( tr( "TurboMetaBot Metadata Browser" ) );
	setModal( false );
	setAttribute( Qt::WA_QuitOnClose, false );
	setWindowFlags( defaultBrowserWindowFlags() );
	resize( kTcpBrowserDialogWidth, kTcpBrowserDialogHeight );
	setMinimumSize( kTcpMinBrowserDialogWidth, kTcpMinBrowserDialogHeight );

	auto* rootLayout = new QVBoxLayout( this );
	rootLayout->setContentsMargins( 8, 8, 8, 8 );
	rootLayout->setSpacing( 6 );

	m_fullUiHost = new QWidget( this );
	auto* fullLayout = new QVBoxLayout( m_fullUiHost );
	fullLayout->setContentsMargins( 0, 0, 0, 0 );
	fullLayout->setSpacing( 6 );
	rootLayout->addWidget( m_fullUiHost, 1 );

#if !TCP_RELEASE_BUILD
	// Developer probe toolbar (validation scripts call setDeveloperMode(true)).
	m_probePanel = new QWidget( m_fullUiHost );
	auto* probeRow = new QHBoxLayout( m_probePanel );
	probeRow->setContentsMargins( 0, 0, 0, 0 );
	m_btnProbeType = new QPushButton( tr( "Type Check" ), m_probePanel );
	probeRow->addWidget( m_btnProbeType );
	probeRow->addStretch( 1 );
	m_probePanel->setVisible( false );
	fullLayout->addWidget( m_probePanel );
#endif

	auto* splitter = new QSplitter( Qt::Horizontal, m_fullUiHost );

	// --- Left: category tree + actions ---
	auto* treePanel = new QWidget( splitter );
	treePanel->setMinimumWidth( 0 );
	auto* treeLayout = new QVBoxLayout( treePanel );
	treeLayout->setContentsMargins( 0, 0, 0, 0 );
	treeLayout->setSpacing( 4 );

	auto* treeActions = new QHBoxLayout();
	m_btnScanCategory = new QPushButton( tr( "Scan Category" ), treePanel );
	treeActions->addWidget( m_btnScanCategory );

	m_sortCombo = new QComboBox( treePanel );
	m_sortCombo->setSizeAdjustPolicy( QComboBox::AdjustToMinimumContentsLengthWithIcon );
	m_sortCombo->addItem(
		tr( "Filename" ), static_cast<int>( TcpPoseGallerySortMode::Filename ) );
	m_sortCombo->addItem(
		tr( "Product name" ), static_cast<int>( TcpPoseGallerySortMode::ProductName ) );
	m_sortCombo->addItem(
		tr( "Artist / vendor" ), static_cast<int>( TcpPoseGallerySortMode::Artist ) );
	m_sortCombo->addItem(
		tr( "Date installed" ), static_cast<int>( TcpPoseGallerySortMode::DateInstalled ) );
	m_sortCombo->addItem(
		tr( "Date purchased" ), static_cast<int>( TcpPoseGallerySortMode::DatePurchased ) );
	m_sortCombo->addItem(
		tr( "Date added (CMS)" ), static_cast<int>( TcpPoseGallerySortMode::DateAdded ) );
	m_sortCombo->addItem(
		tr( "Last updated" ), static_cast<int>( TcpPoseGallerySortMode::LastUpdated ) );
	m_sortCombo->setCurrentIndex( 0 );
	m_sortCombo->setToolTip( tr( "Sort order applied when you click Scan Category." ) );
	treeActions->addWidget( m_sortCombo, 1 );

	m_btnSortDirection = new QToolButton( treePanel );
	m_btnSortDirection->setToolButtonStyle( Qt::ToolButtonTextOnly );
	m_sortAscending = true;
	updateSortDirectionButton();
	treeActions->addWidget( m_btnSortDirection );

	treeActions->addStretch( 1 );
	treeLayout->addLayout( treeActions );

	m_scanProgress = new QProgressBar( treePanel );
	m_scanProgress->setVisible( false );
	m_scanProgress->setTextVisible( true );
	m_scanProgress->setMinimum( 0 );
	m_scanProgress->setMaximum( 100 );
	treeLayout->addWidget( m_scanProgress );

	m_categoryModel = new QStandardItemModel( this );
	m_categoryTree = new QTreeView( treePanel );
	m_categoryTree->setModel( m_categoryModel );
	m_categoryTree->setHeaderHidden( true );
	m_categoryTree->setEditTriggers( QAbstractItemView::NoEditTriggers );
	m_categoryTree->setSelectionMode( QAbstractItemView::SingleSelection );
	m_categoryTree->setMinimumWidth( 0 );
	m_categoryTree->setHorizontalScrollBarPolicy( Qt::ScrollBarAsNeeded );
	treeLayout->addWidget( m_categoryTree, 1 );

	splitter->addWidget( treePanel );

	// --- Right: filters + tile gallery ---
	auto* rightPanel = new QWidget( splitter );
	auto* rightLayout = new QVBoxLayout( rightPanel );
	rightLayout->setContentsMargins( 0, 0, 0, 0 );
	rightLayout->setSpacing( 4 );

	auto* filterInner = new QWidget();
	auto* subcatAndFigureRow = new QHBoxLayout( filterInner );
	subcatAndFigureRow->setContentsMargins( 0, 0, 0, 0 );
	subcatAndFigureRow->setSpacing( 8 );
	m_chkSubcats = new QCheckBox( tr( "Include subcategories" ), filterInner );
	m_chkSubcats->setChecked( true );
	subcatAndFigureRow->addWidget( m_chkSubcats );

	m_figureFilterGroup = new QButtonGroup( this );
	m_radioFilterNone = new QRadioButton( tr( "No figure filtering" ), filterInner );
	m_radioFilterSelected = new QRadioButton( tr( "Filter to Selected Figure(s)" ), filterInner );
	m_radioFilterList = new QRadioButton( tr( "Filter to figure list" ), filterInner );
	m_figureFilterGroup->addButton( m_radioFilterNone, TcpFigureFilter::None );
	m_figureFilterGroup->addButton( m_radioFilterSelected, TcpFigureFilter::SelectedFigure );
	m_figureFilterGroup->addButton( m_radioFilterList, TcpFigureFilter::FigureList );
	m_radioFilterSelected->setChecked( true );
	subcatAndFigureRow->addWidget( m_radioFilterNone );
	subcatAndFigureRow->addWidget( m_radioFilterSelected );
	subcatAndFigureRow->addWidget( m_radioFilterList );

	m_btnSpawnInstance = new QPushButton( tr( "New Instance" ), filterInner );
	m_btnSpawnInstance->setToolTip(
		tr( "Open another independent browser window (separate category scan and gallery)." ) );
	subcatAndFigureRow->addWidget( m_btnSpawnInstance );
	rightLayout->addWidget( makeHorizontalClipRow( rightPanel, filterInner ) );

	auto* figureListRow = new QHBoxLayout();
	figureListRow->setSpacing( 8 );
	m_btnToggleFigureList = new QToolButton( rightPanel );
	m_btnToggleFigureList->setText( tr( "Figure list" ) );
	m_btnToggleFigureList->setCheckable( true );
	m_btnToggleFigureList->setChecked( false );
	m_btnToggleFigureList->setToolButtonStyle( Qt::ToolButtonTextBesideIcon );
	m_btnToggleFigureList->setArrowType( Qt::RightArrow );
	figureListRow->addWidget( m_btnToggleFigureList );
	m_instanceLabelEdit = new QLineEdit( rightPanel );
	m_instanceLabelEdit->setPlaceholderText( tr( "Instance label…" ) );
	m_instanceLabelEdit->setClearButtonEnabled( true );
	m_instanceLabelEdit->setToolTip(
		tr( "Shown in the window title and on the minimized icon so you can tell instances apart." ) );
	figureListRow->addWidget( m_instanceLabelEdit, 1 );
	rightLayout->addLayout( figureListRow );

	m_figureListScroll = new QScrollArea( rightPanel );
	m_figureListScroll->setWidgetResizable( true );
	m_figureListScroll->setMaximumHeight( 300 );
	m_figureListScroll->setVisible( false );
	m_figureListContainer = new QWidget( m_figureListScroll );
	m_figureListLayout = new QVBoxLayout( m_figureListContainer );
	m_figureListLayout->setContentsMargins( 4, 4, 4, 4 );
	m_figureListLayout->setSpacing( 2 );
	m_figureListLayout->addStretch( 1 );
	m_figureListScroll->setWidget( m_figureListContainer );
	rightLayout->addWidget( m_figureListScroll );

	connect( m_figureFilterGroup, &QButtonGroup::idClicked,
		this, [this]( int ) { updateFigureListPanelState(); } );
	connect( m_btnToggleFigureList, &QToolButton::toggled, this, [this]( bool expanded ) {
		if( m_figureListScroll ){
			m_figureListScroll->setVisible( expanded );
		}
		if( m_btnToggleFigureList ){
			m_btnToggleFigureList->setArrowType( expanded ? Qt::DownArrow : Qt::RightArrow );
		}
	} );

	m_figureListConfigPath.clear();
	updateFigureListPanelState();

	m_poseFilter = new QLineEdit( rightPanel );
	m_poseFilter->setPlaceholderText( tr( "Filter by name..." ) );
	m_poseFilter->setClearButtonEnabled( true );
	rightLayout->addWidget( m_poseFilter );

	m_poseFilterTimer = new QTimer( this );
	m_poseFilterTimer->setSingleShot( true );
	m_poseFilterTimer->setInterval( 250 );
	connect( m_poseFilterTimer, &QTimer::timeout,
		this, &TurboMetaBotBrowserDialog::applyPendingPoseFilter );

	m_gallery = new TurboMetaBotGalleryWidget( rightPanel );
	rightLayout->addWidget( m_gallery, 1 );

	splitter->addWidget( rightPanel );
	splitter->setCollapsible( 0, true );
	splitter->setCollapsible( 1, false );
	splitter->setStretchFactor( 0, 0 );
	splitter->setStretchFactor( 1, 1 );
	splitter->setSizes( { kTcpCategoryTreeWidth, kTcpBrowserDialogWidth - kTcpCategoryTreeWidth } );

	fullLayout->addWidget( splitter, 1 );

	m_btnToggleLog = new QToolButton( m_fullUiHost );
	m_btnToggleLog->setText( tr( "Log" ) );
	m_btnToggleLog->setCheckable( true );
	m_btnToggleLog->setChecked( true );
	m_btnToggleLog->setToolButtonStyle( Qt::ToolButtonTextBesideIcon );
	m_btnToggleLog->setArrowType( Qt::DownArrow );
	m_btnToggleLog->setToolTip( tr( "Show or hide the log console." ) );
	fullLayout->addWidget( m_btnToggleLog );

	m_logView = new QPlainTextEdit( m_fullUiHost );
	m_logView->setReadOnly( true );
#if TCP_RELEASE_BUILD
	m_logView->setMinimumHeight( 72 );
	m_logView->setMaximumHeight( 140 );
#else
	m_logView->setMaximumHeight( 96 );
#endif
	fullLayout->addWidget( m_logView );
	m_logExpanded = true;

	connect( m_btnToggleLog, &QToolButton::toggled, this, [this]( bool expanded ) {
		m_logExpanded = expanded;
		if( m_logView ){
			m_logView->setVisible( expanded );
		}
		if( m_btnToggleLog ){
			m_btnToggleLog->setArrowType( expanded ? Qt::DownArrow : Qt::RightArrow );
		}
	} );

#if !TCP_RELEASE_BUILD
	m_btnToggleLog->setVisible( false );
	m_logView->setVisible( false );
	m_logExpanded = false;
	m_btnToggleLog->setChecked( false );
	m_btnToggleLog->setArrowType( Qt::RightArrow );
#endif

	// --- Footer ---
	m_statusLabel = new QLabel(
		tr( "Select a figure, pick a category, then Scan Category." ),
		m_fullUiHost );
	m_statusLabel->setWordWrap( true );

	m_btnApply = new QPushButton( tr( "Load" ), m_fullUiHost );
	m_btnMinimize = new QPushButton( tr( "Minimize" ), m_fullUiHost );
	m_btnMinimize->setToolTip(
		tr( "Collapse to a small TurboMetaBot icon (stays on top). Click the icon to restore." ) );
	m_btnClose = new QPushButton( tr( "Close" ), m_fullUiHost );

	auto* footer = new QHBoxLayout();
	footer->addWidget( m_statusLabel, 1 );
	footer->addWidget( m_btnApply );
	footer->addWidget( m_btnMinimize );
	footer->addWidget( m_btnClose );
	fullLayout->addLayout( footer );

	m_compactHost = new QWidget( this );
	auto* compactLayout = new QVBoxLayout( m_compactHost );
	compactLayout->setContentsMargins( 0, 0, 0, 0 );
	compactLayout->setSpacing( 2 );

	m_compactLogo = new QLabel( m_compactHost );
	m_compactLogo->setAlignment( Qt::AlignCenter );
	m_compactLogo->setScaledContents( true );
	m_compactLogo->setFixedSize( kTcpCompactLogoOuterSize, kTcpCompactLogoOuterSize );
	m_compactLogo->setCursor( Qt::PointingHandCursor );
	m_compactLogo->setToolTip(
		tr( "Click to restore TurboMetaBot Metadata Browser" ) );
	const QPixmap compactLogoPixmap(
		QStringLiteral( ":/turbometabot/resources/turbometabot_compact.png" ) );
	if( !compactLogoPixmap.isNull() ){
		m_compactLogo->setScaledContents( false );
		m_compactLogo->setPixmap(
			compactLogoPixmap.scaled(
				kTcpCompactLogoOuterSize,
				kTcpCompactLogoOuterSize,
				Qt::KeepAspectRatio,
				Qt::SmoothTransformation ) );
	} else {
		m_compactLogo->setText( tr( "TurboMetaBot" ) );
	}
	compactLayout->addWidget( m_compactLogo, 0, Qt::AlignCenter );

	m_compactInstanceLabel = new QLabel( m_compactHost );
	m_compactInstanceLabel->setAlignment( Qt::AlignCenter );
	m_compactInstanceLabel->setWordWrap( false );
	m_compactInstanceLabel->setFixedHeight( kTcpCompactLabelStripHeight );
	m_compactInstanceLabel->setMaximumWidth( kTcpCompactLogoOuterSize );
	m_compactInstanceLabel->hide();
	compactLayout->addWidget( m_compactInstanceLabel );

	m_compactHost->hide();
	m_compactHost->installEventFilter( this );
	m_compactLogo->installEventFilter( this );
	rootLayout->addWidget( m_compactHost, 0, Qt::AlignCenter );

	connect( m_gallery, &TurboMetaBotGalleryWidget::clicked,
		this, &TurboMetaBotBrowserDialog::onGalleryClicked );
	connect( m_gallery, &TurboMetaBotGalleryWidget::doubleClicked,
		this, &TurboMetaBotBrowserDialog::onGalleryDoubleClicked );
	connect( m_gallery, &TurboMetaBotGalleryWidget::convertRequested,
		this, &TurboMetaBotBrowserDialog::onGalleryConvertRequested );
	connect( m_gallery, &TurboMetaBotGalleryWidget::showInContentLibraryRequested,
		this, &TurboMetaBotBrowserDialog::onGalleryShowInContentLibraryRequested );
	connect( m_btnApply, &QPushButton::clicked,
		this, &TurboMetaBotBrowserDialog::onApplyClicked );
	connect( m_btnMinimize, &QPushButton::clicked,
		this, &TurboMetaBotBrowserDialog::onMinimizeClicked );
	connect( m_btnSpawnInstance, &QPushButton::clicked,
		this, &TurboMetaBotBrowserDialog::onSpawnInstanceClicked );
	connect( m_btnClose, &QPushButton::clicked,
		this, &TurboMetaBotBrowserDialog::onCloseClicked );
	connect( m_btnScanCategory, &QPushButton::clicked,
		this, &TurboMetaBotBrowserDialog::onScanCategoryClicked );
	connect( m_btnSortDirection, &QToolButton::clicked,
		this, &TurboMetaBotBrowserDialog::onSortDirectionClicked );
	connect( m_categoryTree, &QTreeView::clicked,
		this, &TurboMetaBotBrowserDialog::onCategoryTreeClicked );
	connect( m_poseFilter, &QLineEdit::textChanged,
		this, &TurboMetaBotBrowserDialog::onPoseFilterChanged );
	connect( m_instanceLabelEdit, &QLineEdit::textChanged,
		this, &TurboMetaBotBrowserDialog::onInstanceLabelChanged );
#if !TCP_RELEASE_BUILD
	connect( m_btnProbeType, &QPushButton::clicked,
		this, &TurboMetaBotBrowserDialog::onProbeTypeCheckClicked );
#endif

	TcpBrowserInstanceRegistry::instance().registerDialog( this, wireScriptBridge );

	if( dzApp ){
		DzApp::deleteAtShutdown( this );
	}
}

TurboMetaBotBrowserDialog::~TurboMetaBotBrowserDialog()
{
	TcpBrowserInstanceRegistry::instance().unregisterDialog( this );
	if( !m_shuttingDown ){
		shutdownBrowserWindow();
	}
}

Qt::WindowFlags TurboMetaBotBrowserDialog::defaultBrowserWindowFlags() const
{
	// Qt::Tool title bars on Windows typically omit minimize; use a normal window in all builds.
	return Qt::Window |
		Qt::WindowTitleHint |
		Qt::WindowCloseButtonHint |
		Qt::WindowMinimizeButtonHint |
		Qt::WindowMaximizeButtonHint;
}

Qt::WindowFlags TurboMetaBotBrowserDialog::compactBrowserWindowFlags( bool stayAboveHost ) const
{
	Qt::WindowFlags flags =
		Qt::Window |
		Qt::WindowTitleHint |
		Qt::WindowCloseButtonHint;
	if( stayAboveHost ){
		flags |= Qt::WindowStaysOnTopHint;
	}
	return flags;
}

void TurboMetaBotBrowserDialog::applyCompactStayAboveHost( bool stayAboveHost )
{
	if( !isVisible() ){
		return;
	}

#ifdef Q_OS_WIN
	createWinId();
	const HWND hwnd = reinterpret_cast<HWND>( winId() );
	if( !hwnd ){
		return;
	}

	const UINT swpFlags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
	const HWND insertAfter = stayAboveHost ? HWND_TOPMOST : HWND_NOTOPMOST;
	SetWindowPos( hwnd, insertAfter, 0, 0, 0, 0, swpFlags );
	// Do not call setWindowFlag() here on Windows — Qt hides the widget on flag change
	// without reshowing, which made compact mode vanish after enter (rev 131 regression).
#else
	const bool wasVisible = isVisible();
	setWindowFlag( Qt::WindowStaysOnTopHint, stayAboveHost );
	if( wasVisible ){
		show();
	}
#endif
}

bool TurboMetaBotBrowserDialog::compactWindowHasTopmostFlag()
{
	bool hasTopmost = ( windowFlags() & Qt::WindowStaysOnTopHint ) != 0;
#ifdef Q_OS_WIN
	if( !hasTopmost && isVisible() ){
		createWinId();
		const HWND hwnd = reinterpret_cast<HWND>( winId() );
		if( hwnd ){
			hasTopmost = ( GetWindowLongPtr( hwnd, GWL_EXSTYLE ) & WS_EX_TOPMOST ) != 0;
		}
	}
#endif
	return hasTopmost;
}

void TurboMetaBotBrowserDialog::syncCompactTopmostForHostActive( bool hostActive )
{
	if( !m_compactCollapsed || m_shuttingDown ){
		return;
	}
	const bool hasTopmost = compactWindowHasTopmostFlag();
	if( m_compactTopmostForHost == hostActive && hasTopmost == hostActive ){
		return;
	}

	auto& registry = TcpBrowserInstanceRegistry::instance();
	registry.suspendHostForegroundRefresh();

	m_compactTopmostForHost = hostActive;
	applyCompactStayAboveHost( hostActive );

	registry.resumeHostForegroundRefresh();

	if( !hostActive ){
		lower();
	}
}

void TurboMetaBotBrowserDialog::sendBrowserToBackground()
{
	if( m_shuttingDown || !isVisible() ){
		return;
	}
	if( m_compactCollapsed ){
		syncCompactTopmostForHostActive( false );
		return;
	}
	lower();
}

void TurboMetaBotBrowserDialog::suppressForMainWindowMinimize()
{
	if( m_shuttingDown || m_suppressedForMainMinimize || !isVisible() ){
		return;
	}

	if( m_compactCollapsed ){
		m_savedCompactGeometry = QRect( compactWindowScreenOrigin(), geometry().size() );
	} else {
		m_savedNormalGeometry = geometry();
	}

	m_suppressedForMainMinimize = true;
	hide();

	const QRect& saved = m_compactCollapsed ? m_savedCompactGeometry : m_savedNormalGeometry;
	tcpDiagTraceDialog(
		this,
		QStringLiteral( "mainMinimize.suppress" ),
		saved.isValid() ?
			QStringLiteral( "x=%1 y=%2 w=%3 h=%4" )
				.arg( saved.x() )
				.arg( saved.y() )
				.arg( saved.width() )
				.arg( saved.height() ) :
			QStringLiteral( "geometry=default" ) );
}

void TurboMetaBotBrowserDialog::restoreAfterMainWindowMinimize()
{
	if( m_shuttingDown || !m_suppressedForMainMinimize ){
		return;
	}

	// Copy before showNormal/show — those can emit moveEvent and clobber saved rects.
	const QRect restoreGeometry = m_compactCollapsed ?
		m_savedCompactGeometry :
		m_savedNormalGeometry;

	m_suppressedForMainMinimize = false;
	m_restoringWindowGeometry = true;

	if( m_compactCollapsed ){
		show();
	} else {
		showNormal();
	}

	if( restoreGeometry.isValid() ){
		if( m_compactCollapsed ){
			applyCompactWindowScreenOrigin( restoreGeometry.topLeft() );
		} else {
			setGeometry( restoreGeometry );
		}
	}

	m_restoringWindowGeometry = false;

	if( m_compactCollapsed ){
		syncCompactTopmostForHostActive( tcpIsHostApplicationForeground() );
	} else {
		raise();
	}

	tcpDiagTraceDialog(
		this,
		QStringLiteral( "mainMinimize.restore" ),
		restoreGeometry.isValid() ?
			QStringLiteral( "x=%1 y=%2 w=%3 h=%4" )
				.arg( restoreGeometry.x() )
				.arg( restoreGeometry.y() )
				.arg( restoreGeometry.width() )
				.arg( restoreGeometry.height() ) :
			QStringLiteral( "geometry=default" ) );
}

void TurboMetaBotBrowserDialog::applyBrowserWindowFlags(
	Qt::WindowFlags flags,
	bool             reshowIfWasVisible )
{
	auto& registry = TcpBrowserInstanceRegistry::instance();
	registry.suspendHostForegroundRefresh();

	const bool wasVisible = isVisible();
	const QRect savedGeometry = geometry();
	hide();
	setWindowFlags( flags );
	if( reshowIfWasVisible && wasVisible ){
		show();
		if( savedGeometry.isValid() ){
			setGeometry( savedGeometry );
		}
	}

	registry.resumeHostForegroundRefresh();
}

void TurboMetaBotBrowserDialog::enterCompactMode()
{
	if( m_compactCollapsed || m_shuttingDown ){
		return;
	}

	tcpDiagTraceDialog( this, QStringLiteral( "compact.enter.begin" ) );

	if( !TcpBrowserInstanceRegistry::instance().liveDialogs().contains( this ) ){
		TcpBrowserInstanceRegistry::instance().registerDialog( this, m_isScriptBridgePrimary );
	}

	m_savedNormalGeometry = geometry();
	m_compactCollapsed = true;
	m_restoringWindowGeometry = true;

	setUpdatesEnabled( false );

	if( m_fullUiHost ){
		m_fullUiHost->hide();
	}
	if( m_gallery ){
		m_gallery->suspendLiveGalleryBinding();
	}
	if( m_compactHost ){
		updateCompactChrome();
		m_compactHost->show();
	}

	setWindowTitle( tr( "TurboMetaBot" ) );
	const bool hostActive = tcpIsHostApplicationForeground();
	m_compactTopmostForHost = hostActive;

	const QPoint compactOrigin = m_savedCompactGeometry.isValid() ?
		m_savedCompactGeometry.topLeft() :
		compactWindowScreenOrigin();

	auto& registry = TcpBrowserInstanceRegistry::instance();
	registry.suspendHostForegroundRefresh();

	const bool wasVisible = isVisible();
	hide();
#ifdef Q_OS_WIN
	// Runtime topmost uses SetWindowPos (rev 127); avoid Qt StaysOnTopHint during show.
	setWindowFlags( compactBrowserWindowFlags( false ) );
#else
	setWindowFlags( compactBrowserWindowFlags( hostActive ) );
#endif
	layout()->setContentsMargins(
		kTcpCompactChromeMargin,
		kTcpCompactChromeMargin,
		kTcpCompactChromeMargin,
		kTcpCompactChromeMargin );
	applyCompactGeometry();

	if( wasVisible ){
		showNormal();
#ifdef Q_OS_WIN
		if( hostActive ){
			applyCompactStayAboveHost( true );
		}
#endif
	}

	registry.resumeHostForegroundRefresh();

	raise();
	activateWindow();

	QTimer::singleShot( 0, this, [this, compactOrigin]() {
		finalizeCompactPlacement( compactOrigin );
	} );

	tcpDiagTraceDialog( this, QStringLiteral( "compact.enter.done" ) );

	TcpBrowserInstanceRegistry::instance().scheduleHostForegroundRefresh();
}

void TurboMetaBotBrowserDialog::exitCompactMode()
{
	if( !m_compactCollapsed ){
		return;
	}

	tcpDiagTraceDialog( this, QStringLiteral( "compact.exit.begin" ) );

	// Keep full-window placement separate from compact icon placement.
	const QRect restoreNormalGeometry = m_savedNormalGeometry;

	m_savedCompactGeometry = QRect( compactWindowScreenOrigin(), geometry().size() );
	m_compactCollapsed = false;
	m_compactTopmostForHost = false;
	m_restoringWindowGeometry = true;

	setUpdatesEnabled( false );

	if( m_compactHost ){
		m_compactHost->hide();
	}
	if( m_fullUiHost ){
		m_fullUiHost->show();
	}
	if( m_gallery ){
		m_gallery->resumeLiveGalleryBinding();
	}

	if( m_poseFilterTimer ){
		m_poseFilterTimer->stop();
	}
	if( m_gallery && !m_pendingPoseFilter.trimmed().isEmpty() ){
		const int scanned = m_gallery->getScannedPoseCount();
		const int bound = m_gallery->getBoundAssetCount();
		if( scanned > 0 && bound >= scanned ){
			applyPendingPoseFilter();
		}
	}

	setWindowTitle( fullWindowTitle() );

	auto& registry = TcpBrowserInstanceRegistry::instance();
	registry.suspendHostForegroundRefresh();

	const bool wasVisible = isVisible();
#ifdef Q_OS_WIN
	if( wasVisible ){
		applyCompactStayAboveHost( false );
	}
#endif

	hide();
	setWindowFlags( defaultBrowserWindowFlags() );

	layout()->setContentsMargins( 8, 8, 8, 8 );
	setMinimumSize( 0, 0 );
	setMaximumSize( QWIDGETSIZE_MAX, QWIDGETSIZE_MAX );

	if( restoreNormalGeometry.isValid() ){
		setGeometry( restoreNormalGeometry );
	} else {
		resize( kTcpBrowserDialogWidth, kTcpBrowserDialogHeight );
	}

	if( wasVisible ){
		showNormal();
	}

	registry.resumeHostForegroundRefresh();

	m_restoringWindowGeometry = false;

	setUpdatesEnabled( true );

	raise();
	activateWindow();

	if( m_gallery ){
		m_gallery->reflowGalleryLayout();
		m_gallery->scrollToBoundSelection();
		QTimer::singleShot( 0, m_gallery, [gallery = m_gallery]() {
			if( gallery ){
				gallery->scrollToBoundSelection();
			}
		} );
		if( DzAsset* asset = m_gallery->selectedBoundAsset() ){
			m_selectedAsset = asset;
			setStatusText(
				tr( "Selected: %1  (Load or double-click; right-click tile to convert)" )
					.arg( asset->getRelativeFilePath() ) );
		}
	}

	tcpDiagTraceDialog( this, QStringLiteral( "compact.exit.done" ) );
}

void TurboMetaBotBrowserDialog::forceHideForApplicationExit()
{
	m_compactCollapsed = false;
	m_compactTopmostForHost = false;

	if( m_compactHost ){
		m_compactHost->hide();
	}
	if( m_fullUiHost ){
		m_fullUiHost->hide();
	}

	setParent( nullptr );

#ifdef Q_OS_WIN
	if( isVisible() ){
		applyCompactStayAboveHost( false );
	}
#endif

	hide();
	setWindowFlag( Qt::WindowStaysOnTopHint, false );
	setWindowFlags( defaultBrowserWindowFlags() );
	setAttribute( Qt::WA_DontShowOnScreen, true );
	hide();
}

void TurboMetaBotBrowserDialog::dismissCompactModeForShutdown()
{
	if( !m_compactCollapsed ){
		return;
	}

	m_compactCollapsed = false;
	m_compactTopmostForHost = false;

	if( m_compactHost ){
		m_compactHost->hide();
	}
	if( m_fullUiHost ){
		m_fullUiHost->show();
	}
	if( m_gallery ){
		m_gallery->resumeLiveGalleryBinding();
	}

	setWindowTitle( fullWindowTitle() );

	auto& registry = TcpBrowserInstanceRegistry::instance();
	registry.suspendHostForegroundRefresh();

	const bool wasVisible = isVisible();
	const QPoint frameTopLeft = frameGeometry().topLeft();

#ifdef Q_OS_WIN
	if( wasVisible ){
		applyCompactStayAboveHost( false );
	}
#endif

	hide();
	setWindowFlags( defaultBrowserWindowFlags() );

	layout()->setContentsMargins( 8, 8, 8, 8 );
	setMinimumSize( 0, 0 );
	setMaximumSize( QWIDGETSIZE_MAX, QWIDGETSIZE_MAX );

	if( wasVisible ){
		show();
		move( frameTopLeft + ( geometry().topLeft() - frameGeometry().topLeft() ) );
	}

	registry.resumeHostForegroundRefresh();
}

void TurboMetaBotBrowserDialog::applyCompactGeometry()
{
	const bool showLabel = !instanceLabelText().isEmpty();
	const int labelHeight = showLabel ? kTcpCompactLabelStripHeight : 0;
	const int chromeWidth = kTcpCompactLogoOuterSize;
	const int chromeHeight = kTcpCompactLogoOuterSize + labelHeight;

	if( m_compactLogo ){
		m_compactLogo->setFixedSize( kTcpCompactLogoOuterSize, kTcpCompactLogoOuterSize );
	}

	setMinimumSize( chromeWidth, chromeHeight );
	setMaximumSize( chromeWidth, chromeHeight );
	resize( chromeWidth, chromeHeight );
}

QPoint TurboMetaBotBrowserDialog::compactWindowScreenOrigin()
{
#ifdef Q_OS_WIN
	if( isVisible() ){
		createWinId();
		const HWND hwnd = reinterpret_cast<HWND>( winId() );
		if( hwnd ){
			RECT rect{};
			if( GetWindowRect( hwnd, &rect ) ){
				return QPoint( rect.left, rect.top );
			}
		}
	}
#endif
	return frameGeometry().topLeft();
}

void TurboMetaBotBrowserDialog::applyCompactWindowScreenOrigin( const QPoint& screenOrigin )
{
#ifdef Q_OS_WIN
	createWinId();
	const HWND hwnd = reinterpret_cast<HWND>( winId() );
	if( hwnd ){
		SetWindowPos(
			hwnd,
			nullptr,
			screenOrigin.x(),
			screenOrigin.y(),
			0,
			0,
			SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE );
		return;
	}
#endif

	const QPoint frameToClient = geometry().topLeft() - frameGeometry().topLeft();
	move( screenOrigin + frameToClient );
}

void TurboMetaBotBrowserDialog::finalizeCompactPlacement( const QPoint& screenOrigin )
{
	if( m_shuttingDown || !m_compactCollapsed ){
		m_restoringWindowGeometry = false;
		setUpdatesEnabled( true );
		return;
	}

	applyCompactWindowScreenOrigin( screenOrigin );
	m_savedCompactGeometry = QRect( screenOrigin, geometry().size() );
	m_restoringWindowGeometry = false;
	setUpdatesEnabled( true );
}

void TurboMetaBotBrowserDialog::updateCompactChrome()
{
	const QString label = instanceLabelText();

	if( m_compactInstanceLabel ){
		if( label.isEmpty() ){
			m_compactInstanceLabel->hide();
		} else {
			QFont labelFont = m_compactInstanceLabel->font();
			labelFont.setPointSize( 11 );
			labelFont.setBold( true );
			m_compactInstanceLabel->setFont( labelFont );

			const QFontMetrics metrics( labelFont );
			m_compactInstanceLabel->setText(
				metrics.elidedText( label, Qt::ElideRight, kTcpCompactLogoOuterSize ) );
			m_compactInstanceLabel->setToolTip( label );
			m_compactInstanceLabel->show();
		}
	}

	if( m_compactCollapsed ){
		applyCompactGeometry();
	}
}

QString TurboMetaBotBrowserDialog::fullWindowTitle() const
{
	const QString label = instanceLabelText();
	if( !label.isEmpty() ){
		return tr( "%1 — TurboMetaBot Metadata Browser" ).arg( label );
	}
	return tr( "TurboMetaBot Metadata Browser" );
}

QString TurboMetaBotBrowserDialog::instanceLabelText() const
{
	if( m_instanceLabelEdit ){
		const QString custom = m_instanceLabelEdit->text().trimmed();
		if( !custom.isEmpty() ){
			return custom;
		}
	}

	if( m_instanceNumber > 0 &&
		TcpBrowserInstanceRegistry::instance().isMultiInstanceMode() ){
		return tr( "Instance %1" ).arg( m_instanceNumber );
	}

	return QString();
}

void TurboMetaBotBrowserDialog::assignInstanceNumber( int instanceNumber )
{
	if( m_instanceNumber > 0 && instanceNumber == 0 && m_instanceLabelEdit ){
		const QString current = m_instanceLabelEdit->text().trimmed();
		if( current == tr( "Instance %1" ).arg( m_instanceNumber ) ){
			m_instanceLabelEdit->clear();
		}
	}

	m_instanceNumber = instanceNumber;

	if( instanceNumber > 0 && m_instanceLabelEdit &&
		m_instanceLabelEdit->text().trimmed().isEmpty() ){
		m_instanceLabelEdit->setText( tr( "Instance %1" ).arg( instanceNumber ) );
	}

	updateInstancePresentation();
}

void TurboMetaBotBrowserDialog::onInstanceLabelChanged( const QString& /*text*/ )
{
	updateInstancePresentation();
}

void TurboMetaBotBrowserDialog::updateInstancePresentation()
{
	if( !m_compactCollapsed ){
		setWindowTitle( fullWindowTitle() );
	}
	updateCompactChrome();
}

void TurboMetaBotBrowserDialog::suspendBackgroundGallery()
{
	tcpDiagTraceDialog( this, QStringLiteral( "peerScan.suspend" ) );
	if( m_gallery ){
		m_gallery->suspendLiveGalleryBinding();
	}
}

void TurboMetaBotBrowserDialog::resumeBackgroundGallery()
{
	tcpDiagTraceDialog( this, QStringLiteral( "peerScan.resume" ) );
	if( m_gallery ){
		m_gallery->resumeLiveGalleryBinding();
	}
}

void TurboMetaBotBrowserDialog::onSpawnInstanceClicked()
{
	if( m_shuttingDown ){
		return;
	}

	auto& registry = TcpBrowserInstanceRegistry::instance();
	if( !registry.isMultiInstanceMode() ){
		registry.enterMultiInstanceMode();
	}

	const int spawnNumber = registry.allocateSpawnInstanceNumber();
	auto* spawned = new TurboMetaBotBrowserDialog(
		resolveDazMainWindowWidget(),
		false );
	spawned->assignInstanceNumber( spawnNumber );
	spawned->setFigureListConfigPath( m_figureListConfigPath );

	const QStringList spawnCategoryPaths = !m_categoryPaths.isEmpty() ?
		m_categoryPaths :
		registry.cachedCategoryPaths();
	if( !spawnCategoryPaths.isEmpty() ){
		tcpDiagTraceDialog(
			this,
			QStringLiteral( "spawn.importCategoryPaths" ),
			QStringLiteral( "paths=%1" ).arg( spawnCategoryPaths.size() ) );
		spawned->importCategoryPaths( spawnCategoryPaths );
	}

	spawned->showBrowser();
	registry.refreshInstancePresentation();
}

void TurboMetaBotBrowserDialog::changeEvent( QEvent* event )
{
#ifndef Q_OS_WIN
	if( event->type() == QEvent::WindowStateChange && !m_shuttingDown && !m_compactCollapsed ){
		if( windowState() & Qt::WindowMinimized ){
			QTimer::singleShot( 0, this, [this]() {
				if( m_shuttingDown ){
					return;
				}
				showNormal();
				enterCompactMode();
			} );
		}
	}
#endif

	QDialog::changeEvent( event );
}

#if defined( Q_OS_WIN )
bool TurboMetaBotBrowserDialog::nativeEvent(
	const QByteArray& eventType,
	void*             message,
	qintptr*          result )
{
	if( eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG" ){
		auto* msg = static_cast<MSG*>( message );
		if( msg->message == WM_SYSCOMMAND && !m_shuttingDown && !m_compactCollapsed ){
			const WPARAM command = msg->wParam & 0xFFF0;
			if( command == SC_MINIMIZE ){
				// Enter compact mode instead of taskbar minimize — prevents the OS minimize
				// animation from fighting showNormal()+enterCompactMode() (rev 130).
				QTimer::singleShot( 0, this, [this]() {
					if( !m_shuttingDown && !m_compactCollapsed ){
						enterCompactMode();
					}
				} );
				if( result ){
					*result = 0;
				}
				return true;
			}
		}
	}

	return QDialog::nativeEvent( eventType, message, result );
}
#endif

void TurboMetaBotBrowserDialog::captureSavedWindowGeometry()
{
	if( m_suppressedForMainMinimize || m_restoringWindowGeometry ){
		return;
	}

	if( m_compactCollapsed ){
		m_savedCompactGeometry = QRect( compactWindowScreenOrigin(), geometry().size() );
	} else if( isVisible() ){
		m_savedNormalGeometry = geometry();
	}
}

void TurboMetaBotBrowserDialog::moveEvent( QMoveEvent* event )
{
	captureSavedWindowGeometry();
	QDialog::moveEvent( event );
}

void TurboMetaBotBrowserDialog::resizeEvent( QResizeEvent* event )
{
	captureSavedWindowGeometry();
	QDialog::resizeEvent( event );
	if( m_gallery ){
		m_gallery->reflowGalleryLayout();
	}
}

QSize TurboMetaBotBrowserDialog::minimumSizeHint() const
{
	return QSize( kTcpMinBrowserDialogWidth, kTcpMinBrowserDialogHeight );
}

void TurboMetaBotBrowserDialog::bringBrowserToFront()
{
	if( isMinimized() ){
		showNormal();
	}
	show();
	raise();
	activateWindow();
	if( !m_compactCollapsed && m_gallery ){
		m_gallery->reflowGalleryLayout();
	}
}

void TurboMetaBotBrowserDialog::passFocusToDazMainWindow()
{
	clearFocus();
	lower();
	if( QWidget* mainWin = resolveDazMainWindowWidget() ){
		mainWin->raise();
		mainWin->activateWindow();
	}
}

void TurboMetaBotBrowserDialog::showBrowser()
{
	if( !TcpBrowserInstanceRegistry::instance().liveDialogs().contains( this ) ){
		TcpBrowserInstanceRegistry::instance().registerDialog( this, m_isScriptBridgePrimary );
	}
	if( m_compactCollapsed ){
		exitCompactMode();
	}
	if( m_figureListConfigPath.isEmpty() ){
		reloadFigureListFromConfig();
	}
	if( !m_savedNormalGeometry.isValid() ){
		resize( kTcpBrowserDialogWidth, kTcpBrowserDialogHeight );
	}
	bringBrowserToFront();
	scheduleCategoryLoadIfNeeded();
}

void TurboMetaBotBrowserDialog::showEvent( QShowEvent* event )
{
	QDialog::showEvent( event );

	captureSavedWindowGeometry();

	if( !m_convertHotkeyFilterInstalled ){
		if( QCoreApplication* app = QCoreApplication::instance() ){
			app->installEventFilter( this );
			m_convertHotkeyFilterInstalled = true;
		}
	}
}

void TurboMetaBotBrowserDialog::hideEvent( QHideEvent* event )
{
	if( m_convertHotkeyFilterInstalled ){
		if( QCoreApplication* app = QCoreApplication::instance() ){
			app->removeEventFilter( this );
		}
		m_convertHotkeyFilterInstalled = false;
	}

	QDialog::hideEvent( event );
}

bool TurboMetaBotBrowserDialog::eventFilter( QObject* watched, QEvent* event )
{
	if( ( watched == m_compactLogo || watched == m_compactHost ) &&
		event->type() == QEvent::MouseButtonRelease ){
		const auto* mouseEvent = static_cast<const QMouseEvent*>( event );
		if( mouseEvent->button() == Qt::LeftButton ){
			exitCompactMode();
			return true;
		}
	}

	Q_UNUSED( watched );

	if( m_shuttingDown || !isVisible() || !isActiveWindow() ){
		return QDialog::eventFilter( watched, event );
	}

	if( event->type() != QEvent::KeyPress && event->type() != QEvent::ShortcutOverride ){
		return QDialog::eventFilter( watched, event );
	}

	const auto* keyEvent = static_cast<QKeyEvent*>( event );
	const bool convertChord =
		keyEvent->key() == Qt::Key_P &&
		keyEvent->modifiers().testFlag( Qt::ControlModifier ) &&
		keyEvent->modifiers().testFlag( Qt::AltModifier ) &&
		!keyEvent->modifiers().testFlag( Qt::ShiftModifier );

	if( !convertChord ){
		return QDialog::eventFilter( watched, event );
	}

	if( event->type() == QEvent::ShortcutOverride ){
		event->accept();
		return true;
	}

	convertAndApplySelectedPose();
	return true;
}

void TurboMetaBotBrowserDialog::scheduleCategoryLoadIfNeeded()
{
	if( m_shuttingDown || !m_categoryPaths.isEmpty() || m_categoriesLoadPending ){
		return;
	}

	auto& registry = TcpBrowserInstanceRegistry::instance();
	if( registry.hasCachedCategoryPaths() ){
		tcpDiagTraceDialog(
			this,
			QStringLiteral( "category.load.cacheHit" ),
			QStringLiteral( "paths=%1" ).arg( registry.cachedCategoryPaths().size() ) );
		importCategoryPaths( registry.cachedCategoryPaths() );
		return;
	}

	m_categoriesLoadPending = true;
	setStatusText( tr( "Loading categories..." ) );

	QTimer::singleShot( 0, this, [this]() {
		if( m_shuttingDown ){
			m_categoriesLoadPending = false;
			return;
		}
		loadCategoriesFromAssetMgr();
		m_categoriesLoadPending = false;
	} );
}

void TurboMetaBotBrowserDialog::hideBrowser()
{
	hide();
}

bool TurboMetaBotBrowserDialog::bindSearchContainer( QObject* container )
{
	if( !m_gallery ){
		return false;
	}
	return m_gallery->bindSearchContainer( container );
}

void TurboMetaBotBrowserDialog::clearGallery()
{
	m_selectedAsset = nullptr;
	if( m_gallery ){
		m_gallery->clearGallery();
	}
}

bool TurboMetaBotBrowserDialog::setItemsPerPage( int itemsPerPage )
{
	if( !m_gallery ){
		return false;
	}
	return m_gallery->setItemsPerPage( itemsPerPage );
}

int TurboMetaBotBrowserDialog::getItemsPerPage() const
{
	if( !m_gallery ){
		return 0;
	}
	return m_gallery->getItemsPerPage();
}

int TurboMetaBotBrowserDialog::getBoundAssetCount() const
{
	if( !m_gallery ){
		return 0;
	}
	return m_gallery->getBoundAssetCount();
}

int TurboMetaBotBrowserDialog::getModelRowCount() const
{
	if( !m_gallery ){
		return 0;
	}
	return m_gallery->getModelRowCount();
}

int TurboMetaBotBrowserDialog::getPluginApiRevision() const
{
	return 159;
}

int TurboMetaBotBrowserDialog::productApiRevision()
{
	return 159;
}

void TurboMetaBotBrowserDialog::setDiagnosticTraceEnabled( bool enabled )
{
	tcpDiagTraceSetEnabled( enabled );
}

bool TurboMetaBotBrowserDialog::diagnosticTraceEnabled()
{
	return tcpDiagTraceIsEnabled();
}

void TurboMetaBotBrowserDialog::setCmsDatabaseOverride(
	const QString& host,
	int port,
	const QString& database,
	const QString& user,
	const QString& password,
	const QString& connectOptions )
{
	tcpSetCmsDatabaseOverride( host, port, database, user, password, connectOptions );
}

void TurboMetaBotBrowserDialog::applyCmsDatabaseOverride(
	const QString& host,
	int port,
	const QString& database,
	const QString& user,
	const QString& password,
	const QString& connectOptions )
{
	setCmsDatabaseOverride( host, port, database, user, password, connectOptions );
}

bool TurboMetaBotBrowserDialog::focusPrimaryBrowserIfOpen()
{
	return TcpBrowserInstanceRegistry::instance().focusFirstLiveBrowser();
}

bool TurboMetaBotBrowserDialog::launchPrimaryBrowser(
	const QString& figureListConfigPath )
{
	if( focusPrimaryBrowserIfOpen() ){
		return true;
	}

	auto* browser = new TurboMetaBotBrowserDialog( nullptr, false );
	return browser->openPrimaryBrowser( figureListConfigPath );
}

bool TurboMetaBotBrowserDialog::openPrimaryBrowser(
	const QString& figureListConfigPath )
{
	if( m_shuttingDown ){
		return false;
	}

	if( focusPrimaryBrowserIfOpen() ){
		// Script fallback may construct a throwaway dialog before calling this.
		if( !isVisible() && !m_compactCollapsed ){
			shutdownBrowserWindow();
		}
		return true;
	}

	const QString path = figureListConfigPath.trimmed();
	if( !path.isEmpty() ){
		setFigureListConfigPath( path );
	}
	showBrowser();
	return true;
}

bool TurboMetaBotBrowserDialog::isActiveBrowserInstance() const
{
	return isVisible() || m_compactCollapsed || m_suppressedForMainMinimize;
}

QString TurboMetaBotBrowserDialog::diagnosticTraceContext() const
{
	const QString galleryCtx = m_gallery ?
		m_gallery->diagnosticTraceContext() :
		QStringLiteral( "gallery=null" );
	return QStringLiteral(
		"dlg=%1 inst=%2 compact=%3 scanActive=%4 scriptPrimary=%5 registryLive=%6 multi=%7 | %8" )
		.arg( quintptr( this ), 0, 16 )
		.arg( m_instanceNumber )
		.arg( m_compactCollapsed ? QStringLiteral( "yes" ) : QStringLiteral( "no" ) )
		.arg( m_categoryScanInProgress ? QStringLiteral( "yes" ) : QStringLiteral( "no" ) )
		.arg( m_isScriptBridgePrimary ? QStringLiteral( "yes" ) : QStringLiteral( "no" ) )
		.arg( TcpBrowserInstanceRegistry::instance().liveCount() )
		.arg( TcpBrowserInstanceRegistry::instance().isMultiInstanceMode() ?
			QStringLiteral( "yes" ) : QStringLiteral( "no" ) )
		.arg( galleryCtx );
}

void TurboMetaBotBrowserDialog::setStatusText( const QString& text )
{
	if( m_statusLabel ){
		m_statusLabel->setText( text );
	}
}

void TurboMetaBotBrowserDialog::appendLog( const QString& line )
{
	if( m_logView ){
		m_logView->appendPlainText( line );
	}
	if( dzApp ){
		dzApp->log(
			QStringLiteral( "[PoseBrowser] %1" ).arg( line ),
			QStringLiteral( "TurboMetaBot" ) );
	}
}

void TurboMetaBotBrowserDialog::clearLog()
{
	if( m_logView ){
		m_logView->clear();
	}
}

bool TurboMetaBotBrowserDialog::writeCmsDatabaseSchemaProbe( const QString& outputFilePath )
{
	DzAssetMgr* assetMgr = dzApp ? dzApp->getAssetMgr() : nullptr;
	QString error;
	const bool ok = runCmsDatabaseSchemaProbe( assetMgr, outputFilePath, &error );
	if( ok ){
		appendLog(
			QStringLiteral(
				"CMS DB schema probe OK — see log category TurboMetaBot [probe] or your output path." ) );
	} else {
		appendLog(
			QStringLiteral( "CMS DB schema probe failed: %1" )
				.arg( error.isEmpty() ? QStringLiteral( "(unknown)" ) : error ) );
	}
	return ok;
}

void TurboMetaBotBrowserDialog::clearCategoryTree()
{
	m_categoryPaths.clear();
	m_selectedCategoryPath.clear();
	if( m_categoryModel ){
		m_categoryModel->clear();
	}
}

void TurboMetaBotBrowserDialog::addCategoryPath( const QString& path )
{
	const QString normalized = path.trimmed();
	if( normalized.isEmpty() || m_categoryPaths.contains( normalized ) ){
		return;
	}
	m_categoryPaths.append( normalized );
	sortStoredCategoryPaths();
	rebuildCategoryTree();
}

void TurboMetaBotBrowserDialog::addCategoryPaths( const QStringList& paths )
{
	for( const QString& path : paths ){
		const QString normalized = path.trimmed();
		if( !normalized.isEmpty() && !m_categoryPaths.contains( normalized ) ){
			m_categoryPaths.append( normalized );
		}
	}
	sortStoredCategoryPaths();
	rebuildCategoryTree();
}

void TurboMetaBotBrowserDialog::sortStoredCategoryPaths()
{
	sortCategoryPathsAlphaNumeric( m_categoryPaths );
}

QStringList TurboMetaBotBrowserDialog::getCategoryPaths() const
{
	return m_categoryPaths;
}

QString TurboMetaBotBrowserDialog::getSelectedCategoryPath() const
{
	return m_selectedCategoryPath;
}

bool TurboMetaBotBrowserDialog::getIncludeSubcategories() const
{
	return m_chkSubcats && m_chkSubcats->isChecked();
}

int TurboMetaBotBrowserDialog::getFigureFilterMode() const
{
	if( !m_figureFilterGroup ){
		return TcpFigureFilter::SelectedFigure;
	}
	return m_figureFilterGroup->checkedId();
}

bool TurboMetaBotBrowserDialog::getMatchFigureFilter() const
{
	return getFigureFilterMode() != TcpFigureFilter::None;
}

void TurboMetaBotBrowserDialog::setFigureListConfigPath( const QString& path )
{
	const QString trimmed = path.trimmed();
	const QString beside = TcpFigureFilter::configPathBesideLauncher( trimmed );
	m_figureListConfigPath = beside.isEmpty() ? trimmed : beside;
	reloadFigureListFromConfig();
}

QString TurboMetaBotBrowserDialog::getFigureListConfigPath() const
{
	return m_figureListConfigPath;
}

void TurboMetaBotBrowserDialog::setDeveloperMode( bool enabled )
{
#if !TCP_RELEASE_BUILD
	if( m_probePanel ){
		m_probePanel->setVisible( enabled );
	}
	if( m_btnToggleLog ){
		m_btnToggleLog->setVisible( enabled );
	}
	if( m_logView ){
		m_logView->setVisible( enabled && m_logExpanded );
	}
	if( enabled && m_btnToggleLog ){
		m_btnToggleLog->setChecked( m_logExpanded );
		m_btnToggleLog->setArrowType(
			m_logExpanded ? Qt::DownArrow : Qt::RightArrow );
	}
#else
	Q_UNUSED( enabled );
#endif
}

bool TurboMetaBotBrowserDialog::applySelectedPose()
{
	if( !m_selectedAsset ){
		setStatusText( tr( "No pose selected. Click a tile first." ) );
		return false;
	}

	DzScene* scene = dzScene;
	if( !scene || !scene->getPrimarySelection() ){
		setStatusText( tr( "Select a figure in the Scene pane first." ) );
		return false;
	}

	DzContentMgr* contentMgr = dzApp->getContentMgr();
	if( !contentMgr ){
		setStatusText( tr( "ContentMgr unavailable." ) );
		return false;
	}

	const QString relPath = m_selectedAsset->getRelativeFilePath();
	if( relPath.isEmpty() ){
		setStatusText( tr( "Selected asset has no relative path." ) );
		return false;
	}

	DzAssetMgr* assetMgr = dzApp->getAssetMgr();
	const QString openPath = resolvePoseOpenPath( m_selectedAsset, contentMgr, assetMgr );

	passFocusToDazMainWindow();

	bool ok = contentMgr->loadAsset( DzAssetPtr( m_selectedAsset ), true );
	if( !ok && !openPath.isEmpty() ){
		ok = contentMgr->openFile( openPath, true );
	}
	if( !ok && openPath != relPath ){
		ok = contentMgr->openFile( relPath, true );
	}

	if( ok ){
		setStatusText( tr( "Applied: %1" ).arg( relPath ) );
	} else {
		setStatusText( tr( "Could not open: %1" ).arg( relPath ) );
	}

	return ok;
}

bool TurboMetaBotBrowserDialog::showSelectedAssetInContentLibrary()
{
	if( !m_selectedAsset ){
		setStatusText( tr( "Select an asset first." ) );
		return false;
	}

	const QString relPath = m_selectedAsset->getRelativeFilePath();
	QString browseError;
	if( !browseAssetInContentLibrary( m_selectedAsset, &browseError ) ){
		setStatusText( browseError.isEmpty() ?
			tr( "Could not show asset in Content Library." ) :
			browseError );
		appendLog( tr( "Content Library browse failed: %1" ).arg( browseError ) );
		return false;
	}

	setStatusText( tr( "Content Library: %1" ).arg( relPath ) );
	appendLog( tr( "Content Library browseToAsset: %1" ).arg( relPath ) );
	return true;
}

bool TurboMetaBotBrowserDialog::convertAndApplySelectedPose()
{
	if( !m_selectedAsset ){
		setStatusText( tr( "No pose selected. Click a tile first." ) );
		return false;
	}

	DzScene* scene = dzScene;
	if( !scene || !scene->getPrimarySelection() ){
		setStatusText( tr( "Select a figure in the Scene pane first." ) );
		return false;
	}

	const QString relPath = m_selectedAsset->getRelativeFilePath();
	if( relPath.isEmpty() ){
		setStatusText( tr( "Selected asset has no relative path." ) );
		return false;
	}

	QString syncError;
	if( !syncPoseConvertorCmsSelection( m_selectedAsset, &syncError ) ){
		setStatusText( syncError.isEmpty() ?
			tr( "Could not register pose with Content Library for conversion." ) :
			syncError );
		appendLog( tr( "Convert sync failed: %1" ).arg( syncError ) );
		return false;
	}

	appendLog( tr(
		"Convert sync: Content Library browseToAsset (folder may change)." ) );

	passFocusToDazMainWindow();

	QString convertError;
	const bool convertOk = triggerPoseConvertorMergeSelected( &convertError );

	if( !convertOk ){
		setStatusText( convertError.isEmpty() ?
			tr( "Pose Convertor failed for: %1" ).arg( relPath ) : convertError );
		appendLog( tr( "Convert trigger failed: %1" ).arg( convertError ) );
		return false;
	}

	setStatusText( tr( "Convert && apply: %1" ).arg( relPath ) );
	appendLog( tr( "Pose Convertor merge triggered for %1" ).arg( relPath ) );
	return true;
}

int TurboMetaBotBrowserDialog::bindCategoryPathSubset( const QString& categoryPath, int maxAssets )
{
	if( !m_gallery ){
		return -1;
	}
	return m_gallery->bindCategoryPathSubset( categoryPath, maxAssets );
}

int TurboMetaBotBrowserDialog::bindPoseRelPaths( const QStringList& relPaths )
{
	if( !m_gallery ){
		return -1;
	}
	return m_gallery->bindPoseRelPaths( relPaths );
}

void TurboMetaBotBrowserDialog::closeEvent( QCloseEvent* event )
{
	if( TcpBrowserInstanceRegistry::instance().isApplicationShuttingDown() ){
		event->accept();
		return;
	}

	requestBrowserClose();
	event->ignore();
}

void TurboMetaBotBrowserDialog::requestBrowserClose()
{
	if( m_shuttingDown ){
		return;
	}

	if( m_isScriptBridgePrimary ){
		emit browserClosing();
	}

	shutdownBrowserWindow();
}

void TurboMetaBotBrowserDialog::onGalleryClicked( DzAsset* asset )
{
	m_selectedAsset = asset;
	emit clicked( asset );

	if( asset ){
		setStatusText(
			tr( "Selected: %1  (Load or double-click; right-click tile to convert)" )
				.arg( asset->getRelativeFilePath() ) );
	}
}

void TurboMetaBotBrowserDialog::onGalleryDoubleClicked( DzAsset* asset )
{
	m_selectedAsset = asset;
	emit doubleClicked( asset );
	applySelectedPose();
}

void TurboMetaBotBrowserDialog::onApplyClicked()
{
	applySelectedPose();
}

void TurboMetaBotBrowserDialog::onGalleryConvertRequested( DzAsset* asset )
{
	m_selectedAsset = asset;
	if( asset ){
		setStatusText(
			tr( "Selected: %1" ).arg( asset->getRelativeFilePath() ) );
	}
	convertAndApplySelectedPose();
}

void TurboMetaBotBrowserDialog::onGalleryShowInContentLibraryRequested( DzAsset* asset )
{
	m_selectedAsset = asset;
	if( asset ){
		setStatusText(
			tr( "Selected: %1" ).arg( asset->getRelativeFilePath() ) );
	}
	showSelectedAssetInContentLibrary();
}

void TurboMetaBotBrowserDialog::onCloseClicked()
{
	requestBrowserClose();
}

void TurboMetaBotBrowserDialog::onMinimizeClicked()
{
	enterCompactMode();
}

void TurboMetaBotBrowserDialog::unwireExternalCallbacks()
{
	if( !m_isScriptBridgePrimary ){
		return;
	}

	if( !dzApp ){
		return;
	}

	DzCallBackMgr* cbMgr = dzApp->getCallBackMgr();
	if( !cbMgr ){
		return;
	}

	const QStringList names = {
		QStringLiteral( "TC_PB_CxxFind" ),
		QStringLiteral( "TC_PB_CxxScan" ),
		QStringLiteral( "TC_PGP_ProbeType" ),
		QStringLiteral( "TC_PGP_ProbeBind" ),
		QStringLiteral( "TC_PGP_ProbeWire" ),
		QStringLiteral( "TC_PGP_BrowserClose" ),
		QStringLiteral( "TC_PGP_Click" ),
		QStringLiteral( "TC_PGP_DClick" ),
		QStringLiteral( "TC_PB_PluginFindCats" ),
		QStringLiteral( "TC_PB_PluginScanCat" ),
		QStringLiteral( "TC_PB_PluginClose" ),
		QStringLiteral( "TC_PB_PluginClick" ),
		QStringLiteral( "TC_PB_PluginDblClick" )
	};

	for( const QString& name : names ){
		if( DzCallBack* cb = cbMgr->getCallBack( name ) ){
			cb->clearConnection();
		}
		cbMgr->deleteCallBack( name );
	}

	cbMgr->deleteCallBackGroup( QStringLiteral( "TurboMetaBotBrowser" ) );
	cbMgr->deleteCallBackGroup( QStringLiteral( "TurboMetaBotPluginGalleryProbe" ) );
}

void TurboMetaBotBrowserDialog::prepareForApplicationShutdown()
{
	shutdownBrowserWindow();
}

void TurboMetaBotBrowserDialog::shutdownBrowserWindow()
{
	if( m_shuttingDown ){
		return;
	}
	m_shuttingDown = true;
	m_categoriesLoadPending = false;

	tcpDiagTraceDialog( this, QStringLiteral( "shutdown.begin" ) );

	if( m_poseFilterTimer ){
		m_poseFilterTimer->stop();
	}

	if( m_categoryScanInProgress ){
		m_categoryScanInProgress = false;
		TcpBrowserInstanceRegistry::instance().endGalleryScan( this );
	}

	const bool appShuttingDown =
		TcpBrowserInstanceRegistry::instance().isApplicationShuttingDown();

	if( appShuttingDown ){
		forceHideForApplicationExit();
	} else {
		dismissCompactModeForShutdown();
	}

	if( m_convertHotkeyFilterInstalled ){
		if( QCoreApplication* app = QCoreApplication::instance() ){
			app->removeEventFilter( this );
		}
		m_convertHotkeyFilterInstalled = false;
	}

	// Native cleanup only — do not emit browserClosing() here; probe/pose scripts may
	// already have cleared App.* namespaces during layout save.
	unwireExternalCallbacks();

	m_selectedAsset = nullptr;
	if( m_gallery ){
		m_gallery->clearGalleryForShutdown( appShuttingDown );
	}

	hide();
	if( appShuttingDown ){
		setAttribute( Qt::WA_DontShowOnScreen, true );
	}

	TcpBrowserInstanceRegistry::instance().unregisterDialog( this );

	if( !appShuttingDown ){
		setParent( nullptr );
		deleteLater();
	}

	tcpDiagTraceDialog( this, QStringLiteral( "shutdown.done" ) );
}

void TurboMetaBotBrowserDialog::loadCategoriesFromAssetMgr()
{
	tcpDiagTraceDialog( this, QStringLiteral( "category.load.assetMgr.begin" ) );

	const int count = populateCategoriesFromAssetMgr();
	if( count > 0 ){
		TcpBrowserInstanceRegistry::instance().storeCategoryPaths( m_categoryPaths );
		setStatusText(
			tr( "Loaded %1 categories — pick one, then Scan Category." ).arg( count ) );
	} else {
		setStatusText( tr( "No categories found under Default in CMS data." ) );
	}

	tcpDiagTraceDialog(
		this,
		QStringLiteral( "category.load.assetMgr.done" ),
		QStringLiteral( "paths=%1" ).arg( count ) );

	// Script callback: sync App.__TurboMetaBotPB state only (no tree rebuild in plugin mode).
	emit findCategoriesRequested();
}

void TurboMetaBotBrowserDialog::importCategoryPaths( const QStringList& paths )
{
	if( m_shuttingDown || paths.isEmpty() ){
		return;
	}

	tcpDiagTraceDialog(
		this,
		QStringLiteral( "category.import.begin" ),
		QStringLiteral( "paths=%1" ).arg( paths.size() ) );

	m_categoryPaths.clear();
	m_selectedCategoryPath.clear();
	addCategoryPaths( paths );

	if( m_categoryPaths.isEmpty() ){
		setStatusText( tr( "No categories found under Default in CMS data." ) );
	} else {
		setStatusText(
			tr( "Loaded %1 categories — pick one, then Scan Category." )
				.arg( m_categoryPaths.size() ) );
	}

	tcpDiagTraceDialog(
		this,
		QStringLiteral( "category.import.done" ),
		QStringLiteral( "paths=%1" ).arg( m_categoryPaths.size() ) );
}

void TurboMetaBotBrowserDialog::beginCategoryScanScope()
{
	tcpDiagTraceDialog( this, QStringLiteral( "scan.scope.begin" ) );
	m_categoryScanInProgress = true;
	TcpBrowserInstanceRegistry::instance().beginGalleryScan( this );
	tcpDiagTraceDialog( this, QStringLiteral( "scan.scope.begin.done" ) );
}

void TurboMetaBotBrowserDialog::endCategoryScanScope()
{
	tcpDiagTraceDialog( this, QStringLiteral( "scan.scope.end.begin" ) );
	TcpBrowserInstanceRegistry::instance().endGalleryScan( this );
	m_categoryScanInProgress = false;
	tcpDiagTraceDialog( this, QStringLiteral( "scan.scope.end.done" ) );
}

void TurboMetaBotBrowserDialog::completeCategoryScanAfterBind(
	int  bound,
	bool filterActive )
{
	tcpDiagTraceDialog(
		this,
		QStringLiteral( "scan.complete.deferred.begin" ),
		QStringLiteral( "bound=%1" ).arg( bound ) );

	tcpDiagTraceDialog( this, QStringLiteral( "scan.ui.deactivate.begin" ) );
	setScanUiActive( false );
	tcpDiagTraceDialog( this, QStringLiteral( "scan.ui.deactivate.done" ) );

	if( bound == -2 ){
		appendLog( tr( "[scan] aborted: selected-figure filter on but no scene selection" ) );
		setStatusText(
			tr( "Select a figure in the Scene pane first (compat filter is on)." ) );
	} else if( bound > 0 ){
		const QString filterNote = filterActive ?
			tr( " (figure filter on)" ) : QString();
		setStatusText(
			tr( "Scan complete — %1 duf files bound%2." ).arg( bound ).arg( filterNote ) );
		appendLog(
			tr( "bindCategoryPathScan: %1 DUF assets from %2%3" )
				.arg( bound )
				.arg( m_selectedCategoryPath )
				.arg( filterActive ? tr( " [filtered]" ) : QString() ) );
		m_lastBoundCategoryPath = m_selectedCategoryPath;
		m_lastScanIncludeSubcats = getIncludeSubcategories();
		m_lastScanFigureFilterMode = getFigureFilterMode();
		m_lastScanListCompatIds = getCheckedFigureListIds();
		m_lastScanSelectedCompatIds = m_gallery ?
			m_gallery->selectedFigureCompatIdsForScan() :
			QList<qint64>();
		tcpDiagTraceDialog( this, QStringLiteral( "scan.complete.beforeModelRows" ) );
		appendLog(
			tr( "[scan] complete: bound=%1 cached=%2 modelRows=%3" )
				.arg( bound )
				.arg( m_gallery ? m_gallery->getScannedPoseCount() : 0 )
				.arg( m_gallery ? m_gallery->getModelRowCount() : 0 ) );
	} else if( bound == 0 ){
		const QString filterNote = filterActive ?
			tr( " (none matched figure filter)" ) : QString();
		appendLog(
			tr( "[scan] complete: no assets matched in %1%2" )
				.arg( m_selectedCategoryPath )
				.arg( filterActive ? tr( " [filtered]" ) : QString() ) );
		setStatusText(
			tr( "Scan complete — no assets found%1 in: %2" )
				.arg( filterNote )
				.arg( m_selectedCategoryPath ) );
	} else {
		appendLog(
			tr( "[scan] failed: could not resolve category %1" )
				.arg( m_selectedCategoryPath ) );
		setStatusText(
			tr( "Scan failed — could not resolve category: %1" )
				.arg( m_selectedCategoryPath ) );
	}

	if( bound < 0 && bound != -2 ){
		emit scanCategoryRequested();
	}

	tcpDiagTraceDialog( this, QStringLiteral( "scan.complete.beforePeerResume" ) );
	endCategoryScanScope();

	if( m_gallery ){
		m_gallery->setGalleryListUpdatesEnabled( true );
		if( bound >= 0 ){
			const int boundCount = bound;
			QTimer::singleShot( 0, this, [this, boundCount]() {
				if( m_shuttingDown || !m_gallery ){
					return;
				}
				if( boundCount > 0 ){
					m_gallery->reflowGalleryLayout();
					tcpDiagTraceDialog(
						this,
						QStringLiteral( "scan.complete.reflow.done" ),
						QStringLiteral( "bound=%1" ).arg( boundCount ) );
				}
			} );
		}
	}

	tcpDiagTraceDialog(
		this,
		QStringLiteral( "scan.complete.deferred.done" ),
		QStringLiteral( "bound=%1" ).arg( bound ) );
}

void TurboMetaBotBrowserDialog::clearPoseFilterField()
{
	if( m_poseFilterTimer ){
		m_poseFilterTimer->stop();
	}
	m_pendingPoseFilter.clear();
	if( m_poseFilter ){
		m_poseFilter->blockSignals( true );
		m_poseFilter->clear();
		m_poseFilter->blockSignals( false );
	}
}

void TurboMetaBotBrowserDialog::prepareForCategoryScan( bool leaveGalleryQuiesced )
{
	tcpDiagTraceDialog( this, QStringLiteral( "scan.prep.begin" ) );
	const int priorCached = m_gallery ? m_gallery->getScannedPoseCount() : 0;
	const int priorBound = m_gallery ? m_gallery->getBoundAssetCount() : 0;
	appendLog(
		tr( "[scan] prep: clearing prior gallery (cached=%1, bound=%2)" )
			.arg( priorCached )
			.arg( priorBound ) );

	clearPoseFilterField();

	m_selectedAsset = nullptr;
	if( m_gallery ){
		m_gallery->prepareForCategoryScan( leaveGalleryQuiesced );
	}

	appendLog( tr( "[scan] prep: gallery memory released" ) );
	tcpDiagTraceDialog( this, QStringLiteral( "scan.prep.done" ) );
}

bool TurboMetaBotBrowserDialog::canResortExistingCategoryScan() const
{
	if( !m_gallery || m_gallery->getScannedPoseCount() <= 0 ){
		return false;
	}
	if( m_lastBoundCategoryPath != m_selectedCategoryPath ){
		return false;
	}
	if( getIncludeSubcategories() != m_lastScanIncludeSubcats ){
		return false;
	}
	const int filterMode = getFigureFilterMode();
	if( filterMode != m_lastScanFigureFilterMode ){
		return false;
	}
	if( filterMode == TcpFigureFilter::FigureList &&
		getCheckedFigureListIds() != m_lastScanListCompatIds ){
		return false;
	}
	if( filterMode == TcpFigureFilter::SelectedFigure && m_gallery ){
		const QList<qint64> selectedIds = m_gallery->selectedFigureCompatIdsForScan();
		if( selectedIds != m_lastScanSelectedCompatIds ){
			return false;
		}
	}
	return true;
}

void TurboMetaBotBrowserDialog::executeCategoryResortRebind()
{
	const int filterMode = getFigureFilterMode();
	const bool filterActive = filterMode != TcpFigureFilter::None;

	appendLog(
		tr( "[scan] resort: %1 | sort=%2 %3 | pluginApiRev=%4" )
			.arg( m_selectedCategoryPath )
			.arg( tcpPoseGallerySortModeLogLabel(
				tcpPoseGallerySortModeFromInt( getGallerySortMode() ) ) )
			.arg( m_sortAscending ? tr( "asc" ) : tr( "desc" ) )
			.arg( getPluginApiRevision() ) );

	setScanUiActive( true );
	reportScanProgress(
		0,
		0,
		tr( "Re-sorting gallery: %1..." ).arg( m_selectedCategoryPath ) );

	tcpDiagTraceDialog( this, QStringLiteral( "scan.resort.begin" ) );
	const int reordered = m_gallery ?
		m_gallery->resortScannedPoses( getGallerySortMode(), m_sortAscending ) :
		-1;
	tcpDiagTraceDialog(
		this,
		QStringLiteral( "scan.resort.reorder" ),
		QStringLiteral( "paths=%1" ).arg( reordered ) );

	if( reordered <= 0 || !m_gallery ){
		appendLog( tr( "[scan] resort failed — falling back to full category scan" ) );
		tcpDiagTraceDialog( this, QStringLiteral( "scan.resort.fallbackFullScan" ) );
		executeCategoryScanBind();
		return;
	}

	tcpDiagTraceDialog(
		this,
		QStringLiteral( "scan.resort.rebind.defer" ),
		QStringLiteral( "paths=%1" ).arg( reordered ) );
	QTimer::singleShot( 0, this, [this, reordered, filterActive]() {
		if( m_shuttingDown ){
			endCategoryScanScope();
			return;
		}

		reportScanProgress(
			reordered,
			reordered,
			tr( "Rebinding gallery (%1 duf files)..." ).arg( reordered ) );

		tcpDiagTraceDialog( this, QStringLiteral( "scan.resort.rebind.call" ) );
		const int bound = m_gallery ?
			m_gallery->rebindGalleryToScannedPaths(
				m_gallery->getScannedRelPaths() ) :
			-1;
		tcpDiagTraceDialog(
			this,
			QStringLiteral( "scan.resort.rebind.return" ),
			QStringLiteral( "bound=%1" ).arg( bound ) );

		tcpDiagTraceDialog(
			this,
			QStringLiteral( "scan.complete.deferred.schedule" ),
			QStringLiteral( "bound=%1 resort=yes" ).arg( bound ) );
		QTimer::singleShot( 0, this, [this, bound, filterActive]() {
			if( m_shuttingDown ){
				endCategoryScanScope();
				return;
			}
			completeCategoryScanAfterBind( bound, filterActive );
		} );
	} );
}

void TurboMetaBotBrowserDialog::executeCategoryScanBind()
{
	const bool includeSub = getIncludeSubcategories();
	const int filterMode = getFigureFilterMode();
	const QList<qint64> listCompatIds = filterMode == TcpFigureFilter::FigureList ?
		getCheckedFigureListIds() : QList<qint64>();
	const QStringList listCompatPaths = filterMode == TcpFigureFilter::FigureList ?
		getCheckedFigureListPaths() : QStringList();

	appendLog(
		tr( "[scan] start: %1 | figureFilter=%2 | subcats=%3 | pluginApiRev=%4" )
			.arg( m_selectedCategoryPath )
			.arg( figureFilterModeLabel() )
			.arg( includeSub ? tr( "on" ) : tr( "off" ) )
			.arg( getPluginApiRevision() ) );
	if( filterMode == TcpFigureFilter::FigureList ){
		appendLog(
			tr( "[scan] figure list: %1 CMS ID(s) checked" ).arg( listCompatIds.size() ) );
	}

	setScanUiActive( true );
	reportScanProgress(
		0,
		0,
		tr( "Releasing prior gallery..." ) );
	prepareForCategoryScan( true );

	reportScanProgress(
		0,
		0,
		tr( "Scanning category: %1%2..." )
			.arg( m_selectedCategoryPath )
			.arg( includeSub ? tr( " (with subcategories)" ) : QString() ) );

	TcpCategoryScanProgressFn progress = [this]( int current, int maximum, const QString& status ) {
		reportScanProgress( current, maximum, status );
	};

	TcpCategoryScanRequest scanRequest;
	scanRequest.categoryPath = m_selectedCategoryPath;
	scanRequest.includeSubcategories = includeSub;
	scanRequest.maxAssets = 0;
	scanRequest.figureFilterMode = filterMode;
	scanRequest.listCompatIds = listCompatIds;
	scanRequest.listCompatPaths = listCompatPaths;
	scanRequest.knownCategoryPaths = m_categoryPaths;
	scanRequest.gallerySortMode = getGallerySortMode();
	scanRequest.sortAscending = m_sortAscending;
	scanRequest.onProgress = progress;

	tcpDiagTraceDialog( this, QStringLiteral( "scan.bind.call" ) );
	const int bound = m_gallery ? m_gallery->bindCategoryPathScan( scanRequest ) : -1;
	tcpDiagTraceDialog(
		this,
		QStringLiteral( "scan.bind.return" ),
		QStringLiteral( "bound=%1" ).arg( bound ) );

	const bool filterActive = filterMode != TcpFigureFilter::None;
	tcpDiagTraceDialog(
		this,
		QStringLiteral( "scan.complete.deferred.schedule" ),
		QStringLiteral( "bound=%1" ).arg( bound ) );
	QTimer::singleShot( 0, this, [this, bound, filterActive]() {
		if( m_shuttingDown ){
			endCategoryScanScope();
			return;
		}
		completeCategoryScanAfterBind( bound, filterActive );
	} );
}

void TurboMetaBotBrowserDialog::onScanCategoryClicked()
{
	if( m_categoryScanInProgress ){
		setStatusText( tr( "Scan already in progress on this window." ) );
		return;
	}

	if( m_selectedCategoryPath.isEmpty() ){
		setStatusText( tr( "Select a category in the tree, then Scan Category." ) );
		return;
	}

	clearPoseFilterField();

	tcpDiagTraceDialog(
		this,
		QStringLiteral( "scan.click" ),
		QStringLiteral( "sort=%1 %2 category=%3" )
			.arg( tcpPoseGallerySortModeLogLabel(
				tcpPoseGallerySortModeFromInt( getGallerySortMode() ) ) )
			.arg( m_sortAscending ? QStringLiteral( "asc" ) : QStringLiteral( "desc" ) )
			.arg( m_selectedCategoryPath ) );

	beginCategoryScanScope();

	if( canResortExistingCategoryScan() ){
		tcpDiagTraceDialog( this, QStringLiteral( "scan.resort.fastPath" ) );
		executeCategoryResortRebind();
		return;
	}

	executeCategoryScanBind();
}

int TurboMetaBotBrowserDialog::populateCategoriesFromAssetMgr()
{
	DzAssetMgr* assetMgr = dzApp ? dzApp->getAssetMgr() : nullptr;
	if( !assetMgr ){
		return 0;
	}

	const QVariantList data = assetMgr->getCategoryData( true );
	if( data.isEmpty() ){
		return 0;
	}

	int startRow = 0;
	int idIdx = -1;
	int pathIdx = -1;
	if( data.size() > 1 ){
		const QVariantList headerRow = data.at( 0 ).toList();
		idIdx = categoryDataColumnIndex(
			headerRow,
			{ QStringLiteral( "id" ), QStringLiteral( "rowid" ), QStringLiteral( "categoryid" ) } );
		pathIdx = categoryDataColumnIndex(
			headerRow,
			{ QStringLiteral( "path" ), QStringLiteral( "categorypath" ),
			  QStringLiteral( "fullpath" ), QStringLiteral( "category" ) } );
		if( idIdx >= 0 || pathIdx >= 0 ){
			startRow = 1;
		}
	}

	static const QString kCategoryRoot = tcpDefaultCategoryRoot();
	QStringList paths;

	for( int rowIndex = startRow; rowIndex < data.size(); ++rowIndex ){
		const QVariantList row = data.at( rowIndex ).toList();
		if( row.isEmpty() ){
			continue;
		}

		QString path;
		if( pathIdx >= 0 ){
			path = normalizeCategoryPath( categoryDataRowCell( row, pathIdx ) );
		}
		if( path.isEmpty() ){
			const int idColumn = idIdx >= 0 ? idIdx : 0;
			const QVariant idValue = row.value( idColumn );
			bool ok = false;
			const qlonglong categoryId = idValue.toLongLong( &ok );
			if( ok ){
				path = normalizeCategoryPath( assetMgr->getCategoryPath( categoryId ) );
			}
		}
		if( path.isEmpty() ){
			continue;
		}
		if( path == kCategoryRoot || path.startsWith( tcpDefaultCategoryPathPrefix(), Qt::CaseInsensitive ) ){
			if( !paths.contains( path ) ){
				paths.append( path );
			}
		}
	}

	sortCategoryPathsAlphaNumeric( paths );
	clearCategoryTree();
	addCategoryPaths( paths );
	return paths.size();
}

int TurboMetaBotBrowserDialog::getGallerySortMode() const
{
	if( !m_sortCombo ){
		return static_cast<int>( TcpPoseGallerySortMode::Filename );
	}
	return m_sortCombo->currentData().toInt();
}

void TurboMetaBotBrowserDialog::updateSortDirectionButton()
{
	if( !m_btnSortDirection ){
		return;
	}
	m_btnSortDirection->setText( m_sortAscending ? QStringLiteral( "\u2191" ) :
	                                              QStringLiteral( "\u2193" ) );
	m_btnSortDirection->setToolTip(
		m_sortAscending ?
			tr( "Ascending (used on next Scan Category) — click for descending" ) :
			tr( "Descending (used on next Scan Category) — click for ascending" ) );
}

void TurboMetaBotBrowserDialog::onSortDirectionClicked()
{
	m_sortAscending = !m_sortAscending;
	updateSortDirectionButton();
}

void TurboMetaBotBrowserDialog::onPoseFilterChanged( const QString& text )
{
	m_pendingPoseFilter = text;
	if( m_poseFilterTimer ){
		m_poseFilterTimer->start();
	}
}

void TurboMetaBotBrowserDialog::applyPendingPoseFilter()
{
	if( m_shuttingDown || !m_gallery ){
		return;
	}

	const int total = m_gallery->getScannedPoseCount();
	if( total <= 0 ){
		return;
	}

	const int shown = m_gallery->applyPoseTextFilter( m_pendingPoseFilter );
	if( shown == -2 ){
		return;
	}
	const QString needle = m_pendingPoseFilter.trimmed();

	if( needle.isEmpty() ){
		if( shown <= 0 && total > 0 ){
			setStatusText(
				tr( "Filter restore failed (%1 scanned). Re-scan or update plugin (need API rev 66+)." )
					.arg( total ) );
		} else {
			setStatusText( tr( "Showing all %1 poses." ).arg( shown ) );
		}
	} else if( shown <= 0 ){
		setStatusText( tr( "No poses match \"%1\" (%2 scanned)." ).arg( needle ).arg( total ) );
	} else {
		setStatusText( tr( "Showing %1 of %2 poses matching \"%3\"." )
			.arg( shown ).arg( total ).arg( needle ) );
	}
}

void TurboMetaBotBrowserDialog::onCategoryTreeClicked( const QModelIndex& index )
{
	if( !index.isValid() ){
		return;
	}
	const QString path = index.data( kCategoryPathRole ).toString();
	if( path.isEmpty() ){
		return;
	}
	m_selectedCategoryPath = path;
	setStatusText( tr( "Category: %1 — click Scan Category" ).arg( path ) );
	emit categoryPathSelected( path );
}

void TurboMetaBotBrowserDialog::onProbeTypeCheckClicked()
{
	emit probeTypeCheckRequested();
}

void TurboMetaBotBrowserDialog::rebuildCategoryTree()
{
	if( !m_categoryModel ){
		return;
	}

	sortStoredCategoryPaths();

	m_categoryModel->clear();
	const QString rootPath = tcpDefaultCategoryRoot();
	auto* root = new QStandardItem( rootPath );
	root->setEditable( false );
	root->setData( rootPath, kCategoryPathRole );
	m_categoryModel->appendRow( root );

	const QString prefix = tcpDefaultCategoryPathPrefix();
	for( const QString& fullPath : m_categoryPaths ){
		QString rest = fullPath;
		if( rest.startsWith( prefix ) ){
			rest = rest.mid( prefix.length() );
		} else if( rest.compare( rootPath, Qt::CaseInsensitive ) == 0 ){
			continue;
		}

		QStandardItem* parent = root;
		const QStringList segments = rest.split( QLatin1Char( '/' ), Qt::SkipEmptyParts );
		QString builtPath = rootPath;
		for( const QString& segment : segments ){
			parent = findOrCreateChild( parent, segment );
			builtPath += QLatin1Char( '/' ) + segment;
			if( parent ){
				parent->setData( builtPath, kCategoryPathRole );
			}
		}
	}

	sortCategoryTreeItemChildren( root );
	m_categoryTree->collapseAll();
	m_categoryTree->expandToDepth( 0 );
}

void TurboMetaBotBrowserDialog::reportScanProgress(
	int current, int maximum, const QString& status )
{
	if( m_scanProgress ){
		m_scanProgress->setVisible( true );
		if( maximum <= 0 ){
			m_scanProgress->setMaximum( 0 );
			if( !status.isEmpty() ){
				m_scanProgress->setFormat( status );
			} else {
				m_scanProgress->setFormat(
					tr( "Scanning assets... %1 examined" ).arg( qMax( 0, current ) ) );
			}
		} else {
			m_scanProgress->setMaximum( maximum );
			m_scanProgress->setValue( qBound( 0, current, maximum ) );
			m_scanProgress->setFormat( tr( "Building gallery... %p%" ) );
		}
	}

	if( !status.isEmpty() ){
		setStatusText( status );
	}
}

void TurboMetaBotBrowserDialog::setScanUiActive( bool active )
{
	if( m_btnScanCategory ){
		m_btnScanCategory->setEnabled( !active );
	}
	if( m_sortCombo ){
		m_sortCombo->setEnabled( !active );
	}
	if( m_btnSortDirection ){
		m_btnSortDirection->setEnabled( !active );
	}
	if( m_categoryTree ){
		m_categoryTree->setEnabled( !active );
	}
	if( m_chkSubcats ){
		m_chkSubcats->setEnabled( !active );
	}
	if( m_radioFilterNone ){
		m_radioFilterNone->setEnabled( !active );
	}
	if( m_radioFilterSelected ){
		m_radioFilterSelected->setEnabled( !active );
	}
	if( m_radioFilterList ){
		m_radioFilterList->setEnabled( !active );
	}
	if( m_btnToggleFigureList ){
		m_btnToggleFigureList->setEnabled( !active );
	}
	for( QCheckBox* check : m_figureListChecks ){
		if( check ){
			check->setEnabled( !active && getFigureFilterMode() == TcpFigureFilter::FigureList );
		}
	}
	if( m_poseFilter ){
		m_poseFilter->setEnabled( !active );
	}

	if( !active && m_scanProgress ){
		m_scanProgress->setVisible( false );
		m_scanProgress->setMaximum( 100 );
		m_scanProgress->setValue( 0 );
		m_scanProgress->setFormat( QString() );
	}
}

void TurboMetaBotBrowserDialog::reloadFigureListFromConfig()
{
	if( m_figureListConfigPath.trimmed().isEmpty() ){
		m_figureListEntries.clear();
		m_figureListLoadStatus.clear();
		rebuildFigureListCheckboxes();
		return;
	}

	m_figureListLoadStatus.clear();
	QString resolvedPath;
	m_figureListEntries = TcpFigureFilter::loadConfig(
		m_figureListConfigPath, &m_figureListLoadStatus, &resolvedPath );
	if( !resolvedPath.isEmpty() ){
		m_figureListConfigPath = resolvedPath;
	}
	rebuildFigureListCheckboxes();
	if( !m_figureListLoadStatus.isEmpty() ){
		appendLog( m_figureListLoadStatus );
	}
}

void TurboMetaBotBrowserDialog::rebuildFigureListCheckboxes()
{
	m_figureListChecks.clear();
	if( !m_figureListLayout ){
		return;
	}

	while( QLayoutItem* item = m_figureListLayout->takeAt( 0 ) ){
		if( QWidget* widget = item->widget() ){
			widget->deleteLater();
		}
		delete item;
	}

	if( m_figureListEntries.isEmpty() ){
		QString hint = tr( "(No figures loaded — check figure_filter_list.json)" );
		if( !m_figureListConfigPath.isEmpty() ){
			hint += QLatin1Char( '\n' ) + tr( "Path: %1" ).arg( m_figureListConfigPath );
		}
		if( !m_figureListLoadStatus.isEmpty() ){
			hint += QLatin1Char( '\n' ) + m_figureListLoadStatus;
		}
		auto* emptyLabel = new QLabel( hint, m_figureListContainer );
		emptyLabel->setWordWrap( true );
		m_figureListLayout->addWidget( emptyLabel );
	} else {
		for( const TcpFigureListEntry& entry : m_figureListEntries ){
			auto* check = new QCheckBox( entry.label, m_figureListContainer );
			check->setProperty( "compatId", QVariant::fromValue( entry.compatibilityBaseId ) );
			check->setProperty( "compatPath", entry.compatibilityBase );
			check->setToolTip( entry.compatibilityBase );
			check->setEnabled( getFigureFilterMode() == TcpFigureFilter::FigureList );
			m_figureListChecks.append( check );
			m_figureListLayout->addWidget( check );
		}
	}

	m_figureListLayout->addStretch( 1 );
}

void TurboMetaBotBrowserDialog::updateFigureListPanelState()
{
	const bool listMode = getFigureFilterMode() == TcpFigureFilter::FigureList;
	for( QCheckBox* check : m_figureListChecks ){
		if( check ){
			check->setEnabled( listMode );
		}
	}
}

QList<qint64> TurboMetaBotBrowserDialog::getCheckedFigureListIds() const
{
	QList<qint64> ids;
	for( QCheckBox* check : m_figureListChecks ){
		if( !check || !check->isChecked() ){
			continue;
		}
		const qint64 id = check->property( "compatId" ).toLongLong();
		if( id && !ids.contains( id ) ){
			ids.append( id );
		}
	}
	return ids;
}

QStringList TurboMetaBotBrowserDialog::getCheckedFigureListPaths() const
{
	QStringList paths;
	for( QCheckBox* check : m_figureListChecks ){
		if( !check || !check->isChecked() ){
			continue;
		}
		const QString path = check->property( "compatPath" ).toString().trimmed();
		if( path.isEmpty() || paths.contains( path ) ){
			continue;
		}
		paths.append( path );
	}
	return paths;
}

QString TurboMetaBotBrowserDialog::figureFilterModeLabel() const
{
	switch( getFigureFilterMode() ){
	case TcpFigureFilter::None:
		return tr( "none" );
	case TcpFigureFilter::SelectedFigure:
		return tr( "selected" );
	case TcpFigureFilter::FigureList:
		return tr( "list" );
	default:
		return tr( "unknown" );
	}
}
