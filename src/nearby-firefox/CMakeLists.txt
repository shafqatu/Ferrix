# Ferrix Nearby Share for Firefox: the add-on (nearby@ferrix) with "Send to a
# Nearby Device…" on pages, links, tabs and the toolbar, and its native-messaging
# bridge, which hands the address to Nearby Share's window. See README.md.
#
#   ferrix-nearby-bridge     /usr/libexec/ferrix/, started by Firefox for the add-on
#   org.ferrix.nearby.json   /usr/lib/mozilla/native-messaging-hosts/ (Firefox looks
#                            only in /usr/lib and /usr/lib64 there, whatever the prefix)
#   ferrix-nearby.xpi        /usr/share/ferrix/firefox/, force-installed by policies.json
#
# Reuses the Downloads bridge's framing (as src/sites does), the Passwords add-on's
# theme reader and table (bridge/look.cpp, extension/look.js, as the Downloads
# add-on does: the toolbar button follows the desktop's theme) and opener.cpp to
# start Nearby Share's window when it isn't open.
include(GNUInstallDirs)

set(FERRIX_FIREFOX_EXE "/usr/lib/firefox-esr/firefox-esr" CACHE STRING
    "Firefox's own program: the bridges run only as its child")
set(FERRIX_NEARBY_FRAMING_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../downloads-firefox/bridge")
set(FERRIX_NEARBY_LOOK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../passwords-firefox")

# ---- the bridge -----------------------------------------------------------------------------
set(FERRIX_NEARBY_BRIDGE_SOURCES
    bridge/main.cpp
    ${FERRIX_NEARBY_FRAMING_DIR}/framing.cpp ${FERRIX_NEARBY_FRAMING_DIR}/framing.h
    ${FERRIX_NEARBY_LOOK_DIR}/bridge/look.cpp ${FERRIX_NEARBY_LOOK_DIR}/bridge/look.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
)
function(ferrix_nearby_bridge target)
    target_include_directories(${target} PRIVATE ${FERRIX_NEARBY_FRAMING_DIR} ${FERRIX_NEARBY_LOOK_DIR}/bridge ${CMAKE_SOURCE_DIR}/common)
    target_link_libraries(${target} PRIVATE Qt6::Core Qt6::DBus)
    target_compile_definitions(${target} PRIVATE FERRIX_FIREFOX_EXE="${FERRIX_FIREFOX_EXE}")
    target_compile_options(${target} PRIVATE -Wall -Wextra)
endfunction()

qt_add_executable(ferrix-nearby-bridge ${FERRIX_NEARBY_BRIDGE_SOURCES})
ferrix_nearby_bridge(ferrix-nearby-bridge)
install(TARGETS ferrix-nearby-bridge RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/ferrix)

set(FERRIX_NEARBY_BRIDGE "${CMAKE_INSTALL_FULL_LIBEXECDIR}/ferrix/ferrix-nearby-bridge")
configure_file(bridge/org.ferrix.nearby.json.in ${CMAKE_CURRENT_BINARY_DIR}/org.ferrix.nearby.json @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.ferrix.nearby.json DESTINATION lib/mozilla/native-messaging-hosts)

# ---- the add-on (packed as the Downloads add-on is: fixed order and times) -------------------
set(FERRIX_NB_XPI_FILES manifest.json look.js background.js icons/nearby.svg)
set(FERRIX_NB_XPI_STAGE "${CMAKE_CURRENT_BINARY_DIR}/xpi")
set(FERRIX_NB_XPI_STAGED "")
foreach(file IN LISTS FERRIX_NB_XPI_FILES)
    if(file STREQUAL "look.js")
        set(source "${FERRIX_NEARBY_LOOK_DIR}/extension/look.js")
    else()
        set(source "${CMAKE_CURRENT_SOURCE_DIR}/extension/${file}")
    endif()
    add_custom_command(OUTPUT ${FERRIX_NB_XPI_STAGE}/${file}
        COMMAND ${CMAKE_COMMAND} -E copy ${source} ${FERRIX_NB_XPI_STAGE}/${file}
        DEPENDS ${source}
        VERBATIM)
    list(APPEND FERRIX_NB_XPI_STAGED ${FERRIX_NB_XPI_STAGE}/${file})
endforeach()
set(FERRIX_NB_XPI "${CMAKE_CURRENT_BINARY_DIR}/ferrix-nearby.xpi")
add_custom_command(OUTPUT ${FERRIX_NB_XPI}
    COMMAND ${CMAKE_COMMAND} -E rm -f ${FERRIX_NB_XPI}
    COMMAND ${CMAKE_COMMAND} -E env TZ=UTC ${CMAKE_COMMAND} -E tar cf ${FERRIX_NB_XPI} --format=zip "--mtime=2026-01-01 00:00:00 UTC"
            -- ${FERRIX_NB_XPI_FILES}
    WORKING_DIRECTORY ${FERRIX_NB_XPI_STAGE}
    DEPENDS ${FERRIX_NB_XPI_STAGED}
    COMMENT "Packing ferrix-nearby.xpi"
    VERBATIM)
add_custom_target(ferrix-nearby-xpi ALL DEPENDS ${FERRIX_NB_XPI})
install(FILES ${FERRIX_NB_XPI} DESTINATION ${CMAKE_INSTALL_DATADIR}/ferrix/firefox)

# ---- tests (not installed) ------------------------------------------------------------------
#   tests/run-bridge-tests.sh BUILD_DIR
# The same bridge plus FERRIX_NEARBY_TEST_PARENT (a test can't run it as Firefox's child).
qt_add_executable(ferrix-nearby-bridge-test EXCLUDE_FROM_ALL ${FERRIX_NEARBY_BRIDGE_SOURCES})
ferrix_nearby_bridge(ferrix-nearby-bridge-test)
target_compile_definitions(ferrix-nearby-bridge-test PRIVATE FERRIX_NEARBY_BRIDGE_TEST=1)

qt_add_executable(ferrix-nearby-window-fake EXCLUDE_FROM_ALL tests/fake-window.cpp)
target_link_libraries(ferrix-nearby-window-fake PRIVATE Qt6::Core Qt6::DBus)
