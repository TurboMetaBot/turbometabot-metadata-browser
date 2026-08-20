#include "SessionStore.h"

#include "AppLog.h"
#include "DimPackager.h"
#include "FeatureSetBuilder.h"
#include "InferenceEngine.h"
#include "Inventory.h"
#include "LayoutNormalizer.h"
#include "ProductImage.h"
#include "VendorCatalog.h"
#include "ZipExtractor.h"

#include "tmbi/Telemetry.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace {

bool publishArtifact(const QString& stagedZip,
					 const QString& artifactRoot,
					 QString* publishedPath,
					 QString* errorOut)
{
	if (!QDir().mkpath(artifactRoot)) {
		if (errorOut) {
			*errorOut = QStringLiteral("Could not create package output directory: %1")
				.arg(artifactRoot);
		}
		return false;
	}
	const QString destination = QDir(artifactRoot).filePath(QFileInfo(stagedZip).fileName());
	const QString pending = destination + QStringLiteral(".part");
	const QString backup = destination + QStringLiteral(".bak");
	QFile::remove(pending);
	QFile::remove(backup);
	if (!QFile::copy(stagedZip, pending)) {
		if (errorOut) {
			*errorOut = QStringLiteral("Could not publish DIM zip to %1").arg(destination);
		}
		return false;
	}
	const bool replacing = QFile::exists(destination);
	if (replacing && !QFile::rename(destination, backup)) {
		QFile::remove(pending);
		if (errorOut) {
			*errorOut = QStringLiteral("Could not preserve existing DIM zip before replacement: %1")
				.arg(destination);
		}
		return false;
	}
	if (!QFile::rename(pending, destination)) {
		QFile::remove(pending);
		if (replacing) {
			QFile::rename(backup, destination);
		}
		if (errorOut) {
			*errorOut = QStringLiteral("Could not finalize DIM zip: %1").arg(destination);
		}
		return false;
	}
	QFile::remove(backup);
	QFile::remove(stagedZip);
	if (publishedPath) {
		*publishedPath = destination;
	}
	return true;
}

} // namespace

SessionStore::SessionStore(QObject* parent,
						   const QString& workingRootOverride,
						   const QString& artifactRootOverride)
	: QObject(parent)
{
	m_workingRoot = workingRootOverride.trimmed().isEmpty()
		? QStandardPaths::writableLocation(QStandardPaths::TempLocation)
			  + QStringLiteral("/TurboMetaBotInjector")
		: QFileInfo(workingRootOverride).absoluteFilePath();
	m_artifactRoot = artifactRootOverride.trimmed().isEmpty()
		? QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
			  .filePath(QStringLiteral("TurboMetaBot Injector/Packages"))
		: QFileInfo(artifactRootOverride).absoluteFilePath();
	QDir().mkpath(m_workingRoot);
	QDir().mkpath(m_artifactRoot);
	QString orphanError;
	if (!cleanupOrphanWorkingTrees(&orphanError)) {
		tmbi::appLogWarn(QStringLiteral("store.startup.orphan_cleanup"),
			orphanError);
	}
}

SessionStore::~SessionStore()
{
	QString error;
	if (!releaseAllSessions(&error)) {
		tmbi::appLogError(QStringLiteral("store.shutdown.cleanup"), error);
	}
	if (!cleanupOrphanWorkingTrees(&error)) {
		tmbi::appLogError(QStringLiteral("store.shutdown.orphan_cleanup"), error);
	}
}

void SessionStore::setRulePack(const tmbi::RulePack& pack)
{
	m_rulePack = pack;
	m_hasRulePack = true;
}

