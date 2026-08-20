#include "ContextRootInference.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QUrl>

#include <iostream>

namespace {

using Node = tmbi::AssetDraft::SceneNodeEvidence;

Node node(const QString& id, const QString& url, const QString& parent = {})
{
	Node n;
	n.id = id;
	n.name = id;
	n.label = id;
	n.url = url;
	n.parent = parent;
	const qsizetype hash = url.indexOf(QLatin1Char('#'));
	n.dsfPath = hash > 0 ? url.left(hash) : QString();
	n.externalDsf = url.startsWith(QStringLiteral("/data/")) && !n.dsfPath.isEmpty();
	return n;
}

tmbi::AssetDraft loader(const QString& path, std::initializer_list<Node> nodes)
{
	tmbi::AssetDraft asset;
	asset.relativePath = path;
	asset.sceneNodes = QVector<Node>(nodes);
	return asset;
}

// A real package Content root: every referenced .dsf must exist on disk so the
// gate can tell package-internal geometry from external figure/spec references.
struct Package {
	QTemporaryDir dir;
	QString contentRoot() const { return dir.path(); }
	void include(const QString& dsfPath)
	{
		QString rel = QUrl::fromPercentEncoding(dsfPath.toUtf8());
		rel.remove(0, 1); // strip leading '/'
		const QString full = QDir(contentRoot()).filePath(rel);
		QDir().mkpath(QFileInfo(full).absolutePath());
		QFile f(full);
		if (!f.open(QIODevice::WriteOnly)) {
			std::cerr << "could not stage fixture dsf\n";
		}
		f.close();
	}
};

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
	bool ok = true;

	// One loader/one root is the baseline identity. ContentType is deliberately noise.
	tmbi::MetadataModel single;
	single.setProductName(QStringLiteral("Active Wear"));
	Package singlePkg;
	singlePkg.include(QStringLiteral("/data/V/Active%20Wear/Top.dsf"));
	single.setContentRoot(singlePkg.contentRoot());
	auto singleLoader = loader(QStringLiteral("Top.duf"),
		{node(QStringLiteral("Top"), QStringLiteral("/data/V/Active%20Wear/Top.dsf#Top"))});
	singleLoader.contentType = QStringLiteral("Preset/Materials");
	single.assets().append(singleLoader);
	const auto singleResult = tmbi::inferContextRoots(&single);
	ok &= check(singleResult.proposed == 1, "single root was not proposed");
	ok &= check(single.objectCompatibilities().size() == 1, "single root cardinality changed");
	ok &= check(single.objectCompatibilities().first().value
				== QLatin1String("/data/V/Active%20Wear/Top.dsf#Top"),
			"encoded Scene ID was not preserved exactly");
	ok &= check(single.assets().first().compatibilityBase == QLatin1String("/Active Wear/Top"),
			"ContentType influenced single-root base identity");
	ok &= check(tmbi::headlessContextReviewReasons(single).isEmpty(),
			"unambiguous single root was not headless-safe");

	// Shared geometry must deduplicate the Scene ID row without collapsing the
	// loader-specific base choices (Classy Collar wearable + prop regression).
	tmbi::MetadataModel shared;
	shared.setProductName(QStringLiteral("Classy Collar for Daz"));
	Package sharedPkg;
	sharedPkg.include(QStringLiteral("/data/Kananav/Collar.dsf"));
	shared.setContentRoot(sharedPkg.contentRoot());
	const QString sharedId = QStringLiteral("/data/Kananav/Collar.dsf#Collar");
	shared.assets().append(loader(
		QStringLiteral("People/Genesis 8 Female/Accessories/Classy Collar Extra G8F Wearable.duf"),
		{node(QStringLiteral("Collar_B_8391"), sharedId)}));
	shared.assets().append(loader(QStringLiteral("Props/Kananav/Classy Collar Extra Prop.duf"),
		{node(QStringLiteral("Collar_B_8391"), sharedId)}));
	const auto sharedCandidates = tmbi::sceneIdBaseCandidates(shared);
	const QString wearableBase =
		QStringLiteral("/Classy Collar for Daz/Classy Collar Extra G8F Wearable");
	const QString propBase = QStringLiteral("/Classy Collar for Daz/Classy Collar Extra Prop");
	ok &= check(sharedCandidates.bases.contains(wearableBase)
		&& sharedCandidates.bases.contains(propBase),
		"shared Scene ID collapsed loader-specific base choices");
	ok &= check(sharedCandidates.baseOwners.value(propBase)
		== QLatin1String("Props/Kananav/Classy Collar Extra Prop.duf"),
		"prop candidate did not retain prop-loader ownership");
	const auto sharedResult = tmbi::inferContextRoots(&shared);
	ok &= check(sharedResult.proposed == 1 && shared.objectCompatibilities().size() == 1,
		"shared Scene ID emitted duplicate mapping rows");
	ok &= check(shared.assets().at(0).compatibilityBase == wearableBase
		&& shared.assets().at(1).compatibilityBase == propBase,
		"fallback bases used shared DSF node identity instead of loader identity");

