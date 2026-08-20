add_library(miniz STATIC
	miniz.c
	miniz_tdef.c
	miniz_tinfl.c
	miniz_zip.c
)

target_include_directories(miniz PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# Quiet MSVC noise from third-party C.
if(MSVC)
	target_compile_options(miniz PRIVATE /W0)
endif()

set_target_properties(miniz PROPERTIES
	FOLDER "TurboMetaBot Injector/third_party"
	OUTPUT_NAME "miniz"
)