QString SessionStore::ingestZip(const QString& zipPath,
								const tmbi::ProductIdentityInput& identity,
								QString* errorOut,
								const IngestOptions& options)
{
	tmbi::appLog(QStringLiteral("ingest.begin"),
				 QStringLiteral("zip=%1 store=%2 sku=%3 product=%4 gate=%5")
					 .arg(zipPath, identity.storeId, identity.sku, identity.productName)
					 .arg(options.interactiveSceneIdGate ? 1 : 0));
	if (!m_hasRulePack) {
		if (errorOut) {
			*errorOut = QStringLiteral("Inference rule pack not loaded.");
		}
		tmbi::appLogError(QStringLiteral("ingest.fail"), QStringLiteral("no rule pack"));
		return {};
	}
	if (identity.storeId.trimmed().isEmpty() || identity.sku.trimmed().isEmpty()
		|| identity.productName.trimmed().isEmpty()) {
		if (errorOut) {
			*errorOut =
				QStringLiteral("Vendor, SKU / Product ID, and product name are required before ingest.");
		}
		tmbi::appLogError(QStringLiteral("ingest.fail"), QStringLiteral("missing vendor/sku/name"));
		return {};
	}

	QString resetError;
	if (!prepareForNewSession(&resetError)) {
		if (errorOut) {
			*errorOut = resetError;
		}
		tmbi::appLogError(QStringLiteral("ingest.fail"), resetError);
		return {};
	}

	const QString sessionId = fixedSessionId();
	const QString work = m_workingRoot + QLatin1Char('/') + sessionId;
	const QString extractDir = work + QStringLiteral("/extract");
	auto cleanupUnpublished = [&]() {
		PackageSession unpublished;
		unpublished.id = sessionId;
		unpublished.workingDir = work;
		QString cleanupError;
		if (!cleanupWorkingTree(unpublished, &cleanupError)) {
			tmbi::appLogError(QStringLiteral("ingest.cleanup.fail"), cleanupError);
		}
	};

	// Always start from an empty tree — session ids reset on app restart and
	// leftover Content/ from a prior smoke/test can steal inventory's content root.
	if (QDir(work).exists()) {
		if (!QDir(work).removeRecursively()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Could not clear session working directory: %1").arg(work);
			}
			return {};
		}
	}
	if (!QDir().mkpath(extractDir)) {
		if (errorOut) {
			*errorOut = QStringLiteral("Could not create session extraction directory: %1")
				.arg(extractDir);
		}
		cleanupUnpublished();
		return {};
	}

	const tmbi::ZipExtractResult xr = tmbi::extractZipArchive(zipPath, extractDir);
	if (!xr.ok) {
		if (errorOut) {
			*errorOut = xr.error;
		}
		tmbi::appLogError(QStringLiteral("ingest.extract.fail"), xr.error);
		cleanupUnpublished();
		return {};
	}

	const tmbi::LayoutNormalizeResult lr =
		tmbi::normalizePackageLayout(extractDir, m_rulePack.layout);
	if (!lr.ok) {
		if (errorOut) {
			*errorOut = lr.error;
		}
		tmbi::appLogError(QStringLiteral("ingest.layout.fail"), lr.error);
		cleanupUnpublished();
		return {};
	}

	const tmbi::InventoryResult ir =
		tmbi::inventoryContentRoot(lr.contentRoot, zipPath, sessionId, m_rulePack);
	if (!ir.ok) {
		if (errorOut) {
			*errorOut = ir.error;
		}
		tmbi::appLogError(QStringLiteral("ingest.inventory.fail"), ir.error);
		cleanupUnpublished();
		return {};
	}

	const tmbi::FeatureBuildResult fr =
		tmbi::buildFeatureSets(extractDir, ir.draft, m_rulePack);

	PackageSession session;
	session.id = sessionId;
	session.displayName = ir.draft.productName();
	session.sourceZip = zipPath;
	session.workingDir = work;
	session.status = QStringLiteral("extracted");
	session.draft = ir.draft;
	session.featureSets = fr.features;
	// Publish exact DUF scene hierarchy evidence through the shared draft/IPC
	// contract. Inventory and feature building preserve identical asset order.
	const qsizetype evidenceCount =
		qMin(session.draft.assets().size(), session.featureSets.size());
	for (qsizetype i = 0; i < evidenceCount; ++i) {
		const auto& sourceNodes = session.featureSets.at(i).duf.sceneNodes;
		auto& targetNodes = session.draft.assets()[i].sceneNodes;
		targetNodes.reserve(sourceNodes.size());
		for (const tmbi::DufSceneNodeEvidence& source : sourceNodes) {
			tmbi::AssetDraft::SceneNodeEvidence target;
			target.id = source.id;
			target.name = source.name;
			target.label = source.label;
			target.url = source.url;
			target.parent = source.parent;
			target.dsfPath = source.dsfPath;
			target.nodeFragment = source.nodeFragment;
			target.externalDsf = source.externalDsf;
			targetNodes.append(target);
		}
	}
	session.packageHints = fr.packageHints;
	session.dufParsed = fr.dufParsed;
	session.dufGzip = fr.dufGzip;
	session.dufFailed = fr.dufFailed;
	session.supportAssetHits = fr.supportAssetHits;
	session.excludedAtInventory = ir.excludedCount;
	if (!fr.packageHints.productName.isEmpty()) {
		session.displayName = fr.packageHints.productName;
		session.draft.setProductName(fr.packageHints.productName);
	}

	// Apply intake identity before inference so minted bases use the real product name.
	session.draft.setStoreId(identity.storeId.trimmed());
	session.draft.setProductToken(tmbi::productTokenFromSku(identity.sku));
	session.draft.setProductName(identity.productName.trimmed());
	session.displayName = session.draft.productName();
	session.vendorCode = identity.vendorCode.trimmed().toUpper();
	session.intakeSku = identity.sku.trimmed();
	tmbi::ensureGlobalId(&session.draft);

	QStringList artists = identity.artists;
	if (artists.isEmpty()) {
		artists = fr.packageHints.artists;
	}
	if (artists.isEmpty()) {
		artists = {QStringLiteral("Unknown")};
	}
	session.draft.setArtists(artists);

	bool needsGate = false;
	const tmbi::InferenceResult phase1 =
		tmbi::runInferenceThroughCompat(&session.draft, session.featureSets, m_rulePack, &needsGate);
	session.inferenceWarnings = phase1.warnings;
	session.contentTypesSet = phase1.contentTypesSet;
	session.conflictsRecorded = phase1.conflictsRecorded;
	session.basesMinted = phase1.basesMinted;
	session.siblingAssigns = phase1.siblingAssigns;
	session.objectCompats = phase1.objectCompats;

	const bool pauseForGate = options.interactiveSceneIdGate && needsGate;
	session.sceneIdConfirmed = !pauseForGate;
	if (pauseForGate) {
		session.status = QStringLiteral("awaiting_scene_id");
		m_sessions.append(session);
		tmbi::appLog(QStringLiteral("ingest.phase1"),
					 QStringLiteral("session=%1 awaiting_scene_id pairs=%2 bases=%3")
						 .arg(sessionId)
						 .arg(session.draft.objectCompatibilities().size())
						 .arg(session.basesMinted));
		emit sessionsChanged();
		return sessionId;
	}

	const tmbi::InferenceResult phase2 =
		tmbi::runInferenceAfterSceneGate(&session.draft, session.featureSets, m_rulePack);
	session.inferenceWarnings += phase2.warnings;
	session.objectCompats = session.draft.objectCompatibilities().size();
	session.conflictsRecorded += phase2.conflictsRecorded;
	session.status = QStringLiteral("extracted");

	m_sessions.append(session);
	tmbi::appLog(QStringLiteral("ingest.ok"),
				 QStringLiteral("session=%1 assets=%2 rev=%3 product=%4 ct=%5 conflicts=%6")
					 .arg(sessionId)
					 .arg(session.draft.assets().size())
					 .arg(session.draft.revision())
					 .arg(session.displayName)
					 .arg(session.contentTypesSet)
					 .arg(session.conflictsRecorded));
	for (const QString& warning : session.inferenceWarnings) {
		tmbi::appLogWarn(QStringLiteral("ingest.inference.warning"), warning);
	}
	tmbi::appLog(QStringLiteral("sessionsChanged.emit"),
				 QStringLiteral("reason=ingest session=%1").arg(sessionId));
	emit sessionsChanged();
	return sessionId;
}

