# Nearby Share: files, links and text to phones and computers nearby, with
# LocalSend's open protocol (the canvas board NearbyShare). See README.md.
#
#   ferrix-nearby                    /usr/bin; the window, and (--service) the background service
#   org.ferrix.Nearby.desktop        the app (launcher, dock)
#   ferrix-nearby.service            user unit, started by D-Bus activation or at login
#                                    while anyone may send (ferrix-nearby --login)
#   org.ferrix.Nearby.service        D-Bus activation file for the session bus
find_package(Qt6 6.8 REQUIRED COMPONENTS Network DBus)
find_package(OpenSSL 3 REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)
pkg_check_modules(QRENCODE REQUIRED IMPORTED_TARGET libqrencode)
option(FERRIX_NEARBY_TESTING "Let any program use the service (tests only; never for an image)" OFF)

qt_add_library(ferrix-nearby-engine STATIC
    engine.cpp engine-send.cpp engine.h
    httpserver.cpp httpserver.h
    identity.cpp identity.h
    protocol.cpp protocol.h
    store.cpp store.h
    service.cpp service.h
    linkdoor.cpp linkdoor.h
    ${CMAKE_SOURCE_DIR}/capture/trust.cpp ${CMAKE_SOURCE_DIR}/capture/trust.hpp
    ${CMAKE_SOURCE_DIR}/common/protectedcaller.cpp ${CMAKE_SOURCE_DIR}/common/protectedcaller.h
)
# Share by link: the phone's page (link/), with Ferrix Reader's copy of TweetNaCl and the mark
set_source_files_properties(${CMAKE_SOURCE_DIR}/reader/phone/nacl-fast.min.js PROPERTIES QT_RESOURCE_ALIAS nacl-fast.min.js)
set_source_files_properties(${CMAKE_SOURCE_DIR}/reader/phone/mark.svg PROPERTIES QT_RESOURCE_ALIAS mark.svg)
qt_add_resources(ferrix-nearby-engine "nearby-link" PREFIX "/nearby-link" BASE link
    FILES link/index.html link/page.css link/page.js ${CMAKE_SOURCE_DIR}/reader/phone/nacl-fast.min.js ${CMAKE_SOURCE_DIR}/reader/phone/mark.svg)
target_include_directories(ferrix-nearby-engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/capture)
target_link_libraries(ferrix-nearby-engine PUBLIC Qt6::Core Qt6::Network Qt6::DBus OpenSSL::Crypto PkgConfig::SODIUM PkgConfig::QRENCODE)
target_compile_options(ferrix-nearby-engine PRIVATE -Wall -Wextra)
if(FERRIX_NEARBY_TESTING)
    target_compile_definitions(ferrix-nearby-engine PUBLIC FERRIX_NEARBY_TESTING)
endif()

# The service on its own (tests; not installed)
qt_add_executable(ferrix-nearby-service tests/service-main.cpp)
target_link_libraries(ferrix-nearby-service PRIVATE ferrix-nearby-engine)
if(FERRIX_NEARBY_ENGINE_ONLY)
    return()
endif()

qt_add_executable(ferrix-nearby
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/common/activation.cpp ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h
    # Names for devices from Contacts (Calendar and Contacts' service, src/pim)
    ${CMAKE_SOURCE_DIR}/pim/client/pimclient.cpp ${CMAKE_SOURCE_DIR}/pim/client/pimclient.h
)
qt_add_qml_module(ferrix-nearby
    URI Ferrix.Nearby
    VERSION 1.0
    QML_FILES
        Main.qml
        SendPage.qml
        DeviceBubble.qml
        ReceivedPage.qml
        DevicesPage.qml
        WhoPage.qml
        HowPage.qml
        Sheet.qml
        ComposeSheet.qml
        ComposeForm.qml
        ComposeWindow.qml
        CodeSheet.qml
        AddressSheet.qml
        PickSheet.qml
        LinkSheet.qml
        PersonLink.qml
        Glyphs.js
    SOURCES
        client.cpp client.h
)
target_include_directories(ferrix-nearby PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR}
                           ${CMAKE_SOURCE_DIR}/pim/client ${CMAKE_SOURCE_DIR}/pim/core)
target_link_libraries(ferrix-nearby PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Network
    ferrix-nearby-engine ferrixuiplugin
)
target_compile_options(ferrix-nearby PRIVATE -Wall -Wextra)
install(TARGETS ferrix-nearby RUNTIME DESTINATION bin)
install(FILES org.ferrix.Nearby.desktop DESTINATION share/applications)
install(FILES ferrix-nearby.service DESTINATION lib/systemd/user)
install(FILES org.ferrix.Nearby.service DESTINATION share/dbus-1/services)

# Tests (not installed): the engine against a LocalSend peer in Python
#   tests/run-tests.sh (in the build VM)
