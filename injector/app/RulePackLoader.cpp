#include "RulePackLoader.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QVariantList>

#include <yaml-cpp/yaml.h>

#include <stdexcept>
#include <string>

namespace tmbi {
namespace {

QString fromStd(const std::string& s)
{
	return QString::fromUtf8(s.data(), static_cast<int>(s.size()));
}

std::string toStd(const QString& s)
{
	const QByteArray utf8 = s.toUtf8();
	return std::string(utf8.constData(), static_cast<size_t>(utf8.size()));
}

QString formatYamlException(const QString& relativeFile, const YAML::Exception& ex)
{
	// yaml-cpp marks are 0-based; report 1-based line/column for authors.
	const int line = ex.mark.line >= 0 ? ex.mark.line + 1 : -1;
	const int column = ex.mark.column >= 0 ? ex.mark.column + 1 : -1;
	if (line > 0 && column > 0) {
		return QStringLiteral("%1:%2:%3: %4")
			.arg(relativeFile)
			.arg(line)
			.arg(column)
			.arg(fromStd(ex.msg));
	}
	if (line > 0) {
		return QStringLiteral("%1:%2: %3").arg(relativeFile).arg(line).arg(fromStd(ex.msg));
	}
	return QStringLiteral("%1: %2").arg(relativeFile, fromStd(ex.what()));
}

QVariant yamlNodeToVariant(const YAML::Node& node)
{
	if (!node || node.IsNull()) {
		return QVariant();
	}
	if (node.IsScalar()) {
		// Prefer bool / int when yaml-cpp tagged them; otherwise keep string.
		try {
			return node.as<bool>();
		} catch (...) {
		}
		try {
			return node.as<int>();
		} catch (...) {
		}
		try {
			return node.as<double>();
		} catch (...) {
		}
		return fromStd(node.as<std::string>());
	}
	if (node.IsSequence()) {
		QVariantList list;
		for (const auto& child : node) {
			list.append(yamlNodeToVariant(child));
		}
		return list;
	}
	if (node.IsMap()) {
		QVariantMap map;
		for (const auto& it : node) {
			map.insert(fromStd(it.first.as<std::string>()), yamlNodeToVariant(it.second));
		}
		return map;
	}
	return QVariant();
}

QStringList stringListFromNode(const YAML::Node& node, const QString& key)
{
	QStringList out;
	if (!node || !node[toStd(key)]) {
		return out;
	}
	const YAML::Node seq = node[toStd(key)];
	if (!seq.IsSequence()) {
		throw std::runtime_error(toStd(QStringLiteral("\"%1\" must be a sequence").arg(key)));
	}
	for (const auto& item : seq) {
		out.append(fromStd(item.as<std::string>()));
	}
	return out;
}

bool boolFromNode(const YAML::Node& node, const char* key, bool fallback)
{
	if (!node || !node[key]) {
		return fallback;
	}
	return node[key].as<bool>();
}

QString stringFromNode(const YAML::Node& node, const char* key, const QString& fallback = {})
{
	if (!node || !node[key]) {
		return fallback;
	}
	return fromStd(node[key].as<std::string>());
}

LayoutRules parseLayoutRules(const YAML::Node& root)
{
	LayoutRules rules;
	rules.canonicalContentDir =
		stringFromNode(root, "canonical_content_dir", QStringLiteral("Content"));
	if (rules.canonicalContentDir.isEmpty()) {
		rules.canonicalContentDir = QStringLiteral("Content");
	}
	rules.contentAliases = stringListFromNode(root, QStringLiteral("content_aliases"));
	rules.libraryChildren = stringListFromNode(root, QStringLiteral("library_children"));
	rules.unwrapSingleWrapper = boolFromNode(root, "unwrap_single_wrapper", true);
	rules.mergeBareLibraryIntoContent = boolFromNode(root, "merge_bare_library_into_content", true);
	rules.onNameConflict =
		stringFromNode(root, "on_name_conflict", QStringLiteral("leave_and_warn"));
	return rules;
}

YAML::Node loadYamlFile(const QString& absolutePath, const QString& relativeName, QString* errorOut)
{
	try {
		return YAML::LoadFile(toStd(absolutePath));
	} catch (const YAML::Exception& ex) {
		if (errorOut) {
			*errorOut = formatYamlException(relativeName, ex);
		}
		return {};
	} catch (const std::exception& ex) {
		if (errorOut) {
			*errorOut = QStringLiteral("%1: %2").arg(relativeName, fromStd(ex.what()));
		}
		return {};
	}
}

} // namespace

QString defaultRulePackDir()
{
	return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("config/inference"));
}

