#include "dzapp.h"
#include "dzclassfactory.h"
#include "dzmainwindow.h"
#include "dzplugin.h"
#include "dzscripthandle.h"

#include <QVariant>
#include <QWidget>

#include "InjectorReviewDialog.h"
#include "version.h"

DZ_PLUGIN_DEFINITION("TurboMetaBot Injector Review");
DZ_PLUGIN_AUTHOR("TurboMetaBot");
DZ_PLUGIN_VERSION(PLUGIN_MAJOR, PLUGIN_MINOR, PLUGIN_REV, PLUGIN_BUILD);
DZ_PLUGIN_DESCRIPTION(QString(
	"TurboMetaBot Injector — metadata review/edit GUI. Connects to the standalone "
	"Injector app over a Windows named pipe. Separate product from the Metadata Browser."));

DZ_PLUGIN_CUSTOM_CLASS_GUID(InjectorReviewDialog, C9D5E123-4A6B-4F0C-1D3E-2B3C4D5E6F70);

QObject* InjectorReviewDialogFactory::createInstance(const QVariantList& args) const
{
	QWidget* parent = nullptr;
	if (!args.isEmpty()) {
		QObject* obj = nullptr;
		if (argToObject(args.first(), &obj, nullptr) && obj && obj->isWidgetType()) {
			parent = static_cast<QWidget*>(obj);
		}

		if (!parent) {
			DzScriptHandle handle(args.first());
			if (handle.isValid()) {
				obj = handle.getObject();
				if (obj && obj->isWidgetType()) {
					parent = static_cast<QWidget*>(obj);
				}
			}
		}
	}
	return new InjectorReviewDialog(parent);
}

QObject* InjectorReviewDialogFactory::createInstance() const
{
	// Parent to Studio main window so the dialog is destroyed with the host UI.
	QWidget* parent = nullptr;
	if (dzApp) {
		parent = qobject_cast<QWidget*>(dzApp->getInterface());
	}
	return new InjectorReviewDialog(parent);
}