bool SessionStore::continueAfterSceneIdGate(
	const QString& sessionId,
	const QVector<tmbi::ObjectCompatibilityDraft>& confirmedPairs,
	const QHash<QString, QString>& confirmedBaseOwners,
	const QHash<QString, QStringList>& explicitNoCompatibilitySceneIds,
	QString* errorOut)
{
	PackageSession* session = findSession(sessionId);
	if (!session) {
		if (errorOut) {
			*errorOut = QStringLiteral("Unknown session: %1").arg(sessionId);
		}
		return false;
	}
	if (session->status != QLatin1String("awaiting_scene_id")) {
		if (errorOut) {
			*errorOut = QStringLiteral("Session is not awaiting Scene ID confirmation.");
		}
		return false;
	}
	// Accepted empty is an intentional clear-all. Cancel never calls this method.
	session->draft.objectCompatibilities() = confirmedPairs;
	// Geometry candidates are options, not output. Clear every candidate base and
	// re-apply only bases referenced by the verified mapping set.
	for (auto& asset : session->draft.assets()) {
		if (!asset.sceneNodes.isEmpty()) {
			asset.compatibilityBase.clear();
			asset.compatibilityExplicitNone = false;
			asset.compatibilityExplicitNoneSceneIds.clear();
		}
	}
	for (auto it = confirmedBaseOwners.cbegin(); it != confirmedBaseOwners.cend(); ++it) {
		for (auto& asset : session->draft.assets()) {
			if (asset.relativePath == it.value()) {
				asset.compatibilityBase = it.key();
				break;
			}
		}
	}
	for (auto it = explicitNoCompatibilitySceneIds.cbegin();
		 it != explicitNoCompatibilitySceneIds.cend(); ++it) {
		for (auto& asset : session->draft.assets()) {
			if (asset.relativePath == it.key()) {
				asset.compatibilityExplicitNoneSceneIds = it.value();
				asset.compatibilityExplicitNone = asset.compatibilityBase.isEmpty()
					&& !asset.compatibilityExplicitNoneSceneIds.isEmpty();
				break;
			}
		}
	}

	const tmbi::InferenceResult phase2 =
		tmbi::runInferenceAfterSceneGate(&session->draft, session->featureSets, m_rulePack);
	session->inferenceWarnings += phase2.warnings;
	session->objectCompats = session->draft.objectCompatibilities().size();
	session->conflictsRecorded += phase2.conflictsRecorded;
	session->status = QStringLiteral("extracted");
	session->sceneIdConfirmed = true;
	tmbi::appLog(QStringLiteral("ingest.phase2"),
				 QStringLiteral("session=%1 rev=%2 object_compats=%3")
					 .arg(sessionId)
					 .arg(session->draft.revision())
					 .arg(session->objectCompats));
	emit sessionsChanged();
	return true;
}

