#include "InjectorCompatibilityPaths.h"

#include "TmbiDiagTrace.h"

#include <QCollator>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTextStream>
#include <QVariant>
#include <QXmlStreamReader>

#include "dzapp.h"
#include "dzassetmgr.h"

#include <algorithm>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace InjectorCompatibilityPaths {
namespace {

constexpr Qt::CaseSensitivity kCi = Qt::CaseInsensitive;
constexpr auto kCmsConnection = "tmbi_injector_compat_cms";

QStringList g_cachedPaths;
Source g_cachedSource = Source::None;
QString g_cachedDetail;
bool g_cacheLoaded = false;
QStringList g_sessionMints;

struct PgParams {
	QString host = QStringLiteral("127.0.0.1");
	int port = 0;
	QString database = QStringLiteral("Content");
	QString user = QStringLiteral("dzcms");
	QString password;
};

void applyDsnKey(const QString& keyRaw, const QString& valueRaw, PgParams& out)
{
	const QString key = keyRaw.trimmed().toLower();
	const QString value = valueRaw.trimmed();
	if (key == QLatin1String("host") || key == QLatin1String("server")) {
		out.host = value;
	} else if (key == QLatin1String("port")) {
		out.port = value.toInt();
	} else if (key == QLatin1String("dbname") || key == QLatin1String("database")) {
		out.database = value;
	} else if (key == QLatin1String("user") || key == QLatin1String("uid")) {
		out.user = value;
	} else if (key == QLatin1String("password") || key == QLatin1String("pwd")) {
		out.password = value;
	}
}

void parseDsn(const QString& dsn, PgParams& out)
{
	const QString trimmed = dsn.trimmed();
	if (trimmed.isEmpty()) {
		return;
	}
	const QChar sep = trimmed.contains(QLatin1Char(';')) ? QLatin1Char(';') : QLatin1Char(' ');
	for (const QString& token : trimmed.split(sep, Qt::SkipEmptyParts)) {
		const int eq = token.indexOf(QLatin1Char('='));
		if (eq <= 0) {
			continue;
		}
		applyDsnKey(token.left(eq), token.mid(eq + 1), out);
	}
}

int readClusterPort(const QString& clusterDir)
{
	if (clusterDir.isEmpty()) {
		return 0;
	}
	QFile pidFile(QDir(clusterDir).filePath(QStringLiteral("postmaster.pid")));
	if (pidFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
		const QStringList lines =
			QString::fromUtf8(pidFile.readAll()).split(QLatin1Char('\n'));
		if (lines.size() >= 4) {
			bool ok = false;
			const int port = lines.at(3).trimmed().toInt(&ok);
			if (ok && port > 0) {
				return port;
			}
		}
	}
	QFile conf(QDir(clusterDir).filePath(QStringLiteral("postgresql.conf")));
	if (!conf.open(QIODevice::ReadOnly | QIODevice::Text)) {
		return 0;
	}
	static const QRegularExpression portLine(QStringLiteral("^\\s*port\\s*=\\s*(\\d+)\\s*$"),
											 QRegularExpression::CaseInsensitiveOption);
	QTextStream stream(&conf);
	while (!stream.atEnd()) {
		const QRegularExpressionMatch m = portLine.match(stream.readLine().trimmed());
		if (m.hasMatch()) {
			return m.captured(1).toInt();
		}
	}
	return 0;
}

QString cmsClusterDirectory(DzAssetMgr* assetMgr)
{
	QStringList candidates;
	if (assetMgr) {
		const QString dbPath = QDir::cleanPath(assetMgr->getDatabaseFilePath().trimmed());
		if (!dbPath.isEmpty()) {
			candidates.append(dbPath);
			candidates.append(QDir(dbPath).filePath(QStringLiteral("ContentCluster")));
		}
	}
	const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	const QString appData = env.value(QStringLiteral("APPDATA"));
	if (!appData.isEmpty()) {
		candidates.append(
			QDir(appData).filePath(QStringLiteral("DAZ 3D/cms/ContentCluster")));
	}
	for (const QString& c : candidates) {
		if (QFile::exists(QDir(c).filePath(QStringLiteral("postmaster.pid")))) {
			return QDir::cleanPath(c);
		}
	}
	return {};
}

PgParams buildPgParams(DzAssetMgr* assetMgr)
{
	PgParams params;
	if (assetMgr) {
		parseDsn(assetMgr->getDatabaseDsn(), params);
	}
	const int clusterPort = readClusterPort(cmsClusterDirectory(assetMgr));
	if (clusterPort > 0) {
		params.port = clusterPort;
	} else if (params.port <= 0) {
		params.port = 5432;
	}
	return params;
}

void releaseCmsConnection()
{
	const QString name = QLatin1String(kCmsConnection);
	if (!QSqlDatabase::contains(name)) {
		return;
	}
	{
		QSqlDatabase existing = QSqlDatabase::database(name);
		if (existing.isOpen()) {
			existing.close();
		}
	}
	QSqlDatabase::removeDatabase(name);
}

bool openCmsDatabase(DzAssetMgr* assetMgr, QSqlDatabase* dbOut, QString* errorOut)
{
	if (!dbOut) {
		return false;
	}
	if (!assetMgr || !assetMgr->haveDatabase()) {
		if (errorOut) {
			*errorOut = QStringLiteral("AssetMgr reports CMS database unavailable");
		}
		return false;
	}

	const PgParams params = buildPgParams(assetMgr);
	const QString appDir = QCoreApplication::applicationDirPath();
	if (!appDir.isEmpty()) {
		QCoreApplication::addLibraryPath(appDir + QStringLiteral("/sqldrivers"));
		QCoreApplication::addLibraryPath(appDir + QStringLiteral("/plugins/sqldrivers"));
	}

	releaseCmsConnection();
	QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QPSQL"), QLatin1String(kCmsConnection));
	if (!db.isValid()) {
		if (errorOut) {
			*errorOut = QStringLiteral("QPSQL driver missing");
		}
		releaseCmsConnection();
		return false;
	}
	db.setHostName(params.host);
	db.setPort(params.port);
	db.setDatabaseName(params.database);
	db.setUserName(params.user);
	db.setPassword(params.password);
	// Avoid multi-minute UI hangs when PostgreSQL is slow/unreachable.
	db.setConnectOptions(QStringLiteral("connect_timeout=3"));
	if (!db.open()) {
		if (errorOut) {
			*errorOut = db.lastError().text();
		}
		releaseCmsConnection();
		return false;
	}
	*dbOut = db;
	return true;
}

struct CompatRow {
	qlonglong id = 0;
	qlonglong parentId = 0;
	QString label;
};

QString buildPathFromParents(qlonglong id, const QHash<qlonglong, CompatRow>& byId)
{
	QStringList segments;
	QSet<qlonglong> seen;
	qlonglong cur = id;
	while (cur > 0 && byId.contains(cur) && !seen.contains(cur)) {
		seen.insert(cur);
		const CompatRow& row = byId[cur];
		if (!row.label.isEmpty()) {
			segments.prepend(row.label);
		}
		cur = row.parentId;
	}
	if (segments.isEmpty()) {
		return {};
	}
	return toSupportPath(segments.join(QLatin1Char('/')));
}

QStringList loadFromCms(QString* detailOut)
{
	DzAssetMgr* assetMgr = dzApp ? dzApp->getAssetMgr() : nullptr;
	QSqlDatabase db;
	QString error;
	tmbiDiagTrace(QStringLiteral("compat.cms.begin"));
	if (!openCmsDatabase(assetMgr, &db, &error)) {
		if (detailOut) {
			*detailOut = error;
		}
		tmbiDiagTrace(QStringLiteral("compat.cms.open_fail"), error);
		return {};
	}

	QSqlQuery query(db);
	// Full installed hierarchy. Parent-chain path build only — never call
	// getCompatibilityBase per RecID (that froze Studio for minutes).
	if (!query.exec(QStringLiteral(
			"SELECT \"RecID\", \"fldCompatibilityBase\", \"fldCompatibilityBaseParent\" "
			"FROM \"tblCompatibilityBase\""))) {
		if (detailOut) {
			*detailOut = query.lastError().text();
		}
		tmbiDiagTrace(QStringLiteral("compat.cms.query_fail"), query.lastError().text());
		releaseCmsConnection();
		return {};
	}

	QHash<qlonglong, CompatRow> byId;
	while (query.next()) {
		CompatRow row;
		row.id = query.value(0).toLongLong();
		row.label = query.value(1).toString().trimmed();
		row.parentId = query.value(2).toLongLong();
		if (row.id <= 0 || row.label.isEmpty()) {
			continue;
		}
		byId.insert(row.id, row);
	}

	QSet<QString> pathSet;
	pathSet.reserve(byId.size());
	for (auto it = byId.constBegin(); it != byId.constEnd(); ++it) {
		const QString path = buildPathFromParents(it.key(), byId);
		if (!path.isEmpty()) {
			pathSet.insert(path);
		}
	}

	releaseCmsConnection();
	QStringList paths = pathSet.values();
	sortPaths(&paths);
	if (detailOut) {
		*detailOut = QStringLiteral("cms rows=%1 paths=%2").arg(byId.size()).arg(paths.size());
	}
	tmbiDiagTrace(QStringLiteral("compat.cms.done"),
				  QStringLiteral("rows=%1 paths=%2").arg(byId.size()).arg(paths.size()));
	return paths;
}

QString pluginModuleDirectory()
{
#ifdef Q_OS_WIN
	HMODULE module = nullptr;
	if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
							   | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
						   reinterpret_cast<LPCWSTR>(&pluginModuleDirectory), &module)
		&& module) {
		wchar_t buf[MAX_PATH];
		const DWORD n = GetModuleFileNameW(module, buf, MAX_PATH);
		if (n > 0 && n < MAX_PATH) {
			return QFileInfo(QString::fromWCharArray(buf, int(n))).absolutePath();
		}
	}
