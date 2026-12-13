# Ferrix Phone: the phone link (canvas row "Next: phone link", v169). Android
# phones with the free KDE Connect app (protocol 8, written by Ferrix) and
# iPhones over Bluetooth (MAP through obexd, ANCS). See README.md.
#
#   ferrix-phone            /usr/bin; the window "Phone"
#   ferrix-phone-bridge     /usr/libexec; the service: D-Bus org.ferrix.Phone, BlueZ,
#                           obexd on its own bus (user unit ferrix-phone.service)
#   ferrix-phone-engine     /usr/libexec; started by the bridge behind ferrix-seal
#                           (spec "phone"): everything that reads what phones send
find_package(Qt6 6.8 REQUIRED COMPONENTS Network DBus Gui)
find_package(OpenSSL 3 REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PHONE_SODIUM REQUIRED IMPORTED_TARGET libsodium)
option(FERRIX_PHONE_TESTING "Let any program use the service, take a test key and test paths (tests only; never for an image)" OFF)

# What both halves share: packets, the identity, ANCS and bMessage bytes, the vault, frames
qt_add_library(ferrix-phone-core STATIC
    core/packet.cpp core/packet.h
    core/identity.cpp core/identity.h
    core/ancs.cpp core/ancs.h
    core/bmessage.cpp core/bmessage.h
    core/vault.cpp core/vault.h
    core/frames.cpp core/frames.h
)
target_include_directories(ferrix-phone-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ferrix-phone-core PUBLIC Qt6::Core Qt6::Network OpenSSL::Crypto PkgConfig::PHONE_SODIUM)
target_compile_options(ferrix-phone-core PRIVATE -Wall -Wextra)

# The engine (sealed)
qt_add_executable(ferrix-phone-engine
    engine/main.cpp
    engine/engine.cpp engine/engine.h
    engine/android.cpp
    engine/iphone.cpp
    engine/lan.cpp engine/lan.h
    engine/store.cpp engine/store.h
    # Mail's keyring client, under the phone link's own name (the message key)
    ${CMAKE_SOURCE_DIR}/mail/secrets.cpp ${CMAKE_SOURCE_DIR}/mail/secrets_keyring.cpp ${CMAKE_SOURCE_DIR}/mail/secrets.h
)
target_include_directories(ferrix-phone-engine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine ${CMAKE_SOURCE_DIR}/common ${CMAKE_SOURCE_DIR}/mail)
target_compile_definitions(ferrix-phone-engine PRIVATE FERRIX_SECRETS_SCHEMA="org.ferrix.Phone" FERRIX_SECRETS_LABEL="Ferrix Phone: "
                           FERRIX_SECRETS_FOLDER="phone")
target_link_libraries(ferrix-phone-engine PRIVATE ferrix-phone-core Qt6::Gui)
target_compile_options(ferrix-phone-engine PRIVATE -Wall -Wextra)

# The bridge (on the buses)
qt_add_executable(ferrix-phone-bridge
    bridge/main.cpp
    bridge/bridge.cpp bridge/bridge.h
    bridge/bluez.cpp bridge/bluez.h
    bridge/obex.cpp bridge/obex.h
    ${CMAKE_SOURCE_DIR}/capture/trust.cpp ${CMAKE_SOURCE_DIR}/capture/trust.hpp
    ${CMAKE_SOURCE_DIR}/common/protectedcaller.cpp ${CMAKE_SOURCE_DIR}/common/protectedcaller.h
)
target_include_directories(ferrix-phone-bridge PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/bridge ${CMAKE_SOURCE_DIR}/capture)
target_link_libraries(ferrix-phone-bridge PRIVATE ferrix-phone-core Qt6::DBus)
target_compile_options(ferrix-phone-bridge PRIVATE -Wall -Wextra)

if(FERRIX_PHONE_TESTING)
    target_compile_definitions(ferrix-phone-engine PRIVATE FERRIX_PHONE_TESTING)
    target_compile_definitions(ferrix-phone-bridge PRIVATE FERRIX_PHONE_TESTING)
endif()

# Unit tests (not installed): ANCS, bMessages and vCards, the key both screens
# show, the vault, packets
qt_add_executable(ferrix-phone-unit tests/unit.cpp)
target_link_libraries(ferrix-phone-unit PRIVATE ferrix-phone-core)

# Also not installed, run by scripts/dev.sh tests: what the engine's Status says
# about this computer's Bluetooth, from a pretend BlueZ on a private bus
qt_add_executable(ferrix-phone-tests EXCLUDE_FROM_ALL
    tests/bluetooth.cpp
    bridge/bluez.cpp bridge/bluez.h
    engine/engine.cpp engine/engine.h engine/android.cpp engine/iphone.cpp engine/lan.cpp engine/lan.h engine/store.cpp engine/store.h
)
target_include_directories(ferrix-phone-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/bridge ${CMAKE_CURRENT_SOURCE_DIR}/engine ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-phone-tests PRIVATE ferrix-phone-core Qt6::DBus Qt6::Gui)
target_compile_options(ferrix-phone-tests PRIVATE -Wall -Wextra)

if(FERRIX_PHONE_ENGINE_ONLY)
    return()
endif()

# The window "Phone"
qt_add_executable(ferrix-phone
    app/main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/activation.cpp ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h
)
# The window's QML lives in app/ but sits at the module's root
file(GLOB PHONE_APP_QML RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} app/*.qml app/*.js)
foreach(f IN LISTS PHONE_APP_QML)
    get_filename_component(name ${f} NAME)
    set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()
qt_add_qml_module(ferrix-phone
    URI Ferrix.Phone
    VERSION 1.0
    QML_FILES
        app/Main.qml
        app/AnswerPage.qml
        app/WorksPage.qml
        app/LinkAndroidPage.qml
        app/LinkIphonePage.qml
        app/MessagesPage.qml
        app/NotificationsPage.qml
        app/CallsPage.qml
        app/ThisPhonePage.qml
        app/ShareGrid.qml
        app/NewMessageSheet.qml
        app/Sheet.qml
        app/PhoneMock.qml
        app/BatteryRing.qml
        app/Glyphs.js
    SOURCES
        app/client.cpp app/client.h
)
target_include_directories(ferrix-phone PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR}/app ${CMAKE_CURRENT_SOURCE_DIR}/client)
target_link_libraries(ferrix-phone PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus ferrixuiplugin)
target_compile_options(ferrix-phone PRIVATE -Wall -Wextra)

install(TARGETS ferrix-phone RUNTIME DESTINATION bin)
install(FILES org.ferrix.Phone.desktop DESTINATION share/applications)
install(TARGETS ferrix-phone-engine ferrix-phone-bridge RUNTIME DESTINATION libexec)
install(FILES ferrix-phone.service DESTINATION lib/systemd/user)
install(FILES org.ferrix.Phone.service DESTINATION share/dbus-1/services)
