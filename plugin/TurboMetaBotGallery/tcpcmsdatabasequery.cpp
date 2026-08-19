#include "tcpcmsdatabasequery.h"

#include "tcpbrowserinstanceregistry.h"
#include "tcpposesort.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QMutex>
#include <QMutexLocker>
#include <QObject>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QStandardPaths>
#include <QStringConverter>
#include <QTextStream>
#include <QThread>
#include <QUrl>
#include <QUrlQuery>
#include <QVariant>

#include <QtConcurrent/QtConcurrent>

#include "dzapp.h"
#include "dzassetmgr.h"
#include "dzcontenttypedefs.h"

namespace {

constexpr const char* kTcpBrowserLogCategory = "TurboMetaBot";
constexpr const char* kTcpCmsDbConnection = "TurboMetaBotBrowserCms";

QMutex g_cmsDbMutex;
QMutex g_cmsOverrideMutex;

struct CmsConnectionOverride {
	bool    enabled{ false };
	QString host;
	int     port{ 0 };
	QString database;
	QString user;
	QString password;
	QString connectOptions;
};

CmsConnectionOverride g_cmsOverride;

bool isLoopbackHost( const QString& hostRaw )
{
	const QString host = hostRaw.trimmed().toLower();
	return host.isEmpty()
		|| host == QLatin1String( "127.0.0.1" )
		|| host == QLatin1String( "localhost" )
		|| host == QLatin1String( "::1" )
		|| host == QLatin1String( "[::1]" );
}

void tcpBrowserLog( const QString& line )
{
	if( !dzApp ){
		return;
	}
	dzApp->log( QStringLiteral( "[PoseBrowser] %1" ).arg( line ), kTcpBrowserLogCategory );
}

QString cmsScanPathKey( QString path )
{
	path = path.trimmed();
	path.replace( QLatin1Char( '\\' ), QLatin1Char( '/' ) );
	return path.toLower();
}

QString cmsTileLabelFromFilename( const QString& filenameRaw )
{
	QString label = filenameRaw.trimmed();
	static const QStringList kStripExtensions{
		QStringLiteral( ".duf" ),
		QStringLiteral( ".dsf" ),
		QStringLiteral( ".dse" ),
	};
	for( const QString& ext : kStripExtensions ){
		if( label.endsWith( ext, Qt::CaseInsensitive ) ){
			label.chop( ext.size() );
			break;
		}
	}
	return label.trimmed();
}

struct PgConnectionParams {
	QString driver;
	QString host;
	int     port{ 0 };
	QString database;
	QString user;
	QString password;
	QString connectOptions;
};

void applyDsnKeyValue( const QString& keyRaw, const QString& valueRaw, PgConnectionParams& out )
{
	const QString key = keyRaw.trimmed().toLower();
	const QString value = valueRaw.trimmed();
	if( key == QStringLiteral( "host" ) || key == QStringLiteral( "server" ) ){
		out.host = value;
	} else if( key == QStringLiteral( "port" ) ){
		out.port = value.toInt();
	} else if( key == QStringLiteral( "dbname" ) || key == QStringLiteral( "database" ) ){
		out.database = value;
	} else if( key == QStringLiteral( "user" ) || key == QStringLiteral( "uid" ) ){
		out.user = value;
	} else if( key == QStringLiteral( "password" ) || key == QStringLiteral( "pwd" ) ){
		out.password = value;
	}
}

void parseDsnUrl( const QString& dsn, PgConnectionParams& out )
{
	QUrl url( dsn );
	const QString scheme = url.scheme().toLower();
	if( scheme != QLatin1String( "postgresql" ) && scheme != QLatin1String( "postgres" ) ){
		return;
	}

	if( !url.host().isEmpty() ){
		out.host = url.host();
	}
	if( url.port() > 0 ){
		out.port = url.port();
	}
	const QString user = url.userName();
	if( !user.isEmpty() ){
		out.user = user;
	}
	if( !url.password().isEmpty() ){
		out.password = url.password();
	}
	QString path = url.path().trimmed();
	if( path.startsWith( QLatin1Char( '/' ) ) ){
		path = path.mid( 1 );
	}
	if( !path.isEmpty() ){
		out.database = path;
	}

	const QUrlQuery query( url );
	const auto applyQuery = [&]( const QString& key, const QString& value ) {
		if( key.compare( QLatin1String( "user" ), Qt::CaseInsensitive ) == 0 && out.user.isEmpty() ){
			out.user = value;
		} else if( key.compare( QLatin1String( "password" ), Qt::CaseInsensitive ) == 0
			&& out.password.isEmpty() ){
			out.password = value;
		} else if( ( key.compare( QLatin1String( "dbname" ), Qt::CaseInsensitive ) == 0
				|| key.compare( QLatin1String( "database" ), Qt::CaseInsensitive ) == 0 )
			&& out.database.isEmpty() ){
			out.database = value;
		}
	};
	const auto items = query.queryItems();
	for( const auto& item : items ){
		applyQuery( item.first, item.second );
	}
}

void parseDsnString( const QString& dsn, PgConnectionParams& out )
{
	const QString trimmed = dsn.trimmed();
	if( trimmed.isEmpty() ){
		return;
	}

	if( trimmed.startsWith( QLatin1String( "postgresql:" ), Qt::CaseInsensitive )
		|| trimmed.startsWith( QLatin1String( "postgres:" ), Qt::CaseInsensitive ) ){
		parseDsnUrl( trimmed, out );
		return;
	}

	const QChar separator = trimmed.contains( QLatin1Char( ';' ) ) ? QLatin1Char( ';' ) :
		QLatin1Char( ' ' );
	const QStringList tokens = trimmed.split( separator, Qt::SkipEmptyParts );
	for( const QString& token : tokens ){
		const int eq = token.indexOf( QLatin1Char( '=' ) );
		if( eq <= 0 ){
			continue;
		}
		applyDsnKeyValue( token.left( eq ), token.mid( eq + 1 ), out );
	}
}

bool clusterHasPostmasterPid( const QString& dir )
{
	if( dir.trimmed().isEmpty() ){
		return false;
	}
	return QFile::exists( QDir( dir ).filePath( QStringLiteral( "postmaster.pid" ) ) );
}

QString cmsClusterDirectory( DzAssetMgr* assetMgr )
{
	QStringList candidates;

	if( assetMgr ){
		const QString dbPath = QDir::cleanPath( assetMgr->getDatabaseFilePath().trimmed() );
		if( !dbPath.isEmpty() ){
			candidates.append( dbPath );
			candidates.append( QDir( dbPath ).filePath( QStringLiteral( "ContentCluster" ) ) );
		}
	}

	const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	const QString appDataRoaming = env.value( QStringLiteral( "APPDATA" ) ).trimmed();
	if( !appDataRoaming.isEmpty() ){
		candidates.append(
			QDir( appDataRoaming ).filePath( QStringLiteral( "DAZ 3D/cms/ContentCluster" ) ) );
	}

	const QString roaming =
		QStandardPaths::writableLocation( QStandardPaths::GenericConfigLocation );
	if( !roaming.isEmpty() ){
		candidates.append(
			QDir( roaming ).filePath( QStringLiteral( "DAZ 3D/cms/ContentCluster" ) ) );
	}

	for( const QString& candidateRaw : candidates ){
		const QString candidate = QDir::cleanPath( candidateRaw );
		if( clusterHasPostmasterPid( candidate ) ){
			return candidate;
		}
	}

	return {};
}

int readPortFromPostmasterPid( const QString& clusterDir )
{
	if( clusterDir.isEmpty() ){
		return 0;
	}

	QFile pidFile( clusterDir + QStringLiteral( "/postmaster.pid" ) );
	if( !pidFile.open( QIODevice::ReadOnly | QIODevice::Text ) ){
		return 0;
	}

	QTextStream stream( &pidFile );
	QStringList lines;
	while( !stream.atEnd() ){
		lines.append( stream.readLine().trimmed() );
	}
	if( lines.size() >= 4 ){
		bool ok = false;
		const int port = lines.at( 3 ).toInt( &ok );
		if( ok && port > 0 ){
			return port;
		}
	}
	return 0;
}

int readPortFromPostgresqlConf( const QString& clusterDir )
{
	if( clusterDir.isEmpty() ){
		return 0;
	}

	QFile confFile( clusterDir + QStringLiteral( "/postgresql.conf" ) );
	if( !confFile.open( QIODevice::ReadOnly | QIODevice::Text ) ){
		return 0;
	}

	static const QRegularExpression portLine(
		QStringLiteral( "^\\s*port\\s*=\\s*(\\d+)\\s*$" ),
		QRegularExpression::CaseInsensitiveOption );

	QTextStream stream( &confFile );
	while( !stream.atEnd() ){
		const QString line = stream.readLine().trimmed();
		if( line.startsWith( QLatin1Char( '#' ) ) ){
			continue;
		}
		const QRegularExpressionMatch match = portLine.match( line );
		if( match.hasMatch() ){
			return match.captured( 1 ).toInt();
		}
	}
	return 0;
}

int readClusterPort( const QString& clusterDir )
{
	if( clusterDir.isEmpty() ){
		return 0;
	}

	int port = readPortFromPostmasterPid( clusterDir );
	if( port <= 0 ){
		port = readPortFromPostgresqlConf( clusterDir );
	}
	return port;
}

PgConnectionParams buildConnectionParams( DzAssetMgr* assetMgr )
{
	PgConnectionParams params;
	params.driver = QStringLiteral( "QPSQL" );
	params.host = QStringLiteral( "127.0.0.1" );
	params.database = QStringLiteral( "Content" );
	params.user = QStringLiteral( "dzcms" );

	int dsnPort = 0;
	QString dsnForLog;
	if( assetMgr ){
		const QString dsn = assetMgr->getDatabaseDsn().trimmed();
		dsnForLog = dsn;
		if( !dsn.isEmpty() ){
			parseDsnString( dsn, params );
			dsnPort = params.port;
		}
	}

	CmsConnectionOverride override;
	{
		QMutexLocker locker( &g_cmsOverrideMutex );
		override = g_cmsOverride;
	}

	const QString clusterDir = cmsClusterDirectory( assetMgr );
	const int clusterPort = readClusterPort( clusterDir );
	const bool useLauncherOverride = override.enabled && !override.host.trimmed().isEmpty();

	if( useLauncherOverride ){
		params.host = override.host.trimmed();
		int overridePort = override.port;
		const int knownLocalPort = dsnPort > 0 ? dsnPort : clusterPort;
		if( overridePort == 5432 && isLoopbackHost( params.host )
			&& knownLocalPort > 0 && knownLocalPort != 5432 ){
			tcpBrowserLog(
				QStringLiteral(
					"[scan] ignoring PB.CMS_PORT=5432 on loopback; using DSN/cluster port %1" )
					.arg( knownLocalPort ) );
			overridePort = 0;
		}
		if( overridePort > 0 ){
			params.port = overridePort;
		}
		if( !override.database.trimmed().isEmpty() ){
			params.database = override.database.trimmed();
		}
		if( !override.user.trimmed().isEmpty() ){
			params.user = override.user.trimmed();
		}
		if( !override.password.isEmpty() ){
			params.password = override.password;
		}
		params.connectOptions = override.connectOptions.trimmed();
	}

	const bool remoteHost = !isLoopbackHost( params.host );

	if( params.port <= 0 && !remoteHost && clusterPort > 0 ){
		params.port = clusterPort;
	} else if( params.port <= 0 ){
		params.port = 5432;
	}

	if( params.connectOptions.isEmpty() ){
		params.connectOptions = QStringLiteral( "connect_timeout=8" );
		if( remoteHost ){
			params.connectOptions += QStringLiteral( ";sslmode=prefer" );
		}
	}

	tcpBrowserLog(
		QStringLiteral(
			"[scan] CMS DB connect: host=%1 port=%2 db=%3 user=%4 cluster=%5 dsnPort=%6 clusterPort=%7 "
			"override=%8 remoteDsn=%9 dbFilePath=%10" )
			.arg( params.host )
			.arg( params.port )
			.arg( params.database )
			.arg( params.user )
			.arg( clusterDir.isEmpty() ? QStringLiteral( "(unknown)" ) : clusterDir )
			.arg( dsnPort > 0 ? QString::number( dsnPort ) : QStringLiteral( "-" ) )
			.arg( clusterPort > 0 ? QString::number( clusterPort ) : QStringLiteral( "-" ) )
			.arg( useLauncherOverride ? QStringLiteral( "yes" ) : QStringLiteral( "no" ) )
			.arg( remoteHost ? QStringLiteral( "yes" ) : QStringLiteral( "no" ) )
			.arg( assetMgr ? assetMgr->getDatabaseFilePath() : QString() ) );

	if( !dsnForLog.isEmpty() ){
		QString sanitized = dsnForLog;
		sanitized.replace(
			QRegularExpression(
				QStringLiteral( "(password|pwd)=\\S+" ),
				QRegularExpression::CaseInsensitiveOption ),
			QStringLiteral( "\\1=***" ) );
		sanitized.replace(
			QRegularExpression( QStringLiteral( "://([^:/@]+):([^/@]+)@" ) ),
			QStringLiteral( "://\\1:***@" ) );
		tcpBrowserLog(
			QStringLiteral( "[scan] CMS DB DSN (sanitized): %1" ).arg( sanitized ) );
	}

	return params;
}

QString odbcConnectionString( const PgConnectionParams& params )
{
	return QStringLiteral(
		"DRIVER={PostgreSQL Unicode};SERVER=%1;PORT=%2;DATABASE=%3;UID=%4;PWD=%5;" )
		.arg( params.host )
		.arg( params.port )
		.arg( params.database )
		.arg( params.user )
		.arg( params.password );
}

void releaseConnection( const QString& connectionName )
{
	if( connectionName.isEmpty() || !QSqlDatabase::contains( connectionName ) ){
		return;
	}
	{
		QSqlDatabase existing = QSqlDatabase::database( connectionName );
		if( existing.isOpen() ){
			existing.close();
		}
	}
	QSqlDatabase::removeDatabase( connectionName );
}

void releaseNamedConnection()
{
	releaseConnection( QLatin1String( kTcpCmsDbConnection ) );
}

struct MainThreadCmsConnectionGuard {
	~MainThreadCmsConnectionGuard()
	{
		releaseNamedConnection();
	}
};

void addSqlDriverLibraryPaths( const QString& appDir )
{
	if( appDir.isEmpty() ){
		return;
	}
	QCoreApplication::addLibraryPath( appDir + QStringLiteral( "/sqldrivers" ) );
	QCoreApplication::addLibraryPath( appDir + QStringLiteral( "/plugins/sqldrivers" ) );
}

bool openDatabaseWithParams(
	const PgConnectionParams& params,
	const QString& connectionName,
	const QString& appDir,
	QSqlDatabase& dbOut,
	QString* errorOut )
{
	addSqlDriverLibraryPaths( appDir );

	if( QSqlDatabase::contains( connectionName ) ){
		QSqlDatabase existing = QSqlDatabase::database( connectionName );
		if( existing.isOpen() ){
			dbOut = existing;
			return true;
		}
		releaseConnection( connectionName );
	}

	auto tryOpenDriver = [&]( const QString& driver, const QString& connectOptions,
							  QString* errorText ) -> bool {
		if( QSqlDatabase::contains( connectionName ) ){
			releaseConnection( connectionName );
		}

		QSqlDatabase db = QSqlDatabase::addDatabase( driver, connectionName );
		if( !db.isValid() ){
			if( errorText ){
				*errorText = QStringLiteral( "%1 driver missing" ).arg( driver );
			}
			return false;
		}

		if( driver == QStringLiteral( "QODBC" ) ){
			db.setDatabaseName( connectOptions );
		} else {
			db.setHostName( params.host );
			db.setPort( params.port );
			db.setDatabaseName( params.database );
			db.setUserName( params.user );
			db.setPassword( params.password );
			if( !params.connectOptions.isEmpty() ){
				db.setConnectOptions( params.connectOptions );
			}
		}

		if( !db.open() ){
			if( errorText ){
				*errorText = db.lastError().text();
			}
			db.close();
			QSqlDatabase::removeDatabase( connectionName );
			return false;
		}

		dbOut = db;
		return true;
	};

	QString qpsqlError;
	if( tryOpenDriver( QStringLiteral( "QPSQL" ), {}, &qpsqlError ) ){
		return true;
	}

	QString odbcError;
	if( tryOpenDriver( QStringLiteral( "QODBC" ), odbcConnectionString( params ), &odbcError ) ){
		return true;
	}

	if( errorOut ){
		*errorOut = QStringLiteral( "CMS DB open failed (QPSQL: %1; QODBC: %2)" )
			.arg( qpsqlError )
			.arg( odbcError );
	}
	return false;
}

bool openDatabase( DzAssetMgr* assetMgr, QSqlDatabase& dbOut, QString* errorOut )
{
	if( !assetMgr || !assetMgr->haveDatabase() ){
		if( errorOut ){
			*errorOut = QStringLiteral( "AssetMgr reports CMS database unavailable" );
		}
		return false;
	}

	const PgConnectionParams params = buildConnectionParams( assetMgr );
	return openDatabaseWithParams(
		params,
		QLatin1String( kTcpCmsDbConnection ),
		QCoreApplication::applicationDirPath(),
		dbOut,
		errorOut );
}

QList<qint64> resolveCategoryIds( DzAssetMgr* assetMgr, const QStringList& categoryPaths )
{
	QList<qint64> ids;
	if( !assetMgr ){
		return ids;
	}

	for( const QString& pathRaw : categoryPaths ){
		const QString path = pathRaw.trimmed();
		if( path.isEmpty() ){
			continue;
		}
		const qint64 id = assetMgr->findCategoryID( path, false );
		if( id > 0 && !ids.contains( id ) ){
			ids.append( id );
		}
	}
	return ids;
}

QString compatIdPlaceholderList( int compatIdCount )
{
	QString list;
	for( int i = 0; i < compatIdCount; ++i ){
		if( i > 0 ){
			list += QLatin1Char( ',' );
		}
		list += QLatin1Char( '?' );
	}
	return list;
}

QString buildExactCompatMatchSql( int compatIdCount )
{
	const QString inList = compatIdPlaceholderList( compatIdCount );
	return QStringLiteral(
		" AND ("
		"  c.compatibility_base_id IN (%1)"
		"  OR EXISTS ("
		"    SELECT 1 FROM compatibility_base_content cbc"
		"    WHERE cbc.content_id = c.id"
		"    AND cbc.compatibility_base_id IN (%1)"
		"  )"
		" )" ).arg( inList );
}

QString buildCompatCtes( int compatIdCount )
{
	QString compatSeed;
	for( int i = 0; i < compatIdCount; ++i ){
		if( i > 0 ){
			compatSeed += QLatin1Char( ',' );
		}
		compatSeed += QLatin1Char( '?' );
	}

	return QStringLiteral(
		"compat_up(\"RecID\", \"fldCompatibilityBaseParent\") AS ("
		"  SELECT \"RecID\", \"fldCompatibilityBaseParent\""
		"  FROM \"tblCompatibilityBase\" WHERE \"RecID\" IN (%1)"
		"  UNION ALL"
		"  SELECT p.\"RecID\", p.\"fldCompatibilityBaseParent\""
		"  FROM \"tblCompatibilityBase\" p"
		"  INNER JOIN compat_up n ON p.\"RecID\" = n.\"fldCompatibilityBaseParent\""
		"),"
		"compat_down(\"RecID\", \"fldCompatibilityBaseParent\") AS ("
		"  SELECT \"RecID\", \"fldCompatibilityBaseParent\""
		"  FROM \"tblCompatibilityBase\" WHERE \"RecID\" IN (%1)"
		"  UNION ALL"
		"  SELECT ch.\"RecID\", ch.\"fldCompatibilityBaseParent\""
		"  FROM \"tblCompatibilityBase\" ch"
		"  INNER JOIN compat_down n ON ch.\"fldCompatibilityBaseParent\" = n.\"RecID\""
		"  WHERE ch.\"fldIsFilter\" = 'f'"
		"),"
		"compat_nodes(\"RecID\") AS ("
		"  SELECT \"RecID\" FROM compat_up"
		"  UNION"
		"  SELECT \"RecID\" FROM compat_down"
		")" ).arg( compatSeed );
}

QString poseScanOrderByClause();
QString poseScanInnerDedupeOrderByClause();
QString poseScanGalleryOrderByClause( TcpPoseGallerySortMode sortMode, bool sortAscending );
QString poseScanGalleryOrderByForContentQuery(
	TcpPoseGallerySortMode sortMode, bool sortAscending );

QString buildPoseQuerySql(
	bool useRecursiveCategories,
	int categoryIdCount,
	int compatIdCount,
	int typeIdCount,
	TcpPoseGallerySortMode sortMode,
	bool sortAscending,
	TcpCmsTierBContentScope contentScope,
	TcpCmsCompatFilterExpansion compatExpansion )
{
	const bool applyCompatFilter = compatIdCount > 0;
	const bool useHierarchyCompat = applyCompatFilter &&
		compatExpansion == TcpCmsCompatFilterExpansion::Hierarchy;
	const QString compatCte = useHierarchyCompat ? buildCompatCtes( compatIdCount ) : QString();

	const QString compatMatch = applyCompatFilter ?
		( useHierarchyCompat ?
			QStringLiteral(
			" AND ("
			"  c.compatibility_base_id IN (SELECT \"RecID\" FROM compat_nodes)"
			"  OR EXISTS ("
			"    SELECT 1 FROM compatibility_base_content cbc"
			"    WHERE cbc.content_id = c.id"
			"    AND cbc.compatibility_base_id IN (SELECT \"RecID\" FROM compat_nodes)"
			"  )"
			" )" ) :
			buildExactCompatMatchSql( compatIdCount ) ) :
		QString();

	const bool poseScope = contentScope == TcpCmsTierBContentScope::PoseDufOnly;

	QString contentFilters = QStringLiteral(
		" AND (cc.is_vendor = 'f' OR cc.show_vendor_categorization = 't')"
		" AND c.user_facing = 't'"
		" AND c.is_installed = 't'"
		" AND c.hide = 'f'" );
	if( poseScope ){
		contentFilters += QStringLiteral( " AND LOWER(c.file_and_path) LIKE '%.duf'" );
	}
	contentFilters += compatMatch;

	QString typeInClause;
	if( poseScope && typeIdCount > 0 ){
		typeInClause = QStringLiteral( " AND t.\"fldType\" IN (" );
		for( int i = 0; i < typeIdCount; ++i ){
			if( i > 0 ){
				typeInClause += QLatin1Char( ',' );
			}
			typeInClause += QLatin1Char( '?' );
		}
		typeInClause += QLatin1Char( ')' );
	}

	QString innerSelectBody = QStringLiteral(
		"SELECT DISTINCT ON (c.file_and_path) c.file_and_path, c.filename,"
		" c.date_created, c.last_update,"
		" p.name AS product_name, p.artists AS product_artists,"
		" p.date_installed, p.date_purchased"
		" FROM content c"
		" INNER JOIN category_content cc ON cc.content_id = c.id" );
	if( poseScope && typeIdCount > 0 ){
		innerSelectBody += QStringLiteral(
			" INNER JOIN \"tblType\" t ON t.\"RecID\" = c.content_type_id" );
	}
	innerSelectBody += QStringLiteral(
		" LEFT JOIN product p ON p.id = c.product_id"
		" WHERE " );

	const QString innerSuffix = contentFilters + typeInClause + poseScanInnerDedupeOrderByClause();

	QString innerSelect;
	if( useRecursiveCategories ){
		innerSelect = innerSelectBody +
			QStringLiteral( "cc.category_id IN (SELECT \"RecID\" FROM cat_children)" ) + innerSuffix;
	} else {
		innerSelect = innerSelectBody + QStringLiteral( "cc.category_id IN (" );
		for( int i = 0; i < categoryIdCount; ++i ){
			if( i > 0 ){
				innerSelect += QLatin1Char( ',' );
			}
			innerSelect += QLatin1Char( '?' );
		}
		innerSelect += QLatin1Char( ')' );
		innerSelect += innerSuffix;
	}

	const QString outerSelect = QStringLiteral( "SELECT sub.file_and_path, sub.filename FROM (" )
		+ innerSelect + QStringLiteral( ") sub" )
		+ poseScanGalleryOrderByClause( sortMode, sortAscending );

	QString sql;
	if( useRecursiveCategories ){
		const QString catCte = QStringLiteral(
			"WITH RECURSIVE cat_children(\"RecID\") AS ("
			"  SELECT \"RecID\" FROM \"tblCategories\" WHERE \"RecID\" = ?"
			"  UNION ALL"
			"  SELECT cat.\"RecID\" FROM \"tblCategories\" cat"
			"  INNER JOIN cat_children parent ON cat.\"fldCategoryParent\" = parent.\"RecID\""
			")" );
		if( useHierarchyCompat ){
			sql = catCte + QLatin1Char( ',' ) + compatCte + outerSelect;
		} else {
			sql = catCte + outerSelect;
		}
	} else if( useHierarchyCompat ){
		sql = QStringLiteral( "WITH RECURSIVE " ) + compatCte + outerSelect;
	} else {
		sql = outerSelect;
	}

	return sql;
}

QString poseScanInnerDedupeOrderByClause()
{
	return QStringLiteral( " ORDER BY c.file_and_path ASC, c.id ASC" );
}

QString poseScanGalleryOrderByForContentQuery(
	TcpPoseGallerySortMode sortMode, bool sortAscending )
{
	const QString dir = sortAscending ? QStringLiteral( "ASC" ) : QStringLiteral( "DESC" );
	const QString filenameTie = QStringLiteral(
		" LOWER(c.filename) ASC, c.file_and_path ASC" );

	switch( sortMode ){
	case TcpPoseGallerySortMode::ProductName:
		return QStringLiteral( " ORDER BY LOWER(p.name) %1 NULLS LAST," ).arg( dir ) +
			filenameTie;
	case TcpPoseGallerySortMode::Artist:
		return QStringLiteral( " ORDER BY LOWER(p.artists) %1 NULLS LAST," ).arg( dir ) +
			filenameTie;
	case TcpPoseGallerySortMode::DateInstalled:
		return QStringLiteral( " ORDER BY p.date_installed %1 NULLS LAST," ).arg( dir ) +
			filenameTie;
	case TcpPoseGallerySortMode::DatePurchased:
		return QStringLiteral( " ORDER BY p.date_purchased %1 NULLS LAST," ).arg( dir ) +
			filenameTie;
	case TcpPoseGallerySortMode::DateAdded:
		return QStringLiteral( " ORDER BY c.date_created %1 NULLS LAST," ).arg( dir ) +
			filenameTie;
	case TcpPoseGallerySortMode::LastUpdated:
		return QStringLiteral( " ORDER BY c.last_update %1 NULLS LAST," ).arg( dir ) +
			filenameTie;
	case TcpPoseGallerySortMode::Filename:
	default:
		if( sortAscending ){
			return QStringLiteral(
				" ORDER BY LOWER(c.filename) ASC, c.filename ASC, c.file_and_path ASC" );
		}
		return QStringLiteral(
			" ORDER BY LOWER(c.filename) DESC, c.filename DESC, c.file_and_path DESC" );
	}
}

QString poseScanGalleryOrderByClause( TcpPoseGallerySortMode sortMode, bool sortAscending )
{
	const QString dir = sortAscending ? QStringLiteral( "ASC" ) : QStringLiteral( "DESC" );
	const QString filenameTieAsc = QStringLiteral(
		" LOWER(sub.filename) ASC, sub.file_and_path ASC" );

	switch( sortMode ){
	case TcpPoseGallerySortMode::ProductName:
		return QStringLiteral( " ORDER BY LOWER(sub.product_name) %1 NULLS LAST," ).arg( dir ) +
			filenameTieAsc;
	case TcpPoseGallerySortMode::Artist:
		return QStringLiteral( " ORDER BY LOWER(sub.product_artists) %1 NULLS LAST," ).arg( dir ) +
			filenameTieAsc;
	case TcpPoseGallerySortMode::DateInstalled:
		return QStringLiteral( " ORDER BY sub.date_installed %1 NULLS LAST," ).arg( dir ) +
			filenameTieAsc;
	case TcpPoseGallerySortMode::DatePurchased:
		return QStringLiteral( " ORDER BY sub.date_purchased %1 NULLS LAST," ).arg( dir ) +
			filenameTieAsc;
	case TcpPoseGallerySortMode::DateAdded:
		return QStringLiteral( " ORDER BY sub.date_created %1 NULLS LAST," ).arg( dir ) +
			filenameTieAsc;
	case TcpPoseGallerySortMode::LastUpdated:
		return QStringLiteral( " ORDER BY sub.last_update %1 NULLS LAST," ).arg( dir ) +
			filenameTieAsc;
	case TcpPoseGallerySortMode::Filename:
	default:
		if( sortAscending ){
			return QStringLiteral(
				" ORDER BY LOWER(sub.filename) ASC, sub.filename ASC, sub.file_and_path ASC" );
		}
		return QStringLiteral(
			" ORDER BY LOWER(sub.filename) DESC, sub.filename DESC, sub.file_and_path DESC" );
	}
}

QString poseScanOrderByClause()
{
	return poseScanGalleryOrderByClause( TcpPoseGallerySortMode::Filename, true );
}

bool orderRelPathsViaCmsDatabaseImpl(
	DzAssetMgr* assetMgr,
	QStringList& relPathsInOut,
	QString* errorOut,
	TcpPoseGallerySortMode sortMode,
	bool sortAscending )
{
	QMutexLocker dbLock( &g_cmsDbMutex );

	if( !assetMgr || relPathsInOut.isEmpty() ){
		return false;
	}

	QSet<QString> unique;
	unique.reserve( relPathsInOut.size() );
	QStringList dedupedInput;
	dedupedInput.reserve( relPathsInOut.size() );
	for( const QString& pathRaw : relPathsInOut ){
		const QString path = pathRaw.trimmed();
		if( path.isEmpty() || unique.contains( path ) ){
			continue;
		}
		unique.insert( path );
		dedupedInput.append( path );
	}
	if( dedupedInput.isEmpty() ){
		return false;
	}

	QSqlDatabase db;
	if( !openDatabase( assetMgr, db, errorOut ) ){
		return false;
	}
	MainThreadCmsConnectionGuard connectionGuard;

	// PostgreSQL caps bind parameters at 65535. Large galleries (e.g. very large populations) must not
	// put every path in one IN (?) list — use a temp table + batched inserts instead.
	constexpr int kTcpCmsReorderMaxInBindParams = 30000;
	constexpr int kTcpCmsReorderInsertBatchSize = 5000;

	auto finishOrderedPaths = [&]( QSqlQuery& query ) -> bool {
		QStringList ordered;
		ordered.reserve( dedupedInput.size() );
		QSet<QString> returned;
		returned.reserve( dedupedInput.size() );
		while( query.next() ){
			const QString path = query.value( 0 ).toString().trimmed();
			if( path.isEmpty() || returned.contains( path ) ){
				continue;
			}
			returned.insert( path );
			ordered.append( path );
		}

		for( const QString& path : dedupedInput ){
			if( !returned.contains( path ) ){
				ordered.append( path );
			}
		}

		if( ordered.isEmpty() ){
			return false;
		}

		relPathsInOut = ordered;
		tcpBrowserLog(
			QStringLiteral(
				"[scan] CMS DB ORDER BY applied to %1 path(s) (%2 %3)" )
				.arg( relPathsInOut.size() )
				.arg( tcpPoseGallerySortModeLogLabel( sortMode ) )
				.arg( sortAscending ? QStringLiteral( "asc" ) : QStringLiteral( "desc" ) ) );
		return true;
	};

	if( dedupedInput.size() <= kTcpCmsReorderMaxInBindParams ){
		QString sql = QStringLiteral(
			"SELECT c.file_and_path FROM content c"
			" LEFT JOIN product p ON p.id = c.product_id"
			" WHERE c.file_and_path IN (" );
		for( int i = 0; i < dedupedInput.size(); ++i ){
			if( i > 0 ){
				sql += QLatin1Char( ',' );
			}
			sql += QLatin1Char( '?' );
		}
		sql += QStringLiteral( ") " );
		sql += poseScanGalleryOrderByForContentQuery( sortMode, sortAscending );

		QSqlQuery query( db );
		query.setForwardOnly( true );
		if( !query.prepare( sql ) ){
			if( errorOut ){
				*errorOut = query.lastError().text();
			}
			return false;
		}
		for( const QString& path : dedupedInput ){
			query.addBindValue( path );
		}
		if( !query.exec() ){
			if( errorOut ){
				*errorOut = query.lastError().text();
			}
			return false;
		}
		return finishOrderedPaths( query );
	}

	tcpBrowserLog(
		QStringLiteral(
			"[scan] CMS DB ORDER BY using temp table for %1 path(s) (over IN-bind limit)" )
			.arg( dedupedInput.size() ) );

	{
		QSqlQuery drop( db );
		if( !drop.exec( QStringLiteral( "DROP TABLE IF EXISTS tcp_resort_paths" ) ) ){
			if( errorOut ){
				*errorOut = drop.lastError().text();
			}
			return false;
		}
	}
	{
		QSqlQuery create( db );
		if( !create.exec(
			QStringLiteral( "CREATE TEMP TABLE tcp_resort_paths (path text PRIMARY KEY)" ) ) ){
			if( errorOut ){
				*errorOut = create.lastError().text();
			}
			return false;
		}
	}

	for( int offset = 0; offset < dedupedInput.size(); offset += kTcpCmsReorderInsertBatchSize ){
		const int batchCount = qMin(
			kTcpCmsReorderInsertBatchSize,
			dedupedInput.size() - offset );
		QString insertSql = QStringLiteral( "INSERT INTO tcp_resort_paths (path) VALUES " );
		for( int i = 0; i < batchCount; ++i ){
			if( i > 0 ){
				insertSql += QLatin1Char( ',' );
			}
			insertSql += QStringLiteral( "(?)" );
		}

		QSqlQuery insert( db );
		if( !insert.prepare( insertSql ) ){
			if( errorOut ){
				*errorOut = insert.lastError().text();
			}
			return false;
		}
		for( int i = 0; i < batchCount; ++i ){
			insert.addBindValue( dedupedInput.at( offset + i ) );
		}
		if( !insert.exec() ){
			if( errorOut ){
				*errorOut = insert.lastError().text();
			}
			return false;
		}
	}

	QString sql = QStringLiteral(
		"SELECT c.file_and_path FROM content c"
		" INNER JOIN tcp_resort_paths t ON t.path = c.file_and_path"
		" LEFT JOIN product p ON p.id = c.product_id " );
	sql += poseScanGalleryOrderByForContentQuery( sortMode, sortAscending );

	QSqlQuery query( db );
	query.setForwardOnly( true );
	if( !query.exec( sql ) ){
		if( errorOut ){
			*errorOut = query.lastError().text();
		}
		return false;
	}
	return finishOrderedPaths( query );
}

QVariantList buildQueryBindValues(
	bool useRecursiveCategories,
	const QList<qint64>& categoryIds,
	const QList<qint64>& compatibilityBaseIds,
	const QStringList& contentTypeNames )
{
	QVariantList values;
	if( useRecursiveCategories ){
		values.append( categoryIds.at( 0 ) );
	}
	for( qint64 compatId : compatibilityBaseIds ){
		values.append( compatId );
	}
	for( qint64 compatId : compatibilityBaseIds ){
		values.append( compatId );
	}
	if( !useRecursiveCategories ){
		for( qint64 categoryId : categoryIds ){
			values.append( categoryId );
		}
	}
	for( const QString& typeName : contentTypeNames ){
		values.append( typeName );
	}
	return values;
}

void bindQueryParams(
	QSqlQuery& query,
	bool useRecursiveCategories,
	const QList<qint64>& categoryIds,
	const QList<qint64>& compatibilityBaseIds,
	const QStringList& contentTypeNames,
	DzAssetMgr* /*assetMgr*/ )
{
	for( const QVariant& value : buildQueryBindValues(
			 useRecursiveCategories,
			 categoryIds,
			 compatibilityBaseIds,
			 contentTypeNames ) ){
		query.addBindValue( value );
	}
}

struct TcpCmsPoseQueryJob {
	PgConnectionParams params;
	QString appDir;
	QString sql;
	QVariantList bindValues;
	bool collectTileLabels{ false };
};

struct TcpCmsPoseQueryWorkerResult {
	QStringList relPaths;
	QHash<QString, QString> tileLabelsByPath;
	QString error;
	bool ok{ false };
};

TcpCmsPoseQueryWorkerResult executeCmsPoseQueryWorker( TcpCmsPoseQueryJob job )
{
	TcpCmsPoseQueryWorkerResult result;
	const QString connectionName = QStringLiteral( "TurboMetaBotBrowserCms-worker-%1" )
		.arg( quintptr( QThread::currentThreadId() ) );

	QSqlDatabase db;
	if( !openDatabaseWithParams( job.params, connectionName, job.appDir, db, &result.error ) ){
		return result;
	}

	auto detachWorkerDb = [&db]() {
		if( db.isValid() && db.isOpen() ){
			db.close();
		}
		db = QSqlDatabase();
	};

	QSqlQuery query( db );
	query.setForwardOnly( true );
	if( !query.prepare( job.sql ) ){
		result.error = QStringLiteral( "CMS DB prepare failed: %1" )
			.arg( query.lastError().text() );
		detachWorkerDb();
		releaseConnection( connectionName );
		return result;
	}

	for( const QVariant& value : job.bindValues ){
		query.addBindValue( value );
	}

	if( !query.exec() ){
		result.error = QStringLiteral( "CMS DB exec failed: %1" )
			.arg( query.lastError().text() );
		detachWorkerDb();
		releaseConnection( connectionName );
		return result;
	}

	while( query.next() ){
		const QString relPath = query.value( 0 ).toString().trimmed();
		if( relPath.isEmpty() ){
			continue;
		}
		result.relPaths.append( relPath );
		if( job.collectTileLabels ){
			const QString filename = query.value( 1 ).toString();
			const QString label = cmsTileLabelFromFilename( filename );
			if( !label.isEmpty() ){
				result.tileLabelsByPath.insert( cmsScanPathKey( relPath ), label );
			}
		}
	}

	query.finish();
	detachWorkerDb();
	releaseConnection( connectionName );
	result.ok = true;
	return result;
}

} // namespace