#endif
	return QCoreApplication::applicationDirPath();
}

void appendXmlCompPaths(QXmlStreamReader& xml, const QString& parentPath, QStringList* out)
{
	while (xml.readNextStartElement()) {
		if (xml.name() != QLatin1String("comp")) {
			xml.skipCurrentElement();
			continue;
		}
		const QString label = xml.attributes().value(QStringLiteral("label")).toString().trimmed();
		if (label.isEmpty()) {
			xml.skipCurrentElement();
			continue;
		}
		const QString path = parentPath.isEmpty() ? toSupportPath(label)
												  : (parentPath + QLatin1Char('/') + label);
		if (!out->contains(path)) {
			out->append(path);
		}
		appendXmlCompPaths(xml, path, out);
		// readNextStartElement loop consumes until end; skipCurrent not needed after recurse
	}
}

QStringList loadFromStockXml(const QString& filePath, QString* detailOut)
{
	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		if (detailOut) {
			*detailOut = QStringLiteral("stock open failed: %1").arg(filePath);
		}
		return {};
	}
	QXmlStreamReader xml(&file);
	QStringList paths;
	if (xml.readNextStartElement() && xml.name() == QLatin1String("Compatibilities")) {
		appendXmlCompPaths(xml, QString(), &paths);
	}
	if (xml.hasError()) {
		if (detailOut) {
			*detailOut = QStringLiteral("stock xml error: %1").arg(xml.errorString());
		}
		return {};
	}
	sortPaths(&paths);
	if (detailOut) {
		*detailOut = QStringLiteral("stock file=%1 paths=%2")
						 .arg(QFileInfo(filePath).fileName())
						 .arg(paths.size());
	}
	return paths;
}

