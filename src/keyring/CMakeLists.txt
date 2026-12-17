# ferrix-keyring: the login keyring. A small daemon on the session bus that
# speaks the freedesktop Secret Service (for Mail and any libsecret app) and
# org.ferrix.Keyring (for the Passwords app and the Firefox add-on), keeps
# everything encrypted under the login password, and asks for passwords in
# Ferrix's own look. See FORMAT.md for the file format and the design notes,
# and org.ferrix.Keyring.xml for the interface the apps use.
#
# Pieces:
#   ferrix-keyring           daemon, CLI and the PAM helper (Qt Core + DBus, OpenSSL)
#   ferrix-keyring-prompt    the password prompts (Qt Quick, layer shell), started by the daemon
#   pam_ferrix_keyring.so    hands the login password to the keyring at login
#   ferrix-keyring-client    small library the Passwords app and the Firefox bridge link
#   ferrix-keyring-tests     tests, not installed (`ninja ferrix-keyring-tests`)
include(GNUInstallDirs)
enable_language(C)

# Argon2id came with OpenSSL 3.2.
find_package(OpenSSL 3.2 REQUIRED COMPONENTS Crypto)
find_package(PkgConfig REQUIRED)

set(KEYRING_HELPER "${CMAKE_INSTALL_FULL_LIBEXECDIR}/ferrix/ferrix-keyring")
set(KEYRING_PROMPT "${CMAKE_INSTALL_FULL_LIBEXECDIR}/ferrix/ferrix-keyring-prompt")

# ---- the client library (also used by the daemon for the bus session crypto) ------
add_library(ferrix-keyring-client STATIC
    client/keyringclient.cpp client/keyringclient.h
    client/sessioncrypto.cpp client/sessioncrypto.h
)
target_include_directories(ferrix-keyring-client PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/client)
target_link_libraries(ferrix-keyring-client PUBLIC Qt6::Core Qt6::DBus OpenSSL::Crypto)

# Test-only switches read from the environment (see testhooks.h). OFF for the
# installed keyring; the tests (here, in src/passwords and in
# src/passwords-firefox) need a build configured with it ON.
option(FERRIX_KEYRING_TEST_HOOKS "Let tests steer the keyring through FERRIX_KEYRING_* variables (never for installed builds)" OFF)

# ---- everything the daemon does, as a library the tests link too ------------------
add_library(ferrix-keyring-core STATIC
    secure.cpp secure.h
    crypto.cpp crypto.h
    collection.cpp collection.h
    keyring.cpp keyring.h
    domains.cpp domains.h
    totp.cpp totp.h
    generator.cpp generator.h
    csvimport.cpp csvimport.h
    callers.cpp callers.h
    # The shell and the lock screen, told by their group (they can't be read in /proc)
    ${CMAKE_SOURCE_DIR}/capture/trust.cpp ${CMAKE_SOURCE_DIR}/capture/trust.hpp
    prompter.cpp prompter.h
    broker.cpp broker.h
    # Fingerprint login: the finger broker's socket (src/securityd/fingerbroker.h)
    fingerlink.cpp fingerlink.h
    control.cpp control.h
    secretservice.cpp secretservice.h
    ferrixapi.cpp ferrixapi.h
    passkey.cpp passkey.h
    passkeys.cpp passkeys.h
    pam/handoff.c pam/handoff.h
)
target_include_directories(ferrix-keyring-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# browsers.h: the Chrome-type browsers Ferrix Passwords' bridge may speak for
target_include_directories(ferrix-keyring-core PRIVATE ${CMAKE_SOURCE_DIR}/browser-helpers)
# The browser bridges that may speak for a Chrome-type browser in its sandbox
# (callers.h, speakFor): Ferrix Passwords' bridge, as ferrix-browser-host starts it
set(KEYRING_SPEAKERS "${CMAKE_INSTALL_FULL_LIBEXECDIR}/ferrix/ferrix-passwords-bridge")
target_compile_definitions(ferrix-keyring-core PUBLIC
    FERRIX_KEYRING_PROMPT="${KEYRING_PROMPT}"
    FERRIX_KEYRING_HELPER="${KEYRING_HELPER}"
    FERRIX_KEYRING_SPEAKERS="${KEYRING_SPEAKERS}")
find_package(Qt6 REQUIRED COMPONENTS Network)
target_link_libraries(ferrix-keyring-core PUBLIC ferrix-keyring-client Qt6::Core Qt6::DBus Qt6::Network OpenSSL::Crypto)
set_target_properties(ferrix-keyring-core ferrix-keyring-client PROPERTIES POSITION_INDEPENDENT_CODE ON)

qt_add_executable(ferrix-keyring main.cpp)
target_link_libraries(ferrix-keyring PRIVATE ferrix-keyring-core)
install(TARGETS ferrix-keyring RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/ferrix)

# ---- the prompts --------------------------------------------------------------------
qt_add_executable(ferrix-keyring-prompt
    prompt/main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
)
qt_add_qml_module(ferrix-keyring-prompt
    URI Ferrix.KeyringPrompt
    VERSION 1.0
    QML_FILES prompt/Main.qml
    SOURCES prompt/promptcontroller.cpp prompt/promptcontroller.h
)
target_include_directories(ferrix-keyring-prompt PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR}/prompt)
target_link_libraries(ferrix-keyring-prompt PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate
    OpenSSL::Crypto
    LayerShellQt::Interface
    ferrixuiplugin
)
install(TARGETS ferrix-keyring-prompt RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/ferrix)

