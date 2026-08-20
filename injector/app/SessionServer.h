#pragma once

#include "tmbi/Framing.h"

#include <QJsonObject>
#include <QObject>
#include <QString>

class QLocalServer;
class QLocalSocket;
class SessionStore;

/**
	Named-pipe SessionServer: hello + list_sessions + fetch_draft + save_edits + submit_review.
*/
class SessionServer : public QObject
{
	Q_OBJECT

public:
	explicit SessionServer(SessionStore* store, QObject* parent = nullptr);

	bool start();
	QString lastError() const { return m_lastError; }
	QString statusText() const { return m_statusText; }
	int clientCount() const { return m_clientCount; }

signals:
	void statusChanged();
	void clientCountChanged();

private:
	void onNewConnection();
	void setStatus(const QString& text);
	void attachClient(QLocalSocket* socket);
	void handlePayload(QLocalSocket* socket, const QByteArray& payload);
	void detachClient(QLocalSocket* socket);
	void sendJson(QLocalSocket* socket, const QJsonObject& obj);
	void sendError(QLocalSocket* socket, const QString& message);

	SessionStore* m_store = nullptr;
	QLocalServer* m_server = nullptr;
	QString m_lastError;
	QString m_statusText;
	int m_clientCount = 0;
};

/** Per-connection framing state (parented to the socket). */
class PipeClientState : public QObject
{
	Q_OBJECT
public:
	explicit PipeClientState(QLocalSocket* socket);

	tmbi::Framing framing;
};
