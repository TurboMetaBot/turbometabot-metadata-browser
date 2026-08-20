#include "LayoutNormalizer.h"

#include <QDir>
#include <QFileInfo>

namespace tmbi {

static bool namesEqualCi(const QString& a, const QString& b)
{
	return a.compare(b, Qt::CaseInsensitive) == 0;
}

static bool listContainsCi(const QStringList& names, const QString& name)
{
	for (const QString& entry : names) {
		if (namesEqualCi(entry, name)) {
			return true;
		}
	}
	return false;
}

static bool isContentAlias(const LayoutRules& rules, const QString& name)
{
	return listContainsCi(rules.contentAliases, name);
}

static bool isLibraryChildName(const LayoutRules& rules, const QString& name)
{
	return listContainsCi(rules.libraryChildren, name);
}

static bool dirHasLibrarySignals(const LayoutRules& rules, const QDir& dir)
{
	const QFileInfoList kids = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
	for (const QFileInfo& fi : kids) {
		if (isContentAlias(rules, fi.fileName()) || isLibraryChildName(rules, fi.fileName())) {
			return true;
		}
	}
	return false;
}

static bool mergeMove(const QString& fromPath,
					  const QString& toPath,
					  QStringList* warnings,
					  QStringList* moves)
{
	const QFileInfo fromInfo(fromPath);
	const QFileInfo toInfo(toPath);

	if (!fromInfo.exists()) {
		return true;
	}

	if (!toInfo.exists()) {
		QDir().mkpath(QFileInfo(toPath).absolutePath());
		if (!QDir().rename(fromPath, toPath)) {
			if (warnings) {
				warnings->append(QStringLiteral("Failed to move \"%1\" → \"%2\"")
									 .arg(fromPath, toPath));
			}
			return false;
		}
		if (moves) {
			moves->append(QStringLiteral("%1 → %2").arg(fromPath, toPath));
		}
		return true;
	}

	if (fromInfo.isDir() && toInfo.isDir()) {
		QDir fromDir(fromPath);
		const QFileInfoList kids = fromDir.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot);
		bool allOk = true;
		for (const QFileInfo& kid : kids) {
			const QString destKid = QDir(toPath).filePath(kid.fileName());
			if (!mergeMove(kid.absoluteFilePath(), destKid, warnings, moves)) {
				allOk = false;
			}
		}
		fromDir.refresh();
		if (fromDir.entryList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot).isEmpty()) {
			QDir().rmdir(fromPath);
		} else if (warnings) {
			warnings->append(
				QStringLiteral("Left residual files under \"%1\" after merge into \"%2\"")
					.arg(fromPath, toPath));
		}
		return allOk;
	}

	if (warnings) {
		warnings->append(
			QStringLiteral("Name conflict (left in place): \"%1\" vs existing \"%2\"")
				.arg(fromPath, toPath));
	}
	return false;
}

static void unwrapSingleWrapper(const QString& extractRoot,
								const LayoutRules& rules,
								QStringList* warnings,
								QStringList* moves)
{
	if (!rules.unwrapSingleWrapper) {
		return;
	}

	QDir root(extractRoot);
	const QFileInfoList dirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
	const QFileInfoList files = root.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
	if (dirs.size() != 1 || !files.isEmpty()) {
		return;
	}

	const QFileInfo wrapper = dirs.first();
	const QString wrapperName = wrapper.fileName();
	if (isContentAlias(rules, wrapperName) || isLibraryChildName(rules, wrapperName)) {
		return;
	}

	const QDir nested(wrapper.absoluteFilePath());
	if (!dirHasLibrarySignals(rules, nested)
		&& !nested.exists(rules.canonicalContentDir)) {
		return;
	}

	const QFileInfoList nestedKids =
		nested.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot);
	for (const QFileInfo& kid : nestedKids) {
		const QString dest = root.filePath(kid.fileName());
		mergeMove(kid.absoluteFilePath(), dest, warnings, moves);
	}
	nested.refresh();
	if (nested.entryList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot).isEmpty()) {
		QDir().rmdir(wrapper.absoluteFilePath());
		if (moves) {
			moves->append(QStringLiteral("unwrapped wrapper \"%1\"").arg(wrapperName));
		}
	} else if (warnings) {
		warnings->append(QStringLiteral("Could not fully unwrap wrapper \"%1\"").arg(wrapperName));
	}
}

