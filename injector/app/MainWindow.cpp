#include "MainWindow.h"

#include "AppLog.h"
#include "ContextRootInference.h"
#include "InferenceEngine.h"
#include "ProductImage.h"
#include "RulePackLoader.h"
#include "RuleViewerDialog.h"
#include "SceneIdEditorDialog.h"
#include "SessionServer.h"
#include "SessionStore.h"
#include "VendorCatalog.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QDesktopServices>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QPixmap>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

namespace {

QSettings intakeSettings()
{
	const QString path =
		QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
		+ QStringLiteral("/TurboMetaBot/Injector/intake.ini");
	return QSettings(path, QSettings::IniFormat);
}

} // namespace

MainWindow::MainWindow(QWidget* parent)
	: QMainWindow(parent)
{
	setWindowTitle(QStringLiteral("TurboMetaBot Injector"));
	resize(720, 520);
	setAcceptDrops(true);

	auto* central = new QWidget(this);
	auto* layout = new QVBoxLayout(central);

	m_statusLabel = new QLabel(central);
	m_statusLabel->setWordWrap(true);
	layout->addWidget(m_statusLabel);

	m_clientsLabel = new QLabel(central);
	layout->addWidget(m_clientsLabel);

	m_packLabel = new QLabel(central);
	m_packLabel->setWordWrap(true);
	layout->addWidget(m_packLabel);

	auto* identityForm = new QFormLayout();
	m_vendorCombo = new QComboBox(central);
	m_vendorCombo->setToolTip(
		QStringLiteral("CDDS vendor prefix → Support StoreID.\n"
					   "DIM zip names: <CODE><8-digit SKU>-<2-digit index>_<Product Name>.zip"));
	identityForm->addRow(QStringLiteral("Vendor"), m_vendorCombo);

	m_skuEdit = new QLineEdit(central);
	m_skuEdit->setPlaceholderText(QStringLiteral("SKU / Product ID (e.g. 117187 or 000117187)"));
	m_skuEdit->setClearButtonEnabled(true);
	auto* skuRow = new QWidget(central);
	auto* skuLayout = new QHBoxLayout(skuRow);
	skuLayout->setContentsMargins(0, 0, 0, 0);
	skuLayout->addWidget(m_skuEdit, 1);
	m_generateSkuButton = new QPushButton(QStringLiteral("Generate"), skuRow);
	m_generateSkuButton->setToolTip(
		QStringLiteral("Fill an 8-digit SKU when the package has no store Product ID.\n"
					   "This is an operator-generated id — not a DAZ store SKU."));
	connect(m_generateSkuButton, &QPushButton::clicked, this, &MainWindow::onGenerateSkuClicked);
	skuLayout->addWidget(m_generateSkuButton);
	identityForm->addRow(QStringLiteral("SKU / Product ID"), skuRow);

	m_productNameEdit = new QLineEdit(central);
	m_productNameEdit->setPlaceholderText(
		QStringLiteral("Product name (e.g. BW Active Wear Outfit For Genesis 9 Feminine)"));
	m_productNameEdit->setClearButtonEnabled(true);
	identityForm->addRow(QStringLiteral("Product name"), m_productNameEdit);

	m_artistsEdit = new QLineEdit(central);
	m_artistsEdit->setPlaceholderText(
		QStringLiteral("Artists (comma-separated; blank → seed from DUF author)"));
	m_artistsEdit->setClearButtonEnabled(true);
	m_artistsEdit->setToolTip(
		QStringLiteral("Support <Artists>/<Artist>. Leave blank to use "
					   "asset_info.contributor.author from ingested DUFs."));
	identityForm->addRow(QStringLiteral("Artists"), m_artistsEdit);

	auto* imageRow = new QWidget(central);
	auto* imageLayout = new QHBoxLayout(imageRow);
	imageLayout->setContentsMargins(0, 0, 0, 0);
	m_productImageEdit = new QLineEdit(imageRow);
	m_productImageEdit->setPlaceholderText(
		QStringLiteral("Local path or https://… (optional for end user)"));
	m_productImageEdit->setClearButtonEnabled(true);
	m_productImageEdit->setToolTip(
		QStringLiteral("Product card image → Content/Runtime/Support/<stem>.jpg\n"
					   "Normalized to 380×494 (10:13) with black letterbox bars.\n"
					   "Browse, paste a URL, or drag-and-drop an image.\n"
					   "Last-run path/URL is restored on launch — press Apply to load."));
	connect(m_productImageEdit, &QLineEdit::returnPressed, this, &MainWindow::onApplyProductImage);
	imageLayout->addWidget(m_productImageEdit, 1);
	m_browseImageButton = new QPushButton(QStringLiteral("Browse…"), imageRow);
	connect(m_browseImageButton, &QPushButton::clicked, this, &MainWindow::onBrowseProductImage);
	imageLayout->addWidget(m_browseImageButton);
	m_applyImageButton = new QPushButton(QStringLiteral("Apply"), imageRow);
	connect(m_applyImageButton, &QPushButton::clicked, this, &MainWindow::onApplyProductImage);
	imageLayout->addWidget(m_applyImageButton);
	m_clearImageButton = new QPushButton(QStringLiteral("Clear"), imageRow);
	connect(m_clearImageButton, &QPushButton::clicked, this, &MainWindow::onClearProductImage);
	imageLayout->addWidget(m_clearImageButton);
	identityForm->addRow(QStringLiteral("Product image"), imageRow);

	m_productImagePreview = new QLabel(central);
	m_productImagePreview->setFixedSize(114, 148);
	m_productImagePreview->setAlignment(Qt::AlignCenter);
	m_productImagePreview->setStyleSheet(QStringLiteral("background: #000; border: 1px solid #666;"));
	m_productImagePreview->setToolTip(QStringLiteral("Preview (letterboxed 10:13)"));
	m_productImagePreview->setText(QStringLiteral("no image"));
	identityForm->addRow(QString(), m_productImagePreview);

	layout->addLayout(identityForm);

	m_openZipButton = new QPushButton(QStringLiteral("Open vendor zip…"), central);
	m_openZipButton->setToolTip(
		QStringLiteral("Set vendor, SKU, and product name first (DIM-named zips auto-fill).\n"
					   "You can also drag and drop .zip files onto this window."));
	connect(m_openZipButton, &QPushButton::clicked, this, &MainWindow::onOpenZipClicked);
	layout->addWidget(m_openZipButton);

	m_openLogsButton = new QPushButton(QStringLiteral("Open diagnostic logs"), central);
	m_openLogsButton->setToolTip(
		QStringLiteral("Open the bounded local log folder used by the app and review plugin"));
	connect(m_openLogsButton, &QPushButton::clicked, this, []() {
		const QString dir = tmbi::appLogDirectory();
		if (!dir.isEmpty()) {
			QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
		}
	});
	layout->addWidget(m_openLogsButton);

	m_sessionSummary = new QLabel(QStringLiteral("No package session yet."), central);
	m_sessionSummary->setWordWrap(true);
	layout->addWidget(m_sessionSummary);

	m_assetList = new QListWidget(central);
	layout->addWidget(m_assetList, 1);

	m_gzipAssetsCheck = new QCheckBox(
		QStringLiteral("Gzip uncompressed DUF/DSF before packaging"), central);
	m_gzipAssetsCheck->setChecked(true);
	m_gzipAssetsCheck->setToolTip(
		QStringLiteral("In the staged Content tree only: compress plain-text .duf/.dsf "
					   "(those containing file_version). Already-gzipped files are left alone. "
					   "Does not modify the extracted working copy."));
	layout->addWidget(m_gzipAssetsCheck);

	m_buildButton = new QPushButton(QStringLiteral("Build DIM package"), central);
	m_buildButton->setEnabled(false);
	m_buildButton->setToolTip(
		QStringLiteral("Stages Content + Support + Manifest/Supplement and writes a DIM zip.\n"
					   "Do not install into live DIM/CMS until acceptance testing (TMBI-68)."));
	connect(m_buildButton, &QPushButton::clicked, this, &MainWindow::onBuildClicked);
	layout->addWidget(m_buildButton);

	auto* rulesButton = new QPushButton(QStringLiteral("Rules Viewer"), central);
	rulesButton->setToolTip(
		QStringLiteral("Open a read-only viewer of the loaded inference rule pack "
					   "(pipeline stages and per-stage YAML roots)."));
	connect(rulesButton, &QPushButton::clicked, this, &MainWindow::onRulesViewerClicked);
	layout->addWidget(rulesButton);

	setCentralWidget(central);

	m_store = new SessionStore(this);
	m_server = new SessionServer(m_store, this);
	connect(m_server, &SessionServer::statusChanged, this, &MainWindow::refreshStatus);
	connect(m_server, &SessionServer::clientCountChanged, this, &MainWindow::refreshStatus);
	connect(m_store, &SessionStore::sessionsChanged, this, &MainWindow::refreshSessionList);

	QString vendorErr;
	if (!tmbi::loadVendorCatalog(tmbi::defaultVendorsPath(), &m_vendors, &vendorErr)) {
		m_openZipButton->setEnabled(false);
		m_packLabel->setText(QStringLiteral("Vendor catalog load FAILED.\n%1").arg(vendorErr));
		QMessageBox::critical(
			this,
			QStringLiteral("Vendor catalog"),
			QStringLiteral("Could not load config/vendors.yaml.\n\n%1").arg(vendorErr));
	} else {
		QVector<tmbi::VendorEntry> display = m_vendors.vendors;
		std::sort(display.begin(),
				  display.end(),
				  [](const tmbi::VendorEntry& a, const tmbi::VendorEntry& b) {
					  return QString::compare(a.storeId, b.storeId, Qt::CaseInsensitive) < 0;
				  });
		for (const tmbi::VendorEntry& v : display) {
			m_vendorCombo->addItem(QStringLiteral("%1 (%2)").arg(v.storeId, v.code), v.code);
		}
		// Prefer Free as a safe default for stripped/test zips without DIM names.
		const int freeIdx = m_vendorCombo->findData(QStringLiteral("FREE"));
		if (freeIdx >= 0) {
			m_vendorCombo->setCurrentIndex(freeIdx);
		}
	}

	const QString packDir = tmbi::defaultRulePackDir();
	const tmbi::RulePackLoadResult loaded = tmbi::loadRulePack(packDir);
	if (!loaded.ok) {
		m_openZipButton->setEnabled(false);
		m_packLabel->setText(
			QStringLiteral("Rule pack load FAILED.\n%1\n\n%2").arg(packDir, loaded.error));
		QMessageBox::critical(
			this,
			QStringLiteral("Inference rule pack"),
			QStringLiteral("Could not load the inference rule pack.\n\nPath:\n%1\n\n%2\n\n"
						   "Copy injector/config/inference next to the exe (build-injector.bat "
						   "does this).")
				.arg(packDir, loaded.error));
	} else {
		m_store->setRulePack(loaded.pack);
		QString packText = QStringLiteral("Rule pack: %1 %2 (schema %3)\n%4")
							   .arg(loaded.pack.packId, loaded.pack.packVersion)
							   .arg(loaded.pack.schemaVersion)
							   .arg(loaded.pack.packDir);
		if (!loaded.pack.warnings.isEmpty()) {
			packText += QStringLiteral("\nWarnings:\n- ")
						+ loaded.pack.warnings.join(QStringLiteral("\n- "));
		}
		if (!m_vendors.isEmpty()) {
			packText += QStringLiteral("\nVendors: %1 entries from config/vendors.yaml")
							.arg(m_vendors.vendors.size());
		}
		m_packLabel->setText(packText);
	}

	// Prefill intake from last run (never auto-load zip; never auto-Apply image).
	restoreIntakeDefaults();
	connectIntakePersistence();

	if (!m_server->start()) {
		tmbi::appLogError(QStringLiteral("ui.server.start.fail"), m_server->lastError());
		QMessageBox::critical(
			this,
			QStringLiteral("Session server"),
			QStringLiteral("Could not start the named-pipe server.\n\n%1")
				.arg(m_server->lastError()));
	}

	refreshStatus();
	refreshSessionList();
	const QString logPath = tmbi::appLogPath();
	if (!logPath.isEmpty()) {
		m_packLabel->setText(m_packLabel->text()
							 + QStringLiteral("\n\nApp log: %1").arg(logPath));
	}
}

