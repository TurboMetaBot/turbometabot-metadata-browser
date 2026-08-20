#include "RulePackLoader.h"
#include "SessionStore.h"
#include "ContextRootInference.h"

#include "miniz.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <iostream>

#ifndef TMBI_TEST_RULE_PACK_DIR
#error TMBI_TEST_RULE_PACK_DIR must name the source rule-pack directory
#endif

namespace {

bool createFixtureZip(const QString& path)
{
	mz_zip_archive zip;
	mz_zip_zero_struct(&zip);
	const QByteArray nativePath = QFile::encodeName(QDir::toNativeSeparators(path));
	if (!mz_zip_writer_init_file(&zip, nativePath.constData(), 0)) {
		return false;
	}
	const QByteArray script("// lifecycle fixture\n");
	const bool added = mz_zip_writer_add_mem(&zip,
		"Content/Scripts/Lifecycle Fixture.dsa", script.constData(), size_t(script.size()),
		MZ_BEST_COMPRESSION) != 0;
	const bool finalized = added && mz_zip_writer_finalize_archive(&zip) != 0;
	mz_zip_writer_end(&zip);
	return finalized;
}

bool createSharedPropFixtureZip(const QString& path)
{
	mz_zip_archive zip;
	mz_zip_zero_struct(&zip);
	const QByteArray nativePath = QFile::encodeName(QDir::toNativeSeparators(path));
	if (!mz_zip_writer_init_file(&zip, nativePath.constData(), 0)) return false;
	auto add = [&zip](const char* name, const QByteArray& data) {
		return mz_zip_writer_add_mem(&zip, name, data.constData(), size_t(data.size()),
			MZ_BEST_COMPRESSION) != 0;
	};
	const QByteArray wearable = R"JSON({
  "asset_info": {"type": "wearable"},
  "scene": {"nodes": [{"id":"Collar","name":"Collar","label":"Collar",
    "url":"/data/Kananav/Classy%20Collar/Collar.dsf#Collar"}]}
})JSON";
	const QByteArray prop = R"JSON({
  "asset_info": {"type": "scene_subset"},
  "scene": {"nodes": [{"id":"Collar","name":"Collar","label":"Collar",
    "url":"/data/Kananav/Classy%20Collar/Collar.dsf#Collar"}]}
})JSON";
	const bool added = add("Content/People/Genesis 8 Female/Accessories/Kananav/Classy Collar/Classy Collar Extra G8F Wearable.duf", wearable)
		&& add("Content/Props/Kananav/Classy Collar/Classy Collar Extra Prop.duf", prop)
		&& add("Content/data/Kananav/Classy Collar/Collar.dsf", QByteArray());
	const bool finalized = added && mz_zip_writer_finalize_archive(&zip) != 0;
	mz_zip_writer_end(&zip);
	return finalized;
}

