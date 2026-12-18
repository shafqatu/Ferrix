# Ferrix Passwords: website passwords, verification codes and secure notes, in
# the desktop's look (Qt Quick, no GTK or KDE). Everything is kept by the login
# keyring (src/keyring) through its client library; this app has no network
# code. See passwordsapp.h.

# The keyring's client library comes from src/keyring; build it here when only
# this folder is being built.
if(NOT TARGET ferrix-keyring-client)
    find_package(OpenSSL 3.2 REQUIRED COMPONENTS Crypto)
    add_library(ferrix-keyring-client STATIC
        ${CMAKE_SOURCE_DIR}/keyring/client/keyringclient.cpp ${CMAKE_SOURCE_DIR}/keyring/client/keyringclient.h
        ${CMAKE_SOURCE_DIR}/keyring/client/sessioncrypto.cpp ${CMAKE_SOURCE_DIR}/keyring/client/sessioncrypto.h)
    target_include_directories(ferrix-keyring-client PUBLIC ${CMAKE_SOURCE_DIR}/keyring/client)
    target_link_libraries(ferrix-keyring-client PUBLIC Qt6::Core Qt6::DBus OpenSSL::Crypto)
endif()

qt_add_executable(ferrix-passwords
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
)
# "The rest wait at home" while travelling (src/travel)
include(${CMAKE_SOURCE_DIR}/travel/sources.cmake)
qt_add_qml_module(ferrix-passwords
    URI Ferrix.Passwords
    VERSION 1.0
    QML_FILES
        Main.qml
        Icons.js
        Sidebar.qml
        ItemList.qml
        Detail.qml
        LockedView.qml
        SiteTile.qml
        Sheet.qml
        SheetBlock.qml
        SheetField.qml
        CheckBox.qml
        ItemSheet.qml
        ExportSheet.qml
        ImportSheet.qml
        FileDialog.qml
        AwayNote.qml
    SOURCES
        ${FERRIX_TRAVEL_CLIENT}
        passwordsapp.cpp passwordsapp.h
        strength.cpp strength.h
        dirmodel.cpp dirmodel.h
)
target_include_directories(ferrix-passwords PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR} ${FERRIX_TRAVEL_INCLUDES})
target_link_libraries(ferrix-passwords PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus
    ferrix-keyring-client
    ferrixuiplugin
)
install(TARGETS ferrix-passwords RUNTIME DESTINATION bin)
install(FILES org.ferrix.Passwords.desktop DESTINATION share/applications)
# .ferrixpasswords exports open in Passwords (update-mime-database runs at image build)
install(FILES ferrix-passwords.xml DESTINATION share/mime/packages)

# ---- tests (not installed) ------------------------------------------------------------
#   ninja ferrix-passwords-tests ferrix-keyring ferrix-passwords
#   dbus-run-session -- ./passwords/ferrix-passwords-tests
# Drives the app's side (PasswordsApp) against the real keyring daemon on a
# private bus, and plays the keyring's prompt itself (see tests/tests.cpp).
# Also seeds a test keyring with the design's made-up items for snapshots:
#   ferrix-passwords-tests --seed
qt_add_executable(ferrix-passwords-tests EXCLUDE_FROM_ALL
    tests/tests.cpp
    passwordsapp.cpp passwordsapp.h
    strength.cpp strength.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
)
find_package(Qt6 REQUIRED COMPONENTS Test)
target_include_directories(ferrix-passwords-tests PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-passwords-tests PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::DBus Qt6::Test ferrix-keyring-client)

# Test switches only in test builds (see keyring/testhooks.h)
if(FERRIX_KEYRING_TEST_HOOKS)
    target_compile_definitions(ferrix-passwords PRIVATE FERRIX_KEYRING_TEST_HOOKS)
    target_compile_definitions(ferrix-passwords-tests PRIVATE FERRIX_KEYRING_TEST_HOOKS)
endif()

