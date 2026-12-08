# Ferrix's input plugin for Wayfire: Mac keyboards and touchpad gestures
# (input.cpp says how each works). C++, no Qt.
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYFIRE REQUIRED IMPORTED_TARGET wayfire)
pkg_check_modules(FXINPUT_DEPS REQUIRED IMPORTED_TARGET xkbcommon libinput)
pkg_get_variable(WAYFIRE_PLUGIN_DIR wayfire plugindir)
pkg_get_variable(WAYFIRE_METADATA_DIR wayfire metadatadir)

add_library(ferrix-input MODULE input.cpp)
set_target_properties(ferrix-input PROPERTIES AUTOMOC OFF PREFIX "lib")
target_compile_definitions(ferrix-input PRIVATE WLR_USE_UNSTABLE WAYFIRE_PLUGIN)
target_link_libraries(ferrix-input PRIVATE PkgConfig::WAYFIRE PkgConfig::FXINPUT_DEPS)

install(TARGETS ferrix-input LIBRARY DESTINATION ${WAYFIRE_PLUGIN_DIR})
install(FILES ferrix-input.xml DESTINATION ${WAYFIRE_METADATA_DIR})
