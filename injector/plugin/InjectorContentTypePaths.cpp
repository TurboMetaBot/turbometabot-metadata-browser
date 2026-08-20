#include "InjectorContentTypePaths.h"

#include "TmbiDiagTrace.h"

#include <QCollator>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QProcessEnvironment>
#include <QSettings>

#include <algorithm>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace InjectorContentTypePaths {
namespace {

QStringList g_cached;
bool g_cacheLoaded = false;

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

QString normalizeTypePath(QString path)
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

/** Legacy CDDS tab-indented tree → slash paths. */
QStringList parseTabIndentedTypes(const QString& text)
{
	QStringList paths;
	QStringList stack;
	const QStringList lines = text.split(QLatin1Char('\n'));
	for (QString line : lines) {
		if (line.endsWith(QLatin1Char('\r'))) {
			line.chop(1);
		}
		if (line.trimmed().isEmpty() || line.trimmed().startsWith(QLatin1Char('#'))) {
			continue;
		}
		int depth = 0;
		while (depth < line.size() && line.at(depth) == QLatin1Char('\t')) {
			++depth;
		}
		const QString label = line.mid(depth).trimmed();
		if (label.isEmpty() || label == QLatin1String("<None>")) {
			continue;
		}
		while (stack.size() > depth) {
			stack.removeLast();
		}
		if (stack.size() < depth) {
			continue;
		}
		stack.append(label);
		const QString path = stack.join(QLatin1Char('/'));
		if (!paths.contains(path)) {
			paths.append(path);
		}
	}
	return paths;
}

/** One ContentType path per line (Categories.txt-shaped). */
QStringList parsePathPerLine(const QString& text)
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
		const QString path = normalizeTypePath(trimmed);
		if (path.isEmpty() || path == QLatin1String("<None>")) {
			continue;
		}
		if (!paths.contains(path)) {
			paths.append(path);
		}
	}
	return paths;
}

bool looksTabIndented(const QString& text)
{
	const QStringList lines = text.split(QLatin1Char('\n'));
	for (QString line : lines) {
		if (line.endsWith(QLatin1Char('\r'))) {
			line.chop(1);
		}
		const QString trimmed = line.trimmed();
		if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#'))) {
			continue;
		}
		return line.startsWith(QLatin1Char('\t'));
	}
	return false;
}

QStringList parseStockFile(const QString& text)
{
	if (looksTabIndented(text)) {
		return parseTabIndentedTypes(text);
	}
	return parsePathPerLine(text);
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
	sortPaths(&paths);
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
	collator.setCaseSensitivity(Qt::CaseInsensitive);
	std::sort(paths->begin(), paths->end(), [&](const QString& a, const QString& b) {
		return collator.compare(a, b) < 0;
	});
}

bool hasCachedPaths()
{
	return g_cacheLoaded && !g_cached.isEmpty();
}

const QStringList& cachedPaths()
{
	return g_cached;
}

void clearContentTypePathCache()
{
	g_cached.clear();
	g_cacheLoaded = false;
}

QStringList stockFileSearchPaths()
{
	QStringList out;
	const QString pluginDir = pluginModuleDirectory();
	if (!pluginDir.isEmpty()) {
		out.append(QDir(pluginDir).filePath(QStringLiteral("ContentTypes.txt")));
		out.append(QDir(pluginDir).filePath(QStringLiteral("config/content_types/ContentTypes.txt")));
	}
	const QString localApp = QProcessEnvironment::systemEnvironment().value(
		QStringLiteral("LOCALAPPDATA"));
	if (!localApp.isEmpty()) {
		out.append(QDir(localApp).filePath(
			QStringLiteral("TurboMetaBot/Injector/config/ContentTypes.txt")));
	}
	const QString user = QProcessEnvironment::systemEnvironment().value(QStringLiteral("USERPROFILE"));
	if (!user.isEmpty()) {
		out.append(QDir(user).filePath(QStringLiteral(
			"Documents/DAZ 3D/Studio/My Library/Scripts/turbometabot/ContentTypes.txt")));
	}
	return out;
}

QStringList refreshContentTypePaths()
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
	g_cached = paths;
	QSettings settings(QStringLiteral("TurboMetaBot"), QStringLiteral("InjectorReview"));
	for (const QString& userPath : settings.value(QStringLiteral("vocabulary/content_types")).toStringList()) {
		if (!g_cached.contains(userPath, Qt::CaseInsensitive)) g_cached.append(userPath);
	}
	sortPaths(&g_cached);
	g_cacheLoaded = true;
	tmbiDiagTrace(QStringLiteral("contenttype.cache.refresh"),
				  QStringLiteral("paths=%1 detail=%2").arg(paths.size()).arg(detail));
	return paths;
}

QStringList contentTypePaths()
{
	if (g_cacheLoaded) {
		return g_cached;
	}
	return refreshContentTypePaths();
}

bool addUserContentTypePath(const QString& path)
{
	const QString value = normalizeTypePath(path);
	if (value.isEmpty() || value != path) return false;
	QSettings settings(QStringLiteral("TurboMetaBot"), QStringLiteral("InjectorReview"));
	QStringList paths = settings.value(QStringLiteral("vocabulary/content_types")).toStringList();
	for (const QString& existing : paths) {
		if (existing.compare(value, Qt::CaseInsensitive) == 0) return true;
	}
	paths.append(value);
	sortPaths(&paths);
	settings.setValue(QStringLiteral("vocabulary/content_types"), paths);
	g_cached = contentTypePaths();
	if (!g_cached.contains(value, Qt::CaseInsensitive)) g_cached.append(value);
	sortPaths(&g_cached);
	return settings.status() == QSettings::NoError;
}

} // namespace InjectorContentTypePaths