void MainWindow::refreshStatus()
{
	if (!m_server) {
		return;
	}

	m_statusLabel->setText(m_server->statusText());
	m_clientsLabel->setText(
		QStringLiteral("Connected plugin clients: %1").arg(m_server->clientCount()));
}

void MainWindow::refreshSessionList()
{
	tmbi::appLog(QStringLiteral("ui.refreshSessionList.begin"),
				 QStringLiteral("sessions=%1")
					 .arg(m_store ? m_store->sessions().size() : 0));
	m_assetList->clear();
	if (!m_store || m_store->sessions().isEmpty()) {
		m_sessionSummary->setText(QStringLiteral("No package session yet."));
		m_buildButton->setEnabled(false);
		tmbi::appLog(QStringLiteral("ui.refreshSessionList.done"), QStringLiteral("empty"));
		return;
	}

	const PackageSession& session = m_store->sessions().constLast();
	tmbi::appLog(QStringLiteral("ui.refreshSessionList.session"),
				 QStringLiteral("id=%1 assets=%2 rev=%3 status=%4 submitted=%5 submitted_rev=%6 can_build=%7")
					 .arg(session.id)
					 .arg(session.draft.assets().size())
					 .arg(session.draft.revision())
					 .arg(session.status)
					 .arg(session.reviewSubmitted ? 1 : 0)
					 .arg(session.submittedRevision)
					 .arg(m_store->canBuildPackage(session.id) ? 1 : 0));
	const bool canBuild = m_store->canBuildPackage(session.id);
	m_buildButton->setEnabled(canBuild);
	m_buildButton->setToolTip(
		canBuild
			? QStringLiteral("Writes Content/Runtime/Support .dsx (+ .dsa) from the current draft. No zip.")
			: QStringLiteral("Disabled until a zip is ingested and inference produces assets."));

	QString summary =
		QStringLiteral("Session %1 — %2 (%3 assets) [%4]\n%5\n")
			.arg(session.id, session.displayName, QString::number(session.draft.assets().size()),
				 session.status, session.sourceZip);
	summary += QStringLiteral("Identity: StoreID=%1  ProductToken=%2  GlobalID=%3\n")
				   .arg(session.draft.storeId(),
						session.draft.productToken(),
						session.draft.globalId());
	summary += QStringLiteral("Artists: %1\n")
				   .arg(session.draft.artists().isEmpty()
							? QStringLiteral("(none)")
							: session.draft.artists().join(QStringLiteral(", ")));
	if (!session.productImageStaged.isEmpty()) {
		summary += QStringLiteral("Product image: set (380×494) — %1\n")
					   .arg(session.productImageSource);
	} else {
		summary += QStringLiteral("Product image: missing (optional for end user)\n");
	}
	summary += QStringLiteral(
				   "Features: DUF parsed %1 (gzip %2, failed %3); Support asset hits %4; "
				   "Support=%5 Manifest=%6 Supplement=%7\n")
				   .arg(session.dufParsed)
				   .arg(session.dufGzip)
				   .arg(session.dufFailed)
				   .arg(session.supportAssetHits)
				   .arg(session.packageHints.hasSupport ? QStringLiteral("yes") : QStringLiteral("no"),
						session.packageHints.hasManifest ? QStringLiteral("yes") : QStringLiteral("no"),
						session.packageHints.hasSupplement ? QStringLiteral("yes")
														   : QStringLiteral("no"));
	summary += QStringLiteral(
				   "Inference: content_types %1, bases %2, siblings %3, object_compats %4, "
				   "conflicts %5, revision %6\n")
				   .arg(session.contentTypesSet)
				   .arg(session.basesMinted)
				   .arg(session.siblingAssigns)
				   .arg(session.objectCompats)
				   .arg(session.conflictsRecorded)
				   .arg(session.draft.revision());
	summary += QStringLiteral("Inventory exclusions applied: %1")
				   .arg(session.excludedAtInventory);
	if (session.reviewSubmitted
		&& session.submittedRevision == session.draft.revision()) {
		summary += QStringLiteral("\nReview: SUBMITTED (rev %1)")
					   .arg(session.submittedRevision);
	} else if (session.reviewSubmitted) {
		summary += QStringLiteral(
					   "\nReview: stale (submitted rev %1, draft rev %2)")
					   .arg(session.submittedRevision)
					   .arg(session.draft.revision());
	} else {
		summary += QStringLiteral(
			"\nReview: not submitted (optional — Build uses current draft)");
	}
	if (canBuild) {
		summary += QStringLiteral("\nBuild DIM package: enabled");
	}
	if (!session.lastPackageZip.isEmpty()) {
		summary += QStringLiteral("\nDIM zip: %1").arg(session.lastPackageZip);
	}
	if (!session.lastSupportDsx.isEmpty()) {
		summary += QStringLiteral("\nSupport DSX: %1").arg(session.lastSupportDsx);
	}
	if (!session.lastSupportDsa.isEmpty()) {
		summary += QStringLiteral("\nSupport DSA: %1").arg(session.lastSupportDsa);
	}
	if (!session.lastSupportJpg.isEmpty()) {
		summary += QStringLiteral("\nSupport JPG: %1").arg(session.lastSupportJpg);
	}
	if (!session.lastPackageRoot.isEmpty()) {
		summary += QStringLiteral("\nStage root: %1").arg(session.lastPackageRoot);
	}
	m_sessionSummary->setText(summary);

	if (!session.productImageStaged.isEmpty()) {
		updateProductImagePreview(session.productImageStaged);
		if (m_productImageEdit->text().trimmed().isEmpty() && !session.productImageSource.isEmpty()) {
			m_productImageEdit->setText(session.productImageSource);
		}
	}

	for (const tmbi::AssetDraft& asset : session.draft.assets()) {
		QString line = asset.relativePath;
		if (!asset.contentType.isEmpty()) {
			line += QStringLiteral("  [%1]").arg(asset.contentType);
		}
		if (!asset.compatibilityBase.isEmpty()) {
			line += QStringLiteral("  base=%1").arg(asset.compatibilityBase);
		}
		m_assetList->addItem(line);
	}
	tmbi::appLog(QStringLiteral("ui.refreshSessionList.done"),
				 QStringLiteral("rows=%1").arg(m_assetList->count()));
}

