#include "tmbi/MetadataModel.h"
#include "tmbi/ReviewAttention.h"

#include <QCoreApplication>

#include <iostream>

namespace {

bool check(bool condition, const char* message)
{
	if (!condition) {
		std::cerr << message << '\n';
	}
	return condition;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	tmbi::MetadataModel source;
	tmbi::AssetDraft asset;
	asset.relativePath = QStringLiteral("Props/Vendor/Product.duf");
	asset.dufType = QStringLiteral("scene_subset");
	asset.compatibilityExplicitNone = true;
	asset.compatibilityExplicitNoneSceneIds.append(
		QStringLiteral("/data/Vendor/Product/Buckle.dsf#BuckleNode"));
	tmbi::AssetDraft::SceneNodeEvidence node;
	node.id = QStringLiteral("Buckle-1");
	node.name = QStringLiteral("Buckle");
	node.label = QStringLiteral("Buckle Label");
	node.url = QStringLiteral("/data/Vendor/Product/Buckle.dsf#BuckleNode");
	node.parent = QStringLiteral("#MainProp-1");
	node.dsfPath = QStringLiteral("/data/Vendor/Product/Buckle.dsf");
	node.nodeFragment = QStringLiteral("BuckleNode");
	node.externalDsf = true;
	asset.sceneNodes.append(node);
	source.assets().append(asset);

	const tmbi::MetadataModel restored = tmbi::MetadataModel::fromJson(source.toJson());
	bool ok = true;
	ok &= check(restored.assets().size() == 1, "asset was lost in round trip");
	if (restored.assets().size() == 1) {
		ok &= check(restored.assets().first().dufType == asset.dufType,
					"DUF file type was lost in round trip");
		ok &= check(restored.assets().first().compatibilityExplicitNone,
					"explicit no-compatibility decision was lost");
		ok &= check(restored.assets().first().compatibilityExplicitNoneSceneIds
					== asset.compatibilityExplicitNoneSceneIds,
					"declined Scene IDs were lost in round trip");
		const auto& nodes = restored.assets().first().sceneNodes;
		ok &= check(nodes.size() == 1, "scene node was lost in round trip");
		if (nodes.size() == 1) {
			const auto& restoredNode = nodes.first();
			ok &= check(restoredNode.url == node.url, "exact Scene ID URL changed");
			ok &= check(restoredNode.parent == node.parent, "parent reference changed");
			ok &= check(restoredNode.dsfPath == node.dsfPath, "DSF path changed");
			ok &= check(restoredNode.nodeFragment == node.nodeFragment,
						"node fragment changed");
			ok &= check(restoredNode.externalDsf, "external DSF flag changed");
		}
	}

	// TMBI-187: the plugin evaluates post-gate drafts where base authorship already
	// happened, so base attention is off under the shared default rules.
	const tmbi::ReviewAttentionRules attentionRules = tmbi::defaultReviewAttentionRules();
	ok &= check(!attentionRules.compatibilityBaseAttentionEnabled,
			"plugin base attention should be off by default");
	tmbi::AssetDraft proposed;
	proposed.relativePath = QStringLiteral("Proposed.duf");
	proposed.contentType = QStringLiteral("Actor/Character");
	proposed.categories.append(QStringLiteral("/Default/Props/Other"));
	proposed.compatibilities.append(QStringLiteral("/Product/Base"));
	tmbi::AssetDraft::SceneNodeEvidence proposedNode;
	proposedNode.externalDsf = true;
	proposedNode.contextRootState = QStringLiteral("proposed");
	proposed.sceneNodes.append(proposedNode);
	const auto proposedAttention = tmbi::evaluateAssetAttention(proposed, attentionRules);
	ok &= check(proposedAttention.severity == tmbi::AttentionSeverity::None,
			"proposed root with no base raised attention in the plugin evaluator");
	ok &= check(proposedAttention.reasons.filter(QStringLiteral("CompatibilityBase")).isEmpty(),
			"proposed root with no base produced a base reason in the plugin evaluator");

	proposed.compatibilityExplicitNone = true;
	proposed.compatibilityExplicitNoneSceneIds.append(QStringLiteral("/data/V/Proposed.dsf#Root"));
	proposed.sceneNodes.first().url = proposed.compatibilityExplicitNoneSceneIds.first();
	proposed.compatibilityBase = QStringLiteral("/Product/Other Root");
	ok &= check(tmbi::evaluateAssetAttention(proposed, attentionRules).severity
				== tmbi::AttentionSeverity::None,
			"explicit no-compatibility raised attention in the plugin evaluator");

	tmbi::AssetDraft reviewRoot;
	reviewRoot.relativePath = QStringLiteral("Ambiguous.duf");
	reviewRoot.contentType = QStringLiteral("Actor/Character");
	reviewRoot.categories.append(QStringLiteral("/Default/Props/Other"));
	reviewRoot.compatibilities.append(QStringLiteral("/Product/Base"));
	auto reviewNode = proposedNode;
	reviewNode.contextRootState = QStringLiteral("review");
	reviewRoot.sceneNodes.append(reviewNode);
	ok &= check(tmbi::evaluateAssetAttention(reviewRoot, attentionRules).severity
				== tmbi::AttentionSeverity::None,
			"review context root with no base raised attention in the plugin evaluator");

	tmbi::AssetDraft outfit;
	outfit.relativePath = QStringLiteral("Sora Outfit.duf");
	outfit.contentType = QStringLiteral("Follower/Wardrobe");
	outfit.categories.append(QStringLiteral("/Default/Wardrobe/Outfits/Suits"));
	outfit.compatibilities.append(QStringLiteral("/Product/Base"));
	outfit.sceneNodes.append(reviewNode);
	ok &= check(tmbi::evaluateAssetAttention(outfit, attentionRules).severity
				== tmbi::AttentionSeverity::None,
			"outfit preset raised attention in the plugin evaluator");

	// Non-base findings must still fire under the plugin contract.
	tmbi::AssetDraft otherFindings;
	otherFindings.relativePath = QStringLiteral("Broken.duf");
	otherFindings.conflicts.append(QStringLiteral("Vendor/Other Product"));
	const auto otherAttention = tmbi::evaluateAssetAttention(otherFindings, attentionRules);
	ok &= check(otherAttention.severity == tmbi::AttentionSeverity::Red,
			"non-base findings no longer red with base attention off");
	ok &= check(otherAttention.reasons.filter(QStringLiteral("conflicts:")).size() == 1,
			"conflict finding did not fire alongside base suppression");

	// Non-plugin surfaces that keep base policy enable the flag; base attention
	// returns, minus the Outfits category exemption.
	tmbi::ReviewAttentionRules strict = attentionRules;
	strict.compatibilityBaseAttentionEnabled = true;
	ok &= check(tmbi::evaluateAssetAttention(proposed, strict).severity
				== tmbi::AttentionSeverity::Red,
			"proposed root with no base was not red with base attention enabled");
	ok &= check(tmbi::evaluateAssetAttention(reviewRoot, strict).severity
				== tmbi::AttentionSeverity::Red,
			"review root with no base was not red with base attention enabled");
	ok &= check(tmbi::evaluateAssetAttention(outfit, strict).severity
				== tmbi::AttentionSeverity::None,
			"Outfits-categorized asset required a base despite the category exemption");
	tmbi::AssetDraft outfitExact;
	outfitExact.relativePath = QStringLiteral("Outfit.duf");
	outfitExact.contentType = QStringLiteral("Follower/Wardrobe");
	outfitExact.categories.append(QStringLiteral("/Default/Wardrobe/Outfits"));
	outfitExact.compatibilities.append(QStringLiteral("/Product/Base"));
	outfitExact.sceneNodes.append(reviewNode);
	ok &= check(tmbi::evaluateAssetAttention(outfitExact, strict).severity
				== tmbi::AttentionSeverity::None,
			"exact Outfits category did not honor the exemption");

	tmbi::AssetDraft orchestration;
	orchestration.relativePath = QStringLiteral("Load All.duf");
	orchestration.contentType = QStringLiteral("Actor/Character");
	orchestration.categories.append(QStringLiteral("/Default/Props/Other"));
	orchestration.compatibilities.append(QStringLiteral("/Product/Base"));
	auto suppressedNode = proposedNode;
	suppressedNode.contextRootState = QStringLiteral("suppressed");
	orchestration.sceneNodes.append(suppressedNode);
	orchestration.compatibilityExplicitNoneSceneIds.append(
		QStringLiteral("/data/V/Set.dsf#Child"));
	ok &= check(tmbi::evaluateAssetAttention(orchestration, strict).reasons
					 .filter(QStringLiteral("CompatibilityBase"))
					 .isEmpty(),
				"suppressed-only loader incorrectly required a base");

	tmbi::AssetDraft compositeChildDeclined;
	compositeChildDeclined.relativePath = QStringLiteral("Composite.duf");
	compositeChildDeclined.contentType = QStringLiteral("Actor/Character");
	compositeChildDeclined.categories.append(QStringLiteral("/Default/Props/Other"));
	compositeChildDeclined.compatibilities.append(QStringLiteral("/Product/Main"));
	compositeChildDeclined.compatibilityBase = QStringLiteral("/Product/Main");
	auto mainNode = proposedNode;
	mainNode.url = QStringLiteral("/data/V/Main.dsf#Main");
	auto childNode = suppressedNode;
	childNode.url = QStringLiteral("/data/V/Child.dsf#Child");
	compositeChildDeclined.sceneNodes = {mainNode, childNode};
	compositeChildDeclined.compatibilityExplicitNoneSceneIds.append(childNode.url);
	ok &= check(!compositeChildDeclined.compatibilityExplicitNone,
			"child-only None was misrepresented as whole-loader None");
	ok &= check(tmbi::evaluateAssetAttention(compositeChildDeclined, strict).reasons
					 .filter(QStringLiteral("context-root CompatibilityBase"))
					 .isEmpty(),
			"declined composite child invalidated retained main-root base");

	auto compatibilityExemptAsset = [&proposedNode](const QString& dufType,
												  const QString& contentType) {
		tmbi::AssetDraft exempt;
		exempt.relativePath = QStringLiteral("Exempt.duf");
		exempt.dufType = dufType;
		exempt.contentType = contentType;
		exempt.categories.append(QStringLiteral("/Default/Props/Other"));
		exempt.sceneNodes.append(proposedNode);
		return exempt;
	};
	for (const QString& dufType : {QStringLiteral("scene"), QStringLiteral("SCENE_SUBSET"),
								QStringLiteral("prop")}) {
		const auto exempt = compatibilityExemptAsset(dufType, QStringLiteral("Actor/Character"));
		ok &= check(tmbi::evaluateAssetAttention(exempt, strict).severity
					== tmbi::AttentionSeverity::None,
					"exempt DUF type raised compatibility attention");
	}
	for (const QString& contentType : {QStringLiteral("prop"), QStringLiteral("Set/Interior"),
									QStringLiteral("Scene")}) {
		const auto exempt = compatibilityExemptAsset(QStringLiteral("wearable"), contentType);
		ok &= check(tmbi::evaluateAssetAttention(exempt, strict).severity
					== tmbi::AttentionSeverity::None,
					"exempt ContentType raised compatibility attention");
	}
	const auto restoredAttentionRules =
		tmbi::ReviewAttentionRules::fromJson(attentionRules.toJson());
	ok &= check(restoredAttentionRules.compatibilityExemptDufTypes
				== attentionRules.compatibilityExemptDufTypes,
				"DUF compatibility exemptions were lost over JSON/IPC");
	ok &= check(restoredAttentionRules.compatibilityExemptContentTypePrefixes
				== attentionRules.compatibilityExemptContentTypePrefixes,
				"ContentType compatibility exemptions were lost over JSON/IPC");
	ok &= check(restoredAttentionRules.compatibilityExemptCategoryPrefixes
				== attentionRules.compatibilityExemptCategoryPrefixes,
				"category compatibility exemptions were lost over JSON/IPC");
	ok &= check(!restoredAttentionRules.compatibilityBaseAttentionEnabled,
			"base-attention flag was not preserved over JSON/IPC");
	const auto strictRestored =
		tmbi::ReviewAttentionRules::fromJson(strict.toJson());
	ok &= check(strictRestored.compatibilityBaseAttentionEnabled,
			"enabled base-attention flag was not preserved over JSON/IPC");
	ok &= check(tmbi::isValidCategoryPath(QStringLiteral("/Default/Props/Furniture")),
				"valid /Default category was rejected");
	for (const QString& invalid : {QStringLiteral("/Default"), QStringLiteral("Default/Props"),
			QStringLiteral("/Other/Props"), QStringLiteral("/default/Props"),
			QStringLiteral("//Default/Props"), QStringLiteral("/Default//Props"),
			QStringLiteral("/Default/../Props"), QStringLiteral(" /Default/Props"),
			QStringLiteral("/Default\\Props")}) {
		ok &= check(!tmbi::isValidCategoryPath(invalid),
					"invalid category path was accepted");
	}
	return ok ? 0 : 1;
}
