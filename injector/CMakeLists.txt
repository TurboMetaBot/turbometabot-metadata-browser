# TurboMetaBot Injector — CMake root
# Builds: injector/shared (static), injector/app (Qt Widgets exe), injector/plugin (Daz DLL)
# Does not touch root plugin/TurboMetaBotGallery.

cmake_minimum_required(VERSION 3.22.0)

if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)

project("TurboMetaBot Injector")

if(NOT WIN32)
	message(FATAL_ERROR "TurboMetaBot Injector supports Windows only.")
endif()

option(TMBI_BUILD_PLUGIN "Build the Daz Studio Injector review plugin" ON)

include(CTest)

set(DZ_PLUGIN_PREFIX "dsp_")

cmake_policy(SET CMP0063 NEW)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN 1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_definitions(-D_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR)
add_definitions(-DDZ_QT_MIGRATION)

add_compile_options("/MD" "/U_DEBUG")

if(MSVC)
	string(APPEND CMAKE_CXX_FLAGS " /Zc:__cplusplus" " /permissive-")
endif()

if(NOT EXISTS "${Qt6_DIR}")
	message(FATAL_ERROR "Set Qt6_DIR to your Qt6 cmake folder, e.g. C:/Qt/6.10.3/msvc2022_64/lib/cmake/Qt6")
endif()

find_package(
	Qt6
	REQUIRED COMPONENTS
		Core
		Core5Compat
		Gui
		Widgets
		Network
		Xml
)

set(TMBI_OUTPUT_DIR "${CMAKE_BINARY_DIR}/output")
file(MAKE_DIRECTORY "${TMBI_OUTPUT_DIR}")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${TMBI_OUTPUT_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${TMBI_OUTPUT_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${TMBI_OUTPUT_DIR}")

add_subdirectory(shared)
add_subdirectory(third_party/miniz)
add_subdirectory(third_party/yaml-cpp)
add_subdirectory(app)

if(BUILD_TESTING)
	add_subdirectory(tests)
endif()

if(TMBI_BUILD_PLUGIN)
	# SDK is local-only (not in git). Same path convention as the Browser plugin build.
	set(DAZ_SDK_DIR "${CMAKE_CURRENT_LIST_DIR}/../reference/Daz Studio 6.25+ BETA SDK" CACHE PATH "Path to Daz Studio SDK")
	set(DAZ_SDK_INCLUDE_DIR "${DAZ_SDK_DIR}/include")

	if(NOT EXISTS "${DAZ_SDK_DIR}/x64/lib/dzcore.lib")
		message(WARNING "dzcore.lib not found at DAZ_SDK_DIR=${DAZ_SDK_DIR}. Skipping Injector plugin (app + shared still build). Place the Daz Studio 6 SDK under reference/ or pass -DDAZ_SDK_DIR=...")
		set(TMBI_BUILD_PLUGIN OFF)
	endif()
endif()

if(TMBI_BUILD_PLUGIN)
	set(DAZ_STUDIO_EXE_DIR "" CACHE PATH "Path to Daz Studio executable directory (must be writable for deploy).")
	if(NOT DAZ_STUDIO_EXE_DIR)
		message(FATAL_ERROR "Set DAZ_STUDIO_EXE_DIR to your Daz Studio 6 install folder (or -DTMBI_BUILD_PLUGIN=OFF).")
	endif()

	find_package(
		Qt6
		REQUIRED COMPONENTS
			Qml
			Sql
			Xml
	)

	add_library(dzcore SHARED IMPORTED)
	set_property(TARGET dzcore APPEND PROPERTY IMPORTED_IMPLIB "${DAZ_SDK_DIR}/x64/lib/dzcore.lib")
	set_property(TARGET dzcore APPEND PROPERTY INTERFACE_INCLUDE_DIRECTORIES "${DAZ_SDK_INCLUDE_DIR}")

	add_library(dzsdkmemory SHARED IMPORTED)
	set_property(TARGET dzsdkmemory APPEND PROPERTY IMPORTED_IMPLIB "${DAZ_SDK_DIR}/x64/lib/dzsdkmemory.lib")
	set_property(TARGET dzsdkmemory APPEND PROPERTY INTERFACE_INCLUDE_DIRECTORIES "${DAZ_SDK_INCLUDE_DIR}")

	add_subdirectory(plugin)
endif()
