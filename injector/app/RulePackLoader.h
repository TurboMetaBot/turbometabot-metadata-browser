#pragma once

#include "tmbi/ReviewAttention.h"

#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

namespace tmbi {

/** Typed layout.yaml keys (INFERENCE_RULE_PACK.md §3.2). */
struct LayoutRules
{
	QString canonicalContentDir = QStringLiteral("Content");
	QStringList contentAliases;
	QStringList libraryChildren;
	bool unwrapSingleWrapper = true;
	bool mergeBareLibraryIntoContent = true;
	QString onNameConflict = QStringLiteral("leave_and_warn");
};

struct RulePackSafety
{
	bool noInventPoseByFunctionWithoutToken = true;
	bool noSceneIdWithoutMesh = true;
	bool noHighConfidenceProductBaseFromFilenameAlone = true;
	QString wearableWeakDefaultCategory;
};

struct RulePackDefaults
{
	QString preferCategoryRoot;
	bool tokenCaseInsensitive = true;
	bool tokenWordBoundaries = true;
};

/**
	Loaded schema_version 1 inference pack (pack.yaml + pipeline stage files).
	Matcher/emit interpretation of non-layout stages is later tickets; those
	YAML roots are retained as QVariantMaps for the engine.
*/
struct RulePack
{
	int schemaVersion = 0;
	QString packId;
	QString packVersion;
	QStringList trustOrder;
	QStringList pipeline;
	RulePackSafety safety;
	RulePackDefaults defaults;
	LayoutRules layout;
	/** Sibling of pack.yaml — not a pipeline stage (TMBI-91). */
	ReviewAttentionRules reviewAttention = defaultReviewAttentionRules();
	/** Stage id → parsed YAML root (exclusions, content_type, …). */
	QVariantMap stageRoots;
	QStringList warnings;
	QString packDir;
};

struct RulePackLoadResult
{
	bool ok = false;
	QString error;
	RulePack pack;
};

/**
	Load config/inference/ per docs/INFERENCE_RULE_PACK.md.
	Parse failures include file name + line (and column when available).
*/
RulePackLoadResult loadRulePack(const QString& packDir);

/** Default pack beside the executable: <appDir>/config/inference */
QString defaultRulePackDir();

} // namespace tmbi