void MainWindow::applyParsedZipName(const QString& zipPath)
{
	const tmbi::DimZipNameParts parsed = tmbi::parseDimZipFileName(zipPath, m_vendors);
	if (!parsed.ok) {
		return;
	}
	const int idx = m_vendorCombo->findData(parsed.vendorCode);
	if (idx >= 0) {
		m_vendorCombo->setCurrentIndex(idx);
	}
	m_skuEdit->setText(parsed.sku8);
	if (!parsed.productName.isEmpty()) {
		m_productNameEdit->setText(parsed.productName);
	}
	if (parsed.packageIndex != 1) {
		QMessageBox::information(
			this,
			QStringLiteral("Multi-package product"),
			QStringLiteral("This zip is package index %1 of a multi-DIM product.\n"
						   "Multi-package authoring is out of scope for now — "
						   "identity was still filled from the filename.")
				.arg(parsed.packageIndex));
	}
}

void MainWindow::onGenerateSkuClicked()
{
	if (!m_skuEdit) {
		return;
	}
	m_skuEdit->setText(tmbi::generateRandomSku());
	m_skuEdit->setFocus();
	m_skuEdit->selectAll();
	tmbi::appLog(QStringLiteral("ui.sku.generate"),
				 QStringLiteral("sku=%1").arg(m_skuEdit->text()));
}