static void promoteContentAliases(const QString& extractRoot,
								  const LayoutRules& rules,
								  QStringList* warnings,
								  QStringList* moves)
{
	QDir root(extractRoot);
	const QString contentPath = root.filePath(rules.canonicalContentDir);

	QFileInfoList dirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
	for (const QFileInfo& fi : dirs) {
		const QString name = fi.fileName();
		if (!isContentAlias(rules, name)) {
			continue;
		}
		if (namesEqualCi(name, rules.canonicalContentDir)) {
			if (name != rules.canonicalContentDir) {
				const QString tmp = root.filePath(QStringLiteral("__tmbi_content_rename__"));
				if (QDir().rename(fi.absoluteFilePath(), tmp)
					&& QDir().rename(tmp, contentPath)) {
					if (moves) {
						moves->append(QStringLiteral("renamed \"%1\" → %2")
										  .arg(name, rules.canonicalContentDir));
					}
				} else if (warnings) {
					warnings->append(
						QStringLiteral("Could not canonicalize Content casing from \"%1\"")
							.arg(name));
				}
			}
			continue;
		}

		mergeMove(fi.absoluteFilePath(), contentPath, warnings, moves);
	}
}

static void ensureContentWithLibraryChildren(const QString& extractRoot,
											 const LayoutRules& rules,
											 QStringList* warnings,
											 QStringList* moves)
{
	QDir root(extractRoot);
	const QString contentPath = root.filePath(rules.canonicalContentDir);
	const bool contentExists = QDir(contentPath).exists();

	QFileInfoList dirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
	QStringList libraryAtRoot;
	QStringList sidecarDirs;

	for (const QFileInfo& fi : dirs) {
		const QString name = fi.fileName();
		if (namesEqualCi(name, rules.canonicalContentDir)) {
			continue;
		}
		if (isLibraryChildName(rules, name)) {
			libraryAtRoot.append(fi.absoluteFilePath());
		} else if (!isContentAlias(rules, name)) {
			sidecarDirs.append(name);
		}
	}

	if (!contentExists && libraryAtRoot.isEmpty()) {
		return;
	}

	if (!rules.mergeBareLibraryIntoContent && contentExists) {
		for (const QString& name : sidecarDirs) {
			if (warnings) {
				warnings->append(
					QStringLiteral("Left non-library folder beside Content/: \"%1\"").arg(name));
			}
		}
		return;
	}

	if (!contentExists) {
		if (!QDir().mkpath(contentPath)) {
			if (warnings) {
				warnings->append(QStringLiteral("Failed to create %1/ under %2")
									 .arg(rules.canonicalContentDir, extractRoot));
			}
			return;
		}
		if (moves) {
			moves->append(QStringLiteral("created %1/").arg(rules.canonicalContentDir));
		}
	}

	if (rules.mergeBareLibraryIntoContent || !contentExists) {
		for (const QString& libPath : libraryAtRoot) {
			const QString name = QFileInfo(libPath).fileName();
			const QString dest = QDir(contentPath).filePath(name);
			QString destFinal = dest;
			if (namesEqualCi(name, QStringLiteral("data")) && name != QStringLiteral("data")) {
				destFinal = QDir(contentPath).filePath(QStringLiteral("data"));
			}
			mergeMove(libPath, destFinal, warnings, moves);
		}
	}

	for (const QString& name : sidecarDirs) {
		if (warnings) {
			warnings->append(
				QStringLiteral("Left non-library folder beside Content/: \"%1\"").arg(name));
		}
	}
}

LayoutNormalizeResult normalizePackageLayout(const QString& extractRoot, const LayoutRules& rules)
{
	LayoutNormalizeResult result;

	if (!QDir(extractRoot).exists()) {
		result.error = QStringLiteral("Extract root missing: %1").arg(extractRoot);
		return result;
	}

	if (rules.canonicalContentDir.isEmpty() || rules.contentAliases.isEmpty()
		|| rules.libraryChildren.isEmpty()) {
		result.error = QStringLiteral("Layout rules incomplete (need canonical_content_dir, "
									  "content_aliases, library_children)");
		return result;
	}

	unwrapSingleWrapper(extractRoot, rules, &result.warnings, &result.moves);
	promoteContentAliases(extractRoot, rules, &result.warnings, &result.moves);
	ensureContentWithLibraryChildren(extractRoot, rules, &result.warnings, &result.moves);

	const QString contentPath = QDir(extractRoot).filePath(rules.canonicalContentDir);
	if (!QDir(contentPath).exists()) {
		result.error =
			QStringLiteral("Layout normalize failed: no %1/ after rearrange under %2")
				.arg(rules.canonicalContentDir, extractRoot);
		return result;
	}

	result.contentRoot = QDir(contentPath).absolutePath();
	result.ok = true;
	return result;
}

} // namespace tmbi
