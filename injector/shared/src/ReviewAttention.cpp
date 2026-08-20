#include "tmbi/ReviewAttention.h"

namespace tmbi {
namespace {

QStringList stringListFromJson(const QJsonObject& o, const QString& key)
{
	QStringList out;
	for (const QJsonValue& v : o.value(key).toArray()) {
		out.append(v.toString());
	}
	return out;
}

QJsonArray stringListToJson(const QStringList& list)
{
	QJsonArray arr;
	for (const QString& s : list) {
		arr.append(s);
	}
	return arr;
}

bool startsWithPath(const QString& cat, const QString& prefix)
{
	return cat == prefix || cat.startsWith(prefix + QLatin1Char('/'));
}

bool hasChildUnder(const QStringList& categories, const QString& root)
{
	if (root.isEmpty()) {
		return false;
	}
	const QString prefix = root + QLatin1Char('/');
	for (const QString& cat : categories) {
		if (cat.startsWith(prefix) && cat.size() > prefix.size()) {
			return true;
		}
	}
	return false;
}

/** Touches root (exact or under) but has no proper child leaf. */
bool incompleteRoot(const QStringList& categories, const QString& root)
{
	bool touches = false;
	for (const QString& cat : categories) {
		if (startsWithPath(cat, root)) {
			touches = true;
			break;
		}
	}
	if (!touches) {
		return false;
	}
	return !hasChildUnder(categories, root);
}

bool matchesContentTypePrefix(const QString& contentType, const QString& prefix)
{
	const QString ct = contentType.trimmed();
	const QString p = prefix.trimmed();
	if (ct.isEmpty() || p.isEmpty()) {
		return false;
	}
	return ct == p || ct.startsWith(p + QLatin1Char('/'));
}

bool requiresCompatibilityBase(const QString& contentType, const ReviewAttentionRules& rules)
{
	for (const QString& prefix : rules.compatibilityBaseContentTypePrefixes) {
		if (matchesContentTypePrefix(contentType, prefix)) {
			return true;
		}
	}
	return false;
}

bool isCompatibilityExempt(const AssetDraft& asset, const ReviewAttentionRules& rules)
{
	const QString dufType = asset.dufType.trimmed();
	for (const QString& exempt : rules.compatibilityExemptDufTypes) {
		if (dufType.compare(exempt.trimmed(), Qt::CaseInsensitive) == 0) {
			return true;
		}
	}
	for (const QString& prefix : rules.compatibilityExemptContentTypePrefixes) {
		const QString contentType = asset.contentType.trimmed();
		const QString exempt = prefix.trimmed();
		if (contentType.compare(exempt, Qt::CaseInsensitive) == 0
			|| contentType.startsWith(exempt + QLatin1Char('/'), Qt::CaseInsensitive)) {
			return true;
		}
	}
	return false;
}

bool isCompatibilityCategoryExempt(const AssetDraft& asset, const ReviewAttentionRules& rules)
{
	for (const QString& prefix : rules.compatibilityExemptCategoryPrefixes) {
		const QString root = prefix.trimmed();
		if (root.isEmpty()) {
			continue;
		}
		for (const QString& cat : asset.categories) {
			const QString c = cat.trimmed();
			if (c.compare(root, Qt::CaseInsensitive) == 0
				|| c.startsWith(root + QLatin1Char('/'), Qt::CaseInsensitive)) {
				return true;
			}
		}
	}
	return false;
}

bool isPoseContentType(const QString& contentType, const ReviewAttentionRules& rules)
{
	for (const QString& prefix : rules.poseContentTypePrefixes) {
		if (matchesContentTypePrefix(contentType, prefix)) {
			return true;
		}
	}
	return false;
}

bool hasPoseEscape(const QStringList& categories, const ReviewAttentionRules& rules)
{
	for (const QString& esc : rules.poseEscapes) {
		if (categories.contains(esc) || hasChildUnder(categories, esc)) {
			return true;
		}
	}
	return false;
}

void raiseSeverity(AttentionFinding& f, AttentionSeverity s, const QString& reason)
{
	if (s > f.severity) {
		f.severity = s;
	}
	if (!reason.isEmpty() && !f.reasons.contains(reason)) {
		f.reasons.append(reason);
	}
}

bool poseNeedsFunctionLeaf(const QStringList& categories, const ReviewAttentionRules& rules)
{
	if (rules.poseRequireFunction.isEmpty()) {
		return false;
	}
	// Empty gate list → legacy: require Function for every non-escape pose.
	if (rules.poseFunctionRequiredWhenCategories.isEmpty()) {
		return true;
	}
	for (const QString& need : rules.poseFunctionRequiredWhenCategories) {
		if (need.isEmpty()) {
			continue;
		}
		if (categories.contains(need) || hasChildUnder(categories, need)) {
			return true;
		}
	}
	return false;
}

} // namespace

ReviewAttentionRules defaultReviewAttentionRules()
{
	ReviewAttentionRules r;
	r.schemaVersion = 1;
	r.requiredBlank = {
		QStringLiteral("content_type"),
		QStringLiteral("categories"),
		QStringLiteral("compatibilities"),
	};
	r.compatibilityBaseContentTypePrefixes = {
		QStringLiteral("Follower/Wardrobe"),
		QStringLiteral("Follower/Accessory"),
		QStringLiteral("Follower/Hair"),
		QStringLiteral("Prop"),
	};
	r.compatibilityExemptDufTypes = {
		QStringLiteral("scene"),
		QStringLiteral("scene_subset"),
		QStringLiteral("prop"),
	};
	r.compatibilityExemptContentTypePrefixes = {
		QStringLiteral("Prop"),
		QStringLiteral("Set"),
		QStringLiteral("Scene"),
	};
	r.compatibilityExemptCategoryPrefixes = {
		QStringLiteral("/Default/Wardrobe/Outfits"),
	};
	r.compatibilityBaseAttentionEnabled = false;
	r.conflictsAreRed = true;
	r.objectCompatNeedsReviewIsRed = true;
	r.categoryLeafRoots = {
		QStringLiteral("/Default/Wardrobe"),
		QStringLiteral("/Default/Accessories"),
		QStringLiteral("/Default/Environments"),
		QStringLiteral("/Default/Transportation"),
	};
	r.poseContentTypePrefixes = {QStringLiteral("Preset/Pose")};
	r.poseRequireRegion = QStringLiteral("/Default/Poses/By Region");
	r.poseRequireFunction = QStringLiteral("/Default/Poses/By Function");
	r.poseFunctionRequiredWhenCategories = {
		QStringLiteral("/Default/Poses/By Region/Full Body"),
	};
	r.poseEscapes = {
		QStringLiteral("/Default/Poses/Expressions"),
		QStringLiteral("/Default/Poses/Other"),
	};
	r.incompletePosesRoot = QStringLiteral("/Default/Poses");
	return r;
}

QJsonObject ReviewAttentionRules::toJson() const
{
	QJsonObject o;
	o.insert(QStringLiteral("schema_version"), schemaVersion);
	o.insert(QStringLiteral("required_blank"), stringListToJson(requiredBlank));
	o.insert(QStringLiteral("compatibility_base_attention_enabled"), compatibilityBaseAttentionEnabled);
	o.insert(QStringLiteral("compatibility_base_required_when_content_type"),
			 stringListToJson(compatibilityBaseContentTypePrefixes));
	o.insert(QStringLiteral("compatibility_exempt_duf_types"),
			 stringListToJson(compatibilityExemptDufTypes));
	o.insert(QStringLiteral("compatibility_exempt_content_type_prefixes"),
			 stringListToJson(compatibilityExemptContentTypePrefixes));
	o.insert(QStringLiteral("compatibility_exempt_category_prefixes"),
			 stringListToJson(compatibilityExemptCategoryPrefixes));
	o.insert(QStringLiteral("conflicts_are_red"), conflictsAreRed);
	o.insert(QStringLiteral("object_compat_needs_review_is_red"), objectCompatNeedsReviewIsRed);
	o.insert(QStringLiteral("category_leaf_roots"), stringListToJson(categoryLeafRoots));
	QJsonObject pose;
	pose.insert(QStringLiteral("content_type_prefixes"), stringListToJson(poseContentTypePrefixes));
	pose.insert(QStringLiteral("require_region"), poseRequireRegion);
	pose.insert(QStringLiteral("require_function"), poseRequireFunction);
	pose.insert(QStringLiteral("function_required_when_categories"),
				stringListToJson(poseFunctionRequiredWhenCategories));
	pose.insert(QStringLiteral("escapes"), stringListToJson(poseEscapes));
	pose.insert(QStringLiteral("incomplete_poses_root"), incompletePosesRoot);
	o.insert(QStringLiteral("pose"), pose);
	return o;
}

ReviewAttentionRules ReviewAttentionRules::fromJson(const QJsonObject& o)
{
	ReviewAttentionRules r = defaultReviewAttentionRules();
	if (o.contains(QStringLiteral("schema_version"))) {
		r.schemaVersion = o.value(QStringLiteral("schema_version")).toInt(1);
	}
	if (o.contains(QStringLiteral("required_blank"))) {
		r.requiredBlank = stringListFromJson(o, QStringLiteral("required_blank"));
	}
	if (o.contains(QStringLiteral("compatibility_base_attention_enabled"))) {
		r.compatibilityBaseAttentionEnabled =
			o.value(QStringLiteral("compatibility_base_attention_enabled")).toBool(false);
	}
	if (o.contains(QStringLiteral("compatibility_base_required_when_content_type"))) {
		r.compatibilityBaseContentTypePrefixes =
			stringListFromJson(o, QStringLiteral("compatibility_base_required_when_content_type"));
	}
	if (o.contains(QStringLiteral("compatibility_exempt_duf_types"))) {
		r.compatibilityExemptDufTypes =
			stringListFromJson(o, QStringLiteral("compatibility_exempt_duf_types"));
	}
	if (o.contains(QStringLiteral("compatibility_exempt_content_type_prefixes"))) {
		r.compatibilityExemptContentTypePrefixes = stringListFromJson(
			o, QStringLiteral("compatibility_exempt_content_type_prefixes"));
	}
	if (o.contains(QStringLiteral("compatibility_exempt_category_prefixes"))) {
		r.compatibilityExemptCategoryPrefixes = stringListFromJson(
			o, QStringLiteral("compatibility_exempt_category_prefixes"));
	}
	if (o.contains(QStringLiteral("conflicts_are_red"))) {
		r.conflictsAreRed = o.value(QStringLiteral("conflicts_are_red")).toBool(true);
	}
	if (o.contains(QStringLiteral("object_compat_needs_review_is_red"))) {
		r.objectCompatNeedsReviewIsRed =
			o.value(QStringLiteral("object_compat_needs_review_is_red")).toBool(true);
	}
	if (o.contains(QStringLiteral("category_leaf_roots"))) {
		r.categoryLeafRoots = stringListFromJson(o, QStringLiteral("category_leaf_roots"));
	}
	const QJsonObject pose = o.value(QStringLiteral("pose")).toObject();
	if (!pose.isEmpty()) {
		if (pose.contains(QStringLiteral("content_type_prefixes"))) {
			r.poseContentTypePrefixes =
				stringListFromJson(pose, QStringLiteral("content_type_prefixes"));
		}
		if (pose.contains(QStringLiteral("require_region"))) {
			r.poseRequireRegion = pose.value(QStringLiteral("require_region")).toString();
		}
		if (pose.contains(QStringLiteral("require_function"))) {
			r.poseRequireFunction = pose.value(QStringLiteral("require_function")).toString();
		}
		if (pose.contains(QStringLiteral("function_required_when_categories"))) {
			r.poseFunctionRequiredWhenCategories =
				stringListFromJson(pose, QStringLiteral("function_required_when_categories"));
		}
		if (pose.contains(QStringLiteral("escapes"))) {
			r.poseEscapes = stringListFromJson(pose, QStringLiteral("escapes"));
		}
		if (pose.contains(QStringLiteral("incomplete_poses_root"))) {
			r.incompletePosesRoot = pose.value(QStringLiteral("incomplete_poses_root")).toString();
		}
	}
	return r;
}

AttentionFinding evaluateAssetAttention(const AssetDraft& asset, const ReviewAttentionRules& rules)
{
	AttentionFinding f;
	f.path = asset.relativePath;
	const bool compatibilityExempt = isCompatibilityExempt(asset, rules);

	for (const QString& key : rules.requiredBlank) {
		const QString k = key.trimmed().toLower();
		if (k == QLatin1String("content_type")) {
			if (asset.contentType.trimmed().isEmpty()) {
				raiseSeverity(f, AttentionSeverity::Red, QStringLiteral("blank ContentType"));
			}
		} else if (k == QLatin1String("categories")) {
			if (asset.categories.isEmpty()) {
				raiseSeverity(f, AttentionSeverity::Red, QStringLiteral("blank Categories"));
			}
		} else if (k == QLatin1String("compatibilities")) {
			if (!compatibilityExempt && asset.compatibilities.isEmpty()) {
				raiseSeverity(f, AttentionSeverity::Red, QStringLiteral("blank Compatibilities"));
			}
		}
	}

	bool hasHierarchyEvidence = false;
	bool hasActionableContextRoot = false;
	bool hasDeclinedActionableContextRoot = false;
	for (const auto& node : asset.sceneNodes) {
		if (!node.externalDsf) {
			continue;
		}
		hasHierarchyEvidence = true;
		if (node.contextRootState == QLatin1String("proposed")
			|| node.contextRootState == QLatin1String("review")) {
			hasActionableContextRoot = true;
			if (!node.url.isEmpty()
				&& asset.compatibilityExplicitNoneSceneIds.contains(node.url)) {
				hasDeclinedActionableContextRoot = true;
			}
		}
	}
	// TMBI-187: the plugin reviews post-gate drafts where base authorship already
	// happened, so base attention is off by default (compatibilityBaseAttentionEnabled).
	// When enabled (non-plugin surfaces only), Outfits-categorized assets stay exempt.
	const bool compatibilityCategoryExempt = isCompatibilityCategoryExempt(asset, rules);
	const bool baseAttentionEnabled =
		rules.compatibilityBaseAttentionEnabled && !compatibilityExempt && !compatibilityCategoryExempt;
	const bool hierarchyRequiresBase =
		baseAttentionEnabled && hasHierarchyEvidence && hasActionableContextRoot;
	const bool legacyRequiresBase =
		baseAttentionEnabled && !hasHierarchyEvidence
		&& requiresCompatibilityBase(asset.contentType, rules);
	if (baseAttentionEnabled && hasDeclinedActionableContextRoot) {
		raiseSeverity(
			f,
			AttentionSeverity::Red,
			QStringLiteral("No compatibility violates required context-root CompatibilityBase"));
	} else if ((hierarchyRequiresBase || legacyRequiresBase)
			   && asset.compatibilityBase.trimmed().isEmpty()) {
		raiseSeverity(
			f,
			AttentionSeverity::Red,
			asset.compatibilityExplicitNone
				? QStringLiteral("No compatibility violates required context-root CompatibilityBase")
				: (hierarchyRequiresBase
					   ? QStringLiteral("unresolved context root has no CompatibilityBase")
					   : QStringLiteral("blank CompatibilityBase")));
	}

	if (rules.conflictsAreRed && !asset.conflicts.isEmpty()) {
		raiseSeverity(f, AttentionSeverity::Red,
					  QStringLiteral("conflicts: %1").arg(asset.conflicts.join(QStringLiteral("; "))));
	}

	for (const QString& root : rules.categoryLeafRoots) {
		if (incompleteRoot(asset.categories, root)) {
			raiseSeverity(f, AttentionSeverity::Yellow,
						  QStringLiteral("incomplete category leaf under %1").arg(root));
		}
	}

	if (isPoseContentType(asset.contentType, rules)) {
		if (hasPoseEscape(asset.categories, rules)) {
			// Escape branches: no Region+Function requirement.
		} else {
			if (!rules.poseRequireRegion.isEmpty()
				&& !hasChildUnder(asset.categories, rules.poseRequireRegion)) {
				raiseSeverity(f, AttentionSeverity::Yellow,
							  QStringLiteral("pose missing %1 leaf").arg(rules.poseRequireRegion));
			}
			if (poseNeedsFunctionLeaf(asset.categories, rules)
				&& !hasChildUnder(asset.categories, rules.poseRequireFunction)) {
				raiseSeverity(f, AttentionSeverity::Yellow,
							  QStringLiteral("pose missing %1 leaf").arg(rules.poseRequireFunction));
			}
		}
	} else if (!rules.incompletePosesRoot.isEmpty()
			   && incompleteRoot(asset.categories, rules.incompletePosesRoot)) {
		raiseSeverity(f, AttentionSeverity::Yellow,
					  QStringLiteral("incomplete category leaf under %1")
						  .arg(rules.incompletePosesRoot));
	}

	return f;
}

QVector<AttentionFinding> evaluateSessionAttention(const MetadataModel& draft,
												   const ReviewAttentionRules& rules)
{
	QVector<AttentionFinding> out;
	out.reserve(draft.assets().size() + draft.objectCompatibilities().size());
	for (const AssetDraft& asset : draft.assets()) {
		out.append(evaluateAssetAttention(asset, rules));
	}
	if (rules.objectCompatNeedsReviewIsRed) {
		for (const ObjectCompatibilityDraft& oc : draft.objectCompatibilities()) {
			if (!oc.needsReview) {
				continue;
			}
			AttentionFinding f;
			f.path = QStringLiteral("objectCompat:%1").arg(oc.value.isEmpty() ? oc.ref : oc.value);
			f.severity = AttentionSeverity::Red;
			f.reasons.append(QStringLiteral(
				"Scene ID mesh↔base pairing ambiguous (package-level ObjectCompat — "
				"not shown on tiles; Exit Anyway if the pairing looks right)"));
			out.append(f);
		}
	}
	return out;
}

} // namespace tmbi
