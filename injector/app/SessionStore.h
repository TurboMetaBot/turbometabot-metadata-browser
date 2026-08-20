#pragma once

#include "FeatureSet.h"
#include "RulePackLoader.h"
#include "VendorCatalog.h"
#include "tmbi/MetadataModel.h"

#include <QObject>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

struct PackageSession
{
	QString id;
	QString displayName;
	QString sourceZip;
	QString workingDir;
	QString status; // extracted | awaiting_scene_id | in_review | reviewed | packaged | error
	QString error;
	tmbi::MetadataModel draft;
	/** Set when plugin submits; Build requires this == draft.revision(). */
	qint64 submittedRevision = 0;
	bool reviewSubmitted = false;
	/** True only after the Scene ID gate is completed (accepted empty is valid). */
	bool sceneIdConfirmed = false;
	/** Per-asset evidence bags (TMBI-31/34); not yet on the IPC draft. */
	QVector<tmbi::FeatureSet> featureSets;
	tmbi::PackageMetadataHints packageHints;
	int dufParsed = 0;
	int dufGzip = 0;
	int dufFailed = 0;
	int supportAssetHits = 0;
	int contentTypesSet = 0;
	int conflictsRecorded = 0;
	int basesMinted = 0;
	int siblingAssigns = 0;
	int objectCompats = 0;
	int excludedAtInventory = 0;
	QStringList inferenceWarnings;
	QString lastPackageZip;
	QString lastPackageRoot;
	QString lastSupportDsx;
	QString lastSupportDsa;
	QString lastSupportJpg;
	int lastGzippedCount = 0;
	/** Vendor DIM code from intake (e.g. IM, FREE) for zip naming. */
	QString vendorCode;
	/** Raw intake SKU (for 8-digit zip name padding). */
	QString intakeSku;
	/** Original path or URL used for the product image (display). */
	QString productImageSource;
	/** Staged 380×494 JPEG under workingDir (empty if unset). */
	QString productImageStaged;
};

/**
	Owns package sessions for the SessionServer / UI.
*/
class SessionStore : public QObject
{
	Q_OBJECT

public:
	explicit SessionStore(QObject* parent = nullptr,
						  const QString& workingRootOverride = QString(),
						  const QString& artifactRootOverride = QString());
	~SessionStore() override;

	QString workingRoot() const { return m_workingRoot; }
	QString artifactRoot() const { return m_artifactRoot; }

	/** Apply a loaded inference pack (required before ingest). */
	void setRulePack(const tmbi::RulePack& pack);
	bool hasRulePack() const { return m_hasRulePack; }
	const tmbi::RulePack& rulePack() const { return m_rulePack; }

	/** Extract zip, layout-normalize, inventory, infer. Returns session id or empty.
		identity.storeId, identity.sku, and identity.productName are required.
		DIM-named zips can auto-fill those fields in the UI before ingest.
		When interactiveSceneIdGate is true and product mesh↔base pairs exist, status is
		awaiting_scene_id until continueAfterSceneIdGate() — App shows SceneIdEditorDialog.
		CLI / default: runs both inference phases without pausing.
	*/
	struct IngestOptions {
		bool interactiveSceneIdGate = false;
	};

	QString ingestZip(const QString& zipPath,
					  const tmbi::ProductIdentityInput& identity,
					  QString* errorOut,
					  const IngestOptions& options = {});

	/**
		Phase 2 after Scene ID confirmation: categories + hierarchical fan-out + stock ObjectCompats.
		Always replaces draft.objectCompatibilities with confirmedPairs. An accepted empty
		list intentionally clears all pairs; dialog Cancel must not call this method.
	*/
	bool continueAfterSceneIdGate(const QString& sessionId,
								  const QVector<tmbi::ObjectCompatibilityDraft>& confirmedPairs,
								  const QHash<QString, QString>& confirmedBaseOwners,
								  const QHash<QString, QStringList>& explicitNoCompatibilitySceneIds,
								  QString* errorOut);

	/**
		Stage Content + Support + Manifest/Supplement and build a DIM zip (TMBI-63/66).
		Optional gzip of uncompressed DUF/DSF in the staged tree only.
		Returns the Support .dsx path, or empty on failure. Zip path on session.lastPackageZip.
	*/
	QString buildPackage(const QString& sessionId, bool gzipUncompressedDufDsf, QString* errorOut);

