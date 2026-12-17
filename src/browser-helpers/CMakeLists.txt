# Ferrix Passwords and Ferrix Downloads in Chrome-type browsers from the
# Ferrix Store (Flathub's Chrome, Edge, Brave and Chromium). See README.md.
#
#   ferrix-browser-shim         static, in each browser's sandbox: /etc/ferrix/browser-helpers/
#                               (Chrome, Edge, Brave see it as /run/host/etc/...) and the
#                               Chromium extension's folder; its native-messaging host
#   ferrix-browser-host         /usr/libexec/ferrix/: one per connection to the browser socket,
#                               checks the browser, then becomes the extension's bridge
#   ferrix-browser-helpers      /usr/lib/ferrix/: setup, enable, disable, status (the Control
#                               Panel, Welcome and Ferrix Store call it)
#   ferrix-passwords.crx, ferrix-downloads.crx, updates.xml
#                               the extensions, signed (tools/pack-crx.cpp), from the Firefox
#                               add-ons' own sources (passwords-firefox, downloads-firefox)
#   policies                    /etc/opt/chrome, /etc/opt/edge, /etc/brave: force-installed
#                               from those files; Chromium: its extension point's folder
#   ferrix-browser-helpers.socket, ferrix-browser-helpers@.service, tmpfiles.d
#
# Tests: tests/run-host-tests.sh BUILD_DIR (the socket, the host, both bridges,
# the keyring, in bwrap sandboxes playing the browsers) and
# tests/chrome-extensions-test.mjs (node: the extensions as Chrome runs them).
include(GNUInstallDirs)
enable_language(C)
find_package(OpenSSL 3.0 REQUIRED COMPONENTS Crypto)
find_program(FERRIX_RSVG_CONVERT rsvg-convert REQUIRED)

set(FERRIX_BROWSER_HELPERS_ETC "/etc/ferrix/browser-helpers")
set(FERRIX_BROWSER_HELPERS_CHROMIUM "${CMAKE_INSTALL_FULL_DATADIR}/ferrix/browser-helpers/chromium")
set(FERRIX_BROWSER_HELPERS_LIBEXEC "${CMAKE_INSTALL_FULL_LIBEXECDIR}/ferrix")
# The extensions' signing keys: an extension's id comes from its key, so the
# same keys keep the same ids from one build to the next. Made here the first
# time (RSA-2048, mode 0600) when the folder has none; a release build can
# point this at keys kept with the release keys (README.md).
set(FERRIX_CRX_KEY_DIR "${CMAKE_BINARY_DIR}/browser-helpers-keys" CACHE PATH
    "Where the Chrome-type extensions' signing keys are (made when missing)")
