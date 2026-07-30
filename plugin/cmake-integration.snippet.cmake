# Add to reference/Daz Studio 6.25+ BETA SDK/samples/CMakeLists.txt
# (after existing add_subdirectory lines):

add_subdirectory(
	${CMAKE_CURRENT_SOURCE_DIR}/../../../plugin/TurboMetaBotGallery
	TurboMetaBotGallery
)

# Adjust the relative path if the TurboMetaBot plugin tree is not three levels above samples/.