RulePackLoadResult loadRulePack(const QString& packDir)
{
	RulePackLoadResult result;
	result.pack.packDir = QDir(packDir).absolutePath();

	const QDir dir(result.pack.packDir);
	if (!dir.exists()) {
		result.error = QStringLiteral("Rule pack directory missing: %1").arg(result.pack.packDir);
		return result;
	}

	const QString packRel = QStringLiteral("pack.yaml");
	const QString packPath = dir.filePath(packRel);
	if (!QFileInfo::exists(packPath)) {
		result.error = QStringLiteral("%1: file not found").arg(packRel);
		return result;
	}

	QString err;
	const YAML::Node packRoot = loadYamlFile(packPath, packRel, &err);
	if (!packRoot) {
		result.error = err;
		return result;
	}

	try {
		if (!packRoot["schema_version"]) {
			result.error = QStringLiteral("%1: missing schema_version").arg(packRel);
			return result;
		}
		result.pack.schemaVersion = packRoot["schema_version"].as<int>();
		if (result.pack.schemaVersion != 1) {
			result.error = QStringLiteral("%1: unsupported schema_version %2 (need 1)")
							   .arg(packRel)
							   .arg(result.pack.schemaVersion);
			return result;
		}

		result.pack.packId = stringFromNode(packRoot, "pack_id");
		result.pack.packVersion = stringFromNode(packRoot, "pack_version");
		result.pack.trustOrder = stringListFromNode(packRoot, QStringLiteral("trust_order"));
		result.pack.pipeline = stringListFromNode(packRoot, QStringLiteral("pipeline"));
		if (result.pack.pipeline.isEmpty()) {
			result.error = QStringLiteral("%1: pipeline must be a non-empty sequence").arg(packRel);
			return result;
		}

		if (packRoot["safety"]) {
			const YAML::Node safety = packRoot["safety"];
			result.pack.safety.noInventPoseByFunctionWithoutToken =
				boolFromNode(safety, "no_invent_pose_by_function_without_token", true);
			result.pack.safety.noSceneIdWithoutMesh =
				boolFromNode(safety, "no_scene_id_without_mesh", true);
			result.pack.safety.noHighConfidenceProductBaseFromFilenameAlone =
				boolFromNode(safety, "no_high_confidence_product_base_from_filename_alone", true);
			result.pack.safety.wearableWeakDefaultCategory =
				stringFromNode(safety, "wearable_weak_default_category");
		}

		if (packRoot["defaults"]) {
			const YAML::Node defaults = packRoot["defaults"];
			result.pack.defaults.preferCategoryRoot =
				stringFromNode(defaults, "prefer_category_root");
			if (defaults["token_match"]) {
				const YAML::Node token = defaults["token_match"];
				result.pack.defaults.tokenCaseInsensitive =
					boolFromNode(token, "case_insensitive", true);
				result.pack.defaults.tokenWordBoundaries =
					boolFromNode(token, "word_boundaries", true);
			}
		}
	} catch (const YAML::Exception& ex) {
		result.error = formatYamlException(packRel, ex);
		return result;
	} catch (const std::exception& ex) {
		result.error = QStringLiteral("%1: %2").arg(packRel, fromStd(ex.what()));
		return result;
	}

	QStringList referenced;
	referenced.append(packRel);
	for (const QString& stageId : result.pack.pipeline) {
		const QString stageRel = stageId + QStringLiteral(".yaml");
		referenced.append(stageRel);
		const QString stagePath = dir.filePath(stageRel);
		if (!QFileInfo::exists(stagePath)) {
			result.error = QStringLiteral("%1: required pipeline stage file missing (pipeline lists \"%2\")")
							   .arg(stageRel, stageId);
			return result;
		}

		QString stageErr;
		const YAML::Node stageRoot = loadYamlFile(stagePath, stageRel, &stageErr);
		if (!stageRoot) {
			result.error = stageErr;
			return result;
		}

		try {
			if (stageId == QStringLiteral("layout")) {
				result.pack.layout = parseLayoutRules(stageRoot);
				if (result.pack.layout.contentAliases.isEmpty()) {
					result.error = QStringLiteral("%1: content_aliases must be a non-empty sequence")
									   .arg(stageRel);
					return result;
				}
				if (result.pack.layout.libraryChildren.isEmpty()) {
					result.error = QStringLiteral("%1: library_children must be a non-empty sequence")
									   .arg(stageRel);
					return result;
				}
			}
			result.pack.stageRoots.insert(stageId, yamlNodeToVariant(stageRoot));
		} catch (const YAML::Exception& ex) {
			result.error = formatYamlException(stageRel, ex);
			return result;
		} catch (const std::exception& ex) {
			result.error = QStringLiteral("%1: %2").arg(stageRel, fromStd(ex.what()));
			return result;
		}
	}

	if (!result.pack.pipeline.contains(QStringLiteral("layout"))) {
		result.error = QStringLiteral("%1: pipeline must include layout as a stage").arg(packRel);
		return result;
	}

	// review_attention.yaml — sibling config (TMBI-91), not a pipeline stage.
	const QString attentionRel = QStringLiteral("review_attention.yaml");
	referenced.append(attentionRel);
	const QString attentionPath = dir.filePath(attentionRel);
	if (!QFileInfo::exists(attentionPath)) {
		result.error = QStringLiteral("%1: file not found").arg(attentionRel);
		return result;
	}
	QString attentionErr;
	const YAML::Node attentionRoot = loadYamlFile(attentionPath, attentionRel, &attentionErr);
	if (!attentionRoot) {
		result.error = attentionErr;
		return result;
	}
	try {
		if (!attentionRoot["schema_version"]) {
			result.error = QStringLiteral("%1: missing schema_version").arg(attentionRel);
			return result;
		}
		const int attentionSchema = attentionRoot["schema_version"].as<int>();
		if (attentionSchema != 1) {
			result.error = QStringLiteral("%1: unsupported schema_version %2 (need 1)")
							   .arg(attentionRel)
							   .arg(attentionSchema);
			return result;
		}
		ReviewAttentionRules rules = defaultReviewAttentionRules();
		rules.schemaVersion = attentionSchema;
		rules.requiredBlank = stringListFromNode(attentionRoot, QStringLiteral("required_blank"));
		rules.compatibilityBaseAttentionEnabled =
			boolFromNode(attentionRoot, "compatibility_base_attention_enabled", false);
		rules.compatibilityBaseContentTypePrefixes =
			stringListFromNode(attentionRoot,
							   QStringLiteral("compatibility_base_required_when_content_type"));
		if (attentionRoot["compatibility_exempt_duf_types"]) {
			rules.compatibilityExemptDufTypes = stringListFromNode(
				attentionRoot, QStringLiteral("compatibility_exempt_duf_types"));
		}
		if (attentionRoot["compatibility_exempt_content_type_prefixes"]) {
			rules.compatibilityExemptContentTypePrefixes = stringListFromNode(
				attentionRoot,
				QStringLiteral("compatibility_exempt_content_type_prefixes"));
		}
		if (attentionRoot["compatibility_exempt_category_prefixes"]) {
			rules.compatibilityExemptCategoryPrefixes = stringListFromNode(
				attentionRoot, QStringLiteral("compatibility_exempt_category_prefixes"));
		}
		rules.conflictsAreRed = boolFromNode(attentionRoot, "conflicts_are_red", true);
		rules.objectCompatNeedsReviewIsRed =
			boolFromNode(attentionRoot, "object_compat_needs_review_is_red", true);
		rules.categoryLeafRoots =
			stringListFromNode(attentionRoot, QStringLiteral("category_leaf_roots"));
		if (attentionRoot["pose"]) {
			const YAML::Node pose = attentionRoot["pose"];
			rules.poseContentTypePrefixes =
				stringListFromNode(pose, QStringLiteral("content_type_prefixes"));
			rules.poseRequireRegion = stringFromNode(pose, "require_region");
			rules.poseRequireFunction = stringFromNode(pose, "require_function");
			rules.poseFunctionRequiredWhenCategories =
				stringListFromNode(pose, QStringLiteral("function_required_when_categories"));
			rules.poseEscapes = stringListFromNode(pose, QStringLiteral("escapes"));
			rules.incompletePosesRoot =
				stringFromNode(pose, "incomplete_poses_root", QStringLiteral("/Default/Poses"));
		}
		result.pack.reviewAttention = rules;
	} catch (const YAML::Exception& ex) {
		result.error = formatYamlException(attentionRel, ex);
		return result;
	} catch (const std::exception& ex) {
		result.error = QStringLiteral("%1: %2").arg(attentionRel, fromStd(ex.what()));
		return result;
	}

	const QFileInfoList yamlFiles =
		dir.entryInfoList({QStringLiteral("*.yaml"), QStringLiteral("*.yml")}, QDir::Files);
	for (const QFileInfo& fi : yamlFiles) {
		const QString name = fi.fileName();
		if (!referenced.contains(name)) {
			result.pack.warnings.append(
				QStringLiteral("Ignoring unreferenced rule-pack file: %1").arg(name));
		}
	}

	result.ok = true;
	return result;
}

} // namespace tmbi