QStringList mergeMints(QStringList paths)
{
	for (const QString& mint : g_sessionMints) {
		const QString support = toSupportPath(mint);
		if (!support.isEmpty() && !paths.contains(support)) {
			paths.append(support);
		}
	}
	sortPaths(&paths);
	return paths;
}

} // namespace

void sortPaths(QStringList* paths)
{
	if (!paths) {
		return;
	}
	QCollator collator(QLocale::system());
	collator.setNumericMode(true);
	collator.setCaseSensitivity(kCi);
	std::sort(paths->begin(), paths->end(), [&](const QString& a, const QString& b) {
		return collator.compare(a, b) < 0;
	});
}

QString toSupportPath(QString path)
{
	path = path.trimmed();
	path.replace(QLatin1Char('\\'), QLatin1Char('/'));
	while (path.startsWith(QLatin1Char('/'))) {
		path = path.mid(1);
	}
	while (path.endsWith(QLatin1Char('/'))) {
		path.chop(1);
	}
	if (path.isEmpty()) {
		return {};
	}
	return QLatin1Char('/') + path;
}

bool hasCachedPaths()
{
	return g_cacheLoaded && !g_cachedPaths.isEmpty();
}

const QStringList& cachedPaths()
{
	return g_cachedPaths;
}

Source cachedSource()
{
	return g_cachedSource;
}

QString cachedStatusDetail()
{
	return g_cachedDetail;
}

void clearCompatibilityPathCache()
{
	const int cleared = g_cachedPaths.size();
	g_cachedPaths.clear();
	g_cachedSource = Source::None;
	g_cachedDetail.clear();
	g_cacheLoaded = false;
	tmbiDiagTrace(QStringLiteral("compat.cache.clear"), QStringLiteral("paths=%1").arg(cleared));
}