	/**
		Load path or http(s) URL, letterbox to 380×494, stage as workingDir/product_image.jpg.
		End users may omit; feature itself is required for TMBI.
	*/
	bool setProductImage(const QString& sessionId, const QString& pathOrUrl, QString* errorOut);
	bool clearProductImage(const QString& sessionId, QString* errorOut);

	const QVector<PackageSession>& sessions() const { return m_sessions; }
	PackageSession* findSession(const QString& id);
	const PackageSession* findSession(const QString& id) const;
	bool isPluginReviewAllowed(const QString& id, QString* errorOut = nullptr) const;

	/** Remove one retained session and its owned temporary tree. */
	bool removeSession(const QString& id, QString* errorOut = nullptr);
	/** Remove every retained session and owned temporary tree. */
	bool removeAllSessions(QString* errorOut = nullptr);

	/** Dirty-field patch for one or more assets (absent flags = leave per-asset value). */
	struct AssetEditPatch {
		bool hasContentType = false;
		QString contentType;
		bool hasCategories = false;
		QStringList categories;
		bool hasCompatibilities = false;
		QStringList compatibilities;
		bool hasCompatibilityBase = false;
		QString compatibilityBase;
		bool hasCompatibilityExplicitNone = false;
		bool compatibilityExplicitNone = false;
		QStringList categoriesAdd;
		QStringList categoriesRemove;
		QStringList compatibilitiesAdd;
		QStringList compatibilitiesRemove;

		bool isEmpty() const
		{
			return !hasContentType && !hasCategories && !hasCompatibilities
				   && !hasCompatibilityBase && !hasCompatibilityExplicitNone
				   && categoriesAdd.isEmpty()
				   && categoriesRemove.isEmpty() && compatibilitiesAdd.isEmpty()
				   && compatibilitiesRemove.isEmpty();
		}
	};

	/**
		Apply editable asset fields from an explicit plugin Save.
		Returns false on unknown session/asset or stale baseRevision.
		Clears reviewSubmitted (edits after submit require re-submit).
	*/
	bool applyAssetEdits(const QString& sessionId,
						 qint64 baseRevision,
						 const QString& relativePath,
						 const QString& contentType,
						 const QStringList& categories,
						 const QStringList& compatibilities,
						 const QString& compatibilityBase,
						 qint64* newRevisionOut,
						 QString* errorOut);

	/**
		Apply a dirty-field patch to every path in relativePaths (one revision bump).
		Only fields with has* set are written; others stay per-asset.
	*/
	bool applyAssetPatches(const QString& sessionId,
						   qint64 baseRevision,
						   const QStringList& relativePaths,
						   const AssetEditPatch& patch,
						   qint64* newRevisionOut,
						   QString* errorOut,
						   const QString& telemetryContext = QString());

	/**
		Mark the session reviewed at baseRevision (must match draft.revision).
		Optional during Support DSX validation; formal review still recorded for later packaging.
	*/
	bool submitReview(const QString& sessionId,
					  qint64 baseRevision,
					  qint64* submittedRevisionOut,
					  QString* errorOut);

	/** True when Build DIM package may run: session has an inferred draft with assets. */
	bool canBuildPackage(const QString& sessionId) const;

signals:
	void sessionsChanged();

private:
	bool cleanupWorkingTree(const PackageSession& session, QString* errorOut) const;
	/** Remove every sess-#### directory under the owned working root. */
	bool cleanupOrphanWorkingTrees(QString* errorOut) const;
	/** Drop all retained sessions and their owned work trees (in-memory + disk). */
	bool releaseAllSessions(QString* errorOut);
	/** One GUI session at a time; also sweeps crash leftovers from prior runs. */
	bool prepareForNewSession(QString* errorOut);

	static QString fixedSessionId();
	static bool isSessionWorkDirName(const QString& name);

	QString m_workingRoot;
	QString m_artifactRoot;
	QVector<PackageSession> m_sessions;
	tmbi::RulePack m_rulePack;
	bool m_hasRulePack = false;
};
