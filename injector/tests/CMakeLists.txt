add_executable(tmbi_core_tests
	ZipExtractorTests.cpp
	../app/ZipExtractor.cpp
)

target_include_directories(tmbi_core_tests PRIVATE ../app)
target_link_libraries(tmbi_core_tests PRIVATE miniz Qt6::Core)

add_test(NAME tmbi_zip_containment COMMAND tmbi_core_tests)

add_executable(tmbi_duf_reader_tests
	DufReaderTests.cpp
	../app/DufReader.cpp
	../app/FeatureSet.cpp
)

target_include_directories(tmbi_duf_reader_tests PRIVATE ../app)
target_link_libraries(tmbi_duf_reader_tests PRIVATE miniz Qt6::Core)

add_test(NAME tmbi_duf_load_graph COMMAND tmbi_duf_reader_tests)

add_executable(tmbi_metadata_model_tests
	MetadataModelTests.cpp
)

target_link_libraries(tmbi_metadata_model_tests PRIVATE tmbi::shared Qt6::Core)

add_test(NAME tmbi_metadata_model_roundtrip COMMAND tmbi_metadata_model_tests)

add_executable(tmbi_telemetry_tests TelemetryTests.cpp)
target_link_libraries(tmbi_telemetry_tests PRIVATE tmbi::shared Qt6::Core)
add_test(NAME tmbi_telemetry_contract COMMAND tmbi_telemetry_tests)

add_executable(tmbi_context_root_tests
	ContextRootInferenceTests.cpp
	../app/ContextRootInference.cpp
)

target_include_directories(tmbi_context_root_tests PRIVATE ../app)
target_link_libraries(tmbi_context_root_tests PRIVATE tmbi::shared Qt6::Core)

add_test(NAME tmbi_context_roots COMMAND tmbi_context_root_tests)

add_executable(tmbi_verified_writer_tests
	VerifiedWriterTests.cpp
	../app/DimPackager.cpp
)

target_include_directories(tmbi_verified_writer_tests PRIVATE ../app)
target_link_libraries(tmbi_verified_writer_tests PRIVATE tmbi::shared miniz Qt6::Core Qt6::Xml)

add_test(NAME tmbi_verified_context_writer COMMAND tmbi_verified_writer_tests)

add_executable(tmbi_scene_id_editor_tests
	SceneIdEditorTests.cpp
	../app/ContextRootInference.cpp
	../app/SceneIdEditorDialog.h
	../app/SceneIdEditorDialog.cpp
)
set_target_properties(tmbi_scene_id_editor_tests PROPERTIES AUTOMOC ON)

target_include_directories(tmbi_scene_id_editor_tests PRIVATE ../app)
target_link_libraries(tmbi_scene_id_editor_tests PRIVATE tmbi::shared Qt6::Core Qt6::Gui Qt6::Widgets)

add_test(NAME tmbi_scene_id_editor_outcomes COMMAND tmbi_scene_id_editor_tests)
set_tests_properties(tmbi_scene_id_editor_outcomes PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=windows")

add_executable(tmbi_compatibility_picker_tests
	CompatibilityPickerTests.cpp
	../plugin/InjectorCompatibilityTreeDialog.h
	../plugin/InjectorCompatibilityTreeDialog.cpp
)
set_target_properties(tmbi_compatibility_picker_tests PROPERTIES AUTOMOC ON)
target_include_directories(tmbi_compatibility_picker_tests PRIVATE ../plugin)
target_link_libraries(tmbi_compatibility_picker_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
add_test(NAME tmbi_compatibility_picker_sessions COMMAND tmbi_compatibility_picker_tests)
set_tests_properties(tmbi_compatibility_picker_sessions PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=windows")

add_executable(tmbi_gallery_model_tests
	GalleryModelTests.cpp
	../plugin/InjectorAssetGalleryModel.h
	../plugin/InjectorAssetGalleryModel.cpp
	../plugin/InjectorGalleryFilterProxy.h
	../plugin/InjectorGalleryFilterProxy.cpp
)
set_target_properties(tmbi_gallery_model_tests PROPERTIES AUTOMOC ON)
target_include_directories(tmbi_gallery_model_tests PRIVATE ../plugin)
target_link_libraries(tmbi_gallery_model_tests PRIVATE tmbi::shared Qt6::Core Qt6::Gui Qt6::Widgets)
add_test(NAME tmbi_gallery_duf_type_sort COMMAND tmbi_gallery_model_tests)
set_tests_properties(tmbi_gallery_duf_type_sort PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=windows")

add_executable(tmbi_cli_gate_tests CliGateTests.cpp)
target_link_libraries(tmbi_cli_gate_tests PRIVATE miniz Qt6::Core)
target_compile_definitions(tmbi_cli_gate_tests PRIVATE
	TMBI_APP_PATH="$<TARGET_FILE:tmbi_app>"
)
add_dependencies(tmbi_cli_gate_tests tmbi_app)
add_test(NAME tmbi_cli_context_gate COMMAND tmbi_cli_gate_tests)
set_tests_properties(tmbi_cli_context_gate PROPERTIES
	WORKING_DIRECTORY "$<TARGET_FILE_DIR:tmbi_app>"
)

add_executable(tmbi_session_lifecycle_tests
	SessionStoreLifecycleTests.cpp
	../app/AppLog.cpp
	../app/SessionStore.cpp
	../app/ZipExtractor.cpp
	../app/LayoutNormalizer.cpp
	../app/Inventory.cpp
	../app/RulePackLoader.cpp
	../app/FeatureSet.cpp
	../app/DufReader.cpp
	../app/MetadataReader.cpp
	../app/FeatureSetBuilder.cpp
	../app/InferenceEngine.cpp
	../app/ContextRootInference.cpp
	../app/ExclusionRules.cpp
	../app/VendorCatalog.cpp
	../app/ProductImage.cpp
	../app/DimPackager.cpp
)
set_target_properties(tmbi_session_lifecycle_tests PROPERTIES AUTOMOC ON)
target_include_directories(tmbi_session_lifecycle_tests PRIVATE ../app)
target_compile_definitions(tmbi_session_lifecycle_tests PRIVATE
	TMBI_TEST_RULE_PACK_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../config/inference"
)
target_link_libraries(tmbi_session_lifecycle_tests PRIVATE
	tmbi::shared miniz yaml-cpp
	Qt6::Core Qt6::Gui Qt6::Network Qt6::Xml
)
add_test(NAME tmbi_session_lifecycle COMMAND tmbi_session_lifecycle_tests)
