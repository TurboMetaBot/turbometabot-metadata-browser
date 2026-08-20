#include "tmbi/MetadataModel.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QUuid>

namespace tmbi {

QJsonObject AssetDraft::SceneNodeEvidence::toJson() const
{
	QJsonObject obj;
	obj.insert(QStringLiteral("id"), id);
	obj.insert(QStringLiteral("name"), name);
	obj.insert(QStringLiteral("label"), label);
	obj.insert(QStringLiteral("url"), url);
	obj.insert(QStringLiteral("parent"), parent);
	obj.insert(QStringLiteral("dsf_path"), dsfPath);
	obj.insert(QStringLiteral("node_fragment"), nodeFragment);
	obj.insert(QStringLiteral("external_dsf"), externalDsf);
	obj.insert(QStringLiteral("context_root_state"), contextRootState);
	obj.insert(QStringLiteral("context_root_reason"), contextRootReason);
	return obj;
}

AssetDraft::SceneNodeEvidence AssetDraft::SceneNodeEvidence::fromJson(const QJsonObject& obj)
{
	SceneNodeEvidence node;
	node.id = obj.value(QStringLiteral("id")).toString();
	node.name = obj.value(QStringLiteral("name")).toString();
	node.label = obj.value(QStringLiteral("label")).toString();
	node.url = obj.value(QStringLiteral("url")).toString();
	node.parent = obj.value(QStringLiteral("parent")).toString();
	node.dsfPath = obj.value(QStringLiteral("dsf_path")).toString();
	node.nodeFragment = obj.value(QStringLiteral("node_fragment")).toString();
	node.externalDsf = obj.value(QStringLiteral("external_dsf")).toBool();
	node.contextRootState = obj.value(QStringLiteral("context_root_state")).toString();
	node.contextRootReason = obj.value(QStringLiteral("context_root_reason")).toString();
	return node;
}

QJsonObject AssetDraft::toJson() const
{
	QJsonObject obj;
	obj.insert(QStringLiteral("relative_path"), relativePath);
	obj.insert(QStringLiteral("absolute_path"), absolutePath);
	obj.insert(QStringLiteral("thumbnail_path"), thumbnailPath);
	obj.insert(QStringLiteral("content_type"), contentType);
	obj.insert(QStringLiteral("duf_type"), dufType);
	obj.insert(QStringLiteral("confidence"), confidence);
	obj.insert(QStringLiteral("confidence_label"), confidenceLabel(confidence));

	QJsonArray cats;
	for (const QString& c : categories) {
		cats.append(c);
	}
	obj.insert(QStringLiteral("categories"), cats);

	QJsonArray comps;
	for (const QString& c : compatibilities) {
		comps.append(c);
	}
	obj.insert(QStringLiteral("compatibilities"), comps);
	obj.insert(QStringLiteral("compatibility_base"), compatibilityBase);
	obj.insert(QStringLiteral("compatibility_explicit_none"), compatibilityExplicitNone);
	QJsonArray noneSceneIds;
	for (const QString& sceneId : compatibilityExplicitNoneSceneIds) {
		noneSceneIds.append(sceneId);
	}
	obj.insert(QStringLiteral("compatibility_explicit_none_scene_ids"), noneSceneIds);
	obj.insert(QStringLiteral("exclude_from_assets"), excludeFromAssets);

	QJsonArray prov;
	for (const QString& p : provenance) {
		prov.append(p);
	}
	obj.insert(QStringLiteral("provenance"), prov);

	QJsonArray conf;
	for (const QString& c : conflicts) {
		conf.append(c);
	}
	obj.insert(QStringLiteral("conflicts"), conf);

	QJsonArray nodes;
	for (const SceneNodeEvidence& node : sceneNodes) {
		nodes.append(node.toJson());
	}
	obj.insert(QStringLiteral("scene_nodes"), nodes);
	return obj;
}

QJsonObject ObjectCompatibilityDraft::toJson() const
{
	QJsonObject obj;
	obj.insert(QStringLiteral("value"), value);
	obj.insert(QStringLiteral("ref"), ref);
	obj.insert(QStringLiteral("confidence"), confidence);
	obj.insert(QStringLiteral("confidence_label"), confidenceLabel(confidence));
	obj.insert(QStringLiteral("provenance"), provenance);
	obj.insert(QStringLiteral("needs_review"), needsReview);
	return obj;
}

ObjectCompatibilityDraft ObjectCompatibilityDraft::fromJson(const QJsonObject& obj)
{
	ObjectCompatibilityDraft o;
	o.value = obj.value(QStringLiteral("value")).toString();
	o.ref = obj.value(QStringLiteral("ref")).toString();
	o.confidence = obj.value(QStringLiteral("confidence")).toVariant().toLongLong();
	if (o.confidence == 0) {
		o.confidence = confidenceRank(obj.value(QStringLiteral("confidence_label")).toString());
	}
	o.provenance = obj.value(QStringLiteral("provenance")).toString();
	o.needsReview = obj.value(QStringLiteral("needs_review")).toBool();
	return o;
}

AssetDraft AssetDraft::fromJson(const QJsonObject& obj)
{
	AssetDraft a;
	a.relativePath = obj.value(QStringLiteral("relative_path")).toString();
	a.absolutePath = obj.value(QStringLiteral("absolute_path")).toString();
	a.thumbnailPath = obj.value(QStringLiteral("thumbnail_path")).toString();
	a.contentType = obj.value(QStringLiteral("content_type")).toString();
	a.dufType = obj.value(QStringLiteral("duf_type")).toString();
	a.confidence = obj.value(QStringLiteral("confidence")).toVariant().toLongLong();
	if (a.confidence == 0) {
		a.confidence = confidenceRank(obj.value(QStringLiteral("confidence_label")).toString());
	}
	const QJsonArray cats = obj.value(QStringLiteral("categories")).toArray();
	for (const QJsonValue& v : cats) {
		a.categories.append(v.toString());
	}
	const QJsonArray comps = obj.value(QStringLiteral("compatibilities")).toArray();
	for (const QJsonValue& v : comps) {
		a.compatibilities.append(v.toString());
	}
	a.compatibilityBase = obj.value(QStringLiteral("compatibility_base")).toString();
	a.compatibilityExplicitNone =
		obj.value(QStringLiteral("compatibility_explicit_none")).toBool();
	for (const QJsonValue& value :
		 obj.value(QStringLiteral("compatibility_explicit_none_scene_ids")).toArray()) {
		const QString sceneId = value.toString().trimmed();
		if (!sceneId.isEmpty() && !a.compatibilityExplicitNoneSceneIds.contains(sceneId)) {
			a.compatibilityExplicitNoneSceneIds.append(sceneId);
		}
	}
	a.excludeFromAssets = obj.value(QStringLiteral("exclude_from_assets")).toBool();
	const QJsonArray prov = obj.value(QStringLiteral("provenance")).toArray();
	for (const QJsonValue& v : prov) {
		a.provenance.append(v.toString());
	}
	const QJsonArray conf = obj.value(QStringLiteral("conflicts")).toArray();
	for (const QJsonValue& v : conf) {
		a.conflicts.append(v.toString());
	}
	const QJsonArray nodes = obj.value(QStringLiteral("scene_nodes")).toArray();
	for (const QJsonValue& v : nodes) {
		if (v.isObject()) {
			a.sceneNodes.append(SceneNodeEvidence::fromJson(v.toObject()));
		}
	}
	return a;
}

QJsonObject MetadataModel::toJson() const
{
	QJsonObject obj;
	obj.insert(QStringLiteral("schema"), QStringLiteral("tmbi.metadata_model"));
	obj.insert(QStringLiteral("schema_version"), 1);
	obj.insert(QStringLiteral("revision"), m_revision);
	obj.insert(QStringLiteral("session_id"), m_sessionId);
	obj.insert(QStringLiteral("product_name"), m_productName);
	obj.insert(QStringLiteral("source_zip"), m_sourceZip);
	obj.insert(QStringLiteral("content_root"), m_contentRoot);
	obj.insert(QStringLiteral("global_id"), m_globalId);
	obj.insert(QStringLiteral("product_token"), m_productToken);
	obj.insert(QStringLiteral("store_id"), m_storeId);
	QJsonArray artists;
	for (const QString& a : m_artists) {
		artists.append(a);
	}
	obj.insert(QStringLiteral("artists"), artists);

	QJsonArray assets;
	for (const AssetDraft& a : m_assets) {
		assets.append(a.toJson());
	}
	obj.insert(QStringLiteral("assets"), assets);

	QJsonArray objectCompats;
	for (const ObjectCompatibilityDraft& o : m_objectCompatibilities) {
		objectCompats.append(o.toJson());
	}
	obj.insert(QStringLiteral("object_compatibilities"), objectCompats);
	return obj;
}

MetadataModel MetadataModel::fromJson(const QJsonObject& obj)
{
	MetadataModel model;
	model.setRevision(obj.value(QStringLiteral("revision")).toVariant().toLongLong());
	model.setSessionId(obj.value(QStringLiteral("session_id")).toString());
	model.setProductName(obj.value(QStringLiteral("product_name")).toString());
	model.setSourceZip(obj.value(QStringLiteral("source_zip")).toString());
	model.setContentRoot(obj.value(QStringLiteral("content_root")).toString());
	model.setGlobalId(obj.value(QStringLiteral("global_id")).toString());
	model.setProductToken(obj.value(QStringLiteral("product_token")).toString());
	model.setStoreId(obj.value(QStringLiteral("store_id")).toString());
	const QJsonArray artists = obj.value(QStringLiteral("artists")).toArray();
	QStringList artistList;
	for (const QJsonValue& v : artists) {
		artistList.append(v.toString());
	}
	model.setArtists(artistList);

	const QJsonArray assets = obj.value(QStringLiteral("assets")).toArray();
	for (const QJsonValue& v : assets) {
		if (v.isObject()) {
			model.assets().append(AssetDraft::fromJson(v.toObject()));
		}
	}
	const QJsonArray objectCompats = obj.value(QStringLiteral("object_compatibilities")).toArray();
	for (const QJsonValue& v : objectCompats) {
		if (v.isObject()) {
			model.objectCompatibilities().append(ObjectCompatibilityDraft::fromJson(v.toObject()));
		}
	}
	return model;
}

void ensureGlobalId(MetadataModel* draft)
{
	if (!draft || !draft->globalId().isEmpty()) {
		return;
	}
	draft->setGlobalId(QUuid::createUuid().toString(QUuid::WithoutBraces));
}

} // namespace tmbi
