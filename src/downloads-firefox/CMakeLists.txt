# Ferrix Downloads for Firefox: the add-on (downloads@ferrix) that hands big
# downloads over to Ferrix Downloads, and its native-messaging bridge. See README.md.
#
#   ferrix-downloads-bridge     /usr/libexec/ferrix/, started by Firefox for the add-on
#   org.ferrix.downloads.json   /usr/lib/mozilla/native-messaging-hosts/ (Firefox looks
#                               only in /usr/lib and /usr/lib64 there, whatever the prefix)
#   ferrix-downloads.xpi        /usr/share/ferrix/firefox/, force-installed by policies.json
#
# Shared with ../passwords-firefox: the theme reader (bridge/look.cpp) and the
# theme table the panel draws with (extension/look.js).
#
# Tests (not installed): tests/run-bridge-tests.sh runs the bridge against a
# stand-in Downloads on a private bus; node tests/background-test.mjs checks
# the add-on's rules and the checksum finder.
include(GNUInstallDirs)

set(FERRIX_FIREFOX_EXE "/usr/lib/firefox-esr/firefox-esr" CACHE STRING
    "Firefox's own program: the downloads bridge runs only as its child")
set(FERRIX_PASSWORDS_FIREFOX_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../passwords-firefox")

# ---- the bridge -----------------------------------------------------------------------------
set(FERRIX_DOWNLOADS_BRIDGE_SOURCES
    bridge/main.cpp
    bridge/bridge.cpp bridge/bridge.h
    bridge/framing.cpp bridge/framing.h
    ${FERRIX_PASSWORDS_FIREFOX_DIR}/bridge/look.cpp ${FERRIX_PASSWORDS_FIREFOX_DIR}/bridge/look.h
)
function(ferrix_downloads_bridge target)
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/bridge ${FERRIX_PASSWORDS_FIREFOX_DIR}/bridge ${CMAKE_SOURCE_DIR}/common)
    target_link_libraries(${target} PRIVATE Qt6::Core Qt6::DBus)
    target_compile_definitions(${target} PRIVATE
        FERRIX_FIREFOX_EXE="${FERRIX_FIREFOX_EXE}")
    target_compile_options(${target} PRIVATE -Wall -Wextra)
endfunction()

qt_add_executable(ferrix-downloads-bridge ${FERRIX_DOWNLOADS_BRIDGE_SOURCES})
ferrix_downloads_bridge(ferrix-downloads-bridge)
install(TARGETS ferrix-downloads-bridge RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/ferrix)

set(FERRIX_DOWNLOADS_BRIDGE "${CMAKE_INSTALL_FULL_LIBEXECDIR}/ferrix/ferrix-downloads-bridge")
configure_file(bridge/org.ferrix.downloads.json.in ${CMAKE_CURRENT_BINARY_DIR}/org.ferrix.downloads.json @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.ferrix.downloads.json DESTINATION lib/mozilla/native-messaging-hosts)

# ---- the add-on -----------------------------------------------------------------------------
# An .xpi is a zip with manifest.json at its root. The files are gathered in
# one folder (look.js comes from passwords-firefox), then packed with fixed
# file order and times, so the same sources give the same file.
set(FERRIX_DL_XPI_FILES
    manifest.json
    look.js
    checksum.js
    background.js
    panel.js
    icons/downloads.svg
)
set(FERRIX_DL_XPI_STAGE "${CMAKE_CURRENT_BINARY_DIR}/xpi")
set(FERRIX_DL_XPI_STAGED "")
foreach(file IN LISTS FERRIX_DL_XPI_FILES)
    if(file STREQUAL "look.js")
        set(source "${FERRIX_PASSWORDS_FIREFOX_DIR}/extension/look.js")
    else()
        set(source "${CMAKE_CURRENT_SOURCE_DIR}/extension/${file}")
    endif()
    add_custom_command(OUTPUT ${FERRIX_DL_XPI_STAGE}/${file}
        COMMAND ${CMAKE_COMMAND} -E copy ${source} ${FERRIX_DL_XPI_STAGE}/${file}
        DEPENDS ${source}
        VERBATIM)
    list(APPEND FERRIX_DL_XPI_STAGED ${FERRIX_DL_XPI_STAGE}/${file})
endforeach()
set(FERRIX_DL_XPI "${CMAKE_CURRENT_BINARY_DIR}/ferrix-downloads.xpi")
add_custom_command(OUTPUT ${FERRIX_DL_XPI}
    COMMAND ${CMAKE_COMMAND} -E rm -f ${FERRIX_DL_XPI}
    # (zip keeps local times: TZ=UTC so every build machine writes the same ones)
    COMMAND ${CMAKE_COMMAND} -E env TZ=UTC ${CMAKE_COMMAND} -E tar cf ${FERRIX_DL_XPI} --format=zip "--mtime=2026-01-01 00:00:00 UTC"
            -- ${FERRIX_DL_XPI_FILES}
    WORKING_DIRECTORY ${FERRIX_DL_XPI_STAGE}
    DEPENDS ${FERRIX_DL_XPI_STAGED}
    COMMENT "Packing ferrix-downloads.xpi"
    VERBATIM)
add_custom_target(ferrix-downloads-xpi ALL DEPENDS ${FERRIX_DL_XPI})
install(FILES ${FERRIX_DL_XPI} DESTINATION ${CMAKE_INSTALL_DATADIR}/ferrix/firefox)

# ---- tests (not installed) ------------------------------------------------------------------
#   tests/run-bridge-tests.sh BUILD_DIR
# The test bridge is the same program plus FERRIX_DOWNLOADS_TEST_PARENT and
# FERRIX_DOWNLOADS_TEST_TIMEOUT_MS (a test can't run it as Firefox's child);
# the installed bridge never reads them.
qt_add_executable(ferrix-downloads-bridge-test EXCLUDE_FROM_ALL ${FERRIX_DOWNLOADS_BRIDGE_SOURCES})
ferrix_downloads_bridge(ferrix-downloads-bridge-test)
target_compile_definitions(ferrix-downloads-bridge-test PRIVATE FERRIX_DOWNLOADS_BRIDGE_TEST=1)

qt_add_executable(ferrix-downloads-fake EXCLUDE_FROM_ALL tests/fake-downloads.cpp)
target_link_libraries(ferrix-downloads-fake PRIVATE Qt6::Core Qt6::DBus)
target_include_directories(ferrix-downloads-fake PRIVATE ${CMAKE_SOURCE_DIR}/browser-helpers)
