# Injector review plugin — separate from root plugin/TurboMetaBotGallery.

set(CMAKE_AUTOMOC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

set(DZ_PLUGIN_TGT_NAME turbometabot_injector)
set(DZ_PLUGIN_PROJECT_NAME "TurboMetaBot Injector Review")

set(OS_SOURCES
	TurboMetaBotInjector.rc
	turbometabot_injector.def
	"${DAZ_SDK_INCLUDE_DIR}/dzsdkmemorydefines.cpp"
)

add_library(${DZ_PLUGIN_TGT_NAME} SHARED
	pluginmain.cpp
	version.h
	InjectorInstanceRegistry.h
	InjectorInstanceRegistry.cpp
	InjectorAssetGalleryModel.h
	InjectorAssetGalleryModel.cpp
	InjectorAssetGalleryDelegate.h
	InjectorAssetGalleryDelegate.cpp
	InjectorAssetGalleryListDelegate.h
	InjectorAssetGalleryListDelegate.cpp
	InjectorGalleryFilterProxy.h
	InjectorGalleryFilterProxy.cpp
	InjectorTagListEditor.h
	InjectorTagListEditor.cpp
	InjectorCategoryPaths.h
	InjectorCategoryPaths.cpp
	InjectorCategoryTreeDialog.h
	InjectorCategoryTreeDialog.cpp
	InjectorCompatibilityPaths.h
	InjectorCompatibilityPaths.cpp
	InjectorCompatibilityTreeDialog.h
	InjectorCompatibilityTreeDialog.cpp
	InjectorContentTypePaths.h
	InjectorContentTypePaths.cpp
	InjectorPathBrowseDialog.h
	InjectorPathBrowseDialog.cpp
	InjectorReviewDialog.h
	InjectorReviewDialog.cpp
	TmbiDiagTrace.h
	TmbiDiagTrace.cpp
	${OS_SOURCES}
)

target_link_libraries(${DZ_PLUGIN_TGT_NAME}
	PRIVATE
		tmbi::shared
		dzcore
		dzsdkmemory
		Qt6::Core
		Qt6::Core5Compat
		Qt6::Gui
		Qt6::Widgets
		Qt6::Network
		Qt6::Qml
		Qt6::Sql
		Qt6::Xml
)

set_target_properties(${DZ_PLUGIN_TGT_NAME}
	PROPERTIES
	FOLDER "TurboMetaBot Injector"
	PROJECT_LABEL ${DZ_PLUGIN_PROJECT_NAME}
	OUTPUT_NAME "${DZ_PLUGIN_PREFIX}${DZ_PLUGIN_TGT_NAME}"
)

source_group("Resource Files" REGULAR_EXPRESSION ".*\\.(rc)")
source_group("Source Files\\generated\\moc" REGULAR_EXPRESSION "/(moc|mocs)_.*\\.c(xx|pp)$")
