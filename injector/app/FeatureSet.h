#pragma once

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

namespace tmbi {

/** One node instantiated by a DUF scene block (TMBI-157 evidence only). */
struct DufSceneNodeEvidence
{
	QString id;          // scene.nodes[].id (instance identity inside this DUF)
	QString name;
	QString label;
	QString url;         // exact node asset URI / local reference as authored
	QString parent;      // exact scene parent reference, often #<instance-id>
	QString dsfPath;     // encoded library path before '#', external DSF nodes only
	QString nodeFragment; // encoded fragment after '#', external DSF nodes only
	bool externalDsf = false;
};

/** DUF-derived fields used by inference leaf predicates (INFERENCE_RULE_PACK §4.5). */
struct DufFeatures
{
	bool attempted = false;
	bool parsed = false;
	bool wasGzip = false;
	QString assetInfoType;   // asset_info.type
	QString contributorAuthor; // asset_info.contributor.author
	QStringList extrasTypes; // any material/library extras[].type
	QVector<DufSceneNodeEvidence> sceneNodes; // scene.nodes[] load-graph evidence
	QString error;           // soft failure; ingest continues
};

/**
	Per-asset evidence bag for the matcher (TMBI-34).
	Not yet serialized over IPC — session-local until TMBI-35 emits proposals.
*/
struct FeatureSet
{
	QString relativePath;
	DufFeatures duf;
	QStringList pathSegments;    // Content/-relative parts (original case)
	QStringList filenameTokens;  // basename stem, lowercased when caseInsensitive
	QStringList pathTokens;      // all path segments tokenized + joined tokens
	QVariantMap supportFields;   // dotted keys from Support for this asset (if any)
	QVariantMap manifestFields;  // package-level Manifest clues (copied onto each asset)
	QVariantMap supplementFields;
};

struct PackageMetadataHints
{
	bool hasSupport = false;
	bool hasManifest = false;
	bool hasSupplement = false;
	QString productName;
	QStringList artists; // seeded from DUF contributor.author when present
	/** Content-relative asset path (forward slashes) → Support field bag. */
	QHash<QString, QVariantMap> assetSupport;
	QVariantMap manifestFields;
	QVariantMap supplementFields;
	QStringList warnings;
};

struct FeatureBuildResult
{
	bool ok = true;
	QString error;
	QVector<FeatureSet> features;
	PackageMetadataHints packageHints;
	int dufParsed = 0;
	int dufGzip = 0;
	int dufFailed = 0;
	int supportAssetHits = 0;
	QStringList warnings;
};

/** Word-boundary tokens: non-alphanumeric separators; `_` and `-` are boundaries. */
QStringList tokenizeText(const QString& text, bool caseInsensitive = true);

/** Path segments from a Content-relative path (forward or backslash). */
QStringList pathSegmentsFromRelative(const QString& relativePath);

} // namespace tmbi