void tcpSetCmsDatabaseOverride(
	const QString& host,
	int port,
	const QString& database,
	const QString& user,
	const QString& password,
	const QString& connectOptions )
{
	QMutexLocker locker( &g_cmsOverrideMutex );
	g_cmsOverride = {};
	g_cmsOverride.host = host.trimmed();
	g_cmsOverride.port = port;
	g_cmsOverride.database = database.trimmed();
	g_cmsOverride.user = user.trimmed();
	g_cmsOverride.password = password;
	g_cmsOverride.connectOptions = connectOptions.trimmed();
	g_cmsOverride.enabled = !g_cmsOverride.host.isEmpty();
}

void tcpClearCmsDatabaseOverride()
{
	QMutexLocker locker( &g_cmsOverrideMutex );
	g_cmsOverride = {};
}

bool tcpCmsDatabaseOverrideActive()
{
	QMutexLocker locker( &g_cmsOverrideMutex );
	return g_cmsOverride.enabled && !g_cmsOverride.host.trimmed().isEmpty();
}

QString cmsPoseScanOrderBySqlClause()
{
	return QStringLiteral(
		" ORDER BY LOWER(sub.filename) ASC, sub.filename ASC, sub.file_and_path ASC" );
}

bool orderRelPathsViaCmsDatabase(
	DzAssetMgr* assetMgr,
	QStringList& relPathsInOut,
	QString* errorOut,
	TcpPoseGallerySortMode sortMode,
	bool sortAscending )
{
	return orderRelPathsViaCmsDatabaseImpl(
		assetMgr, relPathsInOut, errorOut, sortMode, sortAscending );
}

