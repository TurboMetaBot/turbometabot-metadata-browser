#include "InjectorCategoryPaths.h"
#include "tmbi/MetadataModel.h"

#include "TmbiDiagTrace.h"

#include <QCollator>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QProcessEnvironment>
#include <QTextStream>
#include <QSettings>

#include <algorithm>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace InjectorCategoryPaths {
namespace {

constexpr Qt::CaseSensitivity kCi = Qt::CaseInsensitive;

QStringList g_cachedDefaultCategoryPaths;
bool g_cacheLoaded = false;
QString g_cachedDetail;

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

/** Strip leading slashes; unify separators — tree form (no leading /). */
QString normalizeTreePath(QString path)
{
	path = path.trimmed();
	path.replace(QLatin1Char('\\'), QLatin1Char('/'));
	while (path.startsWith(QLatin1Char('/'))) {
		path = path.mid(1);
	}
	while (path.endsWith(QLatin1Char('/'))) {
		path.chop(1);
	}
	return path;
}

QStringList parseStockFile(const QString& text)
{
	QStringList paths;
	const QStringList lines = text.split(QLatin1Char('\n'));
	for (QString line : lines) {
		if (line.endsWith(QLatin1Char('\r'))) {
			line.chop(1);
		}
		const QString trimmed = line.trimmed();
		if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#'))) {
			continue;
		}
		const QString support = toSupportPath(trimmed);
		if (support.isEmpty()) {
			continue;
		}
		if (!paths.contains(support)) {
			paths.append(support);
		}
	}
	sortPaths(&paths);
	return paths;
}

QStringList loadFromFile(const QString& filePath, QString* detailOut)
{
	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		if (detailOut) {
			*detailOut = QStringLiteral("open failed: %1").arg(filePath);
		}
		return {};
	}
	const QString text = QString::fromUtf8(file.readAll());
	QStringList paths = parseStockFile(text);
	if (detailOut) {
		*detailOut = QStringLiteral("file=%1 paths=%2")
						 .arg(QFileInfo(filePath).fileName())
						 .arg(paths.size());
	}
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
	path = normalizeTreePath(std::move(path));
	if (path.isEmpty()) {
		return {};
	}
	return QLatin1Char('/') + path;
}

bool hasCachedDefaultCategoryPaths()
{
	return g_cacheLoaded && !g_cachedDefaultCategoryPaths.isEmpty();
}

const QStringList& cachedDefaultCategoryPaths()
{
	return g_cachedDefaultCategoryPaths;
}

void clearDefaultCategoryPathCache()
{
	const int cleared = g_cachedDefaultCategoryPaths.size();
	g_cachedDefaultCategoryPaths.clear();
	g_cacheLoaded = false;
	g_cachedDetail.clear();
	tmbiDiagTrace(QStringLiteral("categories.cache.clear"),
				  QStringLiteral("paths=%1").arg(cleared));
}

QStringList stockFileSearchPaths()
{
	QStringList out;
	const QString pluginDir = pluginModuleDirectory();
	if (!pluginDir.isEmpty()) {
		out.append(QDir(pluginDir).filePath(QStringLiteral("Categories.txt")));
		out.append(QDir(pluginDir).filePath(QStringLiteral("config/categories/Categories.txt")));
	}
	const QString localApp = QProcessEnvironment::systemEnvironment().value(
		QStringLiteral("LOCALAPPDATA"));
	if (!localApp.isEmpty()) {
		out.append(QDir(localApp).filePath(
			QStringLiteral("TurboMetaBot/Injector/config/Categories.txt")));
	}
	const QString user = QProcessEnvironment::systemEnvironment().value(QStringLiteral("USERPROFILE"));
	if (!user.isEmpty()) {
		out.append(QDir(user).filePath(QStringLiteral(
			"Documents/DAZ 3D/Studio/My Library/Scripts/turbometabot/Categories.txt")));
	}
	return out;
}

QStringList refreshDefaultCategoryPaths()
{
	QString detail;
	QStringList paths;
	for (const QString& candidate : stockFileSearchPaths()) {
		if (!QFileInfo::exists(candidate)) {
			continue;
		}
		paths = loadFromFile(candidate, &detail);
		if (!paths.isEmpty()) {
			break;
		}
	}
	g_cachedDefaultCategoryPaths = paths;
	QSettings settings(QStringLiteral("TurboMetaBot"), QStringLiteral("InjectorReview"));
	for (const QString& userPath : settings.value(QStringLiteral("vocabulary/categories")).toStringList()) {
		if (!g_cachedDefaultCategoryPaths.contains(userPath, Qt::CaseInsensitive))
			g_cachedDefaultCategoryPaths.append(userPath);
	}
	sortPaths(&g_cachedDefaultCategoryPaths);
	g_cacheLoaded = true;
	g_cachedDetail = detail;
	tmbiDiagTrace(QStringLiteral("categories.cache.refresh"),
				  QStringLiteral("paths=%1 detail=%2").arg(paths.size()).arg(detail));
	return paths;
}

QStringList defaultCategoryPaths()
{
	if (g_cacheLoaded) {
		tmbiDiagTrace(QStringLiteral("categories.cache.hit"),
					  QStringLiteral("paths=%1").arg(g_cachedDefaultCategoryPaths.size()));
		return g_cachedDefaultCategoryPaths;
	}
	return refreshDefaultCategoryPaths();
}

bool addUserCategoryPath(const QString& path)
{
	QString reason;
	if (!tmbi::isValidCategoryPath(path, &reason)) return false;
	QSettings settings(QStringLiteral("TurboMetaBot"), QStringLiteral("InjectorReview"));
	QStringList paths = settings.value(QStringLiteral("vocabulary/categories")).toStringList();
	for (const QString& existing : paths) {
		if (existing.compare(path, Qt::CaseInsensitive) == 0) return true;
	}
	paths.append(path);
	sortPaths(&paths);
	settings.setValue(QStringLiteral("vocabulary/categories"), paths);
	g_cachedDefaultCategoryPaths = defaultCategoryPaths();
	if (!g_cachedDefaultCategoryPaths.contains(path, Qt::CaseInsensitive)) g_cachedDefaultCategoryPaths.append(path);
	sortPaths(&g_cachedDefaultCategoryPaths);
	return settings.status() == QSettings::NoError;
}

} // namespace InjectorCategoryPaths