QString SessionStore::buildPackage(const QString& sessionId,
								   bool gzipUncompressedDufDsf,
								   QString* errorOut)
{
	tmbi::appLog(QStringLiteral("store.buildPackage.begin"),
				 QStringLiteral("session=%1 gzip=%2")
					 .arg(sessionId)
					 .arg(gzipUncompressedDufDsf ? 1 : 0));
	PackageSession* session = findSession(sessionId);
	if (!session) {
		if (errorOut) {
			*errorOut = QStringLiteral("Unknown session: %1").arg(sessionId);
		}
		tmbi::appLogError(QStringLiteral("store.buildPackage"), QStringLiteral("unknown session"));
		return {};
	}
	if (!canBuildPackage(sessionId)) {
		if (errorOut) {
			*errorOut = QStringLiteral(
				"Session has no inferred draft assets. Ingest a zip first.");
		}
		tmbi::appLogWarn(QStringLiteral("store.buildPackage.blocked"),
						 QStringLiteral("session=%1 status=%2 assets=%3")
							 .arg(sessionId, session->status)
							 .arg(session->draft.assets().size()));
		return {};
	}
	const QString contentRoot = session->draft.contentRoot();
	if (contentRoot.isEmpty() || !QDir(contentRoot).exists()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Session has no Content/ tree.");
		}
		return {};
	}

	tmbi::PackageBuildOptions options;
	options.gzipUncompressedDufDsf = gzipUncompressedDufDsf;
	options.vendorCode = session->vendorCode;
	options.sku = session->intakeSku;
	options.packageIndex = 1;

	const QString outDir = session->workingDir + QStringLiteral("/package");
	const tmbi::PackageBuildResult built = tmbi::buildDimPackage(
		session->draft, contentRoot, outDir, session->productImageStaged, options);
	if (!built.ok) {
		if (errorOut) {
			*errorOut = built.error;
		}
		tmbi::appLogError(QStringLiteral("store.buildPackage.fail"), built.error);
		return {};
	}
	QString publishedZip;
	QString publishError;
	if (!publishArtifact(built.zipPath, m_artifactRoot, &publishedZip, &publishError)) {
		if (errorOut) {
			*errorOut = publishError;
		}
		tmbi::appLogError(QStringLiteral("store.buildPackage.publish.fail"), publishError);
		return {};
	}
	session->lastPackageZip = publishedZip;
	session->lastPackageRoot = built.packageRoot;
	session->lastSupportDsx = built.supportDsxPath;
	session->lastSupportDsa = built.supportDsaPath;
	session->lastSupportJpg = built.supportJpgPath;
	session->lastGzippedCount = built.gzippedFileCount;
	session->status = QStringLiteral("packaged");
	tmbi::appLog(QStringLiteral("store.buildPackage.ok"),
				 QStringLiteral("session=%1 dsx=%2 zip=%3 gzipped=%4 files=%5")
					 .arg(sessionId, built.supportDsxPath, built.zipPath)
					 .arg(built.gzippedFileCount)
					 .arg(built.manifestFileCount));
	emit sessionsChanged();
	return built.supportDsxPath;
}

