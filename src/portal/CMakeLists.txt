# xdg-desktop-portal-ferrix: Ferrix's backend for xdg-desktop-portal, so other
# apps (Firefox, meeting apps, OBS) can take screenshots, pick colours and
# share the screen, but only by asking. Apps can't read the screen themselves
# (the capture plugin offers capture to Ferrix's own programs only); they ask
# the portal, Ferrix shows its card, and the app gets only what was picked.
#
#   /usr/libexec/xdg-desktop-portal-ferrix   the backend (D-Bus activated user service)
#   share/xdg-desktop-portal/portals/ferrix.portal, ferrix-portals.conf
#                                            tell xdg-desktop-portal to use it for Screenshot,
#                                            ScreenCast and Access in the Ferrix session (Access:
#                                            see access.h)
#   org.freedesktop.impl.portal.desktop.ferrix.service, xdg-desktop-portal-ferrix.service
#                                            D-Bus activation and the systemd user unit
#
# Not installed (`ninja ferrix-portal-testbackend ferrix-portal-testclient`):
#   ferrix-portal-testbackend   the same D-Bus and PipeWire code with a drawn test
#                               picture and answers given on the command line
#   ferrix-portal-testclient    plays an app: through xdg-desktop-portal or directly,
#                               counts the frames it reads
#   tests/run-tests.sh BUILD    both of them on a private bus with PipeWire and xdg-desktop-portal
#   tests/run-wayland-check.sh BUILD OUT
#                               the real backend's card on headless sway, answered from the keyboard
#   xdg-desktop-portal-ferrix --demo screencast|screenshot|access
#                               the card with a sample app (snapshots: FERRIX_SNAPSHOT=…)
include(GNUInstallDirs)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick DBus Concurrent Network)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)

set(PORTAL_EXE "${CMAKE_INSTALL_FULL_LIBEXECDIR}/xdg-desktop-portal-ferrix")
# Debian's xdg-desktop-portal: the only program allowed to call the backend
set(PORTAL_FRONTEND "/usr/libexec/xdg-desktop-portal" CACHE FILEPATH "xdg-desktop-portal's program file")

# ---- D-Bus, the PipeWire producer and the share logic (no window, no capture) ----
qt_add_library(ferrix-portal-core STATIC
    dbustypes.cpp dbustypes.h
    appinfo.cpp appinfo.h
    rules.cpp rules.h
    sources.cpp sources.h
    grabber.h asker.h
    requests.cpp requests.h
    pwstream.cpp pwstream.h
    sharestream.cpp sharestream.h
    portal.cpp portal.h
    screenshot.cpp screenshot.h
    screencast.cpp screencast.h
    access.cpp access.h
)
target_include_directories(ferrix-portal-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-portal-core PUBLIC Qt6::Core Qt6::Gui Qt6::DBus Qt6::Concurrent Qt6::Network PkgConfig::PIPEWIRE)
target_compile_options(ferrix-portal-core PRIVATE -Wall -Wextra)

# ---- the backend: core + Ferrix's card + the capture client ----------------------
qt_add_executable(xdg-desktop-portal-ferrix
    main.cpp
    capturegrabber.cpp capturegrabber.h
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/themeicon.cpp ${CMAKE_SOURCE_DIR}/common/themeicon.h
)
qt_add_qml_module(xdg-desktop-portal-ferrix
    URI Ferrix.Portal
    VERSION 1.0
    QML_FILES ShareCard.qml
    SOURCES sharecard.cpp sharecard.h thumbnails.cpp thumbnails.h
)
target_include_directories(xdg-desktop-portal-ferrix PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(xdg-desktop-portal-ferrix PRIVATE
    PORTAL_FRONTEND="${PORTAL_FRONTEND}"
    SCREENSHOT_EXE="${CMAKE_INSTALL_FULL_BINDIR}/ferrix-screenshot")
target_link_libraries(xdg-desktop-portal-ferrix PRIVATE
    ferrix-portal-core ferrix-capture-client
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Svg
    LayerShellQt::Interface
    ferrixuiplugin
)
target_compile_options(xdg-desktop-portal-ferrix PRIVATE -Wall -Wextra)
install(TARGETS xdg-desktop-portal-ferrix RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})