tmbi::ProductIdentityInput MainWindow::currentIdentity(QString* errorOut) const
{
	tmbi::ProductIdentityInput identity;
	const QString code = m_vendorCombo->currentData().toString();
	const tmbi::VendorEntry* vendor = m_vendors.findByCode(code);
	if (!vendor) {
		if (errorOut) {
			*errorOut = QStringLiteral("Select a vendor from the dropdown.");
		}
		return identity;
	}
	identity.vendorCode = vendor->code;
	identity.storeId = vendor->storeId;
	identity.sku = m_skuEdit->text().trimmed();
	if (identity.sku.isEmpty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Enter a SKU / Product ID.");
		}
		return {};
	}
	identity.productName = m_productNameEdit->text().trimmed();
	if (identity.productName.isEmpty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Enter a product name.");
		}
		return {};
	}
	identity.artists = tmbi::parseArtistsList(m_artistsEdit->text());
	return identity;
}

void MainWindow::onOpenZipClicked()
{
	const QString zipPath = QFileDialog::getOpenFileName(
		this,
		QStringLiteral("Open vendor zip"),
		QString(),
		QStringLiteral("Zip archives (*.zip);;All files (*.*)"));
	if (zipPath.isEmpty()) {
		return;
	}
	applyParsedZipName(zipPath);
	ingestZipPath(zipPath);
}