# Flatpak's name for this computer's kind of chip
set(FERRIX_FLATPAK_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
if(FERRIX_FLATPAK_ARCH STREQUAL "arm64")
    set(FERRIX_FLATPAK_ARCH "aarch64")
elseif(FERRIX_FLATPAK_ARCH STREQUAL "amd64" OR FERRIX_FLATPAK_ARCH STREQUAL "AMD64")
    set(FERRIX_FLATPAK_ARCH "x86_64")
endif()

set(GEN "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(PW_SRC "${CMAKE_SOURCE_DIR}/passwords-firefox/extension")
set(DL_SRC "${CMAKE_SOURCE_DIR}/downloads-firefox/extension")

# ---- packing an extension (build time only) ---------------------------------------------------------------
add_executable(ferrix-pack-crx tools/pack-crx.cpp)
target_link_libraries(ferrix-pack-crx PRIVATE OpenSSL::Crypto)
target_compile_options(ferrix-pack-crx PRIVATE -Wall -Wextra)

function(ferrix_version out manifest)
    file(READ "${manifest}" json)
    string(JSON version GET "${json}" version)
    set(${out} "${version}" PARENT_SCOPE)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${manifest}")
endfunction()
ferrix_version(FERRIX_PASSWORDS_CRX_VERSION "${PW_SRC}/manifest.chrome.json")
ferrix_version(FERRIX_DOWNLOADS_CRX_VERSION "${DL_SRC}/manifest.chrome.json")

# ferrix_crx(NAME ICON SVG FILES dest=source...): stage, zip (fixed order and
# times, as the .xpi files) and sign ferrix-NAME.crx; its id in NAME.id
function(ferrix_crx name icon)
    set(stage "${CMAKE_CURRENT_BINARY_DIR}/${name}")
    set(staged "")
    set(names "")
    foreach(pair IN LISTS ARGN)
        string(REPLACE "=" ";" parts "${pair}")
        list(GET parts 0 dest)
        list(GET parts 1 source)
        add_custom_command(OUTPUT ${stage}/${dest}
            COMMAND ${CMAKE_COMMAND} -E copy ${source} ${stage}/${dest}
            DEPENDS ${source}
            VERBATIM)
        list(APPEND staged ${stage}/${dest})
        list(APPEND names ${dest})
    endforeach()
    # Chrome-type browsers want PNG icons
    foreach(size 16 32 48 128)
        set(png "icons/${name}-${size}.png")
        add_custom_command(OUTPUT ${stage}/${png}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${stage}/icons
            COMMAND ${FERRIX_RSVG_CONVERT} -w ${size} -h ${size} ${icon} -o ${stage}/${png}
            DEPENDS ${icon}
            VERBATIM)
        list(APPEND staged ${stage}/${png})
        list(APPEND names ${png})
    endforeach()
    set(zip "${CMAKE_CURRENT_BINARY_DIR}/ferrix-${name}.zip")
    add_custom_command(OUTPUT ${zip}
        COMMAND ${CMAKE_COMMAND} -E rm -f ${zip}
        # (zip keeps local times: TZ=UTC so every build machine writes the same ones)
        COMMAND ${CMAKE_COMMAND} -E env TZ=UTC ${CMAKE_COMMAND} -E tar cf ${zip} --format=zip "--mtime=2026-01-01 00:00:00 UTC"
                -- ${names}
        WORKING_DIRECTORY ${stage}
        DEPENDS ${staged}
        COMMENT "Packing ferrix-${name} for Chrome-type browsers"
        VERBATIM)
    set(crx "${CMAKE_CURRENT_BINARY_DIR}/ferrix-${name}.crx")
    add_custom_command(OUTPUT ${crx} ${CMAKE_CURRENT_BINARY_DIR}/${name}.id
        COMMAND ${CMAKE_COMMAND} -E make_directory ${FERRIX_CRX_KEY_DIR}
        COMMAND ferrix-pack-crx ${FERRIX_CRX_KEY_DIR}/ferrix-${name}.pem ${zip} ${crx} ${CMAKE_CURRENT_BINARY_DIR}/${name}.id
        DEPENDS ${zip} ferrix-pack-crx
        COMMENT "Signing ferrix-${name}.crx"
        VERBATIM)
endfunction()

ferrix_crx(passwords "${PW_SRC}/icons/passwords.svg"
    "manifest.json=${PW_SRC}/manifest.chrome.json"
    "chrome-background.js=${PW_SRC}/chrome-background.js"
    "background.js=${PW_SRC}/background.js"
    "look.js=${PW_SRC}/look.js"
    "forms.js=${PW_SRC}/forms.js"
    "panels.js=${PW_SRC}/panels.js"
    "content.js=${PW_SRC}/content.js"
    "passkeys.js=${PW_SRC}/passkeys.js"
    "passkeys-page.js=${PW_SRC}/passkeys-page.js")
ferrix_crx(downloads "${DL_SRC}/icons/downloads.svg"
    "manifest.json=${DL_SRC}/manifest.chrome.json"
    "chrome-background.js=${DL_SRC}/chrome-background.js"
    "background.js=${DL_SRC}/background.js"
    "look.js=${PW_SRC}/look.js"
    "checksum.js=${DL_SRC}/checksum.js"
    "panel.js=${DL_SRC}/panel.js")

# ---- what names the ids (generate.cmake) --------------------------------------------------------------------
set(FERRIX_HELPERS_GENERATED
    ${GEN}/extension-ids.h
    ${GEN}/ferrix-browser-helpers
    ${GEN}/etc/updates.xml ${GEN}/etc/policy.json
    ${GEN}/chromium/updates.xml ${GEN}/chromium/policy.json
    ${GEN}/chromium/native-messaging-hosts/org.ferrix.passwords.json
    ${GEN}/chromium/native-messaging-hosts/org.ferrix.downloads.json)
add_custom_command(OUTPUT ${GEN}/generated.stamp
    BYPRODUCTS ${FERRIX_HELPERS_GENERATED}
    COMMAND ${CMAKE_COMMAND}
            -DPASSWORDS_ID_FILE=${CMAKE_CURRENT_BINARY_DIR}/passwords.id
            -DDOWNLOADS_ID_FILE=${CMAKE_CURRENT_BINARY_DIR}/downloads.id
            -DPASSWORDS_VERSION=${FERRIX_PASSWORDS_CRX_VERSION}
            -DDOWNLOADS_VERSION=${FERRIX_DOWNLOADS_CRX_VERSION}
            -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
            -DOUT_DIR=${GEN}
            -DHOST_ETC_DIR=${FERRIX_BROWSER_HELPERS_ETC}
            -DCHROMIUM_DIR=${FERRIX_BROWSER_HELPERS_CHROMIUM}
            -DHELPERS_LIBEXEC=${FERRIX_BROWSER_HELPERS_LIBEXEC}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/generate.cmake
    COMMAND ${CMAKE_COMMAND} -E touch ${GEN}/generated.stamp
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/passwords.id ${CMAKE_CURRENT_BINARY_DIR}/downloads.id
            ${CMAKE_CURRENT_SOURCE_DIR}/generate.cmake ${CMAKE_CURRENT_SOURCE_DIR}/ferrix-browser-helpers.in
            ${CMAKE_CURRENT_BINARY_DIR}/ferrix-passwords.crx ${CMAKE_CURRENT_BINARY_DIR}/ferrix-downloads.crx
    COMMENT "Naming the extensions' ids in the policies, updates.xml and ferrix-browser-host"
    VERBATIM)
add_custom_target(ferrix-browser-extensions ALL DEPENDS ${GEN}/generated.stamp)

# ---- the shim: static, so it runs in any browser's sandbox (whatever its runtime's C library) ----------
add_executable(ferrix-browser-shim shim.c)
set_target_properties(ferrix-browser-shim PROPERTIES AUTOMOC OFF)
target_compile_options(ferrix-browser-shim PRIVATE -Os -Wall -Wextra)
target_link_options(ferrix-browser-shim PRIVATE -static)

# ---- the host ---------------------------------------------------------------------------------------------
function(ferrix_browser_host target)
    add_dependencies(${target} ferrix-browser-extensions)
    set_target_properties(${target} PROPERTIES AUTOMOC OFF)
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${GEN})
    target_compile_definitions(${target} PRIVATE
        FERRIX_PASSWORDS_BRIDGE="${FERRIX_BROWSER_HELPERS_LIBEXEC}/ferrix-passwords-bridge"
        FERRIX_DOWNLOADS_BRIDGE="${FERRIX_BROWSER_HELPERS_LIBEXEC}/ferrix-downloads-bridge")
    target_compile_options(${target} PRIVATE -Wall -Wextra)
endfunction()
add_executable(ferrix-browser-host host.c)
ferrix_browser_host(ferrix-browser-host)
# Test builds only (never installed): FERRIX_BROWSER_TEST_*_BRIDGE start a build folder's bridges
add_executable(ferrix-browser-host-test EXCLUDE_FROM_ALL host.c)
ferrix_browser_host(ferrix-browser-host-test)
target_compile_definitions(ferrix-browser-host-test PRIVATE FERRIX_BROWSER_HOST_TEST=1)

# ---- installing -------------------------------------------------------------------------------------------
install(TARGETS ferrix-browser-host RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/ferrix)
install(PROGRAMS ${GEN}/ferrix-browser-helpers DESTINATION lib/ferrix)

# Chrome, Edge and Brave: the computer's /etc is /run/host/etc in their sandbox,
# and each one's Flathub wrapper takes the policy files it finds there
install(TARGETS ferrix-browser-shim RUNTIME DESTINATION ${FERRIX_BROWSER_HELPERS_ETC})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ferrix-passwords.crx ${CMAKE_CURRENT_BINARY_DIR}/ferrix-downloads.crx ${GEN}/etc/updates.xml
        DESTINATION ${FERRIX_BROWSER_HELPERS_ETC})
