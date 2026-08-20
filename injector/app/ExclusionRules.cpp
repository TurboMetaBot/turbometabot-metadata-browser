#include "ExclusionRules.h"

#include "FeatureSet.h"

#include <QFileInfo>
#include <QVariantList>

namespace tmbi {
namespace {

bool anyTokenPhraseHits(const QStringList& haystack, const QVariantList& phrases)
{
	for (const QVariant& v : phrases) {
		const QStringList parts = tokenizeText(v.toString(), true);
		if (parts.isEmpty()) {
			continue;
		}
		if (parts.size() == 1) {
			if (haystack.contains(parts.first())) {
				return true;
			}
			continue;
		}
		for (int i = 0; i + parts.size() <= haystack.size(); ++i) {
			bool ok = true;
			for (int j = 0; j < parts.size(); ++j) {
				if (haystack.at(i + j) != parts.at(j)) {
					ok = false;
					break;
				}
			}
			if (ok) {
				return true;
			}
		}
	}
	return false;
}

} // namespace

bool exclusionMatchBlock(const QVariantMap& match,
						 const QString& relativePath,
						 const QString& absolutePath,
						 const QStringList& pathSegments,
						 const QStringList& filenameTokens)
{
	const QFileInfo fi(absolutePath);
	QString ext = fi.suffix().toLower();
	if (!ext.isEmpty()) {
		ext.prepend(QLatin1Char('.'));
	}
	const QString pathSlash =
		QStringLiteral("/")
		+ QString(relativePath).replace(QLatin1Char('\\'), QLatin1Char('/'));

	if (match.contains(QStringLiteral("extensions"))) {
		bool extOk = false;
		for (const QVariant& v : match.value(QStringLiteral("extensions")).toList()) {
			if (QString::compare(ext, v.toString(), Qt::CaseInsensitive) == 0) {
				extOk = true;
				break;
			}
		}
		if (!extOk) {
			return false;
		}
	}
	if (match.contains(QStringLiteral("path_contains"))) {
		bool pathOk = false;
		for (const QVariant& v : match.value(QStringLiteral("path_contains")).toList()) {
			if (pathSlash.contains(v.toString(), Qt::CaseInsensitive)
				|| relativePath.contains(v.toString(), Qt::CaseInsensitive)) {
				pathOk = true;
				break;
			}
		}
		if (!pathOk) {
			return false;
		}
	}
	if (match.contains(QStringLiteral("path_segment"))) {
		bool segOk = false;
		for (const QVariant& v : match.value(QStringLiteral("path_segment")).toList()) {
			for (const QString& part : pathSegments) {
				if (QString::compare(part, v.toString(), Qt::CaseInsensitive) == 0) {
					segOk = true;
					break;
				}
			}
			if (segOk) {
				break;
			}
		}
		if (!segOk) {
			return false;
		}
	}
	if (match.contains(QStringLiteral("filename_tokens"))) {
		if (!anyTokenPhraseHits(filenameTokens,
								match.value(QStringLiteral("filename_tokens")).toList())) {
			return false;
		}
	}
	return true;
}

bool isExcludedByRulePack(const QVariantMap& exclusionsStage,
						  const QString& relativePath,
						  const QString& absolutePath)
{
	if (exclusionsStage.isEmpty()) {
		return false;
	}
	const QStringList segments = pathSegmentsFromRelative(relativePath);
	const QStringList fileTokens = tokenizeText(QFileInfo(absolutePath).completeBaseName(), true);
	for (const QVariant& ruleVar : exclusionsStage.value(QStringLiteral("rules")).toList()) {
		const QVariantMap rule = ruleVar.toMap();
		if (!rule.contains(QStringLiteral("match"))) {
			continue;
		}
		if (exclusionMatchBlock(rule.value(QStringLiteral("match")).toMap(),
								relativePath,
								absolutePath,
								segments,
								fileTokens)) {
			return true;
		}
	}
	return false;
}

} // namespace tmbi