bool MainWindow::ingestZipPath(const QString& zipPath)
{
	if (!m_store || !m_store->hasRulePack()) {
		QMessageBox::warning(
			this,
			QStringLiteral("Cannot ingest"),
			QStringLiteral("Inference rule pack is not loaded."));
		return false;
	}

	applyParsedZipName(zipPath);

	QString idError;
	tmbi::ProductIdentityInput identity = currentIdentity(&idError);
	if (identity.storeId.isEmpty() || identity.sku.isEmpty() || identity.productName.isEmpty()) {
		QMessageBox::warning(
			this,
			QStringLiteral("Identity required"),
			idError.isEmpty()
				? QStringLiteral(
					  "Select a vendor and enter SKU / Product ID and product name before ingest.")
				: idError);
		return false;
	}

	QString error;
	SessionStore::IngestOptions opts;
	opts.interactiveSceneIdGate = true;
	const QString sessionId = m_store->ingestZip(zipPath, identity, &error, opts);
	if (sessionId.isEmpty()) {
		QMessageBox::warning(
			this,
			QStringLiteral("Extract failed"),
			error.isEmpty() ? QStringLiteral("Could not ingest zip.") : error);
		return false;
	}

	if (const PackageSession* session = m_store->findSession(sessionId)) {
		if (session->status == QLatin1String("awaiting_scene_id")) {
			SceneIdEditorDialog dlg(this);
			const tmbi::SceneIdBaseCandidates candidates =
				tmbi::sceneIdBaseCandidates(session->draft);
			const QSet<QString> internalRefs = tmbi::packageInternalDsfRefs(session->draft);
			if (dlg.loadProposals(session->draft.objectCompatibilities(),
								  candidates.bases,
								  session->draft.productName(),
								  session->draft.assets(),
								  candidates.baseOwners,
								  candidates.loaderBases,
								  internalRefs)) {
				if (dlg.exec() != QDialog::Accepted) {
					// Cancel is distinct from confirming an empty set. Discard this
					// unpublished session so repeated Cancel/retry does not retain its
					// draft, feature evidence, or temporary extraction tree.
					QString cleanupError;
					if (!m_store->removeSession(sessionId, &cleanupError)) {
						tmbi::appLogError(QStringLiteral("ui.ingest.cancel.cleanup"), cleanupError);
					}
					return false;
				}
			}
			QString gateError;
			if (!m_store->continueAfterSceneIdGate(sessionId,
												 dlg.confirmedPairs(),
												 dlg.confirmedBaseAssignments(),
											 dlg.explicitNoCompatibilitySceneIds(),
												 &gateError)) {
				QMessageBox::warning(
					this,
					QStringLiteral("Scene ID gate"),
					gateError.isEmpty() ? QStringLiteral("Could not finish inference.")
										: gateError);
				QString cleanupError;
				if (!m_store->removeSession(sessionId, &cleanupError)) {
					tmbi::appLogError(QStringLiteral("ui.ingest.gate.cleanup"), cleanupError);
				}
				return false;
			}
		}
	}
	// If the user left Artists blank, surface the DUF-seeded value for next emit.
	if (m_artistsEdit->text().trimmed().isEmpty()) {
		if (const PackageSession* session = m_store->findSession(sessionId)) {
			const QStringList artists = session->draft.artists();
			if (!artists.isEmpty()
				&& !(artists.size() == 1 && artists.first() == QLatin1String("Unknown"))) {
				m_artistsEdit->setText(artists.join(QStringLiteral(", ")));
			}
		}
	}
	// Apply product image from the field if set (path or URL).
	if (!m_productImageEdit->text().trimmed().isEmpty()) {
		QString imgErr;
		if (!applyProductImageToSession(sessionId, &imgErr)) {
			QMessageBox::warning(
				this,
				QStringLiteral("Product image"),
				imgErr.isEmpty() ? QStringLiteral("Could not apply product image.") : imgErr);
		}
	}
	return true;
}