bool collectPoseRelPathsViaCmsDatabase(
	DzAssetMgr* assetMgr,
	const QStringList& categoryPaths,
	bool includeSubcategories,
	const QList<qint64>& compatibilityBaseIds,
	QStringList& relPathsOut,
	QString* errorOut,
	const TcpCategoryScanProgressFn& onProgress,
	QHash<QString, QString>* cmsTileLabelsByPathOut,
	TcpPoseGallerySortMode sortMode,
	bool sortAscending,
	TcpCmsTierBContentScope contentScope,
	TcpCmsCompatFilterExpansion compatExpansion )
{
	relPathsOut.clear();
	if( cmsTileLabelsByPathOut ){
		cmsTileLabelsByPathOut->clear();
	}
	if( !assetMgr || categoryPaths.isEmpty() ){
		if( errorOut ){
			*errorOut = QStringLiteral( "CMS DB query: missing category paths" );
		}
		return false;
	}
	if( !assetMgr->haveDatabase() ){
		if( errorOut ){
			*errorOut = QStringLiteral( "AssetMgr reports CMS database unavailable" );
		}
		return false;
	}

	const QList<qint64> categoryIds = resolveCategoryIds( assetMgr, categoryPaths );
	if( categoryIds.isEmpty() ){
		if( errorOut ){
			*errorOut = QStringLiteral( "CMS DB query: no CMS category IDs resolved" );
		}
		return false;
	}

	QStringList contentTypes;
	if( contentScope == TcpCmsTierBContentScope::PoseDufOnly ){
		contentTypes << DZ_PRESET_POSE_TYPE << DZ_PRESET_POSE_HIERARCHICAL_TYPE;
	}

	const bool useRecursiveCategories = includeSubcategories && categoryIds.size() == 1;

	QStringList categoryIdStrings;
	for( qint64 id : categoryIds ){
		categoryIdStrings.append( QString::number( id ) );
	}
	QStringList compatIdStrings;
	for( qint64 id : compatibilityBaseIds ){
		compatIdStrings.append( QString::number( id ) );
	}
	tcpBrowserLog(
		QStringLiteral(
			"[scan] CMS DB query IDs: categories=[%1] compat=[%2] recursiveCats=%3 contentScope=%4 compatExpansion=%5" )
			.arg( categoryIdStrings.join( QStringLiteral( ", " ) ) )
			.arg( compatIdStrings.join( QStringLiteral( ", " ) ) )
			.arg( useRecursiveCategories ? QStringLiteral( "yes" ) : QStringLiteral( "no" ) )
			.arg( contentScope == TcpCmsTierBContentScope::PoseDufOnly ?
				QStringLiteral( "poseDuf" ) :
				QStringLiteral( "categoryContent" ) )
			.arg( compatExpansion == TcpCmsCompatFilterExpansion::Hierarchy ?
				QStringLiteral( "hierarchy" ) :
				QStringLiteral( "exactSeeds" ) ) );

	const QString sql = buildPoseQuerySql(
		useRecursiveCategories,
		categoryIds.size(),
		compatibilityBaseIds.size(),
		contentTypes.size(),
		sortMode,
		sortAscending,
		contentScope,
		compatExpansion );

	TcpCmsPoseQueryJob job;
	job.params = buildConnectionParams( assetMgr );
	job.appDir = QCoreApplication::applicationDirPath();
	job.sql = sql;
	job.bindValues = buildQueryBindValues(
		useRecursiveCategories,
		categoryIds,
		compatibilityBaseIds,
		contentTypes );
	job.collectTileLabels = ( cmsTileLabelsByPathOut != nullptr );

	tcpBrowserLog( QStringLiteral( "[scan] CMS DB query dispatching to worker thread" ) );

	QFuture<TcpCmsPoseQueryWorkerResult> future = QtConcurrent::run(
		[job]() { return executeCmsPoseQueryWorker( job ); } );

	while( !future.isFinished() ){
		if( TcpBrowserInstanceRegistry::instance().isApplicationShuttingDown() ){
			if( errorOut ){
				*errorOut = QStringLiteral( "CMS DB query aborted during application shutdown" );
			}
			return false;
		}
		QCoreApplication::processEvents( QEventLoop::ExcludeUserInputEvents, 50 );
	}

	if( TcpBrowserInstanceRegistry::instance().isApplicationShuttingDown() ){
		if( errorOut ){
			*errorOut = QStringLiteral( "CMS DB query aborted during application shutdown" );
		}
		return false;
	}

	const TcpCmsPoseQueryWorkerResult workerResult = future.result();
	if( !workerResult.ok ){
		if( errorOut ){
			*errorOut = workerResult.error;
		}
		return false;
	}

	relPathsOut = workerResult.relPaths;
	if( cmsTileLabelsByPathOut ){
		*cmsTileLabelsByPathOut = workerResult.tileLabelsByPath;
	}

	if( onProgress && !relPathsOut.isEmpty() ){
		onProgress(
			relPathsOut.size(),
			0,
			QObject::tr( "CMS database query... %1 path(s)" ).arg( relPathsOut.size() ) );
		if( TcpBrowserInstanceRegistry::instance().isApplicationShuttingDown() ){
			if( errorOut ){
				*errorOut = QStringLiteral( "CMS DB query aborted during application shutdown" );
			}
			return false;
		}
		QCoreApplication::processEvents( QEventLoop::ExcludeUserInputEvents );
		if( TcpBrowserInstanceRegistry::instance().isApplicationShuttingDown() ){
			if( errorOut ){
				*errorOut = QStringLiteral( "CMS DB query aborted during application shutdown" );
			}
			return false;
		}
	}

	if( relPathsOut.isEmpty() ){
		if( contentScope == TcpCmsTierBContentScope::PoseDufOnly ){
			if( errorOut ){
				*errorOut = QStringLiteral( "CMS DB query returned zero .duf paths" );
			}
			return false;
		}
		tcpBrowserLog( QStringLiteral( "[scan] CMS DB query OK: 0 path(s)" ) );
		return true;
	}

	tcpBrowserLog(
		QStringLiteral( "[scan] CMS DB query OK: %1 distinct path(s)" )
			.arg( relPathsOut.size() ) );
	return true;
}

