#pragma once

#include <QString>

/** Smart Content category root loaded in the browser tree (Default and descendants). */
inline QString tcpDefaultCategoryRoot()
{
	return QStringLiteral( "Default" );
}

inline bool tcpIsUnderDefaultCategoryRoot( const QString& path )
{
	const QString normalized = path.trimmed().replace( QLatin1Char( '\\' ), QLatin1Char( '/' ) );
	const QString root = tcpDefaultCategoryRoot();
	if( normalized.compare( root, Qt::CaseInsensitive ) == 0 ){
		return true;
	}
	return normalized.startsWith( root + QLatin1Char( '/' ), Qt::CaseInsensitive );
}

inline QString tcpDefaultCategoryPathPrefix()
{
	return tcpDefaultCategoryRoot() + QLatin1Char( '/' );
}

/** Populated containers must not be cleared synchronously — CTD at very large populations even detached. */
constexpr int kTcpSearchContainerInPlaceClearMaxAssets = 0;
