#pragma once

#include <QList>
#include <QObject>
#include <QPointer>

class InjectorReviewDialog;

/**
	Owns review-dialog lifetime across Daz Studio shutdown.

	Host teardown reaches plugins through several unordered paths (dzApp::closing,
	QCoreApplication::aboutToQuit, main-window close, main-window destroy). Every
	path funnels here so shutdown runs exactly once, before Qt destroys the main
	window. See docs/PLUGIN_LIFETIME.md.
*/
class InjectorInstanceRegistry : public QObject
{
	Q_OBJECT

public:
	static InjectorInstanceRegistry& instance();

	void registerDialog(InjectorReviewDialog* dialog);
	void unregisterDialog(InjectorReviewDialog* dialog);

	bool isApplicationShuttingDown() const { return m_applicationShuttingDown; }
	int liveCount() const { return m_dialogs.size(); }

	/** Raise an already-open review window. False when none is open. */
	bool focusFirstOpenDialog();

	void pruneStaleDialogs();

public Q_SLOTS:
	void prepareAllForApplicationShutdown();

private Q_SLOTS:
	void markApplicationShuttingDown();
	void finishApplicationShutdown();

protected:
	bool eventFilter(QObject* watched, QEvent* event) override;

private:
	explicit InjectorInstanceRegistry(QObject* parent = nullptr);

	void installApplicationLifetimeHooks();
	QList<InjectorReviewDialog*> collectRegisteredDialogs() const;

	QList<QPointer<InjectorReviewDialog>> m_dialogs;
	QPointer<InjectorReviewDialog> m_primary;
	bool m_applicationShuttingDown = false;
	bool m_shutdownFinishStarted = false;
	static bool s_applicationHooksInstalled;
};
