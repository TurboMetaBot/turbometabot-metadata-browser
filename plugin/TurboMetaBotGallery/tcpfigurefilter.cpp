#include "tcpfigurefilter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>

#include "dzapp.h"
#include "dzasset.h"
#include "dzassetmgr.h"

namespace TcpFigureFilter {

namespace {

QString normalizePath( QString path )
{
	path = QDir::fromNativeSeparators( path.trimmed() );
	while( path.endsWith( QLatin1Char( '/' ) ) ){
		path.chop( 1 );
	}
	return path;
}

QString figureListFileName()
{
	return QStringLiteral( "figure_filter_list.json" );
}

QString joinPath( const QString& base, const QString& relative )
{
	if( base.trimmed().isEmpty() ){
		return normalizePath( relative );
	}
	return normalizePath( QDir( base ).filePath( relative ) );
}

QString configPathBesideLauncherImpl( const QString& launcherScriptOrDirPath )
{
	const QString trimmed = launcherScriptOrDirPath.trimmed();
	if( trimmed.isEmpty() ){
		return {};
	}

	QFileInfo info( trimmed );
	if( info.isFile() &&
		info.suffix().compare( QStringLiteral( "json" ), Qt::CaseInsensitive ) == 0 ){
		return normalizePath( info.absoluteFilePath() );
	}

	const QString dir = info.isDir() ? info.absoluteFilePath() : info.absolutePath();
	return joinPath( dir, figureListFileName() );
}

void appendUniquePath( QStringList& candidates, const QString& path )
{
	const QString normalized = normalizePath( path );
	if( normalized.isEmpty() || candidates.contains( normalized ) ){
		return;
	}
	candidates.append( normalized );
}

QList<TcpFigureListEntry> parseConfigFile(
	const QString& configPath, QString* statusMessage, bool* okOut )
{
	auto setStatus = [&]( const QString& msg ) {
		if( statusMessage ){
			*statusMessage = msg;
		}
	};

	if( okOut ){
		*okOut = false;
	}

	QFile file( configPath );
	if( !file.exists() ){
		setStatus(
			QStringLiteral( "Figure list: config not found at %1" ).arg( configPath ) );
		return {};
	}
	if( !file.open( QIODevice::ReadOnly ) ){
		setStatus(
			QStringLiteral( "Figure list: could not read %1" ).arg( configPath ) );
		return {};
	}

	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson( file.readAll(), &parseError );
	if( parseError.error != QJsonParseError::NoError || !doc.isObject() ){
		setStatus(
			QStringLiteral( "Figure list: invalid JSON in %1 (%2)" )
				.arg( configPath )
				.arg( parseError.errorString() ) );
		return {};
	}

	const QJsonArray figures = doc.object().value( QStringLiteral( "figures" ) ).toArray();
	if( figures.isEmpty() ){
		setStatus(
			QStringLiteral( "Figure list: no entries in %1" ).arg( configPath ) );
		return {};
	}

	QList<TcpFigureListEntry> entries;
	entries.reserve( figures.size() );
	QStringList skippedNotes;
	QStringList resolvedNotes;
	for( const QJsonValue& value : figures ){
		if( !value.isObject() ){
			continue;
		}
		const QJsonObject obj = value.toObject();
		const QString label = obj.value( QStringLiteral( "label" ) ).toString().trimmed();
		const QString base = obj.value( QStringLiteral( "compatibilityBase" ) ).toString().trimmed();
		if( label.isEmpty() || base.isEmpty() ){
			continue;
		}

		const qint64 baseId = resolveCompatibilityBaseId( base );
		if( !baseId ){
			skippedNotes.append(
				QStringLiteral( "Figure list: skipped \"%1\" — no CMS compatibility ID for %2" )
					.arg( label )
					.arg( base ) );
			continue;
		}

		entries.append( TcpFigureListEntry{ label, base, baseId } );
		resolvedNotes.append(
			QStringLiteral( "Figure list: \"%1\" -> CMS ID %2 (%3)" )
				.arg( label )
				.arg( baseId )
				.arg( base ) );
	}

	if( entries.isEmpty() ){
		QString msg =
			QStringLiteral( "Figure list: no resolvable entries in %1" ).arg( configPath );
		if( !skippedNotes.isEmpty() ){
			msg += QLatin1Char( '\n' ) + skippedNotes.join( QLatin1Char( '\n' ) );
		}
		setStatus( msg );
		return {};
	}

	if( okOut ){
		*okOut = true;
	}
	QString msg =
		QStringLiteral( "Figure list: loaded %1 entr%2 from %3." )
			.arg( entries.size() )
			.arg( entries.size() == 1 ? QStringLiteral( "y" ) : QStringLiteral( "ies" ) )
			.arg( configPath );
	if( !resolvedNotes.isEmpty() ){
		msg += QLatin1Char( '\n' ) + resolvedNotes.join( QLatin1Char( '\n' ) );
	}
	if( !skippedNotes.isEmpty() ){
		msg += QLatin1Char( '\n' ) + skippedNotes.join( QLatin1Char( '\n' ) );
	}
	setStatus( msg );
	return entries;
}

} // namespace

QString configPathBesideLauncher( const QString& launcherScriptOrDirPath )
{
	return configPathBesideLauncherImpl( launcherScriptOrDirPath );
}

qint64 resolveCompatibilityBaseId( const QString& compatibilityBasePath )
{
	DzAssetMgr* assetMgr = dzApp ? dzApp->getAssetMgr() : nullptr;
	if( !assetMgr ){
		return 0;
	}

	const QString trimmed = compatibilityBasePath.trimmed();
	if( trimmed.isEmpty() ){
		return 0;
	}

	QStringList candidates;
	candidates << trimmed;
	if( trimmed.startsWith( QLatin1Char( '/' ) ) ){
		candidates << trimmed.mid( 1 );
	} else {
		candidates << ( QLatin1Char( '/' ) + trimmed );
	}

	for( const QString& candidate : candidates ){
		const qint64 id = assetMgr->findCompatibilityBaseID( candidate, false );
		if( id ){
			return id;
		}
	}

	return 0;
}

qint64 resolvePoseCompatibilityBaseId( DzAsset* asset )
{
	if( !asset ){
		return 0;
	}

	const qint64 directId = asset->getCompatibilityBaseID();
	if( directId ){
		return directId;
	}

	const QString compatBase = asset->getCompatibilityBase().trimmed();
	if( compatBase.isEmpty() ){
		return 0;
	}

	return resolveCompatibilityBaseId( compatBase );
}

QStringList candidateConfigPaths( const QString& requestedPath )
{
	QStringList candidates;
	appendUniquePath( candidates, configPathBesideLauncher( requestedPath ) );
	if( !requestedPath.trimmed().isEmpty() ){
		appendUniquePath( candidates, normalizePath( requestedPath ) );
	}
	return candidates;
}

QString defaultConfigPath()
{
	return {};
}

QList<TcpFigureListEntry> loadConfig(
	const QString& path, QString* statusMessage, QString* resolvedPathOut )
{
	auto setStatus = [&]( const QString& msg ) {
		if( statusMessage ){
			*statusMessage = msg;
		}
	};

	if( resolvedPathOut ){
		resolvedPathOut->clear();
	}

	const QStringList candidates = candidateConfigPaths( path );
	if( candidates.isEmpty() ){
		setStatus(
			QStringLiteral( "Figure list: no config path — launcher must call setFigureListConfigPath "
				"(figure_filter_list.json beside TurboMetaBot.dsa)." ) );
		return {};
	}

	QStringList attemptNotes;
	for( const QString& configPath : candidates ){
		bool ok = false;
		const QList<TcpFigureListEntry> entries = parseConfigFile( configPath, statusMessage, &ok );
		if( ok ){
			if( resolvedPathOut ){
				*resolvedPathOut = configPath;
			}
			return entries;
		}
		if( statusMessage && !statusMessage->isEmpty() ){
			attemptNotes.append( *statusMessage );
		}
	}

	setStatus(
		QStringLiteral( "Figure list: could not load config. Tried:\n%1\nUsing empty list." )
			.arg( attemptNotes.join( QLatin1Char( '\n' ) ) ) );
	return {};
}

} // namespace TcpFigureFilter