bool SessionStore::setProductImage(const QString& sessionId,
								   const QString& pathOrUrl,
								   QString* errorOut)
{
	PackageSession* session = findSession(sessionId);
	if (!session) {
		if (errorOut) {
			*errorOut = QStringLiteral("Unknown session: %1").arg(sessionId);
		}
		return false;
	}
	const QString dest = session->workingDir + QStringLiteral("/product_image.jpg");
	if (!tmbi::stageProductImage(pathOrUrl, dest, errorOut)) {
		tmbi::appLogError(QStringLiteral("store.productImage.fail"),
						  errorOut ? *errorOut : QStringLiteral("stage failed"));
		return false;
	}
	session->productImageSource = pathOrUrl.trimmed();
	session->productImageStaged = dest;
	tmbi::appLog(QStringLiteral("store.productImage.ok"),
				 QStringLiteral("session=%1 src=%2 dest=%3")
					 .arg(sessionId, session->productImageSource, dest));
	emit sessionsChanged();
	return true;
}

bool SessionStore::cleanupWorkingTree(const PackageSession& session, QString* errorOut) const
{
	const QString root = QDir::cleanPath(QFileInfo(m_workingRoot).absoluteFilePath());
	const QString work = QDir::cleanPath(QFileInfo(session.workingDir).absoluteFilePath());
	const QString relative = QDir(root).relativeFilePath(work);
	if (session.workingDir.trimmed().isEmpty() || relative.isEmpty()
		|| relative == QLatin1String(".") || relative == QLatin1String("..")
		|| relative.startsWith(QStringLiteral("../"))
		|| relative.startsWith(QStringLiteral("..\\"))
		|| relative.contains(QLatin1Char('/')) || relative.contains(QLatin1Char('\\'))) {
		if (errorOut) {
			*errorOut = QStringLiteral("Refused cleanup outside the owned session root: %1")
				.arg(session.workingDir);
		}
		return false;
	}
	if (!QDir(work).exists()) {
		return true;
	}
	if (!QDir(work).removeRecursively()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Could not remove session working tree %1 (%2)")
				.arg(session.id, work);
		}
		return false;
	}
	return true;
}

bool SessionStore::removeSession(const QString& id, QString* errorOut)
{
	for (qsizetype i = 0; i < m_sessions.size(); ++i) {
		if (m_sessions.at(i).id != id) {
			continue;
		}
		QString cleanupError;
		if (!cleanupWorkingTree(m_sessions.at(i), &cleanupError)) {
			if (errorOut) {
				*errorOut = cleanupError;
			}
			tmbi::appLogError(QStringLiteral("store.remove.cleanup"), cleanupError);
			return false;
		}
		m_sessions.removeAt(i);
		tmbi::appLog(QStringLiteral("store.remove.ok"), QStringLiteral("session=%1").arg(id));
		emit sessionsChanged();
		return true;
	}
	if (errorOut) {
		*errorOut = QStringLiteral("Unknown session: %1").arg(id);
	}
	return false;
}

bool SessionStore::removeAllSessions(QString* errorOut)
{
	QStringList failures;
	for (qsizetype i = m_sessions.size(); i > 0; --i) {
		QString cleanupError;
		if (cleanupWorkingTree(m_sessions.at(i - 1), &cleanupError)) {
			m_sessions.removeAt(i - 1);
		} else {
			failures.append(cleanupError);
		}
	}
	if (!failures.isEmpty() && errorOut) {
		*errorOut = failures.join(QStringLiteral(" | "));
	}
	emit sessionsChanged();
	return failures.isEmpty();
}

QString SessionStore::fixedSessionId()
{
	return QStringLiteral("sess-0001");
}

bool SessionStore::isSessionWorkDirName(const QString& name)
{
	if (!name.startsWith(QLatin1String("sess-")) || name.size() != 9) {
		return false;
	}
	for (int i = 5; i < 9; ++i) {
		if (!name.at(i).isDigit()) {
			return false;
		}
	}
	return true;
}

bool SessionStore::cleanupOrphanWorkingTrees(QString* errorOut) const
{
	const QString ownedRoot = QDir::cleanPath(QFileInfo(m_workingRoot).absoluteFilePath());
	QDir root(ownedRoot);
	if (!root.exists()) {
		return true;
	}
	QStringList failures;
	const QFileInfoList entries = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
	for (const QFileInfo& entry : entries) {
		if (!isSessionWorkDirName(entry.fileName())) {
			continue;
		}
		PackageSession orphan;
		orphan.id = entry.fileName();
		orphan.workingDir = entry.absoluteFilePath();
		QString cleanupError;
		if (!cleanupWorkingTree(orphan, &cleanupError)) {
			failures.append(cleanupError);
		}
	}
	if (!failures.isEmpty() && errorOut) {
		*errorOut = failures.join(QStringLiteral(" | "));
	}
	return failures.isEmpty();
}

