# Minimal CMake root — builds TurboMetaBotGallery plugin only.
# Does not require Qt WebEngine (full SDK root CMake does).

cmake_minimum_required( VERSION 3.22.0 )

if( NOT CMAKE_BUILD_TYPE )
	set( CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE )
endif()

set( CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL )

project( "TurboMetaBot Metadata Browser Plugin" )

if( NOT WIN32 )
	message( FATAL_ERROR "This standalone build supports Windows only." )
endif()

set( DAZ_STUDIO_EXE_DIR "" CACHE PATH "Path to Daz Studio executable directory (must be writable)." )
if( NOT DAZ_STUDIO_EXE_DIR )
	message( FATAL_ERROR "Set DAZ_STUDIO_EXE_DIR to your Daz Studio 6 install folder." )
endif()

set( DZ_LIB_SUFFIX ".lib" )
set( DZ_BIN_SUFFIX ".dll" )
set( DZ_LIB_PREFIX "" )
set( DZ_PLATFORM x64 )
set( DZ_MIXED_PLATFORM x64 )
set( DZ_OS_PLATFORM Win64 )
set( DZ_PLUGIN_PREFIX "dsp_" )

cmake_policy( SET CMP0063 NEW )
set( CMAKE_CXX_VISIBILITY_PRESET hidden )
set( CMAKE_C_VISIBILITY_PRESET hidden )
set( CMAKE_VISIBILITY_INLINES_HIDDEN 1 )

set( CMAKE_CXX_STANDARD 17 )
set( CMAKE_CXX_STANDARD_REQUIRED ON )

add_definitions( -D_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR )
add_definitions( -DDZ_QT_MIGRATION )

add_compile_options( "/MD" "/U_DEBUG" )

if( MSVC )
	string( APPEND CMAKE_CXX_FLAGS " /Zc:__cplusplus" " /permissive-" )
endif()

# SDK in repo: plugin/../reference/Daz Studio 6.25+ BETA SDK
set( DAZ_SDK_DIR "${CMAKE_CURRENT_LIST_DIR}/../reference/Daz Studio 6.25+ BETA SDK" CACHE PATH "Path to Daz Studio SDK" )
set( DAZ_SDK_INCLUDE_DIR "${DAZ_SDK_DIR}/include" )

if( NOT EXISTS "${DAZ_SDK_DIR}/x64/lib/dzcore.lib" )
	message( FATAL_ERROR "dzcore.lib not found. Check DAZ_SDK_DIR: ${DAZ_SDK_DIR}" )
endif()

add_library( dzcore SHARED IMPORTED )
set_property( TARGET dzcore APPEND PROPERTY IMPORTED_IMPLIB "${DAZ_SDK_DIR}/x64/lib/dzcore.lib" )
set_property( TARGET dzcore APPEND PROPERTY INTERFACE_INCLUDE_DIRECTORIES "${DAZ_SDK_INCLUDE_DIR}" )

add_library( dzsdkmemory SHARED IMPORTED )
set_property( TARGET dzsdkmemory APPEND PROPERTY IMPORTED_IMPLIB "${DAZ_SDK_DIR}/x64/lib/dzsdkmemory.lib" )
set_property( TARGET dzsdkmemory APPEND PROPERTY INTERFACE_INCLUDE_DIRECTORIES "${DAZ_SDK_INCLUDE_DIR}" )

if( NOT EXISTS ${Qt6_DIR} )
	message( FATAL_ERROR "Set Qt6_DIR to your Qt6 cmake folder, e.g. C:/Qt/6.10.3/msvc2022_64/lib/cmake/Qt6" )
endif()

find_package(
	Qt6
	REQUIRED COMPONENTS
		Core
		Core5Compat
		Gui
		Widgets
		Qml
		Sql
)

set( DZSDK_QT_CORE_TARGET Qt6::Core Qt6::Core5Compat )
set( DZSDK_QT_GUI_TARGET Qt6::Gui Qt6::Widgets )
set( DZSDK_QT_SCRIPT_TARGET Qt6::Qml )
set( DZSDK_QT_SQL_TARGET Qt6::Sql )

# Do not use -i here: it generates moc files without #include "header.h", which breaks MSVC builds.

# Build into repo build folder; deploy copy goes to Daz plugins (see scripts/build-plugin.bat).
set( PLUGIN_BUILD_DIR "${CMAKE_BINARY_DIR}/output" )
file( MAKE_DIRECTORY "${PLUGIN_BUILD_DIR}" )
set( CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PLUGIN_BUILD_DIR}" )
set( CMAKE_LIBRARY_OUTPUT_DIRECTORY "${PLUGIN_BUILD_DIR}" )
add_subdirectory( TurboMetaBotGallery )