QStringList MainWindow::zipPathsFromMime(const QMimeData* mime)
{
	QStringList zips;
	if (!mime || !mime->hasUrls()) {
		return zips;
	}
	for (const QUrl& url : mime->urls()) {
		if (!url.isLocalFile()) {
			continue;
		}
		const QString path = url.toLocalFile();
		if (QFileInfo(path).suffix().compare(QLatin1String("zip"), Qt::CaseInsensitive) == 0) {
			zips.append(path);
		}
	}
	return zips;
}

QStringList MainWindow::imagePathsFromMime(const QMimeData* mime)
{
	QStringList images;
	if (!mime || !mime->hasUrls()) {
		return images;
	}
	for (const QUrl& url : mime->urls()) {
		if (!url.isLocalFile()) {
			continue;
		}
		const QString path = url.toLocalFile();
		if (tmbi::isImageFileSuffix(QFileInfo(path).suffix())) {
			images.append(path);
		}
	}
	return images;
}

bool MainWindow::mimeHasProductImageDrop(const QMimeData* mime)
{
	return !zipPathsFromMime(mime).isEmpty() || !imagePathsFromMime(mime).isEmpty();
}

void MainWindow::updateProductImagePreview(const QString& stagedJpegPath)
{
	if (!m_productImagePreview) {
		return;
	}
	if (stagedJpegPath.isEmpty() || !QFileInfo::exists(stagedJpegPath)) {
		m_productImagePreview->clear();
		m_productImagePreview->setText(QStringLiteral("no image"));
		return;
	}
	const QPixmap px(stagedJpegPath);
	if (px.isNull()) {
		m_productImagePreview->setText(QStringLiteral("no image"));
		return;
	}
	m_productImagePreview->setPixmap(
		px.scaled(m_productImagePreview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

bool MainWindow::applyProductImageToSession(const QString& sessionId, QString* errorOut)
{
	if (!m_store) {
		if (errorOut) {
			*errorOut = QStringLiteral("No session store.");
		}
		return false;
	}
	const QString src = m_productImageEdit->text().trimmed();
	if (src.isEmpty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Enter a local image path or URL.");
		}
		return false;
	}
	QApplication::setOverrideCursor(Qt::WaitCursor);
	const bool ok = m_store->setProductImage(sessionId, src, errorOut);
	QApplication::restoreOverrideCursor();
	if (ok) {
		if (const PackageSession* s = m_store->findSession(sessionId)) {
			updateProductImagePreview(s->productImageStaged);
		}
	}
	return ok;
}

void MainWindow::onBrowseProductImage()
{
	const QString path = QFileDialog::getOpenFileName(
		this,
		QStringLiteral("Product image"),
		QString(),
		QStringLiteral("Images (*.jpg *.jpeg *.png *.bmp *.webp *.tif *.tiff);;All files (*.*)"));
	if (path.isEmpty()) {
		return;
	}
	m_productImageEdit->setText(path);
	onApplyProductImage();
}

void MainWindow::onClearProductImage()
{
	m_productImageEdit->clear();
	updateProductImagePreview(QString());
	if (m_store && !m_store->sessions().isEmpty()) {
		QString err;
		m_store->clearProductImage(m_store->sessions().constLast().id, &err);
	}
}

void MainWindow::onApplyProductImage()
{
	const QString src = m_productImageEdit->text().trimmed();
	if (src.isEmpty()) {
		onClearProductImage();
		return;
	}

	// Preview without a session: letterbox to a temp under the working root.
	if (!m_store || m_store->sessions().isEmpty()) {
		QImage img;
		QString err;
		QApplication::setOverrideCursor(Qt::WaitCursor);
		const bool loaded = tmbi::loadProductImageSource(src, &img, &err);
		QApplication::restoreOverrideCursor();
		if (!loaded) {
			QMessageBox::warning(this, QStringLiteral("Product image"), err);
			return;
		}
		const QImage boxed = tmbi::letterboxProductImage(img);
		m_productImagePreview->setPixmap(QPixmap::fromImage(boxed).scaled(
			m_productImagePreview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
		return;
	}

	QString err;
	if (!applyProductImageToSession(m_store->sessions().constLast().id, &err)) {
		QMessageBox::warning(
			this,
			QStringLiteral("Product image"),
			err.isEmpty() ? QStringLiteral("Could not apply product image.") : err);
	}
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event)
{
	if (mimeHasProductImageDrop(event->mimeData())) {
		event->acceptProposedAction();
	}
}

void MainWindow::dragMoveEvent(QDragMoveEvent* event)
{
	if (mimeHasProductImageDrop(event->mimeData())) {
		event->acceptProposedAction();
	}
}

void MainWindow::dropEvent(QDropEvent* event)
{
	const QStringList images = imagePathsFromMime(event->mimeData());
	const QStringList zips = zipPathsFromMime(event->mimeData());
	if (images.isEmpty() && zips.isEmpty()) {
		return;
	}
	if (m_dropProcessing) {
		event->ignore();
		QTimer::singleShot(0, this, [this]() {
			QMessageBox::information(
				this,
				QStringLiteral("Drop busy"),
				QStringLiteral("A dropped package is already being processed. "
							   "Wait for its review workflow to finish, then drop the next package."));
		});
		return;
	}

	// Own copies of every path before releasing the native OLE data object.
	// No extraction, image work, or modal UI may run inside this callback.
	m_dropProcessing = true;
	event->acceptProposedAction();
	tmbi::appLog(QStringLiteral("ui.drop.accepted"),
				 QStringLiteral("images=%1 zips=%2").arg(images.size()).arg(zips.size()));
	QTimer::singleShot(0, this, [this, images, zips]() {
		tmbi::appLog(QStringLiteral("ui.drop.process.begin"),
					 QStringLiteral("images=%1 zips=%2").arg(images.size()).arg(zips.size()));
		processDroppedPaths(images, zips);
		m_dropProcessing = false;
		tmbi::appLog(QStringLiteral("ui.drop.process.done"));
	});
	tmbi::appLog(QStringLiteral("ui.drop.return"));
}

void MainWindow::processDroppedPaths(const QStringList& images, const QStringList& zips)
{
	if (!images.isEmpty()) {
		m_productImageEdit->setText(images.first());
		onApplyProductImage();
	}

	if (zips.isEmpty()) {
		return;
	}

	int ok = 0;
	QStringList failures;
	for (const QString& path : zips) {
		if (ingestZipPath(path)) {
			++ok;
		} else {
			failures.append(QFileInfo(path).fileName());
		}
	}
	if (zips.size() > 1 && !failures.isEmpty()) {
		QMessageBox::warning(
			this,
			QStringLiteral("Drop ingest"),
			QStringLiteral("Ingested %1 of %2 zip(s).\nFailed:\n- %3")
				.arg(ok)
				.arg(zips.size())
				.arg(failures.join(QStringLiteral("\n- "))));
	}
}

void MainWindow::onBuildClicked()
{
	if (!m_store || m_store->sessions().isEmpty()) {
		return;
	}
	const PackageSession& current = m_store->sessions().constLast();
	const QString sessionId = current.id;
	if (!m_store->canBuildPackage(sessionId)) {
		tmbi::appLogWarn(QStringLiteral("ui.build.blocked"),
						 QStringLiteral("session=%1 — no draft assets").arg(sessionId));
		QMessageBox::warning(
			this,
			QStringLiteral("Build blocked"),
			QStringLiteral("No inferred draft assets yet.\n\nOpen a vendor zip first."));
		return;
	}

	// Re-apply image field if the user typed a path after ingest without clicking Apply.
	if (!m_productImageEdit->text().trimmed().isEmpty()
		&& current.productImageStaged.isEmpty()) {
		QString imgErr;
		if (!applyProductImageToSession(sessionId, &imgErr)) {
			QMessageBox::warning(
				this,
				QStringLiteral("Product image"),
				imgErr.isEmpty() ? QStringLiteral("Could not apply product image.") : imgErr);
			return;
		}
	}

	if (m_store->findSession(sessionId)
		&& m_store->findSession(sessionId)->productImageStaged.isEmpty()) {
		QMessageBox::warning(
			this,
			QStringLiteral("No product image"),
			QStringLiteral(
				"No product image is set. Support DSX/DSA will still be written.\n"
				"Add a path, URL, or drag-and-drop an image if you want "
				"Runtime/Support/<stem>.jpg."));
	}

	const bool gzipAssets = m_gzipAssetsCheck && m_gzipAssetsCheck->isChecked();
	tmbi::appLog(QStringLiteral("ui.build.begin"),
				 QStringLiteral("session=%1 gzip=%2").arg(sessionId).arg(gzipAssets ? 1 : 0));
	QString error;
	const QString dsxPath = m_store->buildPackage(sessionId, gzipAssets, &error);
	if (dsxPath.isEmpty()) {
		tmbi::appLogError(QStringLiteral("ui.build.fail"), error);
		QMessageBox::warning(
			this,
			QStringLiteral("Build failed"),
			error.isEmpty() ? QStringLiteral("Could not build DIM package.") : error);
		return;
	}
	tmbi::appLog(QStringLiteral("ui.build.ok"), QStringLiteral("dsx=%1").arg(dsxPath));
	const PackageSession* session = m_store->findSession(sessionId);
	QString body = QStringLiteral("DIM package built:\n\nZip:\n%1\n\nDSX:\n%2\n\nDSA:\n%3")
					   .arg(session ? session->lastPackageZip : QString(),
							dsxPath,
							session ? session->lastSupportDsa : QString());
	if (session && !session->lastSupportJpg.isEmpty()) {
		body += QStringLiteral("\n\nJPG:\n%1").arg(session->lastSupportJpg);
	} else {
		body += QStringLiteral("\n\nJPG: (not written — no product image)");
	}
	if (session) {
		if (gzipAssets) {
			body += QStringLiteral("\n\nGzipped DUF/DSF: %1").arg(session->lastGzippedCount);
		}
		body += QStringLiteral("\n\nPackage root:\n%1").arg(session->lastPackageRoot);
	}
	body += QStringLiteral(
		"\n\nDo not install this zip into live DIM/CMS until TMBI-68 acceptance.");
	QMessageBox::information(this, QStringLiteral("DIM package built"), body);
	refreshSessionList();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
	saveIntakeDefaults();
	QMainWindow::closeEvent(event);
}

void MainWindow::connectIntakePersistence()
{
	connect(m_vendorCombo, &QComboBox::currentIndexChanged, this, [this](int) {
		saveIntakeDefaults();
	});
	connect(m_skuEdit, &QLineEdit::textChanged, this, [this](const QString&) {
		saveIntakeDefaults();
	});
	connect(m_productNameEdit, &QLineEdit::textChanged, this, [this](const QString&) {
		saveIntakeDefaults();
	});
	connect(m_artistsEdit, &QLineEdit::textChanged, this, [this](const QString&) {
		saveIntakeDefaults();
	});
	connect(m_productImageEdit, &QLineEdit::textChanged, this, [this](const QString&) {
		saveIntakeDefaults();
	});
	if (m_gzipAssetsCheck) {
		connect(m_gzipAssetsCheck, &QCheckBox::toggled, this, [this](bool) {
			saveIntakeDefaults();
		});
	}
}

void MainWindow::saveIntakeDefaults() const
{
	if (m_restoringIntake) {
		return;
	}
	QSettings s = intakeSettings();
	s.beginGroup(QStringLiteral("intake"));
	s.setValue(QStringLiteral("vendor_code"), m_vendorCombo->currentData().toString());
	s.setValue(QStringLiteral("sku"), m_skuEdit->text());
	s.setValue(QStringLiteral("product_name"), m_productNameEdit->text());
	s.setValue(QStringLiteral("artists"), m_artistsEdit->text());
	s.setValue(QStringLiteral("product_image"), m_productImageEdit->text());
	if (m_gzipAssetsCheck) {
		s.setValue(QStringLiteral("gzip_assets"), m_gzipAssetsCheck->isChecked());
	}
	s.endGroup();
	s.sync();
}

void MainWindow::restoreIntakeDefaults()
{
	m_restoringIntake = true;
	QSettings s = intakeSettings();
	s.beginGroup(QStringLiteral("intake"));
	const QString vendorCode = s.value(QStringLiteral("vendor_code")).toString().trimmed();
	const QString sku = s.value(QStringLiteral("sku")).toString();
	const QString productName = s.value(QStringLiteral("product_name")).toString();
	const QString artists = s.value(QStringLiteral("artists")).toString();
	const QString productImage = s.value(QStringLiteral("product_image")).toString();
	const bool gzipAssets = s.value(QStringLiteral("gzip_assets"), true).toBool();
	s.endGroup();

	if (!vendorCode.isEmpty()) {
		const int idx = m_vendorCombo->findData(vendorCode);
		if (idx >= 0) {
			m_vendorCombo->setCurrentIndex(idx);
		}
	}
	m_skuEdit->setText(sku);
	m_productNameEdit->setText(productName);
	m_artistsEdit->setText(artists);
	// Path or URL text only — never Apply / fetch / stage on restore.
	m_productImageEdit->setText(productImage);
	if (m_gzipAssetsCheck) {
		m_gzipAssetsCheck->setChecked(gzipAssets);
	}
	m_restoringIntake = false;

	tmbi::appLog(QStringLiteral("ui.intake.restore"),
				 QStringLiteral("vendor=%1 sku=%2 name=%3 artists=%4 image=%5")
					 .arg(m_vendorCombo->currentData().toString(),
						  sku,
						  productName.isEmpty() ? QStringLiteral("(empty)") : QStringLiteral("(set)"),
						  artists.isEmpty() ? QStringLiteral("(empty)") : QStringLiteral("(set)"),
						  productImage.isEmpty()
							  ? QStringLiteral("(empty)")
							  : (productImage.startsWith(QLatin1String("http"), Qt::CaseInsensitive)
									 ? QStringLiteral("url")
									 : QStringLiteral("path"))));
}
void MainWindow::onRulesViewerClicked()
{
    if (m_store->sessions().isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("No Session"), QStringLiteral("No active session/package loaded to view rules."));
        return;
    }

    tmbi::RulePackLoadResult result = tmbi::loadRulePack(tmbi::defaultRulePackDir());
    if (!result.ok) {
        QMessageBox::critical(this, QStringLiteral("Error"), result.error);
        return;
    }

    auto* dialog = new tmbi::RuleViewerDialog(result.pack, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->show();
}
