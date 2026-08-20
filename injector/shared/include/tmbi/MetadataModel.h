#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace tmbi {

inline bool isValidCategoryPath(const QString& path, QString* reasonOut = nullptr)
{
	QString reason;
	if (path != path.trimmed()) reason = QStringLiteral("leading or trailing whitespace");
	else if (!path.startsWith(QStringLiteral("/Default/"))) reason = QStringLiteral("must start with /Default/");
	else if (path.contains(QLatin1Char('\\'))) reason = QStringLiteral("backslashes are not allowed");
	else if (path.startsWith(QStringLiteral("//")) || path.contains(QStringLiteral("//"))) reason = QStringLiteral("empty path segments are not allowed");
	else if (path.split(QLatin1Char('/')).contains(QStringLiteral("."))
			 || path.split(QLatin1Char('/')).contains(QStringLiteral(".."))) reason = QStringLiteral("dot segments are not allowed");
	if (reasonOut) *reasonOut = reason;
	return reason.isEmpty();
}

inline bool validateCategoryPaths(const QStringList& paths, QString* errorOut = nullptr)
{
	for (const QString& path : paths) {
		QString reason;
		if (!isValidCategoryPath(path, &reason)) {
			if (errorOut) *errorOut = QStringLiteral("Invalid category '%1': %2").arg(path, reason);
			return false;
		}
	}
	return true;
}

/** Map rule-pack confidence labels to a sortable rank (0 = unset). */
inline qint64 confidenceRank(const QString& label)
{
	const QString l = label.toLower();
	if (l == QLatin1String("high")) {
		return 3;
	}
	if (l == QLatin1String("medium")) {
		return 2;
	}
	if (l == QLatin1String("low")) {
		return 1;
	}
	return 0;
}

inline QString confidenceLabel(qint64 rank)
{
	switch (rank) {
	case 3:
		return QStringLiteral("high");
	case 2:
		return QStringLiteral("medium");
	case 1:
		return QStringLiteral("low");
	default:
		return {};
	}
}

struct AssetDraft
{
	struct SceneNodeEvidence {
		QString id;
		QString name;
		QString label;
		QString url;
		QString parent;
		QString dsfPath;
		QString nodeFragment;
		bool externalDsf = false;
		QString contextRootState; // proposed | suppressed | review | empty
		QString contextRootReason;

		QJsonObject toJson() const;
		static SceneNodeEvidence fromJson(const QJsonObject& obj);
	};

	QString relativePath;   // Content/-relative, forward slashes, no leading slash
	QString absolutePath;   // staged file on disk
	QString thumbnailPath;  // absolute sidecar or empty
	QString contentType;    // proposed ContentType path
	QString dufType;        // asset_info.type from DUF (Support Asset/@DUF_TYPE); empty if unknown
	qint64 confidence = 0;  // 3=high, 2=medium, 1=low (content_type confidence)
	QStringList categories;
	QStringList compatibilities;
	QString compatibilityBase;
	bool compatibilityExplicitNone = false; // operator deliberately declined a context identity
	/** Exact Scene IDs explicitly declined by the operator; supports composite child decisions. */
	QStringList compatibilityExplicitNoneSceneIds;
	bool excludeFromAssets = false;
	QStringList provenance; // accepted rule ids (and support.seed)
	QStringList conflicts;  // losing evidence kept for review UI
	QVector<SceneNodeEvidence> sceneNodes; // read-only DUF scene/load hierarchy evidence

	QJsonObject toJson() const;
	static AssetDraft fromJson(const QJsonObject& obj);
};

/** Product-level Scene ID row (Support ObjectCompatibility). */
struct ObjectCompatibilityDraft
{
	QString value; // Scene ID VALUE (/path/to.dsf#node)
	QString ref;   // CompatibilityBase path (byte-identical)
	qint64 confidence = 0;
	QString provenance;
	bool needsReview = false;

	QJsonObject toJson() const;
	static ObjectCompatibilityDraft fromJson(const QJsonObject& obj);
};

/**
	Versioned product + asset draft exchanged over IPC.
*/
class MetadataModel
{
public:
	MetadataModel() = default;

	qint64 revision() const { return m_revision; }
	void setRevision(qint64 revision) { m_revision = revision; }

	QString sessionId() const { return m_sessionId; }
	void setSessionId(const QString& id) { m_sessionId = id; }

	QString productName() const { return m_productName; }
	void setProductName(const QString& name) { m_productName = name; }

	QString sourceZip() const { return m_sourceZip; }
	void setSourceZip(const QString& path) { m_sourceZip = path; }

	QString contentRoot() const { return m_contentRoot; }
	void setContentRoot(const QString& path) { m_contentRoot = path; }

	QString globalId() const { return m_globalId; }
	void setGlobalId(const QString& id) { m_globalId = id; }

	QString productToken() const { return m_productToken; }
	void setProductToken(const QString& token) { m_productToken = token; }

	QString storeId() const { return m_storeId; }
	void setStoreId(const QString& id) { m_storeId = id; }

	QStringList artists() const { return m_artists; }
	void setArtists(const QStringList& artists) { m_artists = artists; }

	QVector<AssetDraft>& assets() { return m_assets; }
	const QVector<AssetDraft>& assets() const { return m_assets; }

	QVector<ObjectCompatibilityDraft>& objectCompatibilities() { return m_objectCompatibilities; }
	const QVector<ObjectCompatibilityDraft>& objectCompatibilities() const
	{
		return m_objectCompatibilities;
	}

	QJsonObject toJson() const;
	static MetadataModel fromJson(const QJsonObject& obj);

private:
	qint64 m_revision = 1;
	QString m_sessionId;
	QString m_productName;
	QString m_sourceZip;
	QString m_contentRoot;
	QString m_globalId;
	QString m_productToken;
	QString m_storeId;
	QStringList m_artists;
	QVector<AssetDraft> m_assets;
	QVector<ObjectCompatibilityDraft> m_objectCompatibilities;
};

/**
	Mint a random UUID (WithoutBraces) when GlobalID is empty; leave set values alone.
	TMBI-7: Support and Manifest share this value; never MD5-from-SKU.
*/
void ensureGlobalId(MetadataModel* draft);

} // namespace tmbi
