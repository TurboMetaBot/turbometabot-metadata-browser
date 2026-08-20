#include "ContextRootInference.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QUrl>

namespace tmbi {

QSet<QString> packageInternalDsfRefs(const MetadataModel& draft)
{
	QSet<QString> refs;
	const QString contentRoot = draft.contentRoot();
	if (contentRoot.trimmed().isEmpty()) {
		return refs;
	}
	for (const auto& asset : draft.assets()) {
		for (const auto& node : asset.sceneNodes) {
			if (!node.externalDsf || node.dsfPath.trimmed().isEmpty()) {
				continue;
			}
			QString decoded = QUrl::fromPercentEncoding(node.dsfPath.toUtf8());
			QString relative = decoded;
			while (relative.startsWith(QLatin1Char('/'))) {
				relative.remove(0, 1);
			}
			if (relative.isEmpty()) {
				continue;
			}
			if (QFileInfo(QDir(contentRoot).filePath(relative)).exists()) {
				refs.insert(decoded);
			}
		}
	}
	return refs;
}

bool isPackageInternalDsfNode(const QSet<QString>& internalRefs,
							  const AssetDraft::SceneNodeEvidence& node)
{
	if (!node.externalDsf || node.dsfPath.trimmed().isEmpty()) {
		return false;
	}
	return internalRefs.contains(QUrl::fromPercentEncoding(node.dsfPath.toUtf8()));
}

bool hasPackageInternalGeometry(const MetadataModel& draft)
{
	const QSet<QString> internalRefs = packageInternalDsfRefs(draft);
	for (const auto& asset : draft.assets()) {
		for (const auto& node : asset.sceneNodes) {
			if (isPackageInternalDsfNode(internalRefs, node)) {
				return true;
			}
		}
	}
	return false;
}

namespace {

QString cleanBaseSegment(QString value)
{
	value = QUrl::fromPercentEncoding(value.toUtf8()).trimmed();
	value.replace(QLatin1Char('/'), QLatin1Char('-'));
	value.replace(QLatin1Char('\\'), QLatin1Char('-'));
	while (value.contains(QStringLiteral("  "))) {
		value.replace(QStringLiteral("  "), QStringLiteral(" "));
	}
	return value;
}

bool loadsGeometry(const AssetDraft& asset, const QSet<QString>& internalRefs)
{
	for (const auto& node : asset.sceneNodes) {
		if (isPackageInternalDsfNode(internalRefs, node) && !node.url.isEmpty()) return true;
	}
	return false;
}

QString loaderBasePath(const MetadataModel& draft, const AssetDraft& asset)
{
	QString leaf = QFileInfo(asset.relativePath).completeBaseName().trimmed();
	if (leaf.isEmpty()) leaf = QStringLiteral("Loader");
	return QStringLiteral("/%1/%2")
		.arg(cleanBaseSegment(draft.productName()), cleanBaseSegment(leaf));
}

QString parentOwner(QString parent)
{
	if (parent.startsWith(QLatin1Char('#'))) {
		parent.remove(0, 1);
	}
	const qsizetype slash = parent.indexOf(QLatin1Char('/'));
	if (slash >= 0) {
		parent.truncate(slash);
	}
	const qsizetype question = parent.indexOf(QLatin1Char('?'));
	if (question >= 0) {
		parent.truncate(question);
	}
	return QUrl::fromPercentEncoding(parent.toUtf8());
}

void markAll(QVector<AssetDraft::SceneNodeEvidence>* nodes,
			 const QSet<QString>& internalRefs,
			 const QString& state,
			 const QString& reason)
{
	for (auto& node : *nodes) {
		if (isPackageInternalDsfNode(internalRefs, node)) {
			node.contextRootState = state;
			node.contextRootReason = reason;
		}
	}
}

} // namespace

SceneIdBaseCandidates sceneIdBaseCandidates(const MetadataModel& draft)
{
	SceneIdBaseCandidates out;
	const QSet<QString> internalRefs = packageInternalDsfRefs(draft);
	auto add = [&out](const QString& base, const QString& owner) {
		const QString trimmed = base.trimmed();
		if (trimmed.isEmpty() || owner.isEmpty() || out.baseOwners.contains(trimmed)) return;
		out.baseOwners.insert(trimmed, owner);
		out.bases.append(trimmed);
	};

	// Preserve existing/inferred REF values so unchanged proposals remain valid.
	for (const auto& asset : draft.assets()) {
		if (loadsGeometry(asset, internalRefs)) add(asset.compatibilityBase, asset.relativePath);
	}

	// Independently expose a semantic choice for every loader. Existing shared
	// REF values must never collapse two loader candidates into one owner.
	for (const auto& asset : draft.assets()) {
		if (!loadsGeometry(asset, internalRefs)) continue;
		const QString desired = loaderBasePath(draft, asset);
		QString candidate = desired;
		if (out.baseOwners.contains(candidate)
			&& out.baseOwners.value(candidate) != asset.relativePath) {
			QString parent = QFileInfo(asset.relativePath).path().section(QLatin1Char('/'), -1);
			parent = cleanBaseSegment(parent);
			if (!parent.isEmpty() && parent != QLatin1String(".")) {
				candidate = desired + QStringLiteral(" [%1]").arg(parent);
			}
			int suffix = 2;
			while (out.baseOwners.contains(candidate)
				   && out.baseOwners.value(candidate) != asset.relativePath) {
				candidate = desired + QStringLiteral(" [%1]").arg(suffix++);
			}
		}
		add(candidate, asset.relativePath);
		out.loaderBases.insert(asset.relativePath, candidate);
	}
	out.bases.removeDuplicates();
	out.bases.sort(Qt::CaseInsensitive);
	return out;
}

ContextRootInferenceResult inferContextRoots(MetadataModel* draft)
{
	ContextRootInferenceResult result;
	if (!draft) {
		result.warnings.append(QStringLiteral("context_root: draft is null"));
		return result;
	}
	const SceneIdBaseCandidates candidates = sceneIdBaseCandidates(*draft);
	const QSet<QString> internalRefs = packageInternalDsfRefs(*draft);

	// Scene IDs having a dedicated one-object loader are already independently
	// addressable. A larger DUF that only reloads them is an orchestration preset.
	QHash<QString, QSet<int>> dedicatedLoaders;
	for (qsizetype assetIndex = 0; assetIndex < draft->assets().size(); ++assetIndex) {
		QSet<QString> ids;
		for (const auto& node : draft->assets().at(assetIndex).sceneNodes) {
			if (isPackageInternalDsfNode(internalRefs, node) && !node.url.isEmpty()) {
				ids.insert(node.url);
			}
		}
		if (ids.size() == 1) {
			dedicatedLoaders[*ids.cbegin()].insert(static_cast<int>(assetIndex));
		}
	}

	QVector<ObjectCompatibilityDraft> preserved;
	for (const auto& row : draft->objectCompatibilities()) {
		if (row.provenance.startsWith(QStringLiteral("support"), Qt::CaseInsensitive)) {
			preserved.append(row);
		}
	}
	draft->objectCompatibilities() = preserved;
	QSet<QString> emittedSceneIds;
	for (const auto& row : preserved) {
		emittedSceneIds.insert(row.value);
	}

	for (qsizetype assetIndex = 0; assetIndex < draft->assets().size(); ++assetIndex) {
		auto& asset = draft->assets()[assetIndex];
		QVector<int> external;
		QSet<QString> uniqueIds;
		for (qsizetype i = 0; i < asset.sceneNodes.size(); ++i) {
			auto& node = asset.sceneNodes[i];
			node.contextRootState.clear();
			node.contextRootReason.clear();
			if (isPackageInternalDsfNode(internalRefs, node) && !node.url.isEmpty()) {
				external.append(static_cast<int>(i));
				uniqueIds.insert(node.url);
			}
		}
		if (external.isEmpty()) {
			continue;
		}

		bool orchestration = uniqueIds.size() > 1;
		for (const QString& id : uniqueIds) {
			bool hasOtherDedicatedLoader = false;
			for (int loader : dedicatedLoaders.value(id)) {
				if (loader != assetIndex) {
					hasOtherDedicatedLoader = true;
					break;
				}
			}
			if (!hasOtherDedicatedLoader) {
				orchestration = false;
				break;
			}
		}
		if (orchestration) {
			markAll(&asset.sceneNodes,
					internalRefs,
					QStringLiteral("suppressed"),
					QStringLiteral("orchestration_existing_context_roots"));
			++result.suppressedLoaders;
			continue;
		}

		int rootIndex = -1;
		if (uniqueIds.size() == 1) {
			rootIndex = external.first();
		} else {
			QSet<QString> externalIds;
			for (int i : external) {
				externalIds.insert(QUrl::fromPercentEncoding(asset.sceneNodes.at(i).id.toUtf8()));
			}
			QVector<int> roots;
			for (int i : external) {
				const QString owner = parentOwner(asset.sceneNodes.at(i).parent);
				if (owner.isEmpty() || !externalIds.contains(owner)) {
					roots.append(i);
				}
			}
			if (roots.size() == 1) {
				rootIndex = roots.first();
			}
		}

		if (rootIndex < 0) {
			markAll(&asset.sceneNodes,
					internalRefs,
					QStringLiteral("review"),
					QStringLiteral("multiple_unresolved_context_roots"));
			++result.reviewLoaders;
			continue;
		}

		auto& root = asset.sceneNodes[rootIndex];
		for (int i : external) {
			auto& node = asset.sceneNodes[i];
			const bool isRoot = i == rootIndex;
			node.contextRootState = isRoot ? QStringLiteral("proposed")
										   : QStringLiteral("suppressed");
			node.contextRootReason = isRoot
				? (uniqueIds.size() == 1 ? QStringLiteral("single_dsf_backed_root")
									 : QStringLiteral("composite_main_root"))
				: QStringLiteral("composite_child_geometry");
		}

		if (asset.compatibilityBase.trimmed().isEmpty()) {
			asset.compatibilityBase = candidates.loaderBases.value(asset.relativePath);
		}
		if (!root.url.isEmpty() && !asset.compatibilityBase.isEmpty()
			&& !emittedSceneIds.contains(root.url)) {
			ObjectCompatibilityDraft row;
			row.value = root.url;
			row.ref = asset.compatibilityBase;
			row.confidence = uniqueIds.size() == 1 ? confidenceRank(QStringLiteral("high"))
												  : confidenceRank(QStringLiteral("medium"));
			row.provenance = uniqueIds.size() == 1
				? QStringLiteral("context_root.single_dsf_backed_root")
				: QStringLiteral("context_root.composite_main_root");
			row.needsReview = uniqueIds.size() != 1;
			draft->objectCompatibilities().append(row);
			emittedSceneIds.insert(root.url);
			++result.proposed;
		}
	}
	return result;
}

QStringList headlessContextReviewReasons(const MetadataModel& draft)
{
	QStringList reasons;
	const QSet<QString> internalRefs = packageInternalDsfRefs(draft);
	QSet<QString> ownedBases;
	for (const auto& asset : draft.assets()) {
		if (!asset.compatibilityBase.trimmed().isEmpty()) {
			ownedBases.insert(asset.compatibilityBase.trimmed());
		}
		int externalCount = 0;
		bool proposed = false;
		for (const auto& node : asset.sceneNodes) {
			if (!isPackageInternalDsfNode(internalRefs, node)) continue;
			++externalCount;
			proposed = proposed || node.contextRootState == QLatin1String("proposed");
			if (node.contextRootState == QLatin1String("review")) {
				reasons.append(QStringLiteral("unresolved context roots: %1").arg(asset.relativePath));
			}
		}
		if (proposed && externalCount > 1) {
			reasons.append(QStringLiteral("composite loader requires review: %1").arg(asset.relativePath));
		}
	}
	for (const auto& row : draft.objectCompatibilities()) {
		if (row.needsReview) {
			reasons.append(QStringLiteral("mapping flagged for review: %1").arg(row.value));
		}
		if (row.confidence < confidenceRank(QStringLiteral("high"))
			&& !row.provenance.startsWith(QStringLiteral("support"), Qt::CaseInsensitive)) {
			reasons.append(QStringLiteral("mapping is not high confidence: %1").arg(row.value));
		}
		if (row.value.trimmed().isEmpty() || row.ref.trimmed().isEmpty()
			|| !ownedBases.contains(row.ref.trimmed())) {
			reasons.append(QStringLiteral("invalid or dangling mapping: %1").arg(row.value));
		}
	}
	reasons.removeDuplicates();
	return reasons;
}

} // namespace tmbi
