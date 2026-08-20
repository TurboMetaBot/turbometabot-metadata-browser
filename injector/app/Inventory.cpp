#include "Inventory.h"

#include "ExclusionRules.h"
#include "FeatureSet.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

namespace tmbi {
namespace {

bool isCandidateExtension(const QString& relForward)
{
	const QString lower = relForward.toLower();
	// .djl (Daz JSON Link) is not a Smart Content Asset — package as a file only.
	return lower.endsWith(QLatin1String(".duf")) || lower.endsWith(QLatin1String(".dsa"))
		   || lower.endsWith(QLatin1String(".dsf"));
}

QString findThumbnail(const QString& absoluteAssetPath)
{
	const QStringList suffixes = {
		QStringLiteral(".duf.png"),
		QStringLiteral(".png"),
		QStringLiteral(".tip.png"),
		QStringLiteral(".jpg"),
		QStringLiteral(".jpeg"),
	};
	for (const QString& suffix : suffixes) {
		const QString candidate = absoluteAssetPath + suffix;
		if (QFileInfo::exists(candidate)) {
			return candidate;
		}
	}
	const QFileInfo fi(absoluteAssetPath);
	const QString stemPng =
		fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".png");
	if (QFileInfo::exists(stemPng)) {
		return stemPng;
	}
	const QString stemJpg =
		fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".jpg");
	if (QFileInfo::exists(stemJpg)) {
		return stemJpg;
	}
	return {};
}

QString guessProductName(const QString& zipPath)
{
	QString base = QFileInfo(zipPath).completeBaseName();
	base.replace(QLatin1Char('_'), QLatin1Char(' '));
	base.replace(QLatin1Char('-'), QLatin1Char(' '));
	return base.trimmed();
}

} // namespace

InventoryResult inventoryContentRoot(const QString& contentRoot,
									 const QString& sourceZip,
									 const QString& sessionId,
									 const RulePack& pack)
{
	InventoryResult result;
	result.contentRoot = QDir(contentRoot).absolutePath();

	if (!QDir(result.contentRoot).exists()) {
		result.error = QStringLiteral("Content/ missing after layout normalize: %1")
						   .arg(result.contentRoot);
		return result;
	}

	const QString baseName = QFileInfo(result.contentRoot).fileName();
	if (baseName.compare(QStringLiteral("Content"), Qt::CaseInsensitive) != 0) {
		result.error = QStringLiteral("Inventory expects a Content/ directory, got: %1")
						   .arg(result.contentRoot);
		return result;
	}

	const QVariantMap exclusions =
		pack.stageRoots.value(QStringLiteral("exclusions")).toMap();

	MetadataModel draft;
	draft.setSessionId(sessionId);
	draft.setSourceZip(sourceZip);
	draft.setContentRoot(result.contentRoot);
	draft.setProductName(guessProductName(sourceZip));
	draft.setRevision(1);

	QDirIterator it(result.contentRoot, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		it.next();
		const QString abs = it.fileInfo().absoluteFilePath();
		QString rel = QDir(result.contentRoot).relativeFilePath(abs);
		rel.replace(QLatin1Char('\\'), QLatin1Char('/'));

		if (!isCandidateExtension(rel)) {
			continue;
		}
		if (isExcludedByRulePack(exclusions, rel, abs)) {
			++result.excludedCount;
			continue;
		}

		AssetDraft asset;
		asset.relativePath = rel;
		asset.absolutePath = abs;
		asset.thumbnailPath = findThumbnail(abs);
		draft.assets().append(asset);
	}

	result.draft = draft;
	result.ok = true;
	return result;
}

} // namespace tmbi
