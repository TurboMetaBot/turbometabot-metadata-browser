#include "SessionServer.h"

#include "AppLog.h"
#include "SessionStore.h"

#include "tmbi/IpcConstants.h"
#include "tmbi/ReviewAttention.h"
#include "tmbi/Telemetry.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
PipeClientState::PipeClientState(QLocalSocket* socket)
	: QObject(socket)
{
}

SessionServer::SessionServer(SessionStore* store, QObject* parent)
	: QObject(parent)
	, m_store(store)
	, m_statusText(QStringLiteral("Session server not started."))
{
}

bool SessionServer::start()
{
	if (m_server) {
		return true;
	}

	m_server = new QLocalServer(this);
	m_server->setSocketOptions(QLocalServer::UserAccessOption);

	if (!m_server->listen(QString::fromUtf8(tmbi::kPipeName))) {
		m_lastError = m_server->errorString();
		setStatus(QStringLiteral("Failed to listen on pipe \"%1\".")
					  .arg(QString::fromUtf8(tmbi::kPipeName)));
		tmbi::appLogError(QStringLiteral("pipe.listen.fail"),
						  QStringLiteral("pipe=%1 err=%2")
							  .arg(QString::fromUtf8(tmbi::kPipeName), m_lastError));
		return false;
	}

	connect(m_server, &QLocalServer::newConnection, this, &SessionServer::onNewConnection);
	setStatus(QStringLiteral("Listening on named pipe \"%1\" (protocol v%2).")
				  .arg(QString::fromUtf8(tmbi::kPipeName))
				  .arg(tmbi::kProtocolVersion));
	tmbi::appLog(QStringLiteral("pipe.listen.ok"),
				 QStringLiteral("pipe=%1 protocol=%2")
					 .arg(QString::fromUtf8(tmbi::kPipeName))
					 .arg(tmbi::kProtocolVersion));
	return true;
}

void SessionServer::onNewConnection()
{
	while (m_server && m_server->hasPendingConnections()) {
		QLocalSocket* socket = m_server->nextPendingConnection();
		if (socket) {
			attachClient(socket);
		}
	}
}

void SessionServer::attachClient(QLocalSocket* socket)
{
	auto* state = new PipeClientState(socket);

	connect(socket, &QLocalSocket::readyRead, this, [this, socket, state]() {
		const QByteArray chunk = socket->readAll();
		if (chunk.isEmpty()) {
			return;
		}

		if (auto payload = state->framing.tryReadMessage(chunk)) {
			handlePayload(socket, *payload);
		}
		while (auto more = state->framing.tryReadMessage(QByteArray())) {
			handlePayload(socket, *more);
		}
	});

	connect(socket, &QLocalSocket::disconnected, this, [this, socket]() {
		detachClient(socket);
	});

	++m_clientCount;
	emit clientCountChanged();
	tmbi::appLog(QStringLiteral("client.attach"),
				 QStringLiteral("clients=%1 sock=%2")
					 .arg(m_clientCount)
					 .arg(quintptr(socket), 0, 16));
}

void SessionServer::sendJson(QLocalSocket* socket, const QJsonObject& obj)
{
	const QByteArray out = QJsonDocument(obj).toJson(QJsonDocument::Compact);
	if (!tmbi::Framing::writeMessage(socket, out)) {
		tmbi::appLogError(QStringLiteral("ipc.write.fail"),
						  QStringLiteral("op=%1 bytes=%2 sock=%3")
							  .arg(obj.value(QStringLiteral("op")).toString())
							  .arg(out.size())
							  .arg(quintptr(socket), 0, 16));
	}
}

void SessionServer::sendError(QLocalSocket* socket, const QString& message)
{
	QJsonObject err;
	err.insert(QStringLiteral("op"), QString::fromUtf8(tmbi::kOpError));
	err.insert(QStringLiteral("ok"), false);
	err.insert(QStringLiteral("error"), message);
	sendJson(socket, err);
}