# ---- systemd user units, D-Bus activation, PAM profile ------------------------------
configure_file(data/ferrix-keyring.service.in ${CMAKE_CURRENT_BINARY_DIR}/ferrix-keyring.service @ONLY)
configure_file(data/org.freedesktop.secrets.service.in ${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.secrets.service @ONLY)
configure_file(data/org.ferrix.Keyring.service.in ${CMAKE_CURRENT_BINARY_DIR}/org.ferrix.Keyring.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ferrix-keyring.service data/ferrix-keyring.socket
        DESTINATION lib/systemd/user)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.secrets.service ${CMAKE_CURRENT_BINARY_DIR}/org.ferrix.Keyring.service
        DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
install(FILES data/pam-configs/ferrix-keyring DESTINATION ${CMAKE_INSTALL_DATADIR}/pam-configs)
install(FILES org.ferrix.Keyring.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/interfaces)

# ---- the PAM module -----------------------------------------------------------------
# Needs libpam0g-dev. Turn it off to build the rest on a machine without it.
option(FERRIX_KEYRING_PAM "Build pam_ferrix_keyring.so (needs libpam0g-dev)" ON)
if(FERRIX_KEYRING_PAM)
    find_path(PAM_INCLUDE_DIR security/pam_modules.h)
    find_library(PAM_LIBRARY pam)
    if(NOT PAM_INCLUDE_DIR OR NOT PAM_LIBRARY)
        message(FATAL_ERROR "pam_ferrix_keyring needs libpam0g-dev (or configure with -DFERRIX_KEYRING_PAM=OFF)")
    endif()
    add_library(pam_ferrix_keyring MODULE pam/pam_ferrix_keyring.c pam/handoff.c pam/handoff.h)
    set_target_properties(pam_ferrix_keyring PROPERTIES PREFIX "" C_VISIBILITY_PRESET hidden)
    target_include_directories(pam_ferrix_keyring PRIVATE ${PAM_INCLUDE_DIR})
    target_compile_definitions(pam_ferrix_keyring PRIVATE FERRIX_KEYRING_HELPER="${KEYRING_HELPER}")
    target_compile_options(pam_ferrix_keyring PRIVATE -Wall -Wextra)
    target_link_libraries(pam_ferrix_keyring PRIVATE ${PAM_LIBRARY})
    install(TARGETS pam_ferrix_keyring LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/security)
endif()

# ---- tests (not installed) ----------------------------------------------------------
#   ninja ferrix-keyring-tests ferrix-keyring-ss-client ferrix-keyring ferrix-keyring-prompt
#   dbus-run-session -- ./src/keyring/ferrix-keyring-tests
qt_add_executable(ferrix-keyring-tests EXCLUDE_FROM_ALL tests/tests.cpp)
target_link_libraries(ferrix-keyring-tests PRIVATE ferrix-keyring-core)
target_compile_definitions(ferrix-keyring-tests PRIVATE FERRIX_KEYRING_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
# A libsecret client in C, as other programs talk to the keyring.
pkg_check_modules(LIBSECRET IMPORTED_TARGET libsecret-1)
if(LIBSECRET_FOUND)
    add_executable(ferrix-keyring-ss-client EXCLUDE_FROM_ALL tests/ss-client.c)
    target_link_libraries(ferrix-keyring-ss-client PRIVATE PkgConfig::LIBSECRET)
    target_compile_options(ferrix-keyring-ss-client PRIVATE -Wall -Wextra)
endif()

if(FERRIX_KEYRING_TEST_HOOKS)
    target_compile_definitions(ferrix-keyring-core PUBLIC FERRIX_KEYRING_TEST_HOOKS)
endif()

