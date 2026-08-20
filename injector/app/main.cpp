#include "MainWindow.h"
#include "AppLog.h"
#include "ContextRootInference.h"
#include "RulePackLoader.h"
#include "SessionStore.h"
#include "VendorCatalog.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QLockFile>
#include <QMessageBox>
#include <QStandardPaths>
#include <cstdio>

static bool loadPackIntoStore(SessionStore* store, QString* errorOut)
{
	const QString packDir = tmbi::defaultRulePackDir();
	const tmbi::RulePackLoadResult loaded = tmbi::loadRulePack(packDir);
	if (!loaded.ok) {
		if (errorOut) {
			*errorOut = QStringLiteral("Failed to load inference rule pack from:\n%1\n\n%2")
							.arg(packDir, loaded.error);
		}
		return false;
	}
	store->setRulePack(loaded.pack);
	for (const QString& warning : loaded.pack.warnings) {
		std::fprintf(stderr, "rule pack warning: %s\n", qPrintable(warning));
	}
	return true;
}

static QString argValue(int argc, char* argv[], const char* key)
{
	const QString want = QString::fromLatin1(key);
	for (int i = 1; i < argc; ++i) {
		const QString a = QString::fromLocal8Bit(argv[i]);
		if (a == want && i + 1 < argc) {
			return QString::fromLocal8Bit(argv[i + 1]);
		}
		if (a.startsWith(want + QLatin1Char('='))) {
			return a.mid(want.size() + 1);
		}
	}
	return {};
}

