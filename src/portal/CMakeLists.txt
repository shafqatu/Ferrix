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

# ---- tests (not installed) --------------------------------------------------------
qt_add_executable(ferrix-portal-testbackend tests/testbackend.cpp)
target_link_libraries(ferrix-portal-testbackend PRIVATE ferrix-portal-core)
qt_add_executable(ferrix-portal-testclient tests/testclient.cpp)
target_link_libraries(ferrix-portal-testclient PRIVATE ferrix-portal-core)
