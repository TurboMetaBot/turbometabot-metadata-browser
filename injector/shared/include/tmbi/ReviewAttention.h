#pragma once

#include "tmbi/MetadataModel.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace tmbi {

/** Per-asset (or session-level) review attention for TMBI-50 / TMBI-91. */
enum class AttentionSeverity {
	None = 0,
	Yellow = 1,
	Red = 2,
};

inline QString attentionSeverityLabel(AttentionSeverity s)
{
	switch (s) {
	case AttentionSeverity::Red:
		return QStringLiteral("red");
	case AttentionSeverity::Yellow:
		return QStringLiteral("yellow");
	default:
		return QStringLiteral("none");
	}
}

inline AttentionSeverity attentionSeverityFromLabel(const QString& label)
{
	const QString l = label.toLower();
	if (l == QLatin1String("red")) {
		return AttentionSeverity::Red;
	}
	if (l == QLatin1String("yellow")) {
		return AttentionSeverity::Yellow;
	}
	return AttentionSeverity::None;
}

struct AttentionFinding
{
	QString path; // asset relativePath, or object-compat value / sentinel
	AttentionSeverity severity = AttentionSeverity::None;
	QStringList reasons;

	QJsonObject toJson() const
	{
		QJsonObject o;
		o.insert(QStringLiteral("path"), path);
		o.insert(QStringLiteral("severity"), attentionSeverityLabel(severity));
		QJsonArray reasonsArr;
		for (const QString& r : reasons) {
			reasonsArr.append(r);
		}
		o.insert(QStringLiteral("reasons"), reasonsArr);
		return o;
	}

	static AttentionFinding fromJson(const QJsonObject& o)
	{
		AttentionFinding f;
		f.path = o.value(QStringLiteral("path")).toString();
		f.severity = attentionSeverityFromLabel(o.value(QStringLiteral("severity")).toString());
		for (const QJsonValue& v : o.value(QStringLiteral("reasons")).toArray()) {
			f.reasons.append(v.toString());
		}
		return f;
	}
};

/**
	Editable attention criteria (review_attention.yaml / IPC hello_ack).
	defaultReviewAttentionRules() mirrors the shipped default YAML.
*/
struct ReviewAttentionRules
{
	int schemaVersion = 1;
	/** Keys: content_type, categories, compatibilities */
	QStringList requiredBlank;
	/** Shipped false: plugin reviews post-gate data, so base authorship is never
		re-judged there (TMBI-187). Non-plugin surfaces that keep base policy set
		this true. */
	bool compatibilityBaseAttentionEnabled = false;
	QStringList compatibilityBaseContentTypePrefixes;
	/** DUF asset_info.type values that never require compatibility attention. */
	QStringList compatibilityExemptDufTypes;
	/** ContentType roots that never require compatibility attention. */
	QStringList compatibilityExemptContentTypePrefixes;
	/** Category roots (exact or under, case-insensitive) that never require a
		CompatibilityBase even when base attention is enabled (TMBI-187). */
	QStringList compatibilityExemptCategoryPrefixes;
	bool conflictsAreRed = true;
	bool objectCompatNeedsReviewIsRed = true;
	QStringList categoryLeafRoots;
	QStringList poseContentTypePrefixes;
	QString poseRequireRegion;
	QString poseRequireFunction;
	/** When non-empty: require By Function only if asset categories include one of these (exact). */
	QStringList poseFunctionRequiredWhenCategories;
	QStringList poseEscapes;
	QString incompletePosesRoot;

	QJsonObject toJson() const;
	static ReviewAttentionRules fromJson(const QJsonObject& o);
};

/** Shipped TMBI-50 behavior (fallback when YAML/IPC missing). */
ReviewAttentionRules defaultReviewAttentionRules();

/**
	Evaluate asset-level red/yellow attention from draft fields (no re-inference).
*/
AttentionFinding evaluateAssetAttention(const AssetDraft& asset,
										const ReviewAttentionRules& rules);

/**
	Session-level findings: each asset + ObjectCompat rows with needsReview.
*/
QVector<AttentionFinding> evaluateSessionAttention(const MetadataModel& draft,
												   const ReviewAttentionRules& rules);

/** Findings with severity != None. */
inline QVector<AttentionFinding> attentionFindingsNeedingAction(
	const QVector<AttentionFinding>& all)
{
	QVector<AttentionFinding> out;
	for (const AttentionFinding& f : all) {
		if (f.severity != AttentionSeverity::None) {
			out.append(f);
		}
	}
	return out;
}

} // namespace tmbi