	// Existing Support mappings are highest-trust pass-through and must not duplicate.
	tmbi::MetadataModel supported;
	supported.setProductName(QStringLiteral("Supported"));
	Package supportedPkg;
	supportedPkg.include(QStringLiteral("/data/V/Known.dsf"));
	supported.setContentRoot(supportedPkg.contentRoot());
	auto supportedLoader = loader(QStringLiteral("Known.duf"),
		{node(QStringLiteral("Known"), QStringLiteral("/data/V/Known.dsf#Known"))});
	supportedLoader.compatibilityBase = QStringLiteral("/Existing/Known");
	supported.assets().append(supportedLoader);
	auto supportRow = tmbi::ObjectCompatibilityDraft{};
	supportRow.value = QStringLiteral("/data/V/Known.dsf#Known");
	supportRow.ref = QStringLiteral("/Existing/Known");
	supportRow.provenance = QStringLiteral("support.seed");
	supported.objectCompatibilities().append(supportRow);
	tmbi::inferContextRoots(&supported);
	ok &= check(supported.objectCompatibilities().size() == 1,
			"existing Support mapping was duplicated");
	ok &= check(supported.objectCompatibilities().first().ref == QLatin1String("/Existing/Known"),
			"existing Support REF was replaced");

	// Independent wardrobe pieces plus an outfit preset: three identities, not four.
	tmbi::MetadataModel wardrobe;
	wardrobe.setProductName(QStringLiteral("Urban Pop"));
	Package wardrobePkg;
	wardrobePkg.include(QStringLiteral("/data/V/Urban/Shirt.dsf"));
	wardrobePkg.include(QStringLiteral("/data/V/Urban/Pants.dsf"));
	wardrobePkg.include(QStringLiteral("/data/V/Urban/Shoes.dsf"));
	wardrobe.setContentRoot(wardrobePkg.contentRoot());
	const QString shirt = QStringLiteral("/data/V/Urban/Shirt.dsf#Shirt");
	const QString pants = QStringLiteral("/data/V/Urban/Pants.dsf#Pants");
	const QString shoes = QStringLiteral("/data/V/Urban/Shoes.dsf#Shoes");
	wardrobe.assets().append(loader(QStringLiteral("Shirt.duf"), {node(QStringLiteral("Shirt"), shirt)}));
	wardrobe.assets().append(loader(QStringLiteral("Pants.duf"), {node(QStringLiteral("Pants"), pants)}));
	wardrobe.assets().append(loader(QStringLiteral("Shoes.duf"), {node(QStringLiteral("Shoes"), shoes)}));
	wardrobe.assets().append(loader(
		QStringLiteral("Outfit.duf"),
		{node(QStringLiteral("Outfit-1"), QStringLiteral("#Outfit")),
		 node(QStringLiteral("Shirt"), shirt, QStringLiteral("#Outfit-1")),
		 node(QStringLiteral("Pants"), pants, QStringLiteral("#Outfit-1")),
		 node(QStringLiteral("Shoes"), shoes, QStringLiteral("#Outfit-1"))}));
	const auto wardrobeResult = tmbi::inferContextRoots(&wardrobe);
	ok &= check(wardrobeResult.proposed == 3, "wardrobe should propose three roots");
	ok &= check(wardrobeResult.suppressedLoaders == 1, "outfit preset was not suppressed");
	ok &= check(wardrobe.objectCompatibilities().size() == 3, "outfit created a duplicate mapping");
	ok &= check(wardrobe.assets().last().compatibilityBase.isEmpty(), "outfit minted a base");

	// Composite prop: only the external main root, not its child geometry.
	tmbi::MetadataModel composite;
	composite.setProductName(QStringLiteral("Buckle Coat"));
	Package compositePkg;
	compositePkg.include(QStringLiteral("/data/V/Coat/Coat.dsf"));
	compositePkg.include(QStringLiteral("/data/V/Coat/Buckle.dsf"));
	composite.setContentRoot(compositePkg.contentRoot());
	composite.assets().append(loader(
		QStringLiteral("Coat.duf"),
		{node(QStringLiteral("Coat-1"), QStringLiteral("/data/V/Coat/Coat.dsf#Coat")),
		 node(QStringLiteral("Buckle-1"),
			  QStringLiteral("/data/V/Coat/Buckle.dsf#Buckle"),
			  QStringLiteral("#Coat-1/chest"))}));
	const auto compositeResult = tmbi::inferContextRoots(&composite);
	ok &= check(compositeResult.proposed == 1, "composite should propose one root");
	ok &= check(composite.objectCompatibilities().size() == 1, "composite child was mapped");
	ok &= check(composite.objectCompatibilities().first().value.endsWith(QStringLiteral("#Coat")),
				"wrong composite root selected");
	ok &= check(composite.assets().first().sceneNodes.at(1).contextRootState
				== QLatin1String("suppressed"),
				"composite child was not marked suppressed");
	ok &= check(!tmbi::headlessContextReviewReasons(composite).isEmpty(),
			"composite was silently headless-safe");
	composite.objectCompatibilities().first().needsReview = false;
	ok &= check(!tmbi::headlessContextReviewReasons(composite).isEmpty(),
			"medium-confidence composite bypassed headless review");

