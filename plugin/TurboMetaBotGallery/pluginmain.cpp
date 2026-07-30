#include "dzapp.h"
#include "dzclassfactory.h"
#include "dzplugin.h"
#include "dzscripthandle.h"

#include <QVariant>

#include "tcposebrowserdialog.h"
#include "tcposegallerywidget.h"
#include "version.h"

DZ_PLUGIN_DEFINITION( "TurboMetaBot Metadata Browser" );
DZ_PLUGIN_AUTHOR( "TurboMetaBot" );
DZ_PLUGIN_VERSION( PLUGIN_MAJOR, PLUGIN_MINOR, PLUGIN_REV, PLUGIN_BUILD );
DZ_PLUGIN_DESCRIPTION( QString(
	"TurboMetaBot Metadata Browser — scrollable CMS thumbnail gallery with category scan, "
	"sort, and filters. Plugin-owned QDialog (showBrowser). "
	"Uses DzAssetItemModel + QListView IconMode — does not modify global AssetMgr settings." ) );

DZ_PLUGIN_CUSTOM_CLASS_GUID( TurboMetaBotGalleryWidget, A7B3C901-2E4F-4D8A-9B1C-0F1E2D3C4B5A );
DZ_PLUGIN_CUSTOM_CLASS_GUID( TurboMetaBotBrowserDialog, B8C4D012-3F5E-4E9B-0C2D-1A2B3C4D5E6F );

QObject* TurboMetaBotGalleryWidgetFactory::createInstance( const QVariantList& args ) const
{
	QWidget* parent = nullptr;
	if( !args.isEmpty() ){
		QObject* obj = nullptr;
		if( argToObject( args.first(), &obj, nullptr ) && obj && obj->isWidgetType() ){
			parent = static_cast<QWidget*>( obj );
		}

		if( !parent ){
			DzScriptHandle handle( args.first() );
			if( handle.isValid() ){
				obj = handle.getObject();
				if( obj && obj->isWidgetType() ){
					parent = static_cast<QWidget*>( obj );
				}
			}
		}
	}
	return new TurboMetaBotGalleryWidget( parent );
}

QObject* TurboMetaBotGalleryWidgetFactory::createInstance() const
{
	return new TurboMetaBotGalleryWidget( nullptr );
}

QObject* TurboMetaBotBrowserDialogFactory::createInstance( const QVariantList& args ) const
{
	QWidget* parent = nullptr;
	if( !args.isEmpty() ){
		QObject* obj = nullptr;
		if( argToObject( args.first(), &obj, nullptr ) && obj && obj->isWidgetType() ){
			parent = static_cast<QWidget*>( obj );
		}

		if( !parent ){
			DzScriptHandle handle( args.first() );
			if( handle.isValid() ){
				obj = handle.getObject();
				if( obj && obj->isWidgetType() ){
					parent = static_cast<QWidget*>( obj );
				}
			}
		}
	}
	return new TurboMetaBotBrowserDialog( parent, false );
}

QObject* TurboMetaBotBrowserDialogFactory::createInstance() const
{
	return new TurboMetaBotBrowserDialog( nullptr, false );
}