void setSessionMintedBases(const QStringList& paths)
{
	g_sessionMints.clear();
	for (const QString& p : paths) {
		const QString support = toSupportPath(p);
		if (!support.isEmpty() && !g_sessionMints.contains(support)) {
			g_sessionMints.append(support);
		}
	}
	sortPaths(&g_sessionMints);
}

QStringList sessionMintedBases()
{
	return g_sessionMints;
}

QStringList stockXmlSearchPaths()
{
	QStringList out;
	const QString pluginDir = pluginModuleDirectory();
	if (!pluginDir.isEmpty()) {
		out.append(QDir(pluginDir).filePath(QStringLiteral("Compatibilities.xml")));
		out.append(QDir(pluginDir).filePath(QStringLiteral("config/compatibilities/Compatibilities.xml")));
	}
	const QString localApp = QProcessEnvironment::systemEnvironment().value(
		QStringLiteral("LOCALAPPDATA"));
	if (!localApp.isEmpty()) {
		out.append(QDir(localApp).filePath(
			QStringLiteral("TurboMetaBot/Injector/config/Compatibilities.xml")));
	}
	const QString docs = QProcessEnvironment::systemEnvironment().value(QStringLiteral("USERPROFILE"));
	if (!docs.isEmpty()) {
		out.append(QDir(docs).filePath(QStringLiteral(
			"Documents/DAZ 3D/Studio/My Library/Scripts/turbometabot/Compatibilities.xml")));
	}
	return out;
}

QStringList loadStockPaths(QString* detailOut)
{
	for (const QString& candidate : stockXmlSearchPaths()) {
		if (!QFileInfo::exists(candidate)) {
			continue;
		}
		QString stockDetail;
		QStringList paths = loadFromStockXml(candidate, &stockDetail);
		if (!paths.isEmpty()) {
			if (detailOut) {
				*detailOut = stockDetail;
			}
			return paths;
		}
	}
	if (detailOut) {
		*detailOut = QStringLiteral("stock_miss");
	}
	return {};
}

void storeCache(QStringList paths, Source source, const QString& detail)
{
	// Never contaminate the process-lifetime installed cache with package-local
	// authoring paths. Those live only in g_sessionMints and are replaced whenever
	// the active draft changes (TMBI-164).
	sortPaths(&paths);
	g_cachedPaths = paths;
	g_cachedSource = source;
	g_cachedDetail = detail;
	g_cacheLoaded = true;
	tmbiDiagTrace(QStringLiteral("compat.cache.store"),
				  QStringLiteral("paths=%1 source=%2 detail=%3")
					  .arg(paths.size())
					  .arg(static_cast<int>(source))
					  .arg(detail));
}

QStringList refreshCompatibilityPaths()
{
	// Fast path for Browse open — never touch CMS here (full table froze Studio).
	QString detail;
	QStringList paths = loadStockPaths(&detail);
	Source source = paths.isEmpty() ? Source::None : Source::StockXml;
	storeCache(paths, source, detail);
	return mergeMints(g_cachedPaths);
}

QStringList refreshCompatibilityPathsIncludingCms()
{
	QString stockDetail;
	QStringList paths = loadStockPaths(&stockDetail);
	Source source = paths.isEmpty() ? Source::None : Source::StockXml;
	QString detail = stockDetail;

	QString cmsDetail;
	const QStringList cmsPaths = loadFromCms(&cmsDetail);
	if (!cmsPaths.isEmpty()) {
		QSet<QString> merged(paths.begin(), paths.end());
		for (const QString& p : cmsPaths) {
			merged.insert(p);
		}
		paths = merged.values();
		sortPaths(&paths);
		source = (source == Source::StockXml) ? Source::Mixed : Source::Cms;
		detail = QStringLiteral("%1; %2").arg(stockDetail, cmsDetail);
	} else if (!cmsDetail.isEmpty()) {
		detail = QStringLiteral("%1; cms_miss=%2").arg(stockDetail, cmsDetail);
	}

	storeCache(paths, source, detail);
	return mergeMints(g_cachedPaths);
}

QStringList compatibilityPaths()
{
	if (g_cacheLoaded) {
		QStringList paths = mergeMints(g_cachedPaths);
		tmbiDiagTrace(QStringLiteral("compat.cache.hit"),
					  QStringLiteral("paths=%1").arg(paths.size()));
		return paths;
	}
	return refreshCompatibilityPaths();
}

} // namespace InjectorCompatibilityPaths