configure_file(data/org.freedesktop.impl.portal.desktop.ferrix.service.in
               ${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.impl.portal.desktop.ferrix.service @ONLY)
configure_file(data/xdg-desktop-portal-ferrix.service.in
               ${CMAKE_CURRENT_BINARY_DIR}/xdg-desktop-portal-ferrix.service @ONLY)
install(FILES data/ferrix.portal DESTINATION ${CMAKE_INSTALL_DATADIR}/xdg-desktop-portal/portals)
install(FILES data/ferrix-portals.conf DESTINATION ${CMAKE_INSTALL_DATADIR}/xdg-desktop-portal)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.impl.portal.desktop.ferrix.service
        DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/xdg-desktop-portal-ferrix.service
        DESTINATION lib/systemd/user)

# ---- xdg-desktop-portal-ferrix-apps: what other apps need to fit in ---------------
# A second backend, apart from the capture one above: an ordinary program (no
# capture group, no layer shell) whose windows are ordinary app windows, so
# Flatpak apps open and save files, follow light and dark and so on in
# Ferrix's look (apps/appsportal.h has the list):
#   /usr/libexec/xdg-desktop-portal-ferrix-apps   the backend (D-Bus activated user service)
#   share/xdg-desktop-portal/portals/ferrixapps.portal, named in ferrix-portals.conf
#   org.freedesktop.impl.portal.desktop.ferrixapps.service, xdg-desktop-portal-ferrix-apps.service
#   org.ferrix.FilePicker.desktop                 its windows' name and icon in the dock (hidden)
#
#   xdg-desktop-portal-ferrix-apps --demo open|save|savefiles|folder|apps
#                                  a window with sample choices (snapshots: FERRIX_SNAPSHOT=…)
#   xdg-desktop-portal-ferrix-apps --demo print --document PDF | prepare
#                                  the print sheet with a store app's pages, or asking first
#   xdg-desktop-portal-ferrix-apps --demo email --files F… [--no-mail]
#                                  Mail's New message from a made-up store app (Lumen Photo)
set(PORTAL_APPS_EXE "${CMAKE_INSTALL_FULL_LIBEXECDIR}/xdg-desktop-portal-ferrix-apps")