namespace {

bool tableNameMatchesProbeFocus( const QString& tableName )
{
	static const QStringList focus{
		QStringLiteral( "content" ),
		QStringLiteral( "category_content" ),
		QStringLiteral( "compatibility_base_content" ),
		QStringLiteral( "product" ),
		QStringLiteral( "tblcategories" ),
		QStringLiteral( "tblcompatibilitybase" ),
		QStringLiteral( "tbltype" ),
	};

	const QString lower = tableName.trimmed().toLower();
	if( focus.contains( lower ) ){
		return true;
	}
	return lower.contains( QStringLiteral( "compat" ) ) ||
		lower.contains( QStringLiteral( "category" ) ) ||
		lower.contains( QStringLiteral( "content" ) );
}

void writeLine( QTextStream& out, const QString& line )
{
	out << line << QLatin1Char( '\n' );
}

void appendQueryResultTable(
	QTextStream& out,
	QSqlDatabase& db,
	const QString& title,
	const QString& sql,
	int maxRows = 500 )
{
	writeLine( out, QString() );
	writeLine( out, QStringLiteral( "=== %1 ===" ).arg( title ) );
	writeLine( out, QStringLiteral( "SQL: %1" ).arg( sql ) );

	QSqlQuery query( db );
	if( !query.exec( sql ) ){
		writeLine(
			out,
			QStringLiteral( "ERROR: %1" ).arg( query.lastError().text() ) );
		return;
	}

	const QSqlRecord record = query.record();
	QStringList headers;
	for( int c = 0; c < record.count(); ++c ){
		headers.append( record.fieldName( c ) );
	}
	writeLine( out, headers.join( QStringLiteral( "\t" ) ) );

	int rows = 0;
	while( query.next() ){
		QStringList cells;
		for( int c = 0; c < record.count(); ++c ){
			const QVariant value = query.value( c );
			QString text = value.isNull() ? QStringLiteral( "(null)" ) : value.toString();
			text.replace( QLatin1Char( '\t' ), QLatin1Char( ' ' ) );
			text.replace( QLatin1Char( '\n' ), QLatin1Char( ' ' ) );
			cells.append( text );
		}
		writeLine( out, cells.join( QStringLiteral( "\t" ) ) );
		++rows;
		if( rows >= maxRows ){
			writeLine( out, QStringLiteral( "... truncated at %1 row(s)" ).arg( maxRows ) );
			break;
		}
	}
	if( rows == 0 ){
		writeLine( out, QStringLiteral( "(no rows)" ) );
	}
}

} // namespace