	// Multiple unrelated roots without dedicated loaders must remain reviewable.
	tmbi::MetadataModel ambiguous;
	ambiguous.setProductName(QStringLiteral("Mystery"));
	Package ambiguousPkg;
	ambiguousPkg.include(QStringLiteral("/data/V/M/One.dsf"));
	ambiguousPkg.include(QStringLiteral("/data/V/M/Two.dsf"));
	ambiguous.setContentRoot(ambiguousPkg.contentRoot());
	ambiguous.assets().append(loader(
		QStringLiteral("Mystery.duf"),
		{node(QStringLiteral("One"), QStringLiteral("/data/V/M/One.dsf#One")),
		 node(QStringLiteral("Two"), QStringLiteral("/data/V/M/Two.dsf#Two"))}));
	const auto ambiguousResult = tmbi::inferContextRoots(&ambiguous);
	ok &= check(ambiguousResult.reviewLoaders == 1, "ambiguous loader was not flagged");
	ok &= check(ambiguous.objectCompatibilities().isEmpty(), "ambiguous roots were guessed");
	ok &= check(!tmbi::headlessContextReviewReasons(ambiguous).isEmpty(),
			"ambiguous roots were silently headless-safe");

	// Daz may uniquify an instance label; it must not leak into base identity.
	tmbi::MetadataModel numberedLabel;
	numberedLabel.setProductName(QStringLiteral("Bedroom"));
	Package roomPkg;
	roomPkg.include(QStringLiteral("/data/V/Room/Stool.dsf"));
	numberedLabel.setContentRoot(roomPkg.contentRoot());
	Node stool = node(QStringLiteral("Stool"), QStringLiteral("/data/V/Room/Stool.dsf#Stool"));
	stool.name = QStringLiteral("Stool");
	stool.label = QStringLiteral("Stool (2)");
	numberedLabel.assets().append(loader(QStringLiteral("Stool.duf"), {stool}));
	tmbi::inferContextRoots(&numberedLabel);
	ok &= check(numberedLabel.assets().first().compatibilityBase
				== QLatin1String("/Bedroom/Stool"),
				"uniquified instance label leaked into CompatibilityBase");

	// TMBI-188: the gate must ignore figure/spec references that do not resolve
	// inside this package's Content root. A loader that only fits an external
	// Genesis figure proposes nothing, minted nothing, and is headless-safe.
	tmbi::MetadataModel figureOnly;
	figureOnly.setProductName(QStringLiteral("Figure Only"));
	Package figurePkg;
	figurePkg.include(QStringLiteral("/data/V/FigureOnly/Fit.dsf"));
	figureOnly.setContentRoot(figurePkg.contentRoot());
	figureOnly.assets().append(loader(
		QStringLiteral("FigureOnly.duf"),
		{node(QStringLiteral("G8F"), QStringLiteral("/data/DAZ%203D/Genesis%208/Female/Genesis8Female.dsf#G8F")),
		 node(QStringLiteral("Fit"), QStringLiteral("/data/V/FigureOnly/Fit.dsf#Fit"))}));
	const auto figureResult = tmbi::inferContextRoots(&figureOnly);
	ok &= check(figureResult.proposed == 1, "package-internal fit mesh was not proposed");
	ok &= check(figureOnly.objectCompatibilities().first().value
					== QLatin1String("/data/V/FigureOnly/Fit.dsf#Fit"),
				"external figure ref leaked into the Scene ID mapping");
	ok &= check(figureOnly.assets().first().sceneNodes.at(0).contextRootState.isEmpty(),
				"external Genesis figure ref was not left untouched");
	ok &= check(tmbi::headlessContextReviewReasons(figureOnly).isEmpty(),
				"external figure ref blocked headless acceptance");

	// A package whose only scene refs are external figures never triggers the gate.
	tmbi::MetadataModel specOnly;
	specOnly.setProductName(QStringLiteral("Spec Only"));
	Package specPkg;
	specPkg.include(QStringLiteral("/data/V/SpecOnly/Unused.dsf"));
	specOnly.setContentRoot(specPkg.contentRoot());
	specOnly.assets().append(loader(
		QStringLiteral("SpecOnly.duf"),
		{node(QStringLiteral("G9"),
			  QStringLiteral("/data/Daz%203D/Genesis%209/Base/Genesis9.dsf#Genesis9"))}));
	ok &= check(!tmbi::hasPackageInternalGeometry(specOnly),
				"external-spec-only package must not pause at the Scene ID gate");
	ok &= check(tmbi::sceneIdBaseCandidates(specOnly).bases.isEmpty(),
				"external-spec-only package minted a CompatibilityBase");

	return ok ? 0 : 1;
}