bool require(bool condition, const QString& message)
{
	if (!condition) {
		std::cerr << message.toStdString() << "\n";
	}
	return condition;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir sandbox;
	if (!sandbox.isValid()) {
		std::cerr << "Could not create lifecycle test sandbox\n";
		return 1;
	}

	const QString zipPath = sandbox.filePath(QStringLiteral("vendor.zip"));
	bool ok = require(createFixtureZip(zipPath), QStringLiteral("Could not create fixture zip"));
	const QString sharedPropZip = sandbox.filePath(QStringLiteral("shared-prop.zip"));
	ok &= require(createSharedPropFixtureZip(sharedPropZip),
		QStringLiteral("Could not create shared prop fixture zip"));
	const tmbi::RulePackLoadResult loaded =
		tmbi::loadRulePack(QString::fromUtf8(TMBI_TEST_RULE_PACK_DIR));
	ok &= require(loaded.ok, QStringLiteral("Could not load rule pack: %1").arg(loaded.error));
	if (!ok) {
		return 1;
	}

	tmbi::ProductIdentityInput identity;
	identity.vendorCode = QStringLiteral("FREE");
	identity.storeId = QStringLiteral("Free");
	identity.sku = QStringLiteral("141");
	identity.productName = QStringLiteral("Lifecycle Fixture");
	identity.artists = {QStringLiteral("Test")};

	const QString workingRoot = sandbox.filePath(QStringLiteral("working"));
	const QString artifactRoot = sandbox.filePath(QStringLiteral("artifacts"));
	QString persistentZip;
	QString destructorWork;
	{
		SessionStore store(nullptr, workingRoot, artifactRoot);
		store.setRulePack(loaded.pack);
		QString error;

		const QString first = store.ingestZip(zipPath, identity, &error);
		ok &= require(!first.isEmpty(), QStringLiteral("First ingest failed: %1").arg(error));
		ok &= require(store.sessions().size() == 1, QStringLiteral("First ingest was not retained"));
		PackageSession* firstSession = store.findSession(first);
		ok &= require(firstSession && firstSession->sceneIdConfirmed,
			QStringLiteral("non-gated ingest did not establish confirmed Scene ID state"));
		const QString firstAsset = firstSession->draft.assets().first().relativePath;
		const qint64 beforeInvalidRevision = firstSession->draft.revision();
		const QStringList beforeInvalidCategories = firstSession->draft.assets().first().categories;
		SessionStore::AssetEditPatch invalidCategoryPatch;
		invalidCategoryPatch.categoriesAdd = {QStringLiteral("/Other/Invalid")};
		qint64 patchedRevision = 0;
		ok &= require(!store.applyAssetPatches(first, beforeInvalidRevision, {firstAsset},
			invalidCategoryPatch, &patchedRevision, &error),
			QStringLiteral("invalid category patch was accepted"));
		ok &= require(error.contains(QStringLiteral("must start with /Default/"))
			&& firstSession->draft.revision() == beforeInvalidRevision
			&& firstSession->draft.assets().first().categories == beforeInvalidCategories,
			QStringLiteral("invalid category patch mutated draft or revision"));
		firstSession->draft.assets().first().categories = {QStringLiteral("/Other/Reopened")};
		SessionStore::AssetEditPatch unrelatedPatch;
		unrelatedPatch.hasContentType = true;
		unrelatedPatch.contentType = QStringLiteral("Preset/Properties");
		error.clear();
		ok &= require(!store.applyAssetPatches(first, beforeInvalidRevision, {firstAsset},
			unrelatedPatch, &patchedRevision, &error)
			&& error.contains(QStringLiteral("must start with /Default/"))
			&& firstSession->draft.revision() == beforeInvalidRevision,
			QStringLiteral("reopened invalid category escaped validation during another edit"));
		firstSession->draft.assets().first().categories = beforeInvalidCategories;

		firstSession->sceneIdConfirmed = false;
		firstSession->status = QStringLiteral("awaiting_scene_id");
		SessionStore::AssetEditPatch gatedPatch;
		gatedPatch.hasContentType = true;
		gatedPatch.contentType = QStringLiteral("Preset/Properties");
		error.clear();
		ok &= require(!store.applyAssetPatches(first, beforeInvalidRevision, {firstAsset}, gatedPatch,
			&patchedRevision, &error) && error == QStringLiteral("scene_id_confirmation_required"),
			QStringLiteral("unconfirmed session accepted a plugin mutation"));
		qint64 submittedRevision = 0;
		error.clear();
		ok &= require(!store.submitReview(first, beforeInvalidRevision, &submittedRevision, &error)
			&& error == QStringLiteral("scene_id_confirmation_required"),
			QStringLiteral("unconfirmed session accepted plugin submit"));
		error.clear();
		ok &= require(store.continueAfterSceneIdGate(first, {}, {}, {}, &error)
			&& firstSession->sceneIdConfirmed,
			QStringLiteral("accepted-empty Scene ID confirmation did not open gate: %1").arg(error));
		const QString firstWork = store.findSession(first)->workingDir;
		ok &= require(first == QStringLiteral("sess-0001"),
			QStringLiteral("First ingest did not use the fixed session id"));
		const QString staleMarker = QDir(firstWork).filePath(QStringLiteral("stale-marker.txt"));
		{
			QFile marker(staleMarker);
			ok &= require(marker.open(QIODevice::WriteOnly),
				QStringLiteral("Could not create stale session marker"));
			marker.write("prior-run\n");
		}
		const QString dsx = store.buildPackage(first, false, &error);
		ok &= require(!dsx.isEmpty(), QStringLiteral("Fixture package build failed: %1").arg(error));
		persistentZip = store.findSession(first)->lastPackageZip;
		ok &= require(QFileInfo::exists(persistentZip), QStringLiteral("Published DIM zip is missing"));
		ok &= require(QDir::cleanPath(persistentZip).startsWith(QDir::cleanPath(artifactRoot)),
			QStringLiteral("DIM zip was not published outside the temporary session tree"));

		const QString second = store.ingestZip(zipPath, identity, &error);
		ok &= require(!second.isEmpty(), QStringLiteral("Second ingest failed: %1").arg(error));
		ok &= require(second == first,
			QStringLiteral("Replacement did not reuse the sole session id"));
		ok &= require(store.sessions().size() == 1,
			QStringLiteral("New ingest retained more than one session"));
		ok &= require(!QFile::exists(staleMarker),
			QStringLiteral("New ingest did not wipe the prior working tree"));
		ok &= require(store.findSession(second)->workingDir == firstWork,
			QStringLiteral("Replacement changed the session working directory"));
		ok &= require(QFileInfo::exists(persistentZip),
			QStringLiteral("Replacing a session removed the published DIM artifact"));
		const QString replacementDsx = store.buildPackage(second, false, &error);
		ok &= require(!replacementDsx.isEmpty(),
			QStringLiteral("Replacement package build failed: %1").arg(error));
		ok &= require(store.findSession(second)->lastPackageZip == persistentZip
				&& QFileInfo::exists(persistentZip),
			QStringLiteral("Publishing a replacement did not safely replace the persistent ZIP"));

		const QString secondWork = store.findSession(second)->workingDir;
		const QString staleMarker2 = QDir(secondWork).filePath(QStringLiteral("stale-marker-2.txt"));
		{
			QFile marker(staleMarker2);
			ok &= require(marker.open(QIODevice::WriteOnly),
				QStringLiteral("Could not create second stale session marker"));
			marker.write("prior-run-2\n");
		}
		const QString third = store.ingestZip(zipPath, identity, &error);
		ok &= require(!third.isEmpty() && store.sessions().size() == 1,
			QStringLiteral("Repeated replacement did not keep retained state bounded"));
		ok &= require(!QFile::exists(staleMarker2),
			QStringLiteral("Repeated ingest did not wipe the prior working tree"));
		const QString thirdWork = store.findSession(third)->workingDir;
		ok &= require(store.removeSession(third, &error),
			QStringLiteral("Explicit removal failed: %1").arg(error));
		ok &= require(store.sessions().isEmpty() && !QDir(thirdWork).exists(),
			QStringLiteral("Explicit removal retained memory or temporary files"));

		const QString fourth = store.ingestZip(zipPath, identity, &error);
		ok &= require(!fourth.isEmpty(), QStringLiteral("Destructor fixture ingest failed: %1").arg(error));
		destructorWork = store.findSession(fourth)->workingDir;
	}

	ok &= require(!QDir(destructorWork).exists(),
		QStringLiteral("SessionStore shutdown did not remove the retained working tree"));
	ok &= require(QFileInfo::exists(persistentZip),
		QStringLiteral("SessionStore shutdown removed the published DIM artifact"));

	// Classy Collar regression: wearable + prop loaders may share a Scene ID, but
	// the prop must remain a distinct choice and own the selected verified base.
	{
		SessionStore store(nullptr, sandbox.filePath(QStringLiteral("shared-working")),
			sandbox.filePath(QStringLiteral("shared-artifacts")));
		store.setRulePack(loaded.pack);
		tmbi::ProductIdentityInput sharedIdentity = identity;
		sharedIdentity.productName = QStringLiteral("Classy Collar for Daz");
		sharedIdentity.sku = QStringLiteral("178");
		QString error;
		SessionStore::IngestOptions options;
		options.interactiveSceneIdGate = true;
		const QString id = store.ingestZip(sharedPropZip, sharedIdentity, &error, options);
		PackageSession* session = store.findSession(id);
		ok &= require(session && session->status == QLatin1String("awaiting_scene_id"),
			QStringLiteral("shared prop fixture did not reach Scene ID gate: %1").arg(error));
		if (session) {
			const QString wearablePath = QStringLiteral(
				"People/Genesis 8 Female/Accessories/Kananav/Classy Collar/Classy Collar Extra G8F Wearable.duf");
			const QString propPath =
				QStringLiteral("Props/Kananav/Classy Collar/Classy Collar Extra Prop.duf");
			const QString propBase =
				QStringLiteral("/Classy Collar for Daz/Classy Collar Extra Prop");
			const QString wearableBase = QStringLiteral(
				"/Classy Collar for Daz/Classy Collar Extra G8F Wearable");
			const auto candidates = tmbi::sceneIdBaseCandidates(session->draft);
			ok &= require(candidates.bases.contains(propBase)
				&& candidates.bases.contains(wearableBase)
				&& candidates.baseOwners.value(propBase) == propPath,
				QStringLiteral("shared Scene ID collapsed prop/wearable base choices"));
			ok &= require(session->draft.objectCompatibilities().size() == 1,
				QStringLiteral("shared Scene ID produced duplicate verified rows"));
			auto pairs = session->draft.objectCompatibilities();
			pairs[0].ref = propBase;
			const QHash<QString, QString> owners{{propBase, propPath}};
			ok &= require(store.continueAfterSceneIdGate(id, pairs, owners, {}, &error),
				QStringLiteral("prop ownership confirmation failed: %1").arg(error));
			const PackageSession* confirmed = store.findSession(id);
			const tmbi::AssetDraft* propAsset = nullptr;
			const tmbi::AssetDraft* wearableAsset = nullptr;
			for (const auto& asset : confirmed->draft.assets()) {
				if (asset.relativePath == propPath) propAsset = &asset;
				else if (asset.relativePath == wearablePath) wearableAsset = &asset;
			}
			ok &= require(propAsset && propAsset->compatibilityBase == propBase,
				QStringLiteral("verified prop did not retain selected base ownership"));
			ok &= require(wearableAsset && wearableAsset->compatibilityBase.isEmpty(),
				QStringLiteral("unselected wearable retained a candidate base"));
			ok &= require(
				wearableAsset->contentType == QLatin1String("Follower/Accessory/Neck"),
				QStringLiteral("Classy Collar wearable did not infer accessory neck ContentType"));
			ok &= require(wearableAsset->categories.contains(
				QStringLiteral("/Default/Accessories/Neck")),
				QStringLiteral("Classy Collar wearable did not infer /Default/Accessories/Neck"));
			for (const QString& category : wearableAsset->categories) {
				ok &= require(!category.startsWith(QStringLiteral("/Default/Saved Files"),
					Qt::CaseInsensitive),
					QStringLiteral("Classy Collar wearable retained a Saved Files category"));
			}
		}
	}

	{
		const QString orphanRoot = sandbox.filePath(QStringLiteral("orphan-working"));
		const QString orphanDir = QDir(orphanRoot).filePath(QStringLiteral("sess-0002"));
		ok &= require(QDir().mkpath(orphanDir + QStringLiteral("/extract")),
			QStringLiteral("Could not create orphan session fixture"));
		{
			QFile leftover(QDir(orphanDir).filePath(QStringLiteral("crash-leftover.txt")));
			ok &= require(leftover.open(QIODevice::WriteOnly),
				QStringLiteral("Could not create orphan leftover marker"));
			leftover.write("crash\n");
		}
		SessionStore store(nullptr, orphanRoot, artifactRoot);
		store.setRulePack(loaded.pack);
		ok &= require(!QDir(orphanDir).exists(),
			QStringLiteral("Startup did not remove orphan session directories"));
		QString error;
		const QString id = store.ingestZip(zipPath, identity, &error);
		ok &= require(id == QStringLiteral("sess-0001"),
			QStringLiteral("Ingest did not use the fixed session id"));
		ok &= require(!QDir(orphanRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot)
				.contains(QStringLiteral("sess-0002")),
			QStringLiteral("New ingest left orphan session directories behind"));
	}
	return ok ? 0 : 1;
}
