# Ferrix's desktop plugin for Wayfire: zoom, inverted colours and hot corners (C++, no Qt).
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYFIRE REQUIRED IMPORTED_TARGET wayfire)
pkg_get_variable(WAYFIRE_PLUGIN_DIR wayfire plugindir)
pkg_get_variable(WAYFIRE_METADATA_DIR wayfire metadatadir)

add_library(ferrix-desktop MODULE desktop.cpp)
set_target_properties(ferrix-desktop PROPERTIES AUTOMOC OFF PREFIX "lib")
target_compile_definitions(ferrix-desktop PRIVATE WLR_USE_UNSTABLE WAYFIRE_PLUGIN)
target_link_libraries(ferrix-desktop PRIVATE PkgConfig::WAYFIRE)

install(TARGETS ferrix-desktop LIBRARY DESTINATION ${WAYFIRE_PLUGIN_DIR})
install(FILES ferrix-desktop.xml DESTINATION ${WAYFIRE_METADATA_DIR})
