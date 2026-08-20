# Thin static build of vendored yaml-cpp 0.8.0 (MIT).
# Upstream CMakeLists kept as CMakeLists.upstream.txt — we avoid FetchContent,
# tests, tools, and install targets so configure stays offline.

file(GLOB YAML_CPP_SOURCES CONFIGURE_DEPENDS
	"${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/src/contrib/*.cpp"
)

add_library(yaml-cpp STATIC ${YAML_CPP_SOURCES})
add_library(yaml-cpp::yaml-cpp ALIAS yaml-cpp)

target_include_directories(yaml-cpp
	PUBLIC
		"${CMAKE_CURRENT_SOURCE_DIR}/include"
	PRIVATE
		"${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_features(yaml-cpp PUBLIC cxx_std_17)
target_compile_definitions(yaml-cpp PUBLIC YAML_CPP_STATIC_DEFINE)

if(MSVC)
	target_compile_options(yaml-cpp PRIVATE /W0 /EHsc)
endif()

set_target_properties(yaml-cpp PROPERTIES
	FOLDER "TurboMetaBot Injector/third_party"
	OUTPUT_NAME "yaml-cpp"
)