foreach(dir /etc/opt/chrome/policies/managed /etc/opt/edge/policies/managed /etc/brave/policies/managed)
    install(FILES ${GEN}/etc/policy.json DESTINATION ${dir} RENAME ferrix-helpers.json)
endforeach()

# Chromium: its extension point's folder (tmpfiles.d links it into /var/lib/flatpak/extension)
install(TARGETS ferrix-browser-shim RUNTIME DESTINATION ${FERRIX_BROWSER_HELPERS_CHROMIUM})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ferrix-passwords.crx ${CMAKE_CURRENT_BINARY_DIR}/ferrix-downloads.crx ${GEN}/chromium/updates.xml
        DESTINATION ${FERRIX_BROWSER_HELPERS_CHROMIUM})
install(FILES ${GEN}/chromium/policy.json DESTINATION ${FERRIX_BROWSER_HELPERS_CHROMIUM}/policies/managed RENAME ferrix-helpers.json)
install(FILES ${GEN}/chromium/native-messaging-hosts/org.ferrix.passwords.json ${GEN}/chromium/native-messaging-hosts/org.ferrix.downloads.json
        DESTINATION ${FERRIX_BROWSER_HELPERS_CHROMIUM}/native-messaging-hosts)
set(FLATPAK_ARCH "${FERRIX_FLATPAK_ARCH}")
set(CHROMIUM_DIR "${FERRIX_BROWSER_HELPERS_CHROMIUM}")
configure_file(data/ferrix-browser-helpers.tmpfiles.in ${CMAKE_CURRENT_BINARY_DIR}/ferrix-browser-helpers.tmpfiles @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ferrix-browser-helpers.tmpfiles DESTINATION lib/tmpfiles.d RENAME ferrix-browser-helpers.conf)

# The socket (enabled for everyone in mkosi.postinst.chroot) and one service per connection
set(FERRIX_BROWSER_HOST "${FERRIX_BROWSER_HELPERS_LIBEXEC}/ferrix-browser-host")
configure_file(data/ferrix-browser-helpers@.service.in ${CMAKE_CURRENT_BINARY_DIR}/ferrix-browser-helpers@.service @ONLY)
install(FILES data/ferrix-browser-helpers.socket ${CMAKE_CURRENT_BINARY_DIR}/ferrix-browser-helpers@.service
        DESTINATION lib/systemd/user)
