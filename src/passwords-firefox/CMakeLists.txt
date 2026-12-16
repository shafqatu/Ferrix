# Ferrix Passwords for Firefox: the add-on (passwords@ferrix) and its
# native-messaging bridge to the keyring. See README.md.
#
#   ferrix-passwords-bridge     /usr/libexec/ferrix/, started by Firefox for the add-on
#   org.ferrix.passwords.json   /usr/lib/mozilla/native-messaging-hosts/ (Firefox looks
#                               only in /usr/lib and /usr/lib64 there, whatever the prefix)
#   ferrix-passwords.xpi        /usr/share/ferrix/firefox/, force-installed by policies.json
#
# Tests (not installed): tests/run-bridge-tests.sh runs the bridge against the
# real keyring daemon on a private bus; tests/content-test.html checks form
# detection and the panels in a browser.
include(GNUInstallDirs)

if(NOT TARGET ferrix-keyring-client)
    message(FATAL_ERROR "passwords-firefox links the keyring's client library: build keyring too "
                        "(FERRIX_ONLY=\"keyring;passwords-firefox\", keyring listed first)")
endif()
# Imported targets are per folder: find it here too (the bridge wipes buffers with it).
find_package(OpenSSL 3.2 REQUIRED COMPONENTS Crypto)

# ---- the bridge -----------------------------------------------------------------------------
set(FERRIX_PASSWORDS_APP "${CMAKE_INSTALL_FULL_BINDIR}/ferrix-passwords" CACHE STRING
    "The Passwords app, started by the add-on's “Open Passwords…”")
qt_add_executable(ferrix-passwords-bridge
    bridge/main.cpp
    bridge/bridge.cpp bridge/bridge.h
    bridge/framing.cpp bridge/framing.h
    bridge/look.cpp bridge/look.h
)
target_link_libraries(ferrix-passwords-bridge PRIVATE Qt6::Core Qt6::DBus OpenSSL::Crypto ferrix-keyring-client)
target_include_directories(ferrix-passwords-bridge PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_compile_definitions(ferrix-passwords-bridge PRIVATE
    FERRIX_PASSWORDS_APP="${FERRIX_PASSWORDS_APP}")
target_compile_options(ferrix-passwords-bridge PRIVATE -Wall -Wextra)
install(TARGETS ferrix-passwords-bridge RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/ferrix)

set(FERRIX_PASSWORDS_BRIDGE "${CMAKE_INSTALL_FULL_LIBEXECDIR}/ferrix/ferrix-passwords-bridge")
configure_file(bridge/org.ferrix.passwords.json.in ${CMAKE_CURRENT_BINARY_DIR}/org.ferrix.passwords.json @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.ferrix.passwords.json DESTINATION lib/mozilla/native-messaging-hosts)

# ---- the add-on -----------------------------------------------------------------------------
# An .xpi is a zip with manifest.json at its root. Fixed file order and times,
# so the same sources give the same file.
set(FERRIX_XPI_FILES
    manifest.json
    background.js
    look.js
    forms.js
    panels.js
    content.js
    passkeys.js
    passkeys-page.js
    icons/passwords.svg
)
list(TRANSFORM FERRIX_XPI_FILES PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/extension/" OUTPUT_VARIABLE FERRIX_XPI_SOURCES)
set(FERRIX_XPI "${CMAKE_CURRENT_BINARY_DIR}/ferrix-passwords.xpi")
add_custom_command(OUTPUT ${FERRIX_XPI}
    COMMAND ${CMAKE_COMMAND} -E rm -f ${FERRIX_XPI}
    # (zip keeps local times: TZ=UTC so every build machine writes the same ones)
    COMMAND ${CMAKE_COMMAND} -E env TZ=UTC ${CMAKE_COMMAND} -E tar cf ${FERRIX_XPI} --format=zip "--mtime=2026-01-01 00:00:00 UTC"
            -- ${FERRIX_XPI_FILES}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/extension
    DEPENDS ${FERRIX_XPI_SOURCES}
    COMMENT "Packing ferrix-passwords.xpi"
    VERBATIM)
add_custom_target(ferrix-passwords-xpi ALL DEPENDS ${FERRIX_XPI})
install(FILES ${FERRIX_XPI} DESTINATION ${CMAKE_INSTALL_DATADIR}/ferrix/firefox)
