set(CMAKE_AUTOMOC ON)

add_executable(tmbi_app
	main.cpp
	AppLog.h
	AppLog.cpp
	MainWindow.h
	MainWindow.cpp
	SceneIdEditorDialog.h
	SceneIdEditorDialog.cpp
	SessionServer.h
	SessionServer.cpp
	SessionStore.h
	SessionStore.cpp
	ZipExtractor.h
	ZipExtractor.cpp
	LayoutNormalizer.h
	LayoutNormalizer.cpp
	Inventory.h
	Inventory.cpp
	RulePackLoader.h
	RulePackLoader.cpp
	FeatureSet.h
	FeatureSet.cpp
	DufReader.h
	DufReader.cpp
	MetadataReader.h
	MetadataReader.cpp
	FeatureSetBuilder.h
	FeatureSetBuilder.cpp
	InferenceEngine.h
	InferenceEngine.cpp
	ContextRootInference.h
	ContextRootInference.cpp
	ExclusionRules.h
	ExclusionRules.cpp
	VendorCatalog.h
	VendorCatalog.cpp
	ProductImage.h
	ProductImage.cpp
	DimPackager.h
	DimPackager.cpp
	RuleViewerDialog.h
	RuleViewerDialog.cpp
)

target_link_libraries(tmbi_app
	PRIVATE
		tmbi::shared
		miniz
		yaml-cpp
		Qt6::Core
		Qt6::Gui
		Qt6::Widgets
		Qt6::Network
		Qt6::Xml
)

set_target_properties(tmbi_app PROPERTIES
	FOLDER "TurboMetaBot Injector"
	OUTPUT_NAME "TurboMetaBotInjector"
	WIN32_EXECUTABLE TRUE
)
