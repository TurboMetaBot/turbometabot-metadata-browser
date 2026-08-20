# Injector shared contract library — linked by app and plugin.

set(CMAKE_AUTOMOC ON)

add_library(tmbi_shared STATIC
	include/tmbi/IpcConstants.h
	include/tmbi/Framing.h
	include/tmbi/MetadataModel.h
	include/tmbi/ReviewAttention.h
	include/tmbi/Telemetry.h
	src/Framing.cpp
	src/MetadataModel.cpp
	src/ReviewAttention.cpp
	src/Telemetry.cpp
)

add_library(tmbi::shared ALIAS tmbi_shared)

target_include_directories(tmbi_shared
	PUBLIC
		${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(tmbi_shared
	PUBLIC
		Qt6::Core
		Qt6::Network
)

set_target_properties(tmbi_shared PROPERTIES
	FOLDER "TurboMetaBot Injector"
	OUTPUT_NAME "tmbi_shared"
)