void SessionServer::handlePayload(QLocalSocket* socket, const QByteArray& payload)
{
	QJsonParseError err;
	const QJsonDocument doc = QJsonDocument::fromJson(payload, &err);
	if (err.error != QJsonParseError::NoError || !doc.isObject()) {
		tmbi::appLogWarn(QStringLiteral("ipc.parse.fail"),
						 QStringLiteral("offset=%1 err=%2 bytes=%3")
							 .arg(err.offset)
							 .arg(err.errorString())
							 .arg(payload.size()));
		sendError(socket, QStringLiteral("Invalid JSON payload"));
		return;
	}

	const QJsonObject obj = doc.object();
	const QString op = obj.value(QStringLiteral("op")).toString();
	tmbi::appLog(QStringLiteral("ipc.recv"),
				 QStringLiteral("op=%1 bytes=%2 sock=%3")
					 .arg(op)
					 .arg(payload.size())
					 .arg(quintptr(socket), 0, 16));

	if (op == QString::fromUtf8(tmbi::kOpHello)) {
		QJsonObject ack;
		ack.insert(QStringLiteral("op"), QString::fromUtf8(tmbi::kOpHelloAck));
		ack.insert(QStringLiteral("protocol_version"), tmbi::kProtocolVersion);
		ack.insert(QStringLiteral("ok"), true);
		if (m_store && m_store->hasRulePack()) {
			ack.insert(QStringLiteral("attention_rules"),
					   m_store->rulePack().reviewAttention.toJson());
		} else {
			ack.insert(QStringLiteral("attention_rules"),
					   tmbi::defaultReviewAttentionRules().toJson());
		}
		sendJson(socket, ack);
		tmbi::appLog(QStringLiteral("ipc.hello"),
					 QStringLiteral("client=%1")
						 .arg(obj.value(QStringLiteral("client")).toString()));
		return;
	}

	if (op == QString::fromUtf8(tmbi::kOpListSessions)) {
		QJsonArray sessions;
		int blockedCount = 0;
		if (m_store) {
			for (const PackageSession& s : m_store->sessions()) {
				if (!s.sceneIdConfirmed) {
					++blockedCount;
					continue;
				}
				QJsonObject row;
				row.insert(QStringLiteral("session_id"), s.id);
				row.insert(QStringLiteral("display_name"), s.displayName);
				row.insert(QStringLiteral("status"), s.status);
				row.insert(QStringLiteral("source_zip"), s.sourceZip);
				row.insert(QStringLiteral("asset_count"), s.draft.assets().size());
				row.insert(QStringLiteral("revision"), s.draft.revision());
				row.insert(QStringLiteral("review_submitted"), s.reviewSubmitted);
				row.insert(QStringLiteral("submitted_revision"), s.submittedRevision);
				sessions.append(row);
			}
		}
		QJsonObject result;
		result.insert(QStringLiteral("op"), QString::fromUtf8(tmbi::kOpListSessionsResult));
		result.insert(QStringLiteral("ok"), true);
		result.insert(QStringLiteral("sessions"), sessions);
		result.insert(QStringLiteral("scene_id_confirmation_required_count"), blockedCount);
		sendJson(socket, result);
		tmbi::appLog(QStringLiteral("ipc.list_sessions"),
					 QStringLiteral("count=%1").arg(sessions.size()));
		return;
	}

	if (op == QString::fromUtf8(tmbi::kOpFetchDraft)) {
		const QString sessionId = obj.value(QStringLiteral("session_id")).toString();
		if (sessionId.isEmpty()) {
			tmbi::appLogWarn(QStringLiteral("ipc.fetch_draft"), QStringLiteral("missing session_id"));
			sendError(socket, QStringLiteral("fetch_draft requires session_id"));
			return;
		}
		const PackageSession* session = m_store ? m_store->findSession(sessionId) : nullptr;
		if (!session) {
			tmbi::appLogWarn(QStringLiteral("ipc.fetch_draft"),
							 QStringLiteral("unknown session_id=%1").arg(sessionId));
			sendError(socket, QStringLiteral("Unknown session_id: %1").arg(sessionId));
			return;
		}
		QString gateError;
		if (!m_store->isPluginReviewAllowed(sessionId, &gateError)) {
			tmbi::appLogWarn(QStringLiteral("ipc.fetch_draft"),
				QStringLiteral("blocked session_id=%1 reason=%2").arg(sessionId, gateError));
			sendError(socket, gateError);
			return;
		}
		QJsonObject result;
		result.insert(QStringLiteral("op"), QString::fromUtf8(tmbi::kOpFetchDraftResult));
		result.insert(QStringLiteral("ok"), true);
		result.insert(QStringLiteral("session_id"), sessionId);
		result.insert(QStringLiteral("draft"), session->draft.toJson());
		sendJson(socket, result);
		tmbi::appLog(QStringLiteral("ipc.fetch_draft"),
					 QStringLiteral("session=%1 assets=%2 rev=%3")
						 .arg(sessionId)
						 .arg(session->draft.assets().size())
						 .arg(session->draft.revision()));
		return;
	}

	if (op == QString::fromUtf8(tmbi::kOpSaveEdits)) {
		const QString sessionId = obj.value(QStringLiteral("session_id")).toString();
		const qint64 baseRevision = obj.value(QStringLiteral("base_revision")).toVariant().toLongLong();
		const QString requestId = obj.value(QStringLiteral("request_id")).toString().isEmpty()
			? tmbi::telemetryCorrelationId(QStringLiteral("req"))
			: obj.value(QStringLiteral("request_id")).toString();
		const QString editBatchId = obj.value(QStringLiteral("edit_batch_id")).toString().isEmpty()
			? tmbi::telemetryCorrelationId(QStringLiteral("batch"))
			: obj.value(QStringLiteral("edit_batch_id")).toString();
		const QString saveAttemptId = obj.value(QStringLiteral("save_attempt_id")).toString().isEmpty()
			? tmbi::telemetryCorrelationId(QStringLiteral("save"))
			: obj.value(QStringLiteral("save_attempt_id")).toString();
		const QString correlation = QStringLiteral("session=%1 request=%2 batch=%3 attempt=%4")
			.arg(sessionId, requestId, editBatchId, saveAttemptId);

		auto jsonLines = [](const QJsonValue& value) -> QStringList {
			QStringList lines;
			for (const QJsonValue& v : value.toArray()) {
				const QString line = v.toString().trimmed();
				if (!line.isEmpty()) {
					lines.append(line);
				}
			}
			return lines;
		};

		QStringList paths;
		SessionStore::AssetEditPatch patch;
		QStringList patchFields;

		if (obj.contains(QStringLiteral("paths")) && obj.contains(QStringLiteral("patch"))) {
			for (const QJsonValue& v : obj.value(QStringLiteral("paths")).toArray()) {
				const QString path = v.toString().trimmed();
				if (!path.isEmpty()) {
					paths.append(path);
				}
			}
			const QJsonObject patchObj = obj.value(QStringLiteral("patch")).toObject();
			patchFields = patchObj.keys();
			if (patchObj.contains(QStringLiteral("content_type"))) {
				patch.hasContentType = true;
				patch.contentType = patchObj.value(QStringLiteral("content_type")).toString();
			}
			if (patchObj.contains(QStringLiteral("categories"))) {
				patch.hasCategories = true;
				patch.categories = jsonLines(patchObj.value(QStringLiteral("categories")));
			}
			if (patchObj.contains(QStringLiteral("categories_add"))) {
				patch.categoriesAdd = jsonLines(patchObj.value(QStringLiteral("categories_add")));
			}
			if (patchObj.contains(QStringLiteral("categories_remove"))) {
				patch.categoriesRemove = jsonLines(patchObj.value(QStringLiteral("categories_remove")));
			}
			if (patchObj.contains(QStringLiteral("compatibilities"))) {
				patch.hasCompatibilities = true;
				patch.compatibilities = jsonLines(patchObj.value(QStringLiteral("compatibilities")));
			}
			if (patchObj.contains(QStringLiteral("compatibilities_add"))) {
				patch.compatibilitiesAdd =
					jsonLines(patchObj.value(QStringLiteral("compatibilities_add")));
			}
			if (patchObj.contains(QStringLiteral("compatibilities_remove"))) {
				patch.compatibilitiesRemove =
					jsonLines(patchObj.value(QStringLiteral("compatibilities_remove")));
			}
			if (patchObj.contains(QStringLiteral("compatibility_base"))) {
				patch.hasCompatibilityBase = true;
				patch.compatibilityBase =
					patchObj.value(QStringLiteral("compatibility_base")).toString();
			}
			if (patchObj.contains(QStringLiteral("compatibility_explicit_none"))) {
				patch.hasCompatibilityExplicitNone = true;
				patch.compatibilityExplicitNone =
					patchObj.value(QStringLiteral("compatibility_explicit_none")).toBool();
			}
		} else {
			// Legacy single-asset full replace (TMBI-48).
			const QJsonObject assetObj = obj.value(QStringLiteral("asset")).toObject();
			const QString relativePath = assetObj.value(QStringLiteral("relative_path")).toString();
			if (!relativePath.isEmpty()) {
				paths.append(relativePath);
			}
			patch.hasContentType = true;
			patch.contentType = assetObj.value(QStringLiteral("content_type")).toString();
			patch.hasCategories = true;
			patch.categories = jsonLines(assetObj.value(QStringLiteral("categories")));
			patch.hasCompatibilities = true;
			patch.compatibilities = jsonLines(assetObj.value(QStringLiteral("compatibilities")));
			patch.hasCompatibilityBase = true;
			patch.compatibilityBase =
				assetObj.value(QStringLiteral("compatibility_base")).toString();
			patchFields = {QStringLiteral("content_type"), QStringLiteral("categories"),
				QStringLiteral("compatibilities"), QStringLiteral("compatibility_base")};
		}

		tmbi::appLog(QStringLiteral("ipc.save_edits.begin"),
					 QStringLiteral("%1 base_rev=%2 paths=%3 fields=%4")
						 .arg(correlation)
						 .arg(baseRevision)
						 .arg(paths.size())
						 .arg(patchFields.join(QLatin1Char(','))));
		if (sessionId.isEmpty() || paths.isEmpty()) {
			tmbi::appLogWarn(QStringLiteral("ipc.save_edits"),
							 correlation + QStringLiteral(" validation=failed reason=missing_session_or_paths"));
			sendError(socket,
					  QStringLiteral("save_edits requires session_id and paths (or asset.relative_path)"));
			return;
		}
		QString gateError;
		if (!m_store->isPluginReviewAllowed(sessionId, &gateError)) {
			tmbi::appLogWarn(QStringLiteral("ipc.fetch_draft"),
				QStringLiteral("blocked session_id=%1 reason=%2").arg(sessionId, gateError));
			sendError(socket, gateError);
			return;
		}
		QStringList assetIds;
		for (const QString& path : paths) {
			assetIds.append(tmbi::telemetryStableId(QStringLiteral("asset"), path));
		}
		tmbi::appLog(QStringLiteral("ipc.save_edits.validated"),
			correlation + QStringLiteral(" validation=passed intended=%1 asset_ids=%2")
				.arg(paths.size()).arg(assetIds.join(QLatin1Char(','))));

		qint64 newRevision = 0;
		QString error;
		tmbi::appLog(QStringLiteral("ipc.save_edits.apply"),
					 QStringLiteral("before applyAssetPatches"));
		const bool ok = m_store
			&& m_store->applyAssetPatches(sessionId,
										  baseRevision,
										  paths,
										  patch,
										  &newRevision,
										  &error,
										  correlation);
		tmbi::appLog(ok ? QStringLiteral("ipc.save_edits.ok") : QStringLiteral("ipc.save_edits.fail"),
					 QStringLiteral("%1 intended=%2 updated=%3 new_rev=%4 reason=%5")
						 .arg(correlation)
						 .arg(paths.size())
						 .arg(ok ? paths.size() : 0)
						 .arg(newRevision)
						 .arg(error.isEmpty() ? QStringLiteral("none")
											  : tmbi::telemetrySafeSummary(error)));
		QStringList loggedAssetResults;
		for (const QString& assetId : assetIds) {
			loggedAssetResults.append(QStringLiteral("%1:%2").arg(assetId).arg(ok ? 1 : 0));
		}
		tmbi::appLog(QStringLiteral("ipc.save_edits.asset_results"),
			correlation + QStringLiteral(" outcomes=%1").arg(loggedAssetResults.join(QLatin1Char(','))));
		QJsonObject result;
		result.insert(QStringLiteral("op"), QString::fromUtf8(tmbi::kOpSaveEditsResult));
		result.insert(QStringLiteral("ok"), ok);
		result.insert(QStringLiteral("session_id"), sessionId);
		result.insert(QStringLiteral("request_id"), requestId);
		result.insert(QStringLiteral("edit_batch_id"), editBatchId);
		result.insert(QStringLiteral("save_attempt_id"), saveAttemptId);
		result.insert(QStringLiteral("relative_path"), paths.first());
		QJsonArray pathArr;
		for (const QString& path : paths) {
			pathArr.append(path);
		}
		result.insert(QStringLiteral("paths"), pathArr);
		result.insert(QStringLiteral("revision"), newRevision);
		QJsonArray assetResults;
		for (const QString& assetId : assetIds) {
			QJsonObject assetResult;
			assetResult.insert(QStringLiteral("asset_id"), assetId);
			assetResult.insert(QStringLiteral("updated"), ok);
			if (!ok) {
				assetResult.insert(QStringLiteral("reason"), error);
			}
			assetResults.append(assetResult);
		}
		result.insert(QStringLiteral("asset_results"), assetResults);
		if (!ok) {
			result.insert(QStringLiteral("error"), error);
		}
		tmbi::appLog(QStringLiteral("ipc.save_edits.reply"),
					 correlation + QStringLiteral(" before_send ok=%1").arg(ok ? 1 : 0));
		sendJson(socket, result);
		tmbi::appLog(QStringLiteral("ipc.save_edits.done"),
					 correlation + QStringLiteral(" after_send"));
		return;
	}

	if (op == QString::fromUtf8(tmbi::kOpSubmitReview)) {
		const QString sessionId = obj.value(QStringLiteral("session_id")).toString();
		const qint64 baseRevision = obj.value(QStringLiteral("base_revision")).toVariant().toLongLong();
		const QJsonArray skips = obj.value(QStringLiteral("skips")).toArray();
		tmbi::appLog(QStringLiteral("ipc.submit_review.begin"),
					 QStringLiteral("session=%1 base_rev=%2 skips=%3")
						 .arg(sessionId)
						 .arg(baseRevision)
						 .arg(skips.size()));
		for (const QJsonValue& v : skips) {
			const QJsonObject s = v.toObject();
			const QString path = s.value(QStringLiteral("path")).toString();
			const QString severity = s.value(QStringLiteral("severity")).toString();
			QStringList reasons;
			for (const QJsonValue& r : s.value(QStringLiteral("reasons")).toArray()) {
				reasons.append(r.toString());
			}
			tmbi::appLogWarn(QStringLiteral("ipc.submit_review.skip"),
							 QStringLiteral("session=%1 path=%2 severity=%3 reasons=%4")
								 .arg(sessionId, path, severity, reasons.join(QStringLiteral("; "))));
		}
		if (sessionId.isEmpty()) {
			tmbi::appLogWarn(QStringLiteral("ipc.submit_review"),
							 QStringLiteral("missing session_id"));
			sendError(socket, QStringLiteral("submit_review requires session_id"));
			return;
		}
		qint64 submittedRevision = 0;
		QString error;
		const bool ok = m_store
			&& m_store->submitReview(sessionId, baseRevision, &submittedRevision, &error);
		tmbi::appLog(ok ? QStringLiteral("ipc.submit_review.ok")
						: QStringLiteral("ipc.submit_review.fail"),
					 QStringLiteral("session=%1 submitted_rev=%2 skips=%3 err=%4")
						 .arg(sessionId)
						 .arg(submittedRevision)
						 .arg(skips.size())
						 .arg(error));
		QJsonObject result;
		result.insert(QStringLiteral("op"), QString::fromUtf8(tmbi::kOpSubmitReviewResult));
		result.insert(QStringLiteral("ok"), ok);
		result.insert(QStringLiteral("session_id"), sessionId);
		result.insert(QStringLiteral("revision"), submittedRevision);
		if (!ok) {
			result.insert(QStringLiteral("error"), error);
		}
		sendJson(socket, result);
		return;
	}

	tmbi::appLogWarn(QStringLiteral("ipc.unknown_op"), QStringLiteral("op=%1").arg(op));
	sendError(socket, QStringLiteral("Unknown op: %1").arg(op));
}

void SessionServer::detachClient(QLocalSocket* socket)
{
	tmbi::appLog(QStringLiteral("client.detach"),
				 QStringLiteral("clients=%1 sock=%2")
					 .arg(m_clientCount > 0 ? m_clientCount - 1 : 0)
					 .arg(quintptr(socket), 0, 16));
	socket->deleteLater();
	if (m_clientCount > 0) {
		--m_clientCount;
		emit clientCountChanged();
	}
}

void SessionServer::setStatus(const QString& text)
{
	m_statusText = text;
	emit statusChanged();
}