bool SessionStore::releaseAllSessions(QString* errorOut)
{
	const bool hadSessions = !m_sessions.isEmpty();
	QStringList failures;
	while (!m_sessions.isEmpty()) {
		const PackageSession session = m_sessions.takeLast();
		QString cleanupError;
		if (!cleanupWorkingTree(session, &cleanupError)) {
			failures.append(cleanupError);
		}
	}
	if (hadSessions) {
		emit sessionsChanged();
	}
	if (!failures.isEmpty() && errorOut) {
		*errorOut = failures.join(QStringLiteral(" | "));
	}
	return failures.isEmpty();
}

bool SessionStore::prepareForNewSession(QString* errorOut)
{
	QStringList failures;
	QString releaseError;
	if (!releaseAllSessions(&releaseError)) {
		failures.append(releaseError);
	}
	QString orphanError;
	if (!cleanupOrphanWorkingTrees(&orphanError)) {
		failures.append(orphanError);
	}
	if (!failures.isEmpty()) {
		const QString message = failures.join(QStringLiteral(" | "));
		if (errorOut) {
			*errorOut = message;
		}
		tmbi::appLogError(QStringLiteral("store.session.reset"), message);
		return false;
	}
	tmbi::appLog(QStringLiteral("store.session.reset"), QStringLiteral("ok"));
	return true;
}

bool SessionStore::clearProductImage(const QString& sessionId, QString* errorOut)
{
	PackageSession* session = findSession(sessionId);
	if (!session) {
		if (errorOut) {
			*errorOut = QStringLiteral("Unknown session: %1").arg(sessionId);
		}
		return false;
	}
	if (!session->productImageStaged.isEmpty() && QFile::exists(session->productImageStaged)) {
		QFile::remove(session->productImageStaged);
	}
	session->productImageSource.clear();
	session->productImageStaged.clear();
	session->lastSupportJpg.clear();
	emit sessionsChanged();
	return true;
}

PackageSession* SessionStore::findSession(const QString& id)
{
	for (PackageSession& s : m_sessions) {
		if (s.id == id) {
			return &s;
		}
	}
	return nullptr;
}

const PackageSession* SessionStore::findSession(const QString& id) const
{
	for (const PackageSession& s : m_sessions) {
		if (s.id == id) {
			return &s;
		}
	}
	return nullptr;
}

bool SessionStore::isPluginReviewAllowed(const QString& id, QString* errorOut) const
{
	const PackageSession* session = findSession(id);
	if (!session) {
		if (errorOut) *errorOut = QStringLiteral("Unknown session_id: %1").arg(id);
		return false;
	}
	if (!session->sceneIdConfirmed) {
		if (errorOut) *errorOut = QStringLiteral("scene_id_confirmation_required");
		return false;
	}
	return true;
}

bool SessionStore::applyAssetEdits(const QString& sessionId,
								   qint64 baseRevision,
								   const QString& relativePath,
								   const QString& contentType,
								   const QStringList& categories,
								   const QStringList& compatibilities,
								   const QString& compatibilityBase,
								   qint64* newRevisionOut,
								   QString* errorOut)
{
	AssetEditPatch patch;
	patch.hasContentType = true;
	patch.contentType = contentType;
	patch.hasCategories = true;
	patch.categories = categories;
	patch.hasCompatibilities = true;
	patch.compatibilities = compatibilities;
	patch.hasCompatibilityBase = true;
	patch.compatibilityBase = compatibilityBase;
	return applyAssetPatches(sessionId,
							 baseRevision,
							 QStringList{relativePath},
							 patch,
							 newRevisionOut,
							 errorOut,
							 QString());
}

