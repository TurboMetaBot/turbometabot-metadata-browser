#include "InjectorInstanceRegistry.h"

#include "InjectorReviewDialog.h"
#include "TmbiDiagTrace.h"

#include "dzapp.h"
#include "dzmainwindow.h"

#include <QCoreApplication>
#include <QEvent>
#include <QEventLoop>

bool InjectorInstanceRegistry::s_applicationHooksInstalled = false;

namespace {

void logLifetime(const QString& event, const QString& detail = QString())
{
	// Always-on: smoke tests must see teardown timing without enabling DiagTrace.
	if (!dzApp) {
		return;
	}
	const QString line = detail.isEmpty()
		? QStringLiteral("[TMBI Lifetime] %1").arg(event)
		: QStringLiteral("[TMBI Lifetime] %1 | %2").arg(event, detail);
	dzApp->log(line, QStringLiteral("TurboMetaBotInjector"));
	tmbiDiagTrace(event, detail);
}

} // namespace

InjectorInstanceRegistry& InjectorInstanceRegistry::instance()
{
	static InjectorInstanceRegistry s_registry;
	return s_registry;
}

InjectorInstanceRegistry::InjectorInstanceRegistry(QObject* parent)
	: QObject(parent)
{
}

void InjectorInstanceRegistry::installApplicationLifetimeHooks()
{
	if (s_applicationHooksInstalled || !dzApp) {
		return;
	}
	s_applicationHooksInstalled = true;

	// Studio's shutdown is mostly synchronous through Plugin Manager unload.
	// Queued finishApplicationShutdown can run AFTER the DLL is torn down, so
	// every host path must tear down synchronously (DirectConnection / event filter).
	connect(dzApp, SIGNAL(closing()), this, SLOT(prepareAllForApplicationShutdown()),
			Qt::DirectConnection);

	if (QCoreApplication* app = QCoreApplication::instance()) {
		connect(app, &QCoreApplication::aboutToQuit, this,
				&InjectorInstanceRegistry::prepareAllForApplicationShutdown, Qt::DirectConnection);
	}

	if (DzMainWindow* mainWin = dzApp->getInterface()) {
		mainWin->installEventFilter(this);

		connect(mainWin, &QObject::destroyed, this,
				&InjectorInstanceRegistry::prepareAllForApplicationShutdown, Qt::DirectConnection);
	}

	logLifetime(QStringLiteral("registry.hooks.installed"));
}

bool InjectorInstanceRegistry::eventFilter(QObject* watched, QEvent* event)
{
	if (!event) {
		return QObject::eventFilter(watched, event);
	}

	// Close is the earliest reliable signal ("Closing main window..." in the log).
	// Do not hook Hide — minimize would tear the review dialog down.
	if (event->type() == QEvent::Close) {
		if (DzMainWindow* mainWin = dzApp ? dzApp->getInterface() : nullptr) {
			if (watched == mainWin) {
				logLifetime(QStringLiteral("registry.mainWindow.event"), QStringLiteral("Close"));
				prepareAllForApplicationShutdown();
			}
		}
	}
	return QObject::eventFilter(watched, event);
}

void InjectorInstanceRegistry::registerDialog(InjectorReviewDialog* dialog)
{
	if (!dialog) {
		return;
	}

	installApplicationLifetimeHooks();

	if (!m_dialogs.contains(dialog)) {
		m_dialogs.append(dialog);
	}
	if (!m_primary) {
		m_primary = dialog;
	}

	logLifetime(QStringLiteral("registry.register"),
			QStringLiteral("dlg=%1 live=%2")
				.arg(quintptr(dialog), 0, 16)
				.arg(m_dialogs.size()));
}

void InjectorInstanceRegistry::unregisterDialog(InjectorReviewDialog* dialog)
{
	if (!dialog) {
		return;
	}

	m_dialogs.removeAll(QPointer<InjectorReviewDialog>(dialog));
	if (m_primary == dialog) {
		m_primary = nullptr;
	}
	pruneStaleDialogs();
	if (!m_primary && !m_dialogs.isEmpty()) {
		m_primary = m_dialogs.first();
	}
}

void InjectorInstanceRegistry::pruneStaleDialogs()
{
	const int before = m_dialogs.size();
	m_dialogs.removeIf([](const QPointer<InjectorReviewDialog>& dialog) { return dialog.isNull(); });

	const int removed = before - m_dialogs.size();
	if (removed > 0) {
		logLifetime(QStringLiteral("registry.prune"),
				QStringLiteral("removed=%1 live=%2").arg(removed).arg(m_dialogs.size()));
	}
}

QList<InjectorReviewDialog*> InjectorInstanceRegistry::collectRegisteredDialogs() const
{
	QList<InjectorReviewDialog*> dialogs;
	for (const QPointer<InjectorReviewDialog>& dialog : m_dialogs) {
		if (dialog) {
			dialogs.append(dialog.data());
		}
	}
	return dialogs;
}

bool InjectorInstanceRegistry::focusFirstOpenDialog()
{
	pruneStaleDialogs();

	if (m_primary && m_primary->isOpenReviewInstance()) {
		m_primary->showReview();
		return true;
	}

	for (const QPointer<InjectorReviewDialog>& dialog : m_dialogs) {
		if (dialog && dialog->isOpenReviewInstance()) {
			dialog->showReview();
			return true;
		}
	}

	return false;
}

void InjectorInstanceRegistry::markApplicationShuttingDown()
{
	m_applicationShuttingDown = true;
}

void InjectorInstanceRegistry::prepareAllForApplicationShutdown()
{
	markApplicationShuttingDown();
	finishApplicationShutdown();
}

void InjectorInstanceRegistry::finishApplicationShutdown()
{
	if (!m_applicationShuttingDown || m_shutdownFinishStarted) {
		return;
	}
	m_shutdownFinishStarted = true;

	pruneStaleDialogs();

	const QList<InjectorReviewDialog*> dialogs = collectRegisteredDialogs();

	logLifetime(QStringLiteral("registry.shutdown.begin"),
			QStringLiteral("collected=%1").arg(dialogs.size()));

	for (InjectorReviewDialog* dialog : dialogs) {
		dialog->shutdownReviewWindow();
	}

	m_dialogs.clear();
	m_primary = nullptr;

	for (InjectorReviewDialog* dialog : dialogs) {
		logLifetime(QStringLiteral("registry.shutdown.delete"),
				QStringLiteral("dlg=%1").arg(quintptr(dialog), 0, 16));
		delete dialog;
	}

	// Drop host hooks while MainWindow / dzApp are still alive. Leaving the
	// event filter and destroyed() connection until MainWindow teardown is
	// unnecessary once we have finished; disconnect explicitly for hygiene.
	if (dzApp) {
		disconnect(dzApp, SIGNAL(closing()), this, SLOT(prepareAllForApplicationShutdown()));
		if (DzMainWindow* mainWin = dzApp->getInterface()) {
			mainWin->removeEventFilter(this);
			disconnect(mainWin, &QObject::destroyed, this,
					   &InjectorInstanceRegistry::prepareAllForApplicationShutdown);
		}
	}
	if (QCoreApplication* app = QCoreApplication::instance()) {
		disconnect(app, &QCoreApplication::aboutToQuit, this,
				   &InjectorInstanceRegistry::prepareAllForApplicationShutdown);
	}
	s_applicationHooksInstalled = false;

	if (QCoreApplication* app = QCoreApplication::instance()) {
		app->processEvents(QEventLoop::ExcludeUserInputEvents);
	}

	logLifetime(QStringLiteral("registry.shutdown.done"));
}
