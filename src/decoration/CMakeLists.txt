# Ferrix window frames: a Wayfire plugin (C++, no Qt).
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYFIRE REQUIRED IMPORTED_TARGET wayfire)
pkg_get_variable(WAYFIRE_PLUGIN_DIR wayfire plugindir)
pkg_get_variable(WAYFIRE_METADATA_DIR wayfire metadatadir)

add_library(ferrix-decoration MODULE
    decoration.cpp
    deco-subsurface.cpp deco-subsurface.hpp
    deco-layout.cpp deco-layout.hpp
    deco-button.cpp deco-button.hpp
    deco-theme.cpp deco-theme.hpp
)
set_target_properties(ferrix-decoration PROPERTIES AUTOMOC OFF PREFIX "lib")
target_compile_definitions(ferrix-decoration PRIVATE WLR_USE_UNSTABLE WAYFIRE_PLUGIN)
target_link_libraries(ferrix-decoration PRIVATE PkgConfig::WAYFIRE)

install(TARGETS ferrix-decoration LIBRARY DESTINATION ${WAYFIRE_PLUGIN_DIR})
install(FILES ferrix-decoration.xml DESTINATION ${WAYFIRE_METADATA_DIR})