bool runCmsDatabaseSchemaProbe(
	DzAssetMgr* assetMgr,
	const QString& outputFilePath,
	QString* errorOut )
{
	if( !assetMgr ){
		if( errorOut ){
			*errorOut = QStringLiteral( "AssetMgr unavailable" );
		}
		return false;
	}

	QMutexLocker dbLock( &g_cmsDbMutex );

	QSqlDatabase db;
	if( !openDatabase( assetMgr, db, errorOut ) ){
		return false;
	}
	MainThreadCmsConnectionGuard connectionGuard;

	QString path = outputFilePath.trimmed();
	if( path.isEmpty() ){
		const QString docs =
			QStandardPaths::writableLocation( QStandardPaths::DocumentsLocation );
		path = QDir( docs ).filePath(
			QStringLiteral( "DAZ 3D/Studio/cms_db_schema_probe_report.txt" ) );
	}

	QDir().mkpath( QFileInfo( path ).absolutePath() );

	QFile file( path );
	if( !file.open( QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate ) ){
		if( errorOut ){
			*errorOut = QStringLiteral( "Cannot write report: %1" ).arg( path );
		}
		return false;
	}

	QTextStream out( &file );
	out.setEncoding( QStringConverter::Utf8 );

	const PgConnectionParams params = buildConnectionParams( assetMgr );

	writeLine(
		out,
		QStringLiteral( "TurboMetaBot CMS Database Schema Probe" ) );
	writeLine(
		out,
		QStringLiteral( "Generated: %1" )
			.arg( QDateTime::currentDateTime().toString( Qt::ISODate ) ) );
	writeLine(
		out,
		QStringLiteral(
			"Connection: host=%1 port=%2 db=%3 user=%4 cluster=%5" )
			.arg( params.host )
			.arg( params.port )
			.arg( params.database )
			.arg( params.user )
			.arg( cmsClusterDirectory( assetMgr ) ) );
	writeLine(
		out,
		QStringLiteral(
			"Purpose: document live PostgreSQL schema for Tier B pose queries (see docs/CMS_DATABASE_SCHEMA.md)." ) );
	writeLine(
		out,
		QStringLiteral(
			"Re-run: scripts/probes/cms_db_schema_probe.dsa (requires plugin API rev 58+)." ) );

	appendQueryResultTable(
		out,
		db,
		QStringLiteral( "PostgreSQL version" ),
		QStringLiteral( "SELECT version()" ),
		1 );

	appendQueryResultTable(
		out,
		db,
		QStringLiteral( "Schemas (non-system)" ),
		QStringLiteral(
			"SELECT nspname FROM pg_catalog.pg_namespace"
			" WHERE nspname NOT LIKE 'pg_%' AND nspname <> 'information_schema'"
			" ORDER BY nspname" ),
		100 );

	appendQueryResultTable(
		out,
		db,
		QStringLiteral( "User tables (pg_catalog, all non-system schemas)" ),
		QStringLiteral(
			"SELECT n.nspname AS schema_name, c.relname AS table_name,"
			" pg_catalog.pg_size_pretty(pg_catalog.pg_total_relation_size(c.oid)) AS total_size,"
			" c.reltuples::bigint AS est_rows"
			" FROM pg_catalog.pg_class c"
			" JOIN pg_catalog.pg_namespace n ON n.oid = c.relnamespace"
			" WHERE n.nspname NOT IN ('pg_catalog', 'information_schema')"
			" AND c.relkind IN ('r','v','m')"
			" ORDER BY n.nspname, c.relname" ),
		2000 );

	appendQueryResultTable(
		out,
		db,
		QStringLiteral( "User columns (pg_catalog, all non-system schemas)" ),
		QStringLiteral(
			"SELECT n.nspname AS schema_name, c.relname AS table_name,"
			" a.attnum AS ordinal, a.attname AS column_name,"
			" pg_catalog.format_type(a.atttypid, a.atttypmod) AS pg_type,"
			" NOT a.attnotnull AS nullable"
			" FROM pg_catalog.pg_attribute a"
			" JOIN pg_catalog.pg_class c ON a.attrelid = c.oid"
			" JOIN pg_catalog.pg_namespace n ON c.relnamespace = n.oid"
			" WHERE n.nspname NOT IN ('pg_catalog', 'information_schema')"
			" AND a.attnum > 0 AND NOT a.attisdropped"
			" ORDER BY n.nspname, c.relname, a.attnum" ),
		8000 );

	writeLine( out, QString() );
	writeLine( out, QStringLiteral( "=== Focus tables (column list) ===" ) );

	QSqlQuery tableQuery( db );
	if( tableQuery.exec(
			QStringLiteral(
				"SELECT n.nspname, c.relname FROM pg_catalog.pg_class c"
				" JOIN pg_catalog.pg_namespace n ON n.oid = c.relnamespace"
				" WHERE n.nspname NOT IN ('pg_catalog', 'information_schema')"
				" AND c.relkind = 'r'"
				" ORDER BY n.nspname, c.relname" ) ) ){
		while( tableQuery.next() ){
			const QString tableName = tableQuery.value( 1 ).toString();
			if( !tableNameMatchesProbeFocus( tableName ) ){
				continue;
			}
			appendQueryResultTable(
				out,
				db,
				QStringLiteral( "Columns: %1" ).arg( tableName ),
				QStringLiteral(
					"SELECT a.attnum AS ordinal, a.attname AS column_name,"
					" pg_catalog.format_type(a.atttypid, a.atttypmod) AS pg_type,"
					" NOT a.attnotnull AS nullable"
					" FROM pg_catalog.pg_attribute a"
					" JOIN pg_catalog.pg_class c ON a.attrelid = c.oid"
					" JOIN pg_catalog.pg_namespace n ON c.relnamespace = n.oid"
					" WHERE n.nspname NOT IN ('pg_catalog', 'information_schema')"
					" AND c.relname = '%1'"
					" AND a.attnum > 0 AND NOT a.attisdropped"
					" ORDER BY a.attnum" )
					.arg( tableName ),
				500 );
		}
	}

	appendQueryResultTable(
		out,
		db,
		QStringLiteral( "Foreign keys (dzcontent)" ),
		QStringLiteral(
			"SELECT tc.table_schema, tc.table_name, kcu.column_name,"
			" ccu.table_schema AS foreign_table_schema, ccu.table_name AS foreign_table,"
			" ccu.column_name AS foreign_column"
			" FROM information_schema.table_constraints tc"
			" JOIN information_schema.key_column_usage kcu"
			"  ON tc.constraint_name = kcu.constraint_name"
			"  AND tc.table_schema = kcu.table_schema"
			" JOIN information_schema.constraint_column_usage ccu"
			"  ON ccu.constraint_name = tc.constraint_name"
			"  AND ccu.table_schema = tc.table_schema"
			" WHERE tc.constraint_type = 'FOREIGN KEY'"
			" AND tc.table_schema = 'dzcontent'"
			" ORDER BY tc.table_name, kcu.ordinal_position" ),
		2000 );

	appendQueryResultTable(
		out,
		db,
		QStringLiteral( "Pose-related types (tblType / fldType)" ),
		QStringLiteral(
			"SELECT * FROM \"tblType\""
			" WHERE \"fldType\" ILIKE '%Pose%'"
			" ORDER BY \"RecID\"" ),
		200 );

	// Resolve sample RecIDs via SDK on *this* install — never hard-code another
	// machine's category / compatibility IDs into the probe report.
	qint64 sampleCategoryId = -1;
	qint64 sampleCompatId = -1;
	QString sampleCategoryPath;
	QString sampleCompatPath;
	if( assetMgr ){
		const QStringList categoryCandidates = {
			QStringLiteral( "Default/Poses/By Function/Standing" ),
			QStringLiteral( "Default/Poses" ),
			QStringLiteral( "Default" )
		};
		for( const QString& candidate : categoryCandidates ){
			const qint64 id = assetMgr->findCategoryID( candidate, false );
			if( id > 0 ){
				sampleCategoryId = id;
				sampleCategoryPath = candidate;
				break;
			}
		}
		const QStringList compatCandidates = {
			QStringLiteral( "/Genesis 9/Base" ),
			QStringLiteral( "/Genesis 8/Female" ),
			QStringLiteral( "/Genesis 8/Male" )
		};
		for( const QString& candidate : compatCandidates ){
			const qint64 id = assetMgr->findCompatibilityBaseID( candidate, false );
			if( id > 0 ){
				sampleCompatId = id;
				sampleCompatPath = candidate;
				break;
			}
		}
	}

	writeLine( out, QString() );
	writeLine(
		out,
		QStringLiteral(
			"NOTE: Sample RecIDs and COUNT diagnostics below are local to this install." ) );
	writeLine(
		out,
		QStringLiteral(
			"Do not publish probe reports or paste row counts into the public docs." ) );

	if( sampleCompatId > 0 ){
		appendQueryResultTable(
			out,
			db,
			QStringLiteral( "Sample compatibility base RecID=%1 (%2)" )
				.arg( sampleCompatId )
				.arg( sampleCompatPath ),
			QStringLiteral( "SELECT * FROM \"tblCompatibilityBase\" WHERE \"RecID\" = %1" )
				.arg( sampleCompatId ),
			5 );
	}
	else {
		writeLine(
			out,
			QStringLiteral(
				"Sample compatibility base: skipped (SDK findCompatibilityBaseID found none)" ) );
	}

	if( sampleCategoryId > 0 ){
		appendQueryResultTable(
			out,
			db,
			QStringLiteral( "Sample category RecID=%1 (%2)" )
				.arg( sampleCategoryId )
				.arg( sampleCategoryPath ),
			QStringLiteral( "SELECT * FROM \"tblCategories\" WHERE \"RecID\" = %1" )
				.arg( sampleCategoryId ),
			5 );

		appendQueryResultTable(
			out,
			db,
			QStringLiteral(
				"Diagnostic: installed pose .duf in category subtree %1 (no compat filter)" )
				.arg( sampleCategoryId ),
			QStringLiteral(
				"WITH RECURSIVE cat_children(\"RecID\") AS ("
				"  SELECT \"RecID\" FROM \"tblCategories\" WHERE \"RecID\" = %1"
				"  UNION ALL"
				"  SELECT cat.\"RecID\" FROM \"tblCategories\" cat"
				"  INNER JOIN cat_children parent ON cat.\"fldCategoryParent\" = parent.\"RecID\""
				")"
				" SELECT COUNT(DISTINCT c.id) AS pose_duf_count"
				" FROM content c"
				" INNER JOIN category_content cc ON cc.content_id = c.id"
				" INNER JOIN \"tblType\" t ON t.\"RecID\" = c.content_type_id"
				" WHERE cc.category_id IN (SELECT \"RecID\" FROM cat_children)"
				" AND c.user_facing = 't' AND c.is_installed = 't' AND c.hide = 'f'"
				" AND LOWER(c.file_and_path) LIKE '%.duf'"
				" AND t.\"fldType\" IN ('Preset/Pose', 'Preset/Pose/Hierarchical')" )
				.arg( sampleCategoryId ),
			5 );
	}
	else {
		writeLine(
			out,
			QStringLiteral(
				"Sample category / pose COUNT diagnostics: skipped (SDK findCategoryID found none)" ) );
	}

	if( sampleCategoryId > 0 && sampleCompatId > 0 ){
		appendQueryResultTable(
			out,
			db,
			QStringLiteral(
				"Diagnostic: pose scan-shaped COUNT (cat %1 + compat seed %2 + vendor cc filter)" )
				.arg( sampleCategoryId )
				.arg( sampleCompatId ),
			QStringLiteral(
				"WITH RECURSIVE cat_children(\"RecID\") AS ("
				"  SELECT \"RecID\" FROM \"tblCategories\" WHERE \"RecID\" = %1"
				"  UNION ALL"
				"  SELECT cat.\"RecID\" FROM \"tblCategories\" cat"
				"  INNER JOIN cat_children parent ON cat.\"fldCategoryParent\" = parent.\"RecID\""
				"),"
				"compat_up(\"RecID\", \"fldCompatibilityBaseParent\") AS ("
				"  SELECT \"RecID\", \"fldCompatibilityBaseParent\" FROM \"tblCompatibilityBase\" WHERE \"RecID\" = %2"
				"  UNION ALL"
				"  SELECT p.\"RecID\", p.\"fldCompatibilityBaseParent\" FROM \"tblCompatibilityBase\" p"
				"  INNER JOIN compat_up n ON p.\"RecID\" = n.\"fldCompatibilityBaseParent\""
				"),"
				"compat_down(\"RecID\", \"fldCompatibilityBaseParent\") AS ("
				"  SELECT \"RecID\", \"fldCompatibilityBaseParent\" FROM \"tblCompatibilityBase\" WHERE \"RecID\" = %2"
				"  UNION ALL"
				"  SELECT ch.\"RecID\", ch.\"fldCompatibilityBaseParent\" FROM \"tblCompatibilityBase\" ch"
				"  INNER JOIN compat_down n ON ch.\"fldCompatibilityBaseParent\" = n.\"RecID\""
				"  WHERE ch.\"fldIsFilter\" = 'f'"
				"),"
				"compat_nodes(\"RecID\") AS ("
				"  SELECT \"RecID\" FROM compat_up UNION SELECT \"RecID\" FROM compat_down"
				")"
				" SELECT COUNT(DISTINCT c.file_and_path) AS pose_duf_paths"
				" FROM content c"
				" INNER JOIN category_content cc ON cc.content_id = c.id"
				" INNER JOIN \"tblType\" t ON t.\"RecID\" = c.content_type_id"
				" WHERE cc.category_id IN (SELECT \"RecID\" FROM cat_children)"
				" AND (cc.is_vendor = 'f' OR cc.show_vendor_categorization = 't')"
				" AND c.user_facing = 't' AND c.is_installed = 't' AND c.hide = 'f'"
				" AND LOWER(c.file_and_path) LIKE '%.duf'"
				" AND t.\"fldType\" IN ('Preset/Pose', 'Preset/Pose/Hierarchical')"
				" AND ("
				"  c.compatibility_base_id IN (SELECT \"RecID\" FROM compat_nodes)"
				"  OR EXISTS ("
				"    SELECT 1 FROM compatibility_base_content cbc"
				"    WHERE cbc.content_id = c.id"
				"    AND cbc.compatibility_base_id IN (SELECT \"RecID\" FROM compat_nodes)"
				"  )"
				" )" )
				.arg( sampleCategoryId )
				.arg( sampleCompatId ),
			5 );
	}

	writeLine( out, QString() );
	writeLine( out, QStringLiteral( "=== End of probe report ===" ) );
	writeLine( out, path );

	file.close();

	tcpBrowserLog(
		QStringLiteral( "[probe] CMS DB schema report written: %1" ).arg( path ) );
	return true;
}
