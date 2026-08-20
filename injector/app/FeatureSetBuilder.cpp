#include "FeatureSetBuilder.h"

#include "DufReader.h"
#include "MetadataReader.h"

#include <QFileInfo>

namespace tmbi {

FeatureBuildResult buildFeatureSets(const QString& extractRoot,
									const MetadataModel& draft,
									const RulePack& pack)
{
	FeatureBuildResult result;
	result.packageHints = readPackageMetadataHints(extractRoot, draft.contentRoot());
	result.warnings = result.packageHints.warnings;

	const bool caseInsensitive = pack.defaults.tokenCaseInsensitive;

	for (const AssetDraft& asset : draft.assets()) {
		FeatureSet fs;
		fs.relativePath = asset.relativePath;
		fs.pathSegments = pathSegmentsFromRelative(asset.relativePath);

		const QFileInfo fi(asset.absolutePath);
		fs.filenameTokens = tokenizeText(fi.completeBaseName(), caseInsensitive);

		for (const QString& segment : fs.pathSegments) {
			fs.pathTokens.append(tokenizeText(segment, caseInsensitive));
		}

		fs.manifestFields = result.packageHints.manifestFields;
		fs.supplementFields = result.packageHints.supplementFields;

		const auto supportIt = result.packageHints.assetSupport.constFind(asset.relativePath);
		if (supportIt != result.packageHints.assetSupport.cend()) {
			fs.supportFields = supportIt.value();
			++result.supportAssetHits;
		}

		const QString suffix = fi.suffix().toLower();
		if (suffix == QLatin1String("duf") || suffix == QLatin1String("dsf")) {
			fs.duf = readDufFeatures(asset.absolutePath);
			if (fs.duf.parsed) {
				++result.dufParsed;
				if (fs.duf.wasGzip) {
					++result.dufGzip;
				}
				if (!fs.duf.contributorAuthor.isEmpty()
					&& !result.packageHints.artists.contains(fs.duf.contributorAuthor)) {
					result.packageHints.artists.append(fs.duf.contributorAuthor);
				}
			} else if (fs.duf.attempted) {
				++result.dufFailed;
				result.warnings.append(QStringLiteral("DUF features %1: %2")
										   .arg(asset.relativePath, fs.duf.error));
			}
		}

		result.features.append(fs);
	}

	return result;
}

} // namespace tmbi
