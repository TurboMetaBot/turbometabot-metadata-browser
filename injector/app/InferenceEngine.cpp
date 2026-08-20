#include "InferenceEngine.h"
#include "ContextRootInference.h"

#include "ExclusionRules.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QVariantList>

namespace tmbi {
namespace {

struct MatchHit
{
	bool matched = false;
	QStringList sources; // contributing evidence sources (excl. prior)
};

struct FieldSlot
{
	QString value;
	qint64 confidence = 0;
	int trustRank = 999; // lower = higher trust (index in trust_order)
	QString ruleId;
	QString primarySource;
};

struct ProposalState
{
	FieldSlot contentType;
	FieldSlot compatibilityBase;
	bool excludeFromAssets = false;
	qint64 excludeConfidence = 0;
	int excludeTrust = 999;
	QString excludeRuleId;
	QStringList categories;
	QStringList compatibilities;
	QStringList provenance;
	QStringList conflicts;
};

int trustIndex(const RulePack& pack, const QString& source)
{
	const int idx = pack.trustOrder.indexOf(source);
	return idx >= 0 ? idx : 100;
}

int bestTrust(const RulePack& pack, const QStringList& sources)
{
	int best = 100;
	for (const QString& s : sources) {
		best = qMin(best, trustIndex(pack, s));
	}
	return best;
}

QString bestSourceName(const RulePack& pack, const QStringList& sources)
{
	if (sources.isEmpty()) {
		return {};
	}
	QString best = sources.first();
	int bestIdx = trustIndex(pack, best);
	for (const QString& s : sources) {
		const int idx = trustIndex(pack, s);
		if (idx < bestIdx) {
			bestIdx = idx;
			best = s;
		}
	}
	return best;
}

bool containsSubsequence(const QStringList& haystack, const QStringList& needle)
{
	if (needle.isEmpty()) {
		return false;
	}
	if (needle.size() == 1) {
		return haystack.contains(needle.first());
	}
	for (int i = 0; i + needle.size() <= haystack.size(); ++i) {
		bool ok = true;
		for (int j = 0; j < needle.size(); ++j) {
			if (haystack.at(i + j) != needle.at(j)) {
				ok = false;
				break;
			}
		}
		if (ok) {
			return true;
		}
	}
	return false;
}

bool anyTokenPhraseHits(const QStringList& haystack, const QVariantList& phrases, bool caseInsensitive)
{
	for (const QVariant& v : phrases) {
		const QStringList parts = tokenizeText(v.toString(), caseInsensitive);
		if (containsSubsequence(haystack, parts)) {
			return true;
		}
	}
	return false;
}

QString structuredFieldValue(const FeatureSet& fs, const QString& source, const QString& field)
{
	auto fromMap = [&](const QVariantMap& map) -> QString {
		if (field.contains(QLatin1Char('.'))) {
			// Flattened keys use underscores or last segment — Support uses content_type etc.
			if (map.contains(field)) {
				return map.value(field).toString();
			}
			const QString last = field.section(QLatin1Char('.'), -1);
			if (map.contains(last)) {
				return map.value(last).toString();
			}
			const QString underscored = QString(field).replace(QLatin1Char('.'), QLatin1Char('_'));
			return map.value(underscored).toString();
		}
		return map.value(field).toString();
	};

	if (source == QLatin1String("duf")) {
		if (field == QLatin1String("asset_info.type")) {
			return fs.duf.assetInfoType;
		}
		return {};
	}
	if (source == QLatin1String("support")) {
		return fromMap(fs.supportFields);
	}
	if (source == QLatin1String("manifest")) {
		return fromMap(fs.manifestFields);
	}
	if (source == QLatin1String("supplement")) {
		return fromMap(fs.supplementFields);
	}
	return {};
}

QStringList structuredFieldList(const FeatureSet& fs, const QString& source, const QString& field)
{
	if (source == QLatin1String("duf") && field == QLatin1String("extras.type")) {
		return fs.duf.extrasTypes;
	}
	const QString single = structuredFieldValue(fs, source, field);
	if (!single.isEmpty()) {
		return {single};
	}
	return {};
}

bool compareOp(const QString& actual, const QVariantMap& leaf)
{
	if (leaf.contains(QStringLiteral("eq"))) {
		return QString::compare(actual, leaf.value(QStringLiteral("eq")).toString(), Qt::CaseInsensitive)
			   == 0;
	}
	if (leaf.contains(QStringLiteral("in"))) {
		const QVariantList list = leaf.value(QStringLiteral("in")).toList();
		for (const QVariant& v : list) {
			if (QString::compare(actual, v.toString(), Qt::CaseInsensitive) == 0) {
				return true;
			}
		}
		return false;
	}
	if (leaf.contains(QStringLiteral("contains"))) {
		return actual.contains(leaf.value(QStringLiteral("contains")).toString(), Qt::CaseInsensitive);
	}
	return false;
}

bool listCompareOp(const QStringList& values, const QVariantMap& leaf)
{
	if (values.isEmpty()) {
		return false;
	}
	if (leaf.contains(QStringLiteral("eq"))) {
		const QString want = leaf.value(QStringLiteral("eq")).toString();
		for (const QString& v : values) {
			if (QString::compare(v, want, Qt::CaseInsensitive) == 0) {
				return true;
			}
		}
		return false;
	}
	if (leaf.contains(QStringLiteral("in"))) {
		const QVariantList list = leaf.value(QStringLiteral("in")).toList();
		for (const QString& v : values) {
			for (const QVariant& want : list) {
				if (QString::compare(v, want.toString(), Qt::CaseInsensitive) == 0) {
					return true;
				}
			}
		}
		return false;
	}
	if (leaf.contains(QStringLiteral("contains"))) {
		const QString needle = leaf.value(QStringLiteral("contains")).toString();
		for (const QString& v : values) {
			if (v.contains(needle, Qt::CaseInsensitive)) {
				return true;
			}
		}
		return false;
	}
	return false;
}

MatchHit evalMatcher(const QVariant& node,
					 const FeatureSet& fs,
					 const ProposalState& state,
					 const RulePack& pack);

MatchHit evalLeaf(const QVariantMap& leaf,
				  const FeatureSet& fs,
				  const ProposalState& state,
				  const RulePack& pack)
{
	MatchHit hit;

	if (leaf.contains(QStringLiteral("prior"))) {
		const QString field = leaf.value(QStringLiteral("prior")).toString();
		QString actual;
		if (field == QLatin1String("content_type")) {
			actual = state.contentType.value;
		} else if (field == QLatin1String("compatibility_base")) {
			actual = state.compatibilityBase.value;
		}
		bool ok = false;
		if (leaf.contains(QStringLiteral("eq"))) {
			ok = QString::compare(actual, leaf.value(QStringLiteral("eq")).toString(), Qt::CaseInsensitive)
				 == 0;
		} else if (leaf.contains(QStringLiteral("prefix"))) {
			const QString prefix = leaf.value(QStringLiteral("prefix")).toString();
			ok = actual.startsWith(prefix, Qt::CaseInsensitive)
				 || QString::compare(actual, prefix, Qt::CaseInsensitive) == 0;
		} else if (leaf.contains(QStringLiteral("in"))) {
			for (const QVariant& v : leaf.value(QStringLiteral("in")).toList()) {
				if (QString::compare(actual, v.toString(), Qt::CaseInsensitive) == 0) {
					ok = true;
					break;
				}
			}
		}
		hit.matched = ok;
		return hit;
	}

	if (leaf.contains(QStringLiteral("all")) || leaf.contains(QStringLiteral("any"))
		|| leaf.contains(QStringLiteral("not"))) {
		return evalMatcher(leaf, fs, state, pack);
	}

	const QString source = leaf.value(QStringLiteral("source")).toString();

	if (leaf.contains(QStringLiteral("path_segment"))) {
		const QVariantMap seg = leaf.value(QStringLiteral("path_segment")).toMap();
		bool ok = false;
		for (const QString& part : fs.pathSegments) {
			if (seg.contains(QStringLiteral("eq"))) {
				if (QString::compare(part, seg.value(QStringLiteral("eq")).toString(), Qt::CaseInsensitive)
					== 0) {
					ok = true;
					break;
				}
			} else if (seg.contains(QStringLiteral("contains"))) {
				if (part.contains(seg.value(QStringLiteral("contains")).toString(), Qt::CaseInsensitive)) {
					ok = true;
					break;
				}
			}
		}
		hit.matched = ok;
		if (ok) {
			hit.sources.append(QStringLiteral("path"));
		}
		return hit;
	}

	if (leaf.contains(QStringLiteral("extension"))) {
		// Match asset file extension (with or without leading '.').
		QString ext = QFileInfo(fs.relativePath).suffix();
		if (!ext.isEmpty()) {
			ext = QLatin1Char('.') + ext.toLower();
		}
		const QVariantMap extLeaf = leaf.value(QStringLiteral("extension")).toMap();
		QVariantMap normalized = extLeaf;
		auto normalizeList = [](const QVariantList& in) {
			QVariantList out;
			for (const QVariant& v : in) {
				QString e = v.toString().trimmed().toLower();
				if (!e.isEmpty() && !e.startsWith(QLatin1Char('.'))) {
					e.prepend(QLatin1Char('.'));
				}
				out.append(e);
			}
			return out;
		};
		if (normalized.contains(QStringLiteral("eq"))) {
			QString e = normalized.value(QStringLiteral("eq")).toString().trimmed().toLower();
			if (!e.isEmpty() && !e.startsWith(QLatin1Char('.'))) {
				e.prepend(QLatin1Char('.'));
			}
			normalized.insert(QStringLiteral("eq"), e);
		}
		if (normalized.contains(QStringLiteral("in"))) {
			normalized.insert(QStringLiteral("in"), normalizeList(normalized.value(QStringLiteral("in")).toList()));
		}
		hit.matched = compareOp(ext, normalized);
		if (hit.matched) {
			hit.sources.append(QStringLiteral("filename"));
		}
		return hit;
	}

	if (leaf.contains(QStringLiteral("tokens"))) {
		const QVariantList phrases = leaf.value(QStringLiteral("tokens")).toList();
		QStringList haystack;
		if (source == QLatin1String("filename") || source.isEmpty()) {
			haystack = fs.filenameTokens;
			if (anyTokenPhraseHits(haystack, phrases, pack.defaults.tokenCaseInsensitive)) {
				hit.matched = true;
				hit.sources.append(QStringLiteral("filename"));
				return hit;
			}
		}
		if (source == QLatin1String("path") || source.isEmpty()) {
			haystack = fs.pathTokens;
			if (anyTokenPhraseHits(haystack, phrases, pack.defaults.tokenCaseInsensitive)) {
				hit.matched = true;
				hit.sources.append(QStringLiteral("path"));
				return hit;
			}
		}
		// Explicit source filename already tried; path-only already tried.
		if (source == QLatin1String("filename") || source == QLatin1String("path")) {
			hit.matched = false;
			return hit;
		}
		hit.matched = false;
		return hit;
	}

	if (leaf.contains(QStringLiteral("field"))) {
		const QString field = leaf.value(QStringLiteral("field")).toString();
		if (source == QLatin1String("duf") && field == QLatin1String("extras.type")) {
			hit.matched = listCompareOp(structuredFieldList(fs, source, field), leaf);
		} else {
			hit.matched = compareOp(structuredFieldValue(fs, source, field), leaf);
		}
		if (hit.matched && !source.isEmpty()) {
			hit.sources.append(source);
		}
		return hit;
	}

	return hit;
}

MatchHit evalMatcher(const QVariant& node,
					 const FeatureSet& fs,
					 const ProposalState& state,
					 const RulePack& pack)
{
	MatchHit hit;
	if (node.canConvert<QVariantMap>()) {
		const QVariantMap map = node.toMap();
		if (map.contains(QStringLiteral("all"))) {
			hit.matched = true;
			for (const QVariant& child : map.value(QStringLiteral("all")).toList()) {
				const MatchHit childHit = evalMatcher(child, fs, state, pack);
				if (!childHit.matched) {
					hit.matched = false;
					hit.sources.clear();
					return hit;
				}
				for (const QString& s : childHit.sources) {
					if (!hit.sources.contains(s)) {
						hit.sources.append(s);
					}
				}
			}
			return hit;
		}
		if (map.contains(QStringLiteral("any"))) {
			for (const QVariant& child : map.value(QStringLiteral("any")).toList()) {
				const MatchHit childHit = evalMatcher(child, fs, state, pack);
				if (childHit.matched) {
					hit.matched = true;
					for (const QString& s : childHit.sources) {
						if (!hit.sources.contains(s)) {
							hit.sources.append(s);
						}
					}
				}
			}
			return hit;
		}
		if (map.contains(QStringLiteral("not"))) {
			const MatchHit childHit = evalMatcher(map.value(QStringLiteral("not")), fs, state, pack);
			hit.matched = !childHit.matched;
			return hit;
		}
		return evalLeaf(map, fs, state, pack);
	}
	return hit;
}

bool isRefinement(const QString& newer, const QString& older)
{
	if (older.isEmpty()) {
		return true;
	}
	if (QString::compare(newer, older, Qt::CaseInsensitive) == 0) {
		return true;
	}
	return newer.startsWith(older + QLatin1Char('/'), Qt::CaseInsensitive);
}

void recordConflict(ProposalState* state, const QString& message)
{
	if (state && !message.isEmpty() && !state->conflicts.contains(message)) {
		state->conflicts.append(message);
	}
}

void applySetField(FieldSlot* slot,
				   ProposalState* state,
				   const QString& value,
				   qint64 confidence,
				   int trust,
				   const QString& ruleId,
				   const QString& primarySource,
				   const QString& fieldName)
{
	if (!slot || !state || value.isEmpty()) {
		return;
	}
	if (slot->value.isEmpty()) {
		slot->value = value;
		slot->confidence = confidence;
		slot->trustRank = trust;
		slot->ruleId = ruleId;
		slot->primarySource = primarySource;
		if (!state->provenance.contains(ruleId)) {
			state->provenance.append(ruleId);
		}
		return;
	}
	if (QString::compare(slot->value, value, Qt::CaseInsensitive) == 0) {
		if (confidence > slot->confidence) {
			slot->confidence = confidence;
		}
		if (!state->provenance.contains(ruleId)) {
			state->provenance.append(ruleId);
		}
		return;
	}

	// Lower trust index = higher trust. New trust worse → keep old, record conflict.
	if (trust > slot->trustRank) {
		recordConflict(state,
					   QStringLiteral("%1: kept %2 (%3/%4); rejected lower-trust %5 from %6")
						   .arg(fieldName,
								slot->value,
								slot->ruleId,
								slot->primarySource,
								value,
								ruleId));
		return;
	}

	// Higher trust, or same trust (later rule wins).
	const QString reason =
		(trust < slot->trustRank)
			? QStringLiteral("%1: replaced %2 (%3) with higher-trust %4 from %5")
				  .arg(fieldName, slot->value, slot->ruleId, value, ruleId)
			: QStringLiteral("%1: replaced %2 (%3) with same-trust later %4 from %5")
				  .arg(fieldName, slot->value, slot->ruleId, value, ruleId);
	recordConflict(state, reason);
	slot->value = value;
	slot->confidence = confidence;
	slot->trustRank = trust;
	slot->ruleId = ruleId;
	slot->primarySource = primarySource;
	if (!state->provenance.contains(ruleId)) {
		state->provenance.append(ruleId);
	}
}

void applyRefineContentType(ProposalState* state,
							const QString& value,
							qint64 confidence,
							int trust,
							const QString& ruleId,
							const QString& primarySource)
{
	if (!state || value.isEmpty()) {
		return;
	}
	if (!isRefinement(value, state->contentType.value)) {
		return;
	}
	// Refinement is expected progression (family → /MDL), not a conflicting set.
	state->contentType.value = value;
	state->contentType.confidence = confidence;
	state->contentType.trustRank = trust;
	state->contentType.ruleId = ruleId;
	state->contentType.primarySource = primarySource;
	if (!state->provenance.contains(ruleId)) {
		state->provenance.append(ruleId);
	}
}

bool isSavedFilesCategory(const QString& category)
{
	const QString trimmed = category.trimmed();
	return trimmed.startsWith(QStringLiteral("/Default/Saved Files"), Qt::CaseInsensitive)
		   || trimmed.startsWith(QStringLiteral("/default/saved files"), Qt::CaseInsensitive);
}

void applyAppendList(QStringList* list,
					 ProposalState* state,
					 const QString& value,
					 const QString& ruleId)
{
	if (!list || !state || value.isEmpty()) {
		return;
	}
	if (isSavedFilesCategory(value)) {
		return;
	}
	if (!list->contains(value)) {
		list->append(value);
	}
	if (!state->provenance.contains(ruleId)) {
		state->provenance.append(ruleId);
	}
}

void stripSavedFilesCategories(MetadataModel* draft, InferenceResult* stats)
{
	const QString prov = QStringLiteral("inference.saved_files_stripped");
	for (AssetDraft& asset : draft->assets()) {
		QStringList kept;
		kept.reserve(asset.categories.size());
		for (const QString& category : asset.categories) {
			if (isSavedFilesCategory(category)) {
				if (!asset.provenance.contains(prov)) {
					asset.provenance.append(prov);
				}
				if (stats) {
					++stats->conflictsRecorded;
				}
			} else {
				kept.append(category);
			}
		}
		asset.categories = kept;
	}
}

struct AccessoryRegionSpec
{
	QVariantList tokenPhrases;
	const char* contentType = nullptr;
};

const AccessoryRegionSpec* matchAccessoryRegion(const FeatureSet& fs)
{
	static const AccessoryRegionSpec regions[] = {
		{QVariantList{
			 QStringLiteral("earring"), QStringLiteral("earrings"), QStringLiteral("earbud"),
			 QStringLiteral("earbuds"), QStringLiteral("ear cuff")},
		 "Follower/Accessory/Head/Ears"},
		{QVariantList{QStringLiteral("ring"), QStringLiteral("rings")},
		 "Follower/Accessory/Arms/Hands"},
		{QVariantList{QStringLiteral("bracelet"), QStringLiteral("bracelets"),
			 QStringLiteral("bangle"), QStringLiteral("bangles"), QStringLiteral("wristband"),
			 QStringLiteral("wrist"), QStringLiteral("cuff"), QStringLiteral("armband"),
			 QStringLiteral("watch")},
		 "Follower/Accessory/Arms/Wrist"},
		{QVariantList{QStringLiteral("anklet"), QStringLiteral("anklets"), QStringLiteral("garter"),
			 QStringLiteral("garters"), QStringLiteral("thigh strap"), QStringLiteral("leg strap")},
		 "Follower/Accessory/Legs/Ankles"},
		{QVariantList{QStringLiteral("necklace"), QStringLiteral("necklaces"), QStringLiteral("pendant"),
			 QStringLiteral("pendants"), QStringLiteral("choker"), QStringLiteral("chokers"),
			 QStringLiteral("collar"), QStringLiteral("collars"), QStringLiteral("scarf"),
			 QStringLiteral("scarves"), QStringLiteral("necktie"), QStringLiteral("neck lace"),
			 QStringLiteral("chain"), QStringLiteral("chains"), QStringLiteral("cuban"),
			 QStringLiteral("jewelry"), QStringLiteral("jewellery")},
		 "Follower/Accessory/Neck"},
		{QVariantList{QStringLiteral("belt"), QStringLiteral("belts"), QStringLiteral("waist chain"),
			 QStringLiteral("loincloth"), QStringLiteral("sash"), QStringLiteral("girdle")},
		 "Follower/Accessory/Waist"},
		{QVariantList{QStringLiteral("thigh"), QStringLiteral("leg strap"), QStringLiteral("medicated patch"),
			 QStringLiteral("leg number")},
		 "Follower/Accessory/Legs/Upper"},
		{QVariantList{QStringLiteral("knee guard"), QStringLiteral("shin"), QStringLiteral("shin guard"),
			 QStringLiteral("straps leg")},
		 "Follower/Accessory/Legs/Lower"},
		{QVariantList{QStringLiteral("forearm"), QStringLiteral("forearm guard"), QStringLiteral("gauntlet"),
			 QStringLiteral("gauntlets"), QStringLiteral("vambrace")},
		 "Follower/Accessory/Arms/Lower"},
		{QVariantList{QStringLiteral("shoulder guard"), QStringLiteral("pauldron")},
		 "Follower/Accessory/Arms/Upper"},
		{QVariantList{QStringLiteral("harness"), QStringLiteral("backpack"), QStringLiteral("shawl"),
			 QStringLiteral("bib"), QStringLiteral("chest"), QStringLiteral("torso")},
		 "Follower/Accessory/Torso"},
		{QVariantList{QStringLiteral("glasses"), QStringLiteral("sunglasses"), QStringLiteral("eyewear"),
			 QStringLiteral("monocle"), QStringLiteral("mask"), QStringLiteral("tiara"),
			 QStringLiteral("crown"), QStringLiteral("circlet"), QStringLiteral("headband"),
			 QStringLiteral("headpiece"), QStringLiteral("hat"), QStringLiteral("cap"),
			 QStringLiteral("beanie"), QStringLiteral("veil"), QStringLiteral("ponytail"),
			 QStringLiteral("hair tie"), QStringLiteral("hairclip"), QStringLiteral("hair clip"),
			 QStringLiteral("slide")},
		 "Follower/Accessory/Head"},
	};

	QStringList haystack = fs.filenameTokens;
	haystack.append(fs.pathTokens);
	for (const AccessoryRegionSpec& region : regions) {
		if (anyTokenPhraseHits(haystack, region.tokenPhrases, true)) {
			return &region;
		}
	}
	return nullptr;
}

bool isReplaceableWearableMisclassification(const QString& contentType)
{
	if (contentType.isEmpty()) {
		return true;
	}
	if (contentType.compare(QLatin1String("Preset/Wearables"), Qt::CaseInsensitive) == 0) {
		return true;
	}
	if (contentType.startsWith(QLatin1String("Follower/Wardrobe"), Qt::CaseInsensitive)) {
		return true;
	}
	if (contentType == QLatin1String("Follower/Accessory")
		|| contentType.startsWith(QLatin1String("Follower/Accessory/"), Qt::CaseInsensitive)) {
		// Allow upgrading bare/generic accessory to a regional leaf.
		return contentType == QLatin1String("Follower/Accessory")
			   || contentType == QLatin1String("Follower/Accessory/Head");
	}
	return false;
}

void runAccessoryWearableContentTypeCorrection(MetadataModel* draft,
											   const QVector<FeatureSet>& featureSets,
											   InferenceResult* stats)
{
	const QString prov = QStringLiteral("inference.accessory_region_correction");
	const int n = qMin(draft->assets().size(), featureSets.size());
	for (int i = 0; i < n; ++i) {
		AssetDraft& asset = draft->assets()[i];
		const FeatureSet& fs = featureSets.at(i);
		if (fs.duf.assetInfoType.compare(QStringLiteral("wearable"), Qt::CaseInsensitive) != 0) {
			continue;
		}
		const AccessoryRegionSpec* region = matchAccessoryRegion(fs);
		if (!region) {
			continue;
		}
		const QString target = QString::fromUtf8(region->contentType);
		if (QString::compare(asset.contentType, target, Qt::CaseInsensitive) == 0) {
			continue;
		}
		if (!isReplaceableWearableMisclassification(asset.contentType)) {
			continue;
		}
		asset.contentType = target;
		asset.confidence = confidenceRank(QStringLiteral("high"));
		if (!asset.provenance.contains(prov)) {
			asset.provenance.append(prov);
		}
		if (stats) {
			++stats->contentTypesSet;
		}
	}
}

void applyEmit(ProposalState* state,
			   const QVariantMap& emitBlock,
			   const MatchHit& hit,
			   const RulePack& pack,
			   const QString& ruleId,
			   InferenceResult* stats)
{
	const int trust = bestTrust(pack, hit.sources);
	const QString primary = bestSourceName(pack, hit.sources);

	auto readValueConf = [](const QVariant& node, QString* value, qint64* conf) {
		const QVariantMap m = node.toMap();
		*value = m.value(QStringLiteral("value")).toString();
		*conf = confidenceRank(m.value(QStringLiteral("confidence")).toString());
	};

	if (emitBlock.contains(QStringLiteral("set"))) {
		const QVariantMap setMap = emitBlock.value(QStringLiteral("set")).toMap();
		if (setMap.contains(QStringLiteral("content_type"))) {
			QString value;
			qint64 conf = 0;
			readValueConf(setMap.value(QStringLiteral("content_type")), &value, &conf);
			applySetField(&state->contentType,
						  state,
						  value,
						  conf,
						  trust,
						  ruleId,
						  primary,
						  QStringLiteral("content_type"));
		}
		if (setMap.contains(QStringLiteral("compatibility_base"))) {
			QString value;
			qint64 conf = 0;
			readValueConf(setMap.value(QStringLiteral("compatibility_base")), &value, &conf);
			applySetField(&state->compatibilityBase,
						  state,
						  value,
						  conf,
						  trust,
						  ruleId,
						  primary,
						  QStringLiteral("compatibility_base"));
		}
		if (setMap.contains(QStringLiteral("exclude_from_assets"))) {
			const QVariantMap m = setMap.value(QStringLiteral("exclude_from_assets")).toMap();
			const bool flag = m.value(QStringLiteral("value")).toBool();
			const qint64 conf = confidenceRank(m.value(QStringLiteral("confidence")).toString());
			if (!state->excludeFromAssets || trust <= state->excludeTrust) {
				state->excludeFromAssets = flag;
				state->excludeConfidence = conf;
				state->excludeTrust = trust;
				state->excludeRuleId = ruleId;
				if (!state->provenance.contains(ruleId)) {
					state->provenance.append(ruleId);
				}
			}
		}
	}

	if (emitBlock.contains(QStringLiteral("refine"))) {
		const QVariantMap refineMap = emitBlock.value(QStringLiteral("refine")).toMap();
		if (refineMap.contains(QStringLiteral("content_type"))) {
			QString value;
			qint64 conf = 0;
			readValueConf(refineMap.value(QStringLiteral("content_type")), &value, &conf);
			applyRefineContentType(state, value, conf, trust, ruleId, primary);
		}
	}

	if (emitBlock.contains(QStringLiteral("append"))) {
		const QVariantMap appendMap = emitBlock.value(QStringLiteral("append")).toMap();
		if (appendMap.contains(QStringLiteral("categories"))) {
			for (const QVariant& item : appendMap.value(QStringLiteral("categories")).toList()) {
				const QVariantMap m = item.toMap();
				const QString value = m.value(QStringLiteral("value")).toString();
				const int before = state->categories.size();
				applyAppendList(&state->categories, state, value, ruleId);
				if (stats && state->categories.size() > before) {
					++stats->categoriesAppended;
				}
			}
		}
		if (appendMap.contains(QStringLiteral("compatibilities"))) {
			for (const QVariant& item : appendMap.value(QStringLiteral("compatibilities")).toList()) {
				const QVariantMap m = item.toMap();
				const QString value = m.value(QStringLiteral("value")).toString();
				const int before = state->compatibilities.size();
				applyAppendList(&state->compatibilities, state, value, ruleId);
				if (stats && state->compatibilities.size() > before) {
					++stats->compatAppended;
				}
			}
		}
	}
}

bool exclusionMatch(const QVariantMap& match, const FeatureSet& fs, const AssetDraft& asset)
{
	return exclusionMatchBlock(
		match, asset.relativePath, asset.absolutePath, fs.pathSegments, fs.filenameTokens);
}

void runRuleList(const QVariantList& rules,
				 const FeatureSet& fs,
				 ProposalState* state,
				 const RulePack& pack,
				 InferenceResult* stats)
{
	for (const QVariant& ruleVar : rules) {
		const QVariantMap rule = ruleVar.toMap();
		const QString id = rule.value(QStringLiteral("id")).toString();
		MatchHit hit;
		if (rule.contains(QStringLiteral("when"))) {
			hit = evalMatcher(rule.value(QStringLiteral("when")), fs, *state, pack);
			if (!hit.matched) {
				continue;
			}
		} else {
			hit.matched = true;
		}
		if (rule.contains(QStringLiteral("emit"))) {
			applyEmit(state, rule.value(QStringLiteral("emit")).toMap(), hit, pack, id, stats);
		}
	}
}

void runExclusionRules(const QVariantMap& stage,
					   const FeatureSet& fs,
					   AssetDraft* asset,
					   ProposalState* state,
					   const RulePack& pack,
					   InferenceResult* stats)
{
	const QVariantList rules = stage.value(QStringLiteral("rules")).toList();
	for (const QVariant& ruleVar : rules) {
		const QVariantMap rule = ruleVar.toMap();
		const QString id = rule.value(QStringLiteral("id")).toString();
		bool matched = true;
		MatchHit hit;

		if (rule.contains(QStringLiteral("when"))) {
			hit = evalMatcher(rule.value(QStringLiteral("when")), fs, *state, pack);
			matched = hit.matched;
		}
		if (matched && rule.contains(QStringLiteral("match"))) {
			matched = exclusionMatch(rule.value(QStringLiteral("match")).toMap(), fs, *asset);
			if (matched && hit.sources.isEmpty()) {
				hit.sources.append(QStringLiteral("path"));
			}
		}
		if (!matched) {
			continue;
		}
		hit.matched = true;
		if (rule.contains(QStringLiteral("emit"))) {
			applyEmit(state, rule.value(QStringLiteral("emit")).toMap(), hit, pack, id, stats);
		}
	}
}

void runContentTypeStage(const QVariantMap& stage,
						 const FeatureSet& fs,
						 ProposalState* state,
						 const RulePack& pack,
						 InferenceResult* stats)
{
	runRuleList(stage.value(QStringLiteral("rules")).toList(), fs, state, pack, stats);
}

void runCategoriesStage(const QVariantMap& stage,
						const FeatureSet& fs,
						ProposalState* state,
						const RulePack& pack,
						InferenceResult* stats)
{
	runRuleList(stage.value(QStringLiteral("base_rules")).toList(), fs, state, pack, stats);

	const QVariantList tables = stage.value(QStringLiteral("token_tables")).toList();
	for (const QVariant& tableVar : tables) {
		const QVariantMap table = tableVar.toMap();
		const QString tableId = table.value(QStringLiteral("id")).toString();
		if (table.contains(QStringLiteral("when"))) {
			const MatchHit gate = evalMatcher(table.value(QStringLiteral("when")), fs, *state, pack);
			if (!gate.matched) {
				continue;
			}
		}
		QStringList sources = {QStringLiteral("filename"), QStringLiteral("path")};
		bool caseInsensitive = pack.defaults.tokenCaseInsensitive;
		if (table.contains(QStringLiteral("match"))) {
			const QVariantMap match = table.value(QStringLiteral("match")).toMap();
			if (match.contains(QStringLiteral("sources"))) {
				sources.clear();
				for (const QVariant& s : match.value(QStringLiteral("sources")).toList()) {
					sources.append(s.toString());
				}
			}
			if (match.contains(QStringLiteral("case_insensitive"))) {
				caseInsensitive = match.value(QStringLiteral("case_insensitive")).toBool();
			}
		}

		QStringList haystack;
		for (const QString& src : sources) {
			if (src == QLatin1String("filename")) {
				haystack.append(fs.filenameTokens);
			} else if (src == QLatin1String("path")) {
				haystack.append(fs.pathTokens);
			}
		}

		for (const QVariant& entryVar : table.value(QStringLiteral("entries")).toList()) {
			const QVariantMap entry = entryVar.toMap();
			const QVariantList phrases = entry.value(QStringLiteral("tokens")).toList();
			if (!anyTokenPhraseHits(haystack, phrases, caseInsensitive)) {
				continue;
			}
			if (pack.safety.noInventPoseByFunctionWithoutToken
				&& tableId.contains(QStringLiteral("by_function")) && phrases.isEmpty()) {
				continue;
			}
			const QString appendPath = entry.value(QStringLiteral("append")).toString();
			const QString entryId =
				tableId + QLatin1Char('.')
				+ (phrases.isEmpty() ? QStringLiteral("hit") : phrases.first().toString());
			const int before = state->categories.size();
			applyAppendList(&state->categories, state, appendPath, entryId);
			if (stats && state->categories.size() > before) {
				++stats->categoriesAppended;
			}
		}
	}
}

void runCompatibilityStage(const QVariantMap& stage,
						   const FeatureSet& fs,
						   const AssetDraft& asset,
						   const QString& productName,
						   ProposalState* state,
						   const RulePack& pack,
						   InferenceResult* stats)
{
	runRuleList(stage.value(QStringLiteral("stock_figures")).toList(), fs, state, pack, stats);

	const QFileInfo fi(asset.absolutePath);
	const QString fileStem = fi.completeBaseName();

	for (const QVariant& ruleVar : stage.value(QStringLiteral("mint_rules")).toList()) {
		const QVariantMap rule = ruleVar.toMap();
		const QString id = rule.value(QStringLiteral("id")).toString();
		MatchHit hit;
		if (rule.contains(QStringLiteral("when"))) {
			hit = evalMatcher(rule.value(QStringLiteral("when")), fs, *state, pack);
			if (!hit.matched) {
				continue;
			}
		} else {
			hit.matched = true;
		}
		if (pack.safety.noHighConfidenceProductBaseFromFilenameAlone) {
			const bool onlyFilename =
				hit.sources.size() == 1 && hit.sources.first() == QLatin1String("filename");
			if (onlyFilename) {
				continue;
			}
		}
		if (!rule.contains(QStringLiteral("emit"))) {
			continue;
		}

		QVariantMap emitBlock = rule.value(QStringLiteral("emit")).toMap();
		QVariantMap setMap = emitBlock.value(QStringLiteral("set")).toMap();
		if (setMap.contains(QStringLiteral("compatibility_base"))) {
			QVariantMap base = setMap.value(QStringLiteral("compatibility_base")).toMap();
			QString value = base.value(QStringLiteral("value")).toString();
			value.replace(QStringLiteral("{{product_name}}"), productName);
			value.replace(QStringLiteral("{{file_stem}}"), fileStem);
			base.insert(QStringLiteral("value"), value);

			qint64 conf = confidenceRank(base.value(QStringLiteral("confidence")).toString());
			if (pack.safety.noHighConfidenceProductBaseFromFilenameAlone && conf >= 3) {
				conf = 2;
				base.insert(QStringLiteral("confidence"), QStringLiteral("medium"));
			}
			setMap.insert(QStringLiteral("compatibility_base"), base);
			emitBlock.insert(QStringLiteral("set"), setMap);
		}

		const bool hadBase = !state->compatibilityBase.value.isEmpty();
		applyEmit(state, emitBlock, hit, pack, id, stats);
		if (stats && !hadBase && !state->compatibilityBase.value.isEmpty()) {
			++stats->basesMinted;
		}
	}
}

QString productFolderKey(const QString& relativePath)
{
	QStringList parts = pathSegmentsFromRelative(relativePath);
	if (parts.isEmpty()) {
		return {};
	}
	parts.removeLast(); // filename
	// Truncate at the first sidecar segment so nested trees like
	// .../Product/Materials/Iray/Bra/ still key to .../Product (not .../Bra).
	static const QStringList sidecarDirs = {
		QStringLiteral("Materials"),
		QStringLiteral("Material"),
		QStringLiteral("Morphs"),
		QStringLiteral("Shapes"),
		QStringLiteral("Properties"),
		QStringLiteral("Scripts"),
		QStringLiteral("Pose"),
		QStringLiteral("Poses"),
	};
	for (int i = 0; i < parts.size(); ++i) {
		const QString& seg = parts.at(i);
		bool sidecar = false;
		for (const QString& side : sidecarDirs) {
			if (QString::compare(seg, side, Qt::CaseInsensitive) == 0) {
				sidecar = true;
				break;
			}
		}
		// Vendor trees often use "IRAY Materials" / "Iray Materials" not bare "Materials".
		if (!sidecar && seg.contains(QStringLiteral("material"), Qt::CaseInsensitive)) {
			sidecar = true;
		}
		if (sidecar) {
			parts = parts.mid(0, i);
			return parts.join(QLatin1Char('/')).toLower();
		}
	}
	return parts.join(QLatin1Char('/')).toLower();
}

int stemTokenOverlap(const QString& stemA, const QString& stemB)
{
	auto meaningful = [](const QString& tok) -> bool {
		if (tok.size() < 3) {
			return false;
		}
		static const QStringList weak = {
			QStringLiteral("left"),
			QStringLiteral("right"),
			QStringLiteral("the"),
			QStringLiteral("and"),
			QStringLiteral("for"),
			QStringLiteral("with"),
			QStringLiteral("g8f"),
			QStringLiteral("g8m"),
		};
		return !weak.contains(tok);
	};
	auto related = [](const QString& a, const QString& b) -> bool {
		if (a == b) {
			return true;
		}
		// wristband ↔ wristbands, kneeband ↔ kneebands
		if (a.size() >= 4 && b.size() >= 4 && (a.startsWith(b) || b.startsWith(a))) {
			return true;
		}
		return false;
	};

	const QStringList a = tokenizeText(stemA, true);
	const QStringList b = tokenizeText(stemB, true);
	int score = 0;
	for (const QString& tokA : a) {
		if (!meaningful(tokA)) {
			continue;
		}
		for (const QString& tokB : b) {
			if (!meaningful(tokB)) {
				continue;
			}
			if (related(tokA, tokB)) {
				++score;
				break;
			}
		}
	}
	return score;
}

bool prefersOutfitTieBreak(const QString& stem)
{
	const QStringList toks = tokenizeText(stem, true);
	return toks.contains(QStringLiteral("outfit")) || toks.contains(QStringLiteral("full"))
		   || toks.contains(QStringLiteral("all"));
}

/** Prefer body-garment pieces when assigning CompatBase onto LoadAll / Wearables. */
int wearablesBasePriority(const QString& contentType)
{
	const QString ct = contentType.trimmed();
	if (ct.startsWith(QLatin1String("Follower/Wardrobe/Pant"), Qt::CaseInsensitive)
		|| ct.compare(QLatin1String("Follower/Wardrobe/Pant"), Qt::CaseInsensitive) == 0) {
		return 100;
	}
	if (ct.startsWith(QLatin1String("Follower/Wardrobe/Dress"), Qt::CaseInsensitive)) {
		return 90;
	}
	if (ct.startsWith(QLatin1String("Follower/Wardrobe/Skirt"), Qt::CaseInsensitive)) {
		return 85;
	}
	if (ct.startsWith(QLatin1String("Follower/Wardrobe/Outerwear"), Qt::CaseInsensitive)) {
		return 80;
	}
	if (ct.startsWith(QLatin1String("Follower/Wardrobe/Shirt"), Qt::CaseInsensitive)) {
		return 75;
	}
	if (ct.startsWith(QLatin1String("Follower/Wardrobe/Underwear"), Qt::CaseInsensitive)) {
		return 60;
	}
	if (ct.startsWith(QLatin1String("Follower/Wardrobe/Footwear"), Qt::CaseInsensitive)
		|| ct.startsWith(QLatin1String("Follower/Wardrobe/Socks"), Qt::CaseInsensitive)) {
		return 40;
	}
	if (ct.startsWith(QLatin1String("Follower/Wardrobe/Headwear"), Qt::CaseInsensitive)
		|| ct.startsWith(QLatin1String("Follower/Wardrobe/Gloves"), Qt::CaseInsensitive)) {
		return 20;
	}
	if (ct.startsWith(QLatin1String("Follower/"), Qt::CaseInsensitive)) {
		return 50;
	}
	return 0;
}

bool contentTypeHasPrefix(const QString& contentType, const QVariantList& prefixes)
{
	for (const QVariant& v : prefixes) {
		const QString prefix = v.toString();
		if (contentType.startsWith(prefix, Qt::CaseInsensitive)
			|| QString::compare(contentType, prefix, Qt::CaseInsensitive) == 0) {
			return true;
		}
	}
	return false;
}

void runSiblingAssign(const QVariantMap& stage,
					  MetadataModel* draft,
					  InferenceResult* stats)
{
	const QVariantMap sibling = stage.value(QStringLiteral("sibling_assign")).toMap();
	if (sibling.isEmpty()) {
		return;
	}
	if (sibling.contains(QStringLiteral("enabled")) && !sibling.value(QStringLiteral("enabled")).toBool()) {
		return;
	}

	const QVariantList prefixes =
		sibling.value(QStringLiteral("when_prior_content_type_prefix")).toList();
	const QVariantMap correlate = sibling.value(QStringLiteral("correlate")).toMap();
	const bool sameParent = correlate.value(QStringLiteral("same_parent_folder"), true).toBool();
	const bool stemOverlap = correlate.value(QStringLiteral("stem_token_overlap"), true).toBool();
	const QString confLabel =
		sibling.value(QStringLiteral("emit_confidence"), QStringLiteral("medium")).toString();
	Q_UNUSED(confLabel);

	struct MintedBase {
		int assetIndex = -1;
		QString basePath;
		QString folderKey;
		QString stem;
		QString contentType;
	};
	QVector<MintedBase> minted;
	for (int i = 0; i < draft->assets().size(); ++i) {
		const AssetDraft& a = draft->assets().at(i);
		if (a.compatibilityBase.isEmpty()) {
			continue;
		}
		MintedBase m;
		m.assetIndex = i;
		m.basePath = a.compatibilityBase;
		m.folderKey = productFolderKey(a.relativePath);
		m.stem = QFileInfo(a.absolutePath).completeBaseName();
		m.contentType = a.contentType;
		minted.append(m);
	}
	if (minted.isEmpty()) {
		return;
	}

	for (int i = 0; i < draft->assets().size(); ++i) {
		AssetDraft& asset = draft->assets()[i];
		if (!contentTypeHasPrefix(asset.contentType, prefixes)) {
			continue;
		}
		const QString folder = productFolderKey(asset.relativePath);
		const QString stem = QFileInfo(asset.absolutePath).completeBaseName();
		const bool hierarchical =
			asset.contentType.startsWith(QStringLiteral("Preset/Materials/Hierarchical"),
										 Qt::CaseInsensitive);

		int bestScore = 0;
		QStringList bestBases;
		QStringList bestStems;
		for (const MintedBase& m : minted) {
			if (m.assetIndex == i) {
				continue;
			}
			if (sameParent && !folder.isEmpty() && folder != m.folderKey) {
				continue;
			}
			int score = 1;
			if (stemOverlap) {
				score = stemTokenOverlap(stem, m.stem);
				if (score <= 0) {
					continue;
				}
			}
			if (score > bestScore) {
				bestScore = score;
				bestBases = {m.basePath};
				bestStems = {m.stem};
			} else if (score == bestScore && !bestBases.contains(m.basePath)) {
				bestBases.append(m.basePath);
				bestStems.append(m.stem);
			}
		}

		// On a pure product-token tie (e.g. shared "m7up"), prefer the outfit wearable.
		if (bestBases.size() > 1) {
			QStringList filteredBases;
			for (int bi = 0; bi < bestBases.size(); ++bi) {
				if (prefersOutfitTieBreak(bestStems.at(bi))) {
					filteredBases.append(bestBases.at(bi));
				}
			}
			if (!filteredBases.isEmpty()) {
				bestBases = filteredBases;
			}
		}

		// Hierarchical mats (e.g. "All 01"): DAZ Support lists every piece base, not
		// LoadAll / stem-best single piece. Prefer the full Follower mint set in-folder.
		if (hierarchical) {
			QStringList pieceBases;
			for (const MintedBase& m : minted) {
				if (m.assetIndex == i) {
					continue;
				}
				if (sameParent && !folder.isEmpty() && folder != m.folderKey) {
					continue;
				}
				if (!m.contentType.startsWith(QStringLiteral("Follower/"), Qt::CaseInsensitive)) {
					continue;
				}
				if (!pieceBases.contains(m.basePath)) {
					pieceBases.append(m.basePath);
				}
			}
			if (!pieceBases.isEmpty()) {
				bestBases = pieceBases;
			}
		}

		for (const QString& base : bestBases) {
			if (!asset.compatibilities.contains(base)) {
				asset.compatibilities.append(base);
				if (!asset.provenance.contains(QStringLiteral("compat.sibling_assign"))) {
					asset.provenance.append(QStringLiteral("compat.sibling_assign"));
				}
				if (stats) {
					++stats->siblingAssigns;
				}
			}
		}
	}
}

/**
	Hierarchical material categories: Iray Wardrobe is emitted by categories.yaml when CT is
	…/MDL. If the mat's Compatibility list also targets Follower/Accessory pieces in this
	package, also append /Default/Materials/Iray/Accessories and drop bare /Default/Materials.
	Wardrobe-only hierarchies (Active Wear All) stay Wardrobe-only.
*/
void runHierarchicalMaterialCategoryFanout(MetadataModel* draft, InferenceResult* stats)
{
	QHash<QString, QString> baseToCt;
	baseToCt.reserve(draft->assets().size());
	for (const AssetDraft& a : draft->assets()) {
		if (!a.compatibilityBase.isEmpty() && !a.contentType.isEmpty()) {
			baseToCt.insert(a.compatibilityBase, a.contentType);
		}
	}

	auto isAccessoryCt = [](const QString& ct) {
		return ct.startsWith(QLatin1String("Follower/Accessory"), Qt::CaseInsensitive);
	};
	auto isWardrobeCt = [](const QString& ct) {
		return ct.startsWith(QLatin1String("Follower/Wardrobe"), Qt::CaseInsensitive)
			   || ct.compare(QLatin1String("Preset/Wearables"), Qt::CaseInsensitive) == 0;
	};
	auto leafLooksAccessory = [](const QString& compatPath) {
		const QString leaf = compatPath.section(QLatin1Char('/'), -1).toLower();
		static const QStringList tokens = {
			QStringLiteral("strap"),	 QStringLiteral("wrist"),	QStringLiteral("wristband"),
			QStringLiteral("bracelet"),	 QStringLiteral("necklace"), QStringLiteral("choker"),
			QStringLiteral("earring"),	 QStringLiteral("ring"),		QStringLiteral("belt"),
			QStringLiteral("garter"),	 QStringLiteral("accessory"),
		};
		for (const QString& t : tokens) {
			if (leaf.contains(t)) {
				return true;
			}
		}
		return false;
	};

	for (AssetDraft& asset : draft->assets()) {
		if (!asset.contentType.startsWith(QLatin1String("Preset/Materials/Hierarchical"),
										  Qt::CaseInsensitive)) {
			continue;
		}
		const bool iray =
			asset.contentType.contains(QLatin1String("/MDL"), Qt::CaseInsensitive);
		if (!iray) {
			continue;
		}

		bool wantWardrobe = false;
		bool wantAccessories = false;
		for (const QString& compat : asset.compatibilities) {
			const QString ct = baseToCt.value(compat);
			if (isAccessoryCt(ct)) {
				wantAccessories = true;
			} else if (isWardrobeCt(ct)) {
				wantWardrobe = true;
			} else if (ct.isEmpty() && leafLooksAccessory(compat)) {
				wantAccessories = true;
			} else if (!ct.isEmpty()) {
				// Other follower/prop targets still count as "in hierarchy" wardrobe-ish.
				wantWardrobe = true;
			}
		}
		if (!wantWardrobe && !wantAccessories) {
			wantWardrobe = true;
		}

		const QString bare = QStringLiteral("/Default/Materials");
		const QString wardrobe = QStringLiteral("/Default/Materials/Iray/Wardrobe");
		const QString accessories = QStringLiteral("/Default/Materials/Iray/Accessories");
		bool changed = false;
		if (asset.categories.removeAll(bare) > 0) {
			changed = true;
		}
		if (wantWardrobe && !asset.categories.contains(wardrobe)) {
			asset.categories.append(wardrobe);
			changed = true;
		}
		if (wantAccessories && !asset.categories.contains(accessories)) {
			asset.categories.append(accessories);
			changed = true;
		}
		if (changed) {
			const QString prov = QStringLiteral("cat.hierarchical_iray_fanout");
			if (!asset.provenance.contains(prov)) {
				asset.provenance.append(prov);
			}
			if (stats) {
				++stats->categoriesAppended;
			}
		}
	}
}

/**
	Normalize a wearable/prop stem into a cross-figure piece key.
	Drops figure tokens (g8/g9/…) but keeps L/R so Star Gears sides stay distinct.
*/
QString compatPieceKey(const QString& stem)
{
	static const QSet<QString> drop = {
		QStringLiteral("g8"),	   QStringLiteral("g9"),		QStringLiteral("g8f"),
		QStringLiteral("g8m"),	   QStringLiteral("g81"),		QStringLiteral("g8_1"),
		QStringLiteral("wearable"), QStringLiteral("genesis"),	QStringLiteral("female"),
		QStringLiteral("male"),	   QStringLiteral("base"),		QStringLiteral("the"),
		QStringLiteral("and"),	   QStringLiteral("for"),		QStringLiteral("with"),
	};
	QStringList keep;
	for (const QString& tok : tokenizeText(stem, true)) {
		if (drop.contains(tok)) {
			continue;
		}
		keep.append(tok);
	}
	return keep.join(QLatin1Char('|'));
}

/** Family key: piece key without L/R discriminators (matched accessory sets). */
QString compatFamilyKey(const QString& stem)
{
	static const QSet<QString> dropSide = {
		QStringLiteral("l"),
		QStringLiteral("r"),
		QStringLiteral("left"),
		QStringLiteral("right"),
	};
	QStringList keep;
	for (const QString& tok : compatPieceKey(stem).split(QLatin1Char('|'), Qt::SkipEmptyParts)) {
		if (dropSide.contains(tok)) {
			continue;
		}
		keep.append(tok);
	}
	return keep.join(QLatin1Char('|'));
}

QString assetParentDir(const QString& relativePath)
{
	QStringList parts = pathSegmentsFromRelative(relativePath);
	if (parts.isEmpty()) {
		return {};
	}
	parts.removeLast();
	return parts.join(QLatin1Char('/')).toLower();
}

bool isStockFigureCompatPath(const QString& path)
{
	const QString p = path.trimmed();
	return p.startsWith(QLatin1String("/Genesis "), Qt::CaseInsensitive)
		   || p.startsWith(QLatin1String("/Genesis8"), Qt::CaseInsensitive)
		   || p.startsWith(QLatin1String("/Victoria"), Qt::CaseInsensitive)
		   || p.startsWith(QLatin1String("/Michael"), Qt::CaseInsensitive);
}

/**
	Product law: if folder P has its own .duf loaders and child folders also have .dufs,
	those child assets modify the parent loaders — assign parent CompatibilityBases
	(stem-scored when parents are mixed pieces; all when they are an L/R set).
*/
void runParentFolderModifierAssign(MetadataModel* draft, InferenceResult* stats)
{
	struct Loader {
		QString basePath;
		QString stem;
		QString dir;
	};
	QHash<QString, QVector<int>> indicesByDir;
	QVector<Loader> loaders;
	loaders.reserve(draft->assets().size());

	for (int i = 0; i < draft->assets().size(); ++i) {
		const AssetDraft& a = draft->assets().at(i);
		const QString dir = assetParentDir(a.relativePath);
		indicesByDir[dir].append(i);
		if (a.compatibilityBase.isEmpty()) {
			continue;
		}
		if (!a.contentType.startsWith(QLatin1String("Follower/"), Qt::CaseInsensitive)
			&& !a.contentType.startsWith(QLatin1String("Prop"), Qt::CaseInsensitive)) {
			continue;
		}
		Loader L;
		L.basePath = a.compatibilityBase;
		L.stem = QFileInfo(a.absolutePath).completeBaseName();
		L.dir = dir;
		loaders.append(L);
	}
	if (loaders.isEmpty()) {
		return;
	}

	QSet<QString> parentDirs;
	for (auto it = indicesByDir.constBegin(); it != indicesByDir.constEnd(); ++it) {
		const QString& dir = it.key();
		if (dir.isEmpty()) {
			continue;
		}
		bool hasLocalLoader = false;
		for (const Loader& L : loaders) {
			if (L.dir == dir) {
				hasLocalLoader = true;
				break;
			}
		}
		if (!hasLocalLoader) {
			continue;
		}
		const QString prefix = dir + QLatin1Char('/');
		for (auto jt = indicesByDir.constBegin(); jt != indicesByDir.constEnd(); ++jt) {
			if (jt.key().startsWith(prefix)) {
				parentDirs.insert(dir);
				break;
			}
		}
	}

	for (const QString& parentDir : parentDirs) {
		QVector<Loader> parentLoaders;
		for (const Loader& L : loaders) {
			if (L.dir == parentDir) {
				parentLoaders.append(L);
			}
		}
		if (parentLoaders.isEmpty()) {
			continue;
		}

		QString sharedFamily;
		bool singleFamily = true;
		for (const Loader& L : parentLoaders) {
			const QString fam = compatFamilyKey(L.stem);
			if (sharedFamily.isEmpty()) {
				sharedFamily = fam;
			} else if (fam != sharedFamily) {
				singleFamily = false;
				break;
			}
		}

		const QString prefix = parentDir + QLatin1Char('/');
		for (auto it = indicesByDir.constBegin(); it != indicesByDir.constEnd(); ++it) {
			if (!it.key().startsWith(prefix)) {
				continue;
			}
			for (int idx : it.value()) {
				AssetDraft& asset = draft->assets()[idx];
				if (!asset.compatibilityBase.isEmpty()) {
					continue; // child loaders keep their own mint
				}
				// Global presets (simulation/render/etc.) and non-modifier CTs do not
				// inherit parent loader Compatibility — only Materials/Morph/Properties/Shape.
				const QString& ct = asset.contentType;
				const bool modifierCt =
					ct.startsWith(QLatin1String("Preset/Materials"), Qt::CaseInsensitive)
					|| ct.startsWith(QLatin1String("Preset/Morph"), Qt::CaseInsensitive)
					|| ct.startsWith(QLatin1String("Preset/Properties"), Qt::CaseInsensitive)
					|| ct.startsWith(QLatin1String("Preset/Shape"), Qt::CaseInsensitive);
				if (!modifierCt) {
					continue;
				}

				const QString stem = QFileInfo(asset.absolutePath).completeBaseName();
				int bestScore = 0;
				QStringList bestBases;
				for (const Loader& L : parentLoaders) {
					const int score = stemTokenOverlap(stem, L.stem);
					if (score > bestScore) {
						bestScore = score;
						bestBases = {L.basePath};
					} else if (score == bestScore && score > 0 && !bestBases.contains(L.basePath)) {
						bestBases.append(L.basePath);
					}
				}
				if (bestScore <= 0) {
					if (!singleFamily || sharedFamily.isEmpty()) {
						continue;
					}
					bestBases.clear();
					for (const Loader& L : parentLoaders) {
						if (!bestBases.contains(L.basePath)) {
							bestBases.append(L.basePath);
						}
					}
				}

				for (const QString& base : bestBases) {
					if (asset.compatibilities.contains(base)) {
						continue;
					}
					asset.compatibilities.append(base);
					if (!asset.provenance.contains(QStringLiteral("compat.parent_folder_modifier"))) {
						asset.provenance.append(QStringLiteral("compat.parent_folder_modifier"));
					}
					if (stats) {
						++stats->siblingAssigns;
					}
				}
			}
		}
	}
}

/**
	When an asset already lists a product CompatibilityBase path, also list other
	in-package minted bases that share the same piece key (G8 ↔ G9 fan-out).
*/
void runCrossFigureCompatFanout(MetadataModel* draft, InferenceResult* stats)
{
	QHash<QString, QStringList> basesByPiece;
	QHash<QString, QString> baseToPiece;
	for (const AssetDraft& a : draft->assets()) {
		if (a.compatibilityBase.isEmpty()) {
			continue;
		}
		if (!a.contentType.startsWith(QLatin1String("Follower/"), Qt::CaseInsensitive)
			&& !a.contentType.startsWith(QLatin1String("Prop"), Qt::CaseInsensitive)) {
			continue;
		}
		const QString stem = QFileInfo(a.absolutePath).completeBaseName();
		const QString leaf = a.compatibilityBase.section(QLatin1Char('/'), -1);
		const QString key = compatPieceKey(stem.isEmpty() ? leaf : stem);
		if (key.isEmpty()) {
			continue;
		}
		baseToPiece.insert(a.compatibilityBase, key);
		QStringList& list = basesByPiece[key];
		if (!list.contains(a.compatibilityBase)) {
			list.append(a.compatibilityBase);
		}
	}
	if (basesByPiece.isEmpty()) {
		return;
	}

	for (AssetDraft& asset : draft->assets()) {
		QStringList add;
		for (const QString& compat : asset.compatibilities) {
			if (isStockFigureCompatPath(compat)) {
				continue;
			}
			QString key = baseToPiece.value(compat);
			if (key.isEmpty()) {
				key = compatPieceKey(compat.section(QLatin1Char('/'), -1));
			}
			if (key.isEmpty()) {
				continue;
			}
			for (const QString& sibling : basesByPiece.value(key)) {
				if (sibling != compat && !asset.compatibilities.contains(sibling)
					&& !add.contains(sibling)) {
					add.append(sibling);
				}
			}
		}
		for (const QString& base : add) {
			asset.compatibilities.append(base);
			if (!asset.provenance.contains(QStringLiteral("compat.cross_figure_fanout"))) {
				asset.provenance.append(QStringLiteral("compat.cross_figure_fanout"));
			}
			if (stats) {
				++stats->siblingAssigns;
			}
		}
	}
}

/**
	Preset/Wearables (LoadAll) do not mint their own base; store packs often set
	CompatibilityBase to a primary piece (e.g. Active Wear LoadAll → Leggings).
*/
void runWearablesBaseAssign(MetadataModel* draft, InferenceResult* stats)
{
	struct MintedBase {
		QString basePath;
		QString folderKey;
		QString stem;
		QString contentType;
	};
	QVector<MintedBase> minted;
	for (const AssetDraft& a : draft->assets()) {
		if (a.compatibilityBase.isEmpty()) {
			continue;
		}
		if (!a.contentType.startsWith(QLatin1String("Follower/"), Qt::CaseInsensitive)
			&& !a.contentType.startsWith(QLatin1String("Prop"), Qt::CaseInsensitive)) {
			continue;
		}
		MintedBase m;
		m.basePath = a.compatibilityBase;
		m.folderKey = productFolderKey(a.relativePath);
		m.stem = QFileInfo(a.absolutePath).completeBaseName();
		m.contentType = a.contentType;
		minted.append(m);
	}
	if (minted.isEmpty()) {
		return;
	}

	for (AssetDraft& asset : draft->assets()) {
		if (!asset.contentType.startsWith(QLatin1String("Preset/Wearables"), Qt::CaseInsensitive)
			&& asset.contentType.compare(QLatin1String("Preset/Wearables"), Qt::CaseInsensitive)
				   != 0) {
			continue;
		}
		if (!asset.compatibilityBase.isEmpty()) {
			continue;
		}
		const QString folder = productFolderKey(asset.relativePath);
		const QString stem = QFileInfo(asset.absolutePath).completeBaseName();

		int bestScore = -1;
		int bestPri = -1;
		QString bestBase;
		for (const MintedBase& m : minted) {
			if (!folder.isEmpty() && folder != m.folderKey) {
				continue;
			}
			const int score = stemTokenOverlap(stem, m.stem);
			const int pri = wearablesBasePriority(m.contentType);
			if (score > bestScore || (score == bestScore && pri > bestPri)
				|| (score == bestScore && pri == bestPri
					&& (bestBase.isEmpty() || m.basePath < bestBase))) {
				bestScore = score;
				bestPri = pri;
				bestBase = m.basePath;
			}
		}
		if (bestBase.isEmpty()) {
			continue;
		}
		asset.compatibilityBase = bestBase;
		if (!asset.provenance.contains(QStringLiteral("compat.wearables_base_assign"))) {
			asset.provenance.append(QStringLiteral("compat.wearables_base_assign"));
		}
		if (stats) {
			++stats->siblingAssigns;
		}
	}
}

QString encodeSceneIdPath(const QString& contentRelativePath)
{
	QString path = contentRelativePath;
	path.replace(QLatin1Char('\\'), QLatin1Char('/'));
	while (path.startsWith(QLatin1Char('/'))) {
		path.remove(0, 1);
	}
	if (path.startsWith(QStringLiteral("Content/"), Qt::CaseInsensitive)) {
		path = path.mid(static_cast<int>(QStringLiteral("Content/").size()));
	}
	QString encoded;
	for (const QChar ch : path) {
		if (ch == QLatin1Char(' ')) {
			encoded += QStringLiteral("%20");
		} else {
			encoded += ch;
		}
	}
	return QStringLiteral("/") + encoded;
}

/** Encode Scene ID fragment after '#': spaces → %20 (store DSX convention). */
QString encodeSceneIdFragment(const QString& fragment)
{
	QString encoded;
	for (const QChar ch : fragment) {
		if (ch == QLatin1Char(' ')) {
			encoded += QStringLiteral("%20");
		} else {
			encoded += ch;
		}
	}
	return encoded;
}

QStringList discoverMeshDsf(const QString& contentRoot, const QVariantMap& sceneStage)
{
	QStringList meshes;
	const QVariantList excludeSegs = sceneStage.value(QStringLiteral("exclude_path_segments")).toList();
	QDirIterator it(QDir(contentRoot).filePath(QStringLiteral("data")),
					{QStringLiteral("*.dsf")},
					QDir::Files,
					QDirIterator::Subdirectories);
	while (it.hasNext()) {
		it.next();
		const QString abs = it.filePath();
		const QString rel = QDir(contentRoot).relativeFilePath(abs);
		const QString norm = QString(rel).replace(QLatin1Char('\\'), QLatin1Char('/'));
		bool excluded = false;
		for (const QVariant& seg : excludeSegs) {
			if (norm.contains(seg.toString(), Qt::CaseInsensitive)) {
				excluded = true;
				break;
			}
		}
		if (!excluded) {
			meshes.append(norm);
		}
	}
	return meshes;
}

void proposeProductSceneIdPairs(const QVariantMap& sceneStage,
								MetadataModel* draft,
								const RulePack& pack,
								InferenceResult* stats)
{
	draft->objectCompatibilities().clear();
	if (sceneStage.contains(QStringLiteral("enabled"))
		&& !sceneStage.value(QStringLiteral("enabled")).toBool()) {
		return;
	}

	const QStringList meshes = discoverMeshDsf(draft->contentRoot(), sceneStage);
	if (meshes.isEmpty()) {
		return;
	}

	QVector<QPair<QString, QString>> minted; // stem, basePath
	for (const AssetDraft& a : draft->assets()) {
		if (a.compatibilityBase.isEmpty()) {
			continue;
		}
		minted.append({QFileInfo(a.absolutePath).completeBaseName(), a.compatibilityBase});
	}
	if (minted.isEmpty()) {
		if (stats) {
			stats->warnings.append(
				QStringLiteral("scene_id: %1 mesh(es) found but no minted CompatibilityBase yet")
					.arg(meshes.size()));
		}
		return;
	}

	const QVariantMap confMap = sceneStage.value(QStringLiteral("confidence")).toMap();
	const qint64 confOne =
		confidenceRank(confMap.value(QStringLiteral("one_mesh_one_base"), QStringLiteral("high")).toString());
	const qint64 confMany =
		confidenceRank(confMap.value(QStringLiteral("many_to_many"), QStringLiteral("medium")).toString());
	const bool multi = meshes.size() > 1 || minted.size() > 1;
	const qint64 conf = multi ? confMany : confOne;

	for (const QString& meshRel : meshes) {
		const QString meshStem = QFileInfo(meshRel).completeBaseName();
		const QString meshFolder = QFileInfo(QFileInfo(meshRel).path()).fileName();
		int bestScore = -1;
		int tieCount = 0;
		QString bestRef;
		for (const auto& m : minted) {
			const QString baseLeaf = m.second.section(QLatin1Char('/'), -1);
			int score = qMax(stemTokenOverlap(meshStem, m.first),
							 qMax(stemTokenOverlap(meshFolder, m.first),
								  qMax(stemTokenOverlap(meshStem, baseLeaf),
									   stemTokenOverlap(meshFolder, baseLeaf))));
			// Exact piece identity after stripping "wearable" / punctuation — distinguishes
			// L/R and G8/G9 when camelCase mesh stems otherwise tie on shared tokens.
			auto pieceKey = [](QString s) {
				s = s.toLower();
				s.replace(QStringLiteral("(wearable)"), QString());
				s.replace(QStringLiteral("wearable"), QString());
				QString out;
				out.reserve(s.size());
				for (const QChar ch : s) {
					if (ch.isLetterOrNumber()) {
						out.append(ch);
					}
				}
				return out;
			};
			const QString meshKey = pieceKey(meshFolder.isEmpty() ? meshStem : meshFolder);
			const QString meshStemKey = pieceKey(meshStem);
			const QString baseKey = pieceKey(baseLeaf);
			const QString stemKey = pieceKey(m.first);
			if (!meshKey.isEmpty()
				&& (meshKey == baseKey || meshKey == stemKey || meshStemKey == baseKey
					|| meshStemKey == stemKey)) {
				score += 100;
			}
			if (score > bestScore) {
				bestScore = score;
				bestRef = m.second;
				tieCount = 1;
			} else if (score == bestScore && score >= 0 && m.second != bestRef) {
				// Same CompatibilityBase on multiple assets (e.g. LoadAll → Leggings)
				// is not ambiguity — only distinct REF candidates count as a tie.
				++tieCount;
			}
		}
		if (bestRef.isEmpty()) {
			bestRef = minted.first().second;
			bestScore = 0;
			QSet<QString> distinctRefs;
			for (const auto& m : minted) {
				distinctRefs.insert(m.second);
			}
			tieCount = distinctRefs.size();
		}

		ObjectCompatibilityDraft row;
		row.value = encodeSceneIdPath(meshRel) + QLatin1Char('#') + encodeSceneIdFragment(meshStem);
		row.ref = bestRef;
		row.confidence = conf;
		row.provenance = QStringLiteral("scene_id.stem_path_correlation");
		// Multi-mesh packs are normal — do not force review solely because multi.
		// Review when correlation is weak or ambiguous (tied distinct REF candidates).
		row.needsReview = bestScore <= 0 || tieCount > 1;
		draft->objectCompatibilities().append(row);
		if (stats) {
			++stats->objectCompats;
		}
	}
}

void appendStockObjectCompats(const QVariantMap& sceneStage,
							  MetadataModel* draft,
							  InferenceResult* stats)
{
	if (sceneStage.contains(QStringLiteral("enabled"))
		&& !sceneStage.value(QStringLiteral("enabled")).toBool()) {
		return;
	}

	QSet<QString> stockRefsSeen;
	for (const AssetDraft& a : draft->assets()) {
		for (const QString& c : a.compatibilities) {
			stockRefsSeen.insert(c);
		}
	}
	const QVariantList stockRows = sceneStage.value(QStringLiteral("stock_object_compat")).toList();
	for (const QVariant& v : stockRows) {
		const QVariantMap rowMap = v.toMap();
		const QString ref = rowMap.value(QStringLiteral("compatibility")).toString().trimmed();
		const QString sceneId = rowMap.value(QStringLiteral("scene_id")).toString().trimmed();
		if (ref.isEmpty() || sceneId.isEmpty() || !stockRefsSeen.contains(ref)) {
			continue;
		}
		bool already = false;
		for (const ObjectCompatibilityDraft& existing : draft->objectCompatibilities()) {
			if (existing.ref == ref || existing.value == sceneId) {
				already = true;
				break;
			}
		}
		if (already) {
			continue;
		}
		ObjectCompatibilityDraft row;
		row.value = sceneId;
		row.ref = ref;
		row.confidence = confidenceRank(QStringLiteral("high"));
		row.provenance = QStringLiteral("scene_id.stock_object_compat");
		row.needsReview = false;
		draft->objectCompatibilities().append(row);
		if (stats) {
			++stats->objectCompats;
		}
	}
}

void seedFromSupport(const FeatureSet& fs, ProposalState* state, const RulePack& pack)
{
	const QString ct = fs.supportFields.value(QStringLiteral("content_type")).toString();
	if (!ct.isEmpty()) {
		state->contentType.value = ct;
		state->contentType.confidence = confidenceRank(QStringLiteral("high"));
		state->contentType.trustRank = trustIndex(pack, QStringLiteral("support"));
		state->contentType.ruleId = QStringLiteral("support.existing");
		state->contentType.primarySource = QStringLiteral("support");
		state->provenance.append(QStringLiteral("support.existing"));
	}
	const QStringList cats = fs.supportFields.value(QStringLiteral("categories")).toStringList();
	for (const QString& c : cats) {
		if (c.isEmpty() || isSavedFilesCategory(c)) {
			continue;
		}
		if (!state->categories.contains(c)) {
			state->categories.append(c);
		}
	}
	const QStringList comps = fs.supportFields.value(QStringLiteral("compatibilities")).toStringList();
	for (const QString& c : comps) {
		if (!c.isEmpty() && !state->compatibilities.contains(c)) {
			state->compatibilities.append(c);
		}
	}
	const QString base = fs.supportFields.value(QStringLiteral("compatibility_base")).toString();
	if (!base.isEmpty()) {
		state->compatibilityBase.value = base;
		state->compatibilityBase.confidence = confidenceRank(QStringLiteral("high"));
		state->compatibilityBase.trustRank = trustIndex(pack, QStringLiteral("support"));
		state->compatibilityBase.ruleId = QStringLiteral("support.existing");
		state->compatibilityBase.primarySource = QStringLiteral("support");
	}
}

void commitState(const ProposalState& state, AssetDraft* asset, InferenceResult* stats)
{
	asset->contentType = state.contentType.value;
	asset->confidence = state.contentType.confidence;
	asset->categories = state.categories;
	asset->compatibilities = state.compatibilities;
	asset->compatibilityBase = state.compatibilityBase.value;
	asset->excludeFromAssets = state.excludeFromAssets;
	asset->provenance = state.provenance;
	asset->conflicts = state.conflicts;
	if (stats) {
		stats->conflictsRecorded += state.conflicts.size();
	}
}

void restoreStateFromAsset(const AssetDraft& asset, ProposalState* state)
{
	state->contentType.value = asset.contentType;
	state->contentType.confidence = asset.confidence;
	state->categories = asset.categories;
	state->compatibilities = asset.compatibilities;
	state->compatibilityBase.value = asset.compatibilityBase;
	state->excludeFromAssets = asset.excludeFromAssets;
	state->provenance = asset.provenance;
	state->conflicts = asset.conflicts;
}

void runPerAssetStages(MetadataModel* draft,
					   const QVector<FeatureSet>& featureSets,
					   const RulePack& pack,
					   const QStringList& stageIds,
					   InferenceResult* result)
{
	const QString productName = draft->productName();
	const int n = qMin(draft->assets().size(), featureSets.size());
	for (int i = 0; i < n; ++i) {
		AssetDraft& asset = draft->assets()[i];
		const FeatureSet& fs = featureSets.at(i);
		ProposalState state;
		const bool restoring = stageIds.contains(QStringLiteral("categories"))
							   && !stageIds.contains(QStringLiteral("content_type"));
		if (restoring) {
			restoreStateFromAsset(asset, &state);
		} else {
			seedFromSupport(fs, &state, pack);
		}

		for (const QString& stageId : stageIds) {
			if (!pack.stageRoots.contains(stageId)) {
				continue;
			}
			const QVariantMap stage = pack.stageRoots.value(stageId).toMap();
			if (stageId == QLatin1String("exclusions")) {
				runExclusionRules(stage, fs, &asset, &state, pack, result);
			} else if (stageId == QLatin1String("content_type")) {
				runContentTypeStage(stage, fs, &state, pack, result);
			} else if (stageId == QLatin1String("categories")) {
				runCategoriesStage(stage, fs, &state, pack, result);
			} else if (stageId == QLatin1String("compatibility")) {
				runCompatibilityStage(stage, fs, asset, productName, &state, pack, result);
			}
		}

		commitState(state, &asset, result);
		if (!restoring) {
			if (!fs.duf.assetInfoType.isEmpty()) {
				asset.dufType = fs.duf.assetInfoType;
			}
			if (!asset.contentType.isEmpty()) {
				++result->contentTypesSet;
			}
			++result->assetsInferred;
		}
	}
}

void runCompatibilityPostPasses(MetadataModel* draft, const RulePack& pack, InferenceResult* result)
{
	if (!pack.stageRoots.contains(QStringLiteral("compatibility"))) {
		return;
	}
	runSiblingAssign(pack.stageRoots.value(QStringLiteral("compatibility")).toMap(),
					 draft,
					 result);
	runWearablesBaseAssign(draft, result);
	runParentFolderModifierAssign(draft, result);
	runCrossFigureCompatFanout(draft, result);
}

} // namespace

QStringList mintedCompatibilityBases(const MetadataModel& draft)
{
	QStringList bases;
	QSet<QString> seen;
	for (const AssetDraft& a : draft.assets()) {
		if (a.compatibilityBase.isEmpty() || seen.contains(a.compatibilityBase)) {
			continue;
		}
		seen.insert(a.compatibilityBase);
		bases.append(a.compatibilityBase);
	}
	bases.sort(Qt::CaseInsensitive);
	return bases;
}

InferenceResult runInferenceThroughCompat(MetadataModel* draft,
										  const QVector<FeatureSet>& featureSets,
										  const RulePack& pack,
										  bool* outNeedsSceneIdGate)
{
	InferenceResult result;
	if (outNeedsSceneIdGate) {
		*outNeedsSceneIdGate = false;
	}
	if (!draft) {
		result.ok = false;
		result.error = QStringLiteral("draft is null");
		return result;
	}
	if (draft->assets().size() != featureSets.size()) {
		result.warnings.append(
			QStringLiteral("asset/feature count mismatch (%1 vs %2) — inferring min")
				.arg(draft->assets().size())
				.arg(featureSets.size()));
	}

	runPerAssetStages(draft,
					  featureSets,
					  pack,
					  {QStringLiteral("exclusions"),
					   QStringLiteral("content_type"),
					   QStringLiteral("compatibility")},
					  &result);
	runAccessoryWearableContentTypeCorrection(draft, featureSets, &result);
	runCompatibilityPostPasses(draft, pack, &result);

	if (pack.stageRoots.contains(QStringLiteral("scene_id"))) {
		const ContextRootInferenceResult contextRoots = inferContextRoots(draft);
		result.objectCompats += contextRoots.proposed;
		result.warnings.append(contextRoots.warnings);
	}

	if (outNeedsSceneIdGate) {
		// Ambiguous loaders deliberately produce zero proposals; they still require
		// the operator gate and must never bypass review because the row set is empty.
		*outNeedsSceneIdGate = tmbi::hasPackageInternalGeometry(*draft);
	}
	return result;
}

InferenceResult runInferenceAfterSceneGate(MetadataModel* draft,
										   const QVector<FeatureSet>& featureSets,
										   const RulePack& pack)
{
	InferenceResult result;
	if (!draft) {
		result.ok = false;
		result.error = QStringLiteral("draft is null");
		return result;
	}
	runPerAssetStages(draft,
					  featureSets,
					  pack,
					  {QStringLiteral("categories")},
					  &result);
	runHierarchicalMaterialCategoryFanout(draft, &result);
	stripSavedFilesCategories(draft, &result);

	if (pack.stageRoots.contains(QStringLiteral("scene_id"))) {
		appendStockObjectCompats(pack.stageRoots.value(QStringLiteral("scene_id")).toMap(),
								 draft,
								 &result);
	}

	draft->setRevision(draft->revision() + 1);
	return result;
}

InferenceResult runInference(MetadataModel* draft,
							 const QVector<FeatureSet>& featureSets,
							 const RulePack& pack)
{
	InferenceResult phase1 = runInferenceThroughCompat(draft, featureSets, pack, nullptr);
	if (!phase1.ok) {
		return phase1;
	}
	InferenceResult phase2 = runInferenceAfterSceneGate(draft, featureSets, pack);
	phase2.warnings = phase1.warnings + phase2.warnings;
	phase2.assetsInferred = phase1.assetsInferred;
	phase2.contentTypesSet = phase1.contentTypesSet;
	phase2.compatAppended += phase1.compatAppended;
	phase2.basesMinted += phase1.basesMinted;
	phase2.siblingAssigns += phase1.siblingAssigns;
	phase2.objectCompats += phase1.objectCompats;
	phase2.conflictsRecorded += phase1.conflictsRecorded;
	phase2.categoriesAppended += phase1.categoriesAppended;
	return phase2;
}

} // namespace tmbi
