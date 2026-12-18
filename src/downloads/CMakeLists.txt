# Ferrix Downloads: the download manager. Fetches a file in pieces over several
# connections at once when the site allows it, keeps going after a restart, and
# checks checksums. See README.md.
#
#   ferrix-downloads                 /usr/bin; the window, and the background service
#   org.ferrix.Downloads.desktop     the app (launcher, dock)
#   ferrix-downloads.service         user unit, started by D-Bus activation (Firefox's
#                                    hand-over) and at login while there is work left
#   org.ferrix.Downloads.service     D-Bus activation file for the session bus
#   ferrix-downloads-others.path     user unit: starts it when the security service has seen an
#                                    app in a Linux box, or a store app, save a big file into
#                                    Downloads (otherapps.h)
find_package(Qt6 6.8 REQUIRED COMPONENTS Network Concurrent)

qt_add_library(ferrix-downloads-engine STATIC
    engine.cpp engine.h
    worker.cpp worker.h
    httputil.cpp httputil.h
    settings.cpp settings.h
    conditions.cpp conditions.h
    store.cpp store.h
    otherapps.cpp otherapps.h
)
target_include_directories(ferrix-downloads-engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(ferrix-downloads-engine PRIVATE ${CMAKE_SOURCE_DIR}/common)   # once.h: where a file came from
target_link_libraries(ferrix-downloads-engine PUBLIC Qt6::Core Qt6::Network Qt6::Concurrent)
target_compile_options(ferrix-downloads-engine PRIVATE -Wall -Wextra)

# The engine on its own, from the command line (tests and measurements; not installed)
qt_add_executable(ferrix-downloads-fetch tests/fetch.cpp)
target_link_libraries(ferrix-downloads-fetch PRIVATE ferrix-downloads-engine)
if(FERRIX_DOWNLOADS_ENGINE_ONLY)
    return()
endif()

qt_add_executable(ferrix-downloads
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/common/packagekind.h
    ${CMAKE_SOURCE_DIR}/common/themeicon.cpp ${CMAKE_SOURCE_DIR}/common/themeicon.h
)
qt_add_qml_module(ferrix-downloads
    URI Ferrix.Downloads
    VERSION 1.0
    QML_FILES
        Main.qml
        DownloadRow.qml
        Details.qml
        Lanes.qml
        FileTile.qml
        AddSheet.qml
        SettingsSheet.qml
        Sheet.qml
        Glyph.qml
    SOURCES
        app.cpp app.h
        listmodel.cpp listmodel.h
        service.cpp service.h
)
target_include_directories(ferrix-downloads PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/browser-helpers)   # peer.h, browsers.h: the Chrome-type browsers it takes hand-overs from
target_link_libraries(ferrix-downloads PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Network
    ferrix-downloads-engine ferrixuiplugin
)
target_compile_options(ferrix-downloads PRIVATE -Wall -Wextra)
install(TARGETS ferrix-downloads RUNTIME DESTINATION bin)
install(FILES org.ferrix.Downloads.desktop DESTINATION share/applications)
install(FILES ferrix-downloads.service ferrix-downloads-others.path DESTINATION lib/systemd/user)
install(FILES org.ferrix.Downloads.service DESTINATION share/dbus-1/services)

# Tests (not installed): the engine against a local test server
#   tests/testserver.py   ranges or not, per-connection speed caps, ETag, redirects, checksums
#   tests/run-engine-tests.sh