int main(int argc, char* argv[])
{
	// Headless smoke:
	//   TurboMetaBotInjector.exe --ingest-zip path\to\file.zip [--vendor IM] [--sku 117187]
	//     [--product-name "..."] [--artists "..."] [--product-image path|url]
	//     [--build-package] [--gzip-assets]
	for (int i = 1; i < argc; ++i) {
		if (QString::fromLocal8Bit(argv[i]) == QLatin1String("--ingest-zip") && i + 1 < argc) {
			QCoreApplication app(argc, argv);
			QCoreApplication::setApplicationName(QStringLiteral("TurboMetaBot Injector"));
			QCoreApplication::setOrganizationName(QStringLiteral("TurboMetaBot"));
			tmbi::appLogInit();
			SessionStore store;
			QString error;
			if (!loadPackIntoStore(&store, &error)) {
				std::fprintf(stderr, "%s\n", qPrintable(error));
				return 1;
			}
			tmbi::VendorCatalog vendors;
			if (!tmbi::loadVendorCatalog(tmbi::defaultVendorsPath(), &vendors, &error)) {
				std::fprintf(stderr, "%s\n", qPrintable(error));
				return 1;
			}
			std::printf("rule_pack=%s %s (schema %d) from %s\n",
						qPrintable(store.rulePack().packId),
						qPrintable(store.rulePack().packVersion),
						store.rulePack().schemaVersion,
						qPrintable(store.rulePack().packDir));

			const QString zipPath = QString::fromLocal8Bit(argv[i + 1]);
			tmbi::ProductIdentityInput identity;
			identity.vendorCode = argValue(argc, argv, "--vendor").trimmed().toUpper();
			identity.sku = argValue(argc, argv, "--sku").trimmed();
			identity.productName = argValue(argc, argv, "--product-name").trimmed();
			identity.artists = tmbi::parseArtistsList(argValue(argc, argv, "--artists"));

			const tmbi::DimZipNameParts parsed = tmbi::parseDimZipFileName(zipPath, vendors);
			if (parsed.ok) {
				if (identity.vendorCode.isEmpty()) {
					identity.vendorCode = parsed.vendorCode;
				}
				if (identity.sku.isEmpty()) {
					identity.sku = parsed.sku8;
				}
				if (identity.productName.isEmpty()) {
					identity.productName = parsed.productName;
				}
			}
			if (identity.vendorCode.isEmpty()) {
				identity.vendorCode = QStringLiteral("FREE");
			}
			if (identity.sku.isEmpty()) {
				std::fprintf(stderr, "SKU required: pass --sku <id> or use a DIM-named zip\n");
				return 1;
			}
			if (identity.productName.isEmpty()) {
				std::fprintf(stderr,
							 "Product name required: pass --product-name \"...\" or use a DIM-named zip\n");
				return 1;
			}
			const tmbi::VendorEntry* vendor = vendors.findByCode(identity.vendorCode);
			if (!vendor) {
				std::fprintf(stderr, "unknown --vendor code: %s\n", qPrintable(identity.vendorCode));
				return 1;
			}
			identity.storeId = vendor->storeId;

			SessionStore::IngestOptions ingestOptions;
			ingestOptions.interactiveSceneIdGate = true;
			const QString sessionId = store.ingestZip(zipPath, identity, &error, ingestOptions);
			if (sessionId.isEmpty()) {
				std::fprintf(stderr, "ingest failed: %s\n", qPrintable(error));
				return 1;
			}
			const PackageSession* session = store.findSession(sessionId);
			if (session && session->status == QLatin1String("awaiting_scene_id")) {
				const QStringList reviewReasons = tmbi::headlessContextReviewReasons(session->draft);
				if (!reviewReasons.isEmpty()) {
					std::fprintf(stderr, "review_required: context mappings were not auto-accepted\n");
					for (const QString& reason : reviewReasons) {
						std::fprintf(stderr, "  %s\n", qPrintable(reason));
					}
					return 2;
				}
				QHash<QString, QString> owners;
				for (const auto& asset : session->draft.assets()) {
					if (!asset.compatibilityBase.trimmed().isEmpty()) {
						owners.insert(asset.compatibilityBase.trimmed(), asset.relativePath);
					}
				}
				if (!store.continueAfterSceneIdGate(sessionId,
						session->draft.objectCompatibilities(), owners, {}, &error)) {
					std::fprintf(stderr, "scene-id confirmation failed: %s\n", qPrintable(error));
					return 1;
				}
				session = store.findSession(sessionId);
				std::printf("context_mappings=auto_confirmed_unambiguous\n");
			}
			std::printf("session=%s assets=%d product=%s store=%s token=%s artists=%s\ncontent_root=%s\n",
						qPrintable(sessionId),
						session ? int(session->draft.assets().size()) : 0,
						session ? qPrintable(session->draft.productName()) : "",
						session ? qPrintable(session->draft.storeId()) : "",
						session ? qPrintable(session->draft.productToken()) : "",
						session ? qPrintable(session->draft.artists().join(QLatin1Char(','))) : "",
						session ? qPrintable(session->draft.contentRoot()) : "");
			if (session) {
				std::printf("inventory_excluded=%d\n", session->excludedAtInventory);
				std::printf(
					"features: duf_parsed=%d duf_gzip=%d duf_failed=%d support_hits=%d "
					"support=%d manifest=%d supplement=%d\n",
					session->dufParsed,
					session->dufGzip,
					session->dufFailed,
					session->supportAssetHits,
					session->packageHints.hasSupport ? 1 : 0,
					session->packageHints.hasManifest ? 1 : 0,
					session->packageHints.hasSupplement ? 1 : 0);
				std::printf("inference: content_types=%d bases=%d siblings=%d object_compats=%d "
							"conflicts=%d revision=%lld\n",
							session->contentTypesSet,
							session->basesMinted,
							session->siblingAssigns,
							session->objectCompats,
							session->conflictsRecorded,
							static_cast<long long>(session->draft.revision()));
				for (const tmbi::AssetDraft& a : session->draft.assets()) {
					if (!a.contentType.isEmpty()) {
						std::printf("  %s\n    type=%s conf=%s base=%s cats=%s compat=%s\n",
									qPrintable(a.relativePath),
									qPrintable(a.contentType),
									qPrintable(tmbi::confidenceLabel(a.confidence)),
									qPrintable(a.compatibilityBase),
									qPrintable(a.categories.join(QLatin1Char(','))),
									qPrintable(a.compatibilities.join(QLatin1Char(','))));
					} else {
						std::printf("  %s\n    (no content_type)\n", qPrintable(a.relativePath));
					}
					if (!a.provenance.isEmpty()) {
						std::printf("    prov=%s\n", qPrintable(a.provenance.join(QLatin1Char(','))));
					}
					if (!a.conflicts.isEmpty()) {
						std::printf("    conflicts=%s\n",
									qPrintable(a.conflicts.join(QStringLiteral(" | "))));
					}
				}
				for (const tmbi::ObjectCompatibilityDraft& o :
					 session->draft.objectCompatibilities()) {
					std::printf("  object_compat value=%s ref=%s conf=%s review=%d\n",
								qPrintable(o.value),
								qPrintable(o.ref),
								qPrintable(tmbi::confidenceLabel(o.confidence)),
								o.needsReview ? 1 : 0);
				}
			}

			bool doBuild = false;
			for (int j = 1; j < argc; ++j) {
				if (QString::fromLocal8Bit(argv[j]) == QLatin1String("--build-package")) {
					doBuild = true;
					break;
				}
			}
			const QString productImageArg = argValue(argc, argv, "--product-image").trimmed();
			if (!productImageArg.isEmpty()) {
				if (!store.setProductImage(sessionId, productImageArg, &error)) {
					std::fprintf(stderr, "product image failed: %s\n", qPrintable(error));
					return 1;
				}
				const PackageSession* withImg = store.findSession(sessionId);
				std::printf("product_image=%s\n",
							withImg ? qPrintable(withImg->productImageStaged) : "");
			}
			if (doBuild) {
				bool gzipAssets = false;
				for (int j = 1; j < argc; ++j) {
					if (QString::fromLocal8Bit(argv[j]) == QLatin1String("--gzip-assets")) {
						gzipAssets = true;
						break;
					}
				}
				const QString dsxOut = store.buildPackage(sessionId, gzipAssets, &error);
				if (dsxOut.isEmpty()) {
					std::fprintf(stderr, "build failed: %s\n", qPrintable(error));
					return 1;
				}
				const PackageSession* packed = store.findSession(sessionId);
				std::printf(
					"support_dsx=%s\nsupport_dsa=%s\nsupport_jpg=%s\npackage_root=%s\n"
					"zip=%s\ngzipped=%d\nglobal_id=%s\n",
					qPrintable(dsxOut),
					packed ? qPrintable(packed->lastSupportDsa) : "",
					packed ? qPrintable(packed->lastSupportJpg) : "",
					packed ? qPrintable(packed->lastPackageRoot) : "",
					packed ? qPrintable(packed->lastPackageZip) : "",
					packed ? packed->lastGzippedCount : 0,
					packed ? qPrintable(packed->draft.globalId()) : "");
			}
			return 0;
		}
	}

	QApplication app(argc, argv);
	QApplication::setApplicationName(QStringLiteral("TurboMetaBot Injector"));
	QApplication::setOrganizationName(QStringLiteral("TurboMetaBot"));
	QApplication::setApplicationVersion(QStringLiteral("0.0.1"));

	tmbi::appLogInit();

	// Windows named pipes permit multiple server instances with the same name.
	// Without a process-level guard, Review can connect to an arbitrary empty
	// Injector while another instance owns the package draft (TMBI-171).
	const QString lockPath = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
		.filePath(QStringLiteral("TurboMetaBotInjector-gui.lock"));
	QLockFile instanceLock(lockPath);
	instanceLock.setStaleLockTime(5000);
	if (!instanceLock.tryLock(0)) {
		qint64 pid = 0;
		QString host;
		QString application;
		instanceLock.getLockInfo(&pid, &host, &application);
		const QString detail = pid > 0
			? QStringLiteral("The existing Injector process is PID %1.").arg(pid)
			: QStringLiteral("The existing Injector process owns the session server.");
		tmbi::appLogWarn(QStringLiteral("app.single_instance.reject"),
			QStringLiteral("lock=%1 pid=%2 host=%3 app=%4")
				.arg(lockPath)
				.arg(pid)
				.arg(host, application));
		QMessageBox::information(
			nullptr,
			QStringLiteral("TurboMetaBot Injector is already running"),
			QStringLiteral("Only one Injector window can own package sessions at a time.\n\n%1\n\n"
				"Use the existing Injector window, then press Refresh sessions in Review.")
				.arg(detail));
		return 0;
	}

	MainWindow window;
	window.show();
	tmbi::appLog(QStringLiteral("ui.mainWindow.shown"));
	return app.exec();
}
