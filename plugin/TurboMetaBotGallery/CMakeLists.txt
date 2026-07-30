# TurboMetaBot Metadata Browser — Daz Studio 6 SDK plugin
# Build from SDK root CMake project (see plugin/README.md).

set( CMAKE_AUTOMOC ON )
set( CMAKE_AUTORCC ON )
set( CMAKE_INCLUDE_CURRENT_DIR ON )

set( DZ_PLUGIN_TGT_NAME turbometabot_metadata )
set( DZ_PLUGIN_PROJECT_NAME "TurboMetaBot Metadata Browser" )

option( TCP_RELEASE_BUILD "Release UI: no probe toolbar; log + status always visible" ON )

if( WIN32 )
	set( OS_SOURCES
		TurboMetaBotGallery.rc
		turbometabotmetadata.def
		"${DAZ_SDK_INCLUDE_DIR}/dzsdkmemorydefines.cpp"
	)
elseif( APPLE )
	set( OS_SOURCES "" )
endif()

add_library( ${DZ_PLUGIN_TGT_NAME} SHARED
	pluginmain.cpp
	tcpbrowserinstanceregistry.cpp
	tcpbrowserinstanceregistry.h
	tcpdiagtrace.cpp
	tcpdiagtrace.h
	tcpcmsdatabasequery.cpp
	tcpcmsdatabasequery.h
	tcpconstants.h
	tcpfigurefilter.cpp
	tcpfigurefilter.h
	tcposebrowserdialog.cpp
	tcposebrowserdialog.h
	tcposegallerywidget.cpp
	tcposegallerywidget.h
	version.h
	tcpcategoryscanrequest.h
	tcpposesort.h
	turbometabot_resources.qrc
	${OS_SOURCES}
)

if( TCP_RELEASE_BUILD )
	target_compile_definitions( ${DZ_PLUGIN_TGT_NAME} PRIVATE TCP_RELEASE_BUILD=1 )
else()
	target_compile_definitions( ${DZ_PLUGIN_TGT_NAME} PRIVATE TCP_RELEASE_BUILD=0 )
endif()

target_link_libraries( ${DZ_PLUGIN_TGT_NAME}
	PRIVATE
	dzcore
	${DZSDK_QT_CORE_TARGET}
	${DZSDK_QT_GUI_TARGET}
	${DZSDK_QT_SCRIPT_TARGET}
	Qt6::Sql
	Qt6::Concurrent
)

if( WIN32 )
	target_link_libraries( ${DZ_PLUGIN_TGT_NAME}
		PRIVATE
		dzsdkmemory
	)
endif()

set_target_properties( ${DZ_PLUGIN_TGT_NAME}
	PROPERTIES
	FOLDER "TurboMetaBot"
	PROJECT_LABEL ${DZ_PLUGIN_PROJECT_NAME}
	OUTPUT_NAME "${DZ_PLUGIN_PREFIX}${DZ_PLUGIN_TGT_NAME}"
)

source_group( "Resource Files" REGULAR_EXPRESSION ".*\\.(rc)" )
source_group( "Source Files\\generated\\moc" REGULAR_EXPRESSION "/(moc|mocs)_.*\\.c(xx|pp)$" )