bool SessionStore::applyAssetPatches(const QString& sessionId,
									 qint64 baseRevision,
									 const QStringList& relativePaths,
									 const AssetEditPatch& patch,
									 qint64* newRevisionOut,
									 QString* errorOut,
									 const QString& telemetryContext)
{
	tmbi::appLog(QStringLiteral("store.applyAssetPatches.begin"),
				 QStringLiteral("%1 session=%2 base_rev=%3 paths=%4 fields=%5%6%7%8")
					 .arg(telemetryContext)
					 .arg(sessionId)
					 .arg(baseRevision)
					 .arg(relativePaths.size())
					 .arg(patch.hasContentType ? QStringLiteral("ct ") : QString())
					 .arg(patch.hasCategories ? QStringLiteral("cat ") : QString())
					 .arg(patch.hasCompatibilities ? QStringLiteral("comp ") : QString())
					 .arg(patch.hasCompatibilityBase ? QStringLiteral("base") : QString()));
	PackageSession* session = findSession(sessionId);
	if (!session) {
		if (errorOut) {
			*errorOut = QStringLiteral("Unknown session_id: %1").arg(sessionId);
		}
		tmbi::appLogWarn(QStringLiteral("store.applyAssetPatches"),
						 telemetryContext + QStringLiteral(" validation=failed reason=unknown_session"));
		return false;
	}
	if (relativePaths.isEmpty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("save_edits requires at least one path");
		}
		return false;
	}
	if (patch.isEmpty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("save_edits patch is empty");
		}
		return false;
	}
	if (baseRevision != session->draft.revision()) {
		if (errorOut) {
			*errorOut = QStringLiteral("stale_revision");
		}
		if (newRevisionOut) {
			*newRevisionOut = session->draft.revision();
		}
		tmbi::appLogWarn(QStringLiteral("store.applyAssetPatches"),
						 telemetryContext + QStringLiteral(" validation=failed reason=stale_revision base=%1 current=%2")
							 .arg(baseRevision)
							 .arg(session->draft.revision()));
		return false;
	}
	if (!session->sceneIdConfirmed) {
		if (errorOut) *errorOut = QStringLiteral("scene_id_confirmation_required");
		return false;
	}
	QString categoryError;
	if ((patch.hasCategories && !tmbi::validateCategoryPaths(patch.categories, &categoryError))
		|| !tmbi::validateCategoryPaths(patch.categoriesAdd, &categoryError)) {
		if (errorOut) *errorOut = categoryError;
		return false;
	}

	QVector<tmbi::AssetDraft*> targets;
	targets.reserve(relativePaths.size());
	for (const QString& relativePath : relativePaths) {
		tmbi::AssetDraft* target = nullptr;
		for (tmbi::AssetDraft& asset : session->draft.assets()) {
			if (asset.relativePath == relativePath) {
				target = &asset;
				break;
			}
		}
		if (!target) {
			if (errorOut) {
				*errorOut = QStringLiteral("Unknown asset: %1").arg(relativePath);
			}
			tmbi::appLogWarn(QStringLiteral("store.applyAssetPatches"),
							 telemetryContext + QStringLiteral(" validation=failed reason=unknown_asset asset_id=%1")
								 .arg(tmbi::telemetryStableId(QStringLiteral("asset"), relativePath)));
			return false;
		}
		targets.append(target);
	}
	for (tmbi::AssetDraft* target : targets) {
		QStringList resultingCategories = patch.hasCategories ? patch.categories : target->categories;
		if (!patch.hasCategories) {
			for (const QString& removed : patch.categoriesRemove) {
				resultingCategories.removeAll(removed);
			}
			for (const QString& added : patch.categoriesAdd) {
				if (!resultingCategories.contains(added)) resultingCategories.append(added);
			}
		}
		if (!tmbi::validateCategoryPaths(resultingCategories, &categoryError)) {
			if (errorOut) {
				*errorOut = QStringLiteral("%1: %2").arg(target->relativePath, categoryError);
			}
			return false;
		}
	}

	for (tmbi::AssetDraft* target : targets) {
		if (patch.hasContentType) {
			target->contentType = patch.contentType.trimmed();
		}
		if (patch.hasCategories) {
			target->categories = patch.categories;
		} else if (!patch.categoriesAdd.isEmpty() || !patch.categoriesRemove.isEmpty()) {
			QStringList cats = target->categories;
			for (const QString& r : patch.categoriesRemove) {
				cats.removeAll(r);
			}
			for (const QString& a : patch.categoriesAdd) {
				if (!cats.contains(a)) {
					cats.append(a);
				}
			}
			target->categories = cats;
		}
		if (patch.hasCompatibilities) {
			target->compatibilities = patch.compatibilities;
		} else if (!patch.compatibilitiesAdd.isEmpty() || !patch.compatibilitiesRemove.isEmpty()) {
			QStringList comps = target->compatibilities;
			for (const QString& r : patch.compatibilitiesRemove) {
				comps.removeAll(r);
			}
			for (const QString& a : patch.compatibilitiesAdd) {
				if (!comps.contains(a)) {
					comps.append(a);
				}
			}
			target->compatibilities = comps;
		}
		if (patch.hasCompatibilityBase) {
			target->compatibilityBase = patch.compatibilityBase.trimmed();
		}
		if (patch.hasCompatibilityExplicitNone) {
			target->compatibilityExplicitNone = patch.compatibilityExplicitNone;
			if (patch.compatibilityExplicitNone) {
				target->compatibilityBase.clear();
				target->compatibilityExplicitNoneSceneIds.clear();
				for (const auto& node : target->sceneNodes) {
					if (node.externalDsf && (node.contextRootState == QLatin1String("proposed")
						|| node.contextRootState == QLatin1String("review"))) {
						target->compatibilityExplicitNoneSceneIds.append(node.url);
					}
				}
			} else {
				target->compatibilityExplicitNoneSceneIds.clear();
			}
		}
	}

	session->draft.setRevision(session->draft.revision() + 1);
	// Edits after a submit invalidate the reviewed gate until re-submit.
	session->reviewSubmitted = false;
	session->submittedRevision = 0;
	if (session->status == QStringLiteral("extracted") || session->status == QStringLiteral("packaged")
		|| session->status == QStringLiteral("reviewed")
		|| session->status == QStringLiteral("support_written")) {
		session->status = QStringLiteral("in_review");
	}
	if (newRevisionOut) {
		*newRevisionOut = session->draft.revision();
	}
	tmbi::appLog(QStringLiteral("store.applyAssetPatches.ok"),
				 QStringLiteral("%1 session=%2 paths=%3 new_rev=%4 status=%5 persistence=authoritative_memory_draft")
					 .arg(telemetryContext)
					 .arg(sessionId)
					 .arg(targets.size())
					 .arg(session->draft.revision())
					 .arg(session->status));
	tmbi::appLog(QStringLiteral("sessionsChanged.emit"),
				 QStringLiteral("reason=applyAssetPatches session=%1 rev=%2")
					 .arg(sessionId)
					 .arg(session->draft.revision()));
	emit sessionsChanged();
	tmbi::appLog(QStringLiteral("store.applyAssetPatches.afterEmit"),
				 QStringLiteral("session=%1").arg(sessionId));
	return true;
}

