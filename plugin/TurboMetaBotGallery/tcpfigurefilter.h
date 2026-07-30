#pragma once

#include <QList>
#include <QString>

class DzAsset;

struct TcpFigureListEntry {
	QString label;
	QString compatibilityBase;
	qint64  compatibilityBaseId{ 0 };
};

namespace TcpFigureFilter {

/** 0 = none, 1 = selected figure, 2 = figure list */
enum Mode {
	None = 0,
	SelectedFigure = 1,
	FigureList = 2
};

QString defaultConfigPath();
/** Resolve figure_filter_list.json beside launcher script path or explicit config path. */
QString configPathBesideLauncher( const QString& launcherScriptOrDirPath );
QStringList candidateConfigPaths( const QString& requestedPath = QString() );
qint64 resolveCompatibilityBaseId( const QString& compatibilityBasePath );
qint64 resolvePoseCompatibilityBaseId( DzAsset* asset );
QList<TcpFigureListEntry> loadConfig( const QString& path, QString* statusMessage, QString* resolvedPathOut = nullptr );

} // namespace TcpFigureFilter