# The picker is Files: its folder model, drives and places (C++) and its bar,
# list, icons and buttons (QML), used as they are. The QML is copied here at
# configure time with its module import pointed at this one (cmake runs again
# when Files' copy changes).
# (CloudBadge.qml: ItemIcon's badge for files in cloud drives, src/clouds)
set(picker_from_files Toolbar.qml FileList.qml FileGrid.qml ItemIcon.qml ToolButton.qml EmptyState.qml CloudBadge.qml)
set(picker_files_qml "")
set(AT "@")
foreach(qml IN LISTS picker_from_files)
    set(from "${CMAKE_SOURCE_DIR}/files/${qml}")
    set(to "${CMAKE_CURRENT_BINARY_DIR}/fromfiles/${qml}")
    file(READ "${from}" text)
    string(REPLACE "@" "@AT@" text "${text}")
    string(REPLACE "import Ferrix.Files" "import Ferrix.PortalApps" text "${text}")
    file(CONFIGURE OUTPUT "${to}" CONTENT "${text}" @ONLY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${from}")
    set_source_files_properties("${to}" PROPERTIES QT_RESOURCE_ALIAS "${qml}")
    list(APPEND picker_files_qml "${to}")
endforeach()
set(picker_own_qml Picker.qml PickerSidebar.qml AppChooserWindow.qml AppearanceSource.qml PrintWindow.qml)
set(picker_apps_qml "")
foreach(qml IN LISTS picker_own_qml)
    set_source_files_properties(apps/${qml} PROPERTIES QT_RESOURCE_ALIAS "${qml}")
    list(APPEND picker_apps_qml apps/${qml})
endforeach()

# Keeping the screen on for an app (Inhibit): the Wayland idle-inhibit protocol
pkg_check_modules(PORTAL_WAYLAND REQUIRED IMPORTED_TARGET wayland-client)
pkg_get_variable(PORTAL_WL_PROTOCOLS wayland-protocols pkgdatadir)
pkg_get_variable(PORTAL_WL_SCANNER wayland-scanner wayland_scanner)
if(NOT PORTAL_WL_SCANNER)
    find_program(PORTAL_WL_SCANNER wayland-scanner REQUIRED)
endif()
if(NOT PORTAL_WL_PROTOCOLS)
    set(PORTAL_WL_PROTOCOLS /usr/share/wayland-protocols)
endif()
enable_language(C)   # wayland-scanner writes C
set(PORTAL_GEN ${CMAKE_CURRENT_BINARY_DIR}/protocol)
set(PORTAL_IDLE_XML ${PORTAL_WL_PROTOCOLS}/unstable/idle-inhibit/idle-inhibit-unstable-v1.xml)
file(MAKE_DIRECTORY ${PORTAL_GEN})
add_custom_command(OUTPUT ${PORTAL_GEN}/idle-inhibit-unstable-v1-client-protocol.h
    COMMAND ${PORTAL_WL_SCANNER} client-header ${PORTAL_IDLE_XML} ${PORTAL_GEN}/idle-inhibit-unstable-v1-client-protocol.h
    DEPENDS ${PORTAL_IDLE_XML} COMMENT "wayland-scanner client-header idle-inhibit (portal)")
add_custom_command(OUTPUT ${PORTAL_GEN}/idle-inhibit-unstable-v1-protocol.c
    COMMAND ${PORTAL_WL_SCANNER} private-code ${PORTAL_IDLE_XML} ${PORTAL_GEN}/idle-inhibit-unstable-v1-protocol.c
    DEPENDS ${PORTAL_IDLE_XML} COMMENT "wayland-scanner private-code idle-inhibit (portal)")

qt_add_executable(xdg-desktop-portal-ferrix-apps
    apps/main.cpp
    ${PORTAL_GEN}/idle-inhibit-unstable-v1-client-protocol.h
    ${PORTAL_GEN}/idle-inhibit-unstable-v1-protocol.c
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/themeicon.cpp ${CMAKE_SOURCE_DIR}/common/themeicon.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/common/packageinfo.cpp ${CMAKE_SOURCE_DIR}/common/packageinfo.h
    ${CMAKE_SOURCE_DIR}/common/peinfo.cpp ${CMAKE_SOURCE_DIR}/common/peinfo.h
    ${CMAKE_SOURCE_DIR}/common/packagekind.h ${CMAKE_SOURCE_DIR}/common/debversion.h
    ${CMAKE_SOURCE_DIR}/common/installedpackages.cpp ${CMAKE_SOURCE_DIR}/common/installedpackages.h
)
qt_add_qml_module(xdg-desktop-portal-ferrix-apps
    URI Ferrix.PortalApps
    VERSION 1.0
    DEPENDENCIES QtQuick
    QML_FILES ${picker_apps_qml} ${picker_files_qml}
    SOURCES
        apps/appsportal.cpp apps/appsportal.h
        apps/appstypes.cpp apps/appstypes.h
        apps/filechooser.cpp apps/filechooser.h
        apps/pickerfolder.cpp apps/pickerfolder.h
        apps/settingsportal.cpp apps/settingsportal.h
        apps/appchooser.cpp apps/appchooser.h
        apps/notification.cpp apps/notification.h
        apps/inhibit.cpp apps/inhibit.h
        apps/background.cpp apps/background.h
        apps/print.cpp apps/print.h
        apps/email.cpp apps/email.h
        ${CMAKE_SOURCE_DIR}/files/folder.cpp ${CMAKE_SOURCE_DIR}/files/folder.h
        ${CMAKE_SOURCE_DIR}/files/fileops.cpp ${CMAKE_SOURCE_DIR}/files/fileops.h
        ${CMAKE_SOURCE_DIR}/files/fileops-drives.cpp
        ${CMAKE_SOURCE_DIR}/files/places.cpp
        ${CMAKE_SOURCE_DIR}/files/tags.cpp
        ${CMAKE_SOURCE_DIR}/files/jobs.cpp ${CMAKE_SOURCE_DIR}/files/jobs.h
        ${CMAKE_SOURCE_DIR}/files/archives.cpp ${CMAKE_SOURCE_DIR}/files/archives.h
        ${CMAKE_SOURCE_DIR}/files/recent.cpp ${CMAKE_SOURCE_DIR}/files/recent.h
        ${CMAKE_SOURCE_DIR}/files/thumbnails.cpp ${CMAKE_SOURCE_DIR}/files/thumbnails.h
        ${CMAKE_SOURCE_DIR}/files/pdfpreview.cpp ${CMAKE_SOURCE_DIR}/files/pdfpreview.h
        ${CMAKE_SOURCE_DIR}/common/officepeek.cpp ${CMAKE_SOURCE_DIR}/common/officepeek.h
        # (FileOps::peek, Quick Look's text, lives here)
        ${CMAKE_SOURCE_DIR}/files/quicklook.cpp ${CMAKE_SOURCE_DIR}/files/quicklook.h
)
target_include_directories(xdg-desktop-portal-ferrix-apps PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/apps ${CMAKE_SOURCE_DIR}/common ${CMAKE_SOURCE_DIR}/files ${PORTAL_GEN})
target_compile_definitions(xdg-desktop-portal-ferrix-apps PRIVATE PORTAL_FRONTEND="${PORTAL_FRONTEND}")
# PDF previews in the picker come from Ferrix's safe reader, as in Files
if(NOT TARGET ferrixpdfrender)
    add_subdirectory(${CMAKE_SOURCE_DIR}/reader/render ${CMAKE_BINARY_DIR}/reader/render)
endif()
# Print: Ferrix's one print sheet (src/common/print), as Ferrix's own apps show it
if(NOT TARGET ferrixprint)
    add_subdirectory(${CMAKE_SOURCE_DIR}/common/print ${CMAKE_BINARY_DIR}/common/print)
endif()
target_link_libraries(xdg-desktop-portal-ferrix-apps PRIVATE
    ferrix-portal-core ferrixpdfrender ferrixprint ferrixprintplugin PkgConfig::PORTAL_WAYLAND
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Concurrent Qt6::Svg
    ferrixuiplugin
)
# Windows programs in the picker are read by peinfo.cpp (OpenSSL for their signatures)
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
target_link_libraries(xdg-desktop-portal-ferrix-apps PRIVATE OpenSSL::Crypto)
if(PkgConfig_FOUND)
    pkg_check_modules(PICKER_ARCHIVE QUIET IMPORTED_TARGET libarchive)
endif()
if(PICKER_ARCHIVE_FOUND)
    target_link_libraries(xdg-desktop-portal-ferrix-apps PRIVATE PkgConfig::PICKER_ARCHIVE)
    target_compile_definitions(xdg-desktop-portal-ferrix-apps PRIVATE FERRIX_HAVE_ARCHIVE)
endif()
target_compile_options(xdg-desktop-portal-ferrix-apps PRIVATE -Wall -Wextra)
install(TARGETS xdg-desktop-portal-ferrix-apps RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
configure_file(data/org.freedesktop.impl.portal.desktop.ferrixapps.service.in
               ${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.impl.portal.desktop.ferrixapps.service @ONLY)
configure_file(data/xdg-desktop-portal-ferrix-apps.service.in
               ${CMAKE_CURRENT_BINARY_DIR}/xdg-desktop-portal-ferrix-apps.service @ONLY)
install(FILES data/ferrixapps.portal DESTINATION ${CMAKE_INSTALL_DATADIR}/xdg-desktop-portal/portals)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.impl.portal.desktop.ferrixapps.service
        DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/xdg-desktop-portal-ferrix-apps.service
        DESTINATION lib/systemd/user)
install(FILES data/org.ferrix.FilePicker.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

# ---- tests (not installed) --------------------------------------------------------
qt_add_executable(ferrix-portal-testbackend tests/testbackend.cpp)
target_link_libraries(ferrix-portal-testbackend PRIVATE ferrix-portal-core)
qt_add_executable(ferrix-portal-testclient tests/testclient.cpp)
target_link_libraries(ferrix-portal-testclient PRIVATE ferrix-portal-core)