bool SessionStore::submitReview(const QString& sessionId,
								qint64 baseRevision,
								qint64* submittedRevisionOut,
								QString* errorOut)
{
	tmbi::appLog(QStringLiteral("store.submitReview.begin"),
				 QStringLiteral("session=%1 base_rev=%2").arg(sessionId).arg(baseRevision));
	PackageSession* session = findSession(sessionId);
	if (!session) {
		if (errorOut) {
			*errorOut = QStringLiteral("Unknown session_id: %1").arg(sessionId);
		}
		tmbi::appLogWarn(QStringLiteral("store.submitReview"),
						 QStringLiteral("unknown session_id=%1").arg(sessionId));
		return false;
	}
	if (!session->sceneIdConfirmed) {
		if (errorOut) *errorOut = QStringLiteral("scene_id_confirmation_required");
		return false;
	}
	if (baseRevision != session->draft.revision()) {
		if (errorOut) {
			*errorOut = QStringLiteral("stale_revision");
		}
		if (submittedRevisionOut) {
			*submittedRevisionOut = session->draft.revision();
		}
		tmbi::appLogWarn(QStringLiteral("store.submitReview"),
						 QStringLiteral("stale_revision base=%1 current=%2")
							 .arg(baseRevision)
							 .arg(session->draft.revision()));
		return false;
	}

	session->submittedRevision = baseRevision;
	session->reviewSubmitted = true;
	session->status = QStringLiteral("reviewed");
	if (submittedRevisionOut) {
		*submittedRevisionOut = session->submittedRevision;
	}
	tmbi::appLog(QStringLiteral("store.submitReview.ok"),
				 QStringLiteral("session=%1 submitted_rev=%2 status=reviewed")
					 .arg(sessionId)
					 .arg(session->submittedRevision));
	tmbi::appLog(QStringLiteral("sessionsChanged.emit"),
				 QStringLiteral("reason=submitReview session=%1 rev=%2")
					 .arg(sessionId)
					 .arg(session->submittedRevision));
	emit sessionsChanged();
	return true;
}

bool SessionStore::canBuildPackage(const QString& sessionId) const
{
	const PackageSession* session = findSession(sessionId);
	if (!session) {
		return false;
	}
	if (session->status == QLatin1String("awaiting_scene_id")) {
		return false;
	}
	return !session->draft.assets().isEmpty();
}
