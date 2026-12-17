# Web apps: Netflix, Teams, WhatsApp or any site as an app of its own (docs/design.md, "Web apps").
#
#   ferrix-site                       /usr/bin: list, turn on and off, start (the .desktop Exec),
#                                     the top bar's commands, Make App, Google's video module
#   catalog/<id>.json                 /usr/share/ferrix/sites: the apps Control Panel lists
#   ferrix-webapps-bridge             /usr/libexec/ferrix: ferrix-site again, as the native
#                                     host of the Make App add-on (it checks its own name)
#   org.ferrix.webapps.json           /usr/lib/mozilla/native-messaging-hosts
#   ferrix-webapps.xpi                /usr/share/ferrix/firefox, force-installed by policies.json
# The walls are /etc/apparmor.d/ferrix.sites (mkosi.extra, made by make-apparmor.py from the
# catalog); the look of an app's window is site-app.css and ferrix.cfg's web-app mode.
include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SITES_ARCHIVE REQUIRED IMPORTED_TARGET libarchive)
find_package(Qt6 REQUIRED COMPONENTS Network)

qt_add_executable(ferrix-site
    main.cpp
    site.cpp site.h
    widevine.cpp widevine.h
    icon.cpp icon.h
    net.cpp net.h
    # Firefox's native-messaging framing, as the Downloads bridge has it
    ../downloads-firefox/bridge/framing.cpp ../downloads-firefox/bridge/framing.h
    # Your browser: web apps open in Chrome, Edge, Brave or Chromium too
    ${CMAKE_SOURCE_DIR}/common/browsers.cpp ${CMAKE_SOURCE_DIR}/common/browsers.h
    ${CMAKE_SOURCE_DIR}/common/chromiumflags.cpp ${CMAKE_SOURCE_DIR}/common/chromiumflags.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
)
target_include_directories(ferrix-site PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-site PRIVATE Qt6::Core Qt6::Gui Qt6::Network Qt6::DBus PkgConfig::SITES_ARCHIVE)
target_compile_options(ferrix-site PRIVATE -Wall -Wextra)
install(TARGETS ferrix-site RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# Your browser (src/common/browsers.h, Control Panel › Browser): ferrix-browser gets
# Chrome, Edge, Brave or Chromium through Ferrix Store's helper, at sign-in for the
# one picked in Welcome (wayfire.ini's autostart), and makes it the default
qt_add_executable(ferrix-browser
    browser.cpp
    ${CMAKE_SOURCE_DIR}/common/browsers.cpp ${CMAKE_SOURCE_DIR}/common/browsers.h
    ${CMAKE_SOURCE_DIR}/common/chromiumflags.cpp ${CMAKE_SOURCE_DIR}/common/chromiumflags.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
)
target_include_directories(ferrix-browser PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-browser PRIVATE Qt6::Core Qt6::DBus)
# (no windows: the person's language through src/language's loader without its window parts)
if(TARGET ferrixlanguagecore)
    target_link_libraries(ferrix-browser PRIVATE ferrixlanguagecore)
endif()
target_compile_options(ferrix-browser PRIVATE -Wall -Wextra)
install(TARGETS ferrix-browser RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

file(GLOB FERRIX_SITES_CATALOG ${CMAKE_CURRENT_SOURCE_DIR}/catalog/*.json)
install(FILES ${FERRIX_SITES_CATALOG} DESTINATION ${CMAKE_INSTALL_DATADIR}/ferrix/sites)

# The add-on's host is the same program under another name
install(CODE "file(MAKE_DIRECTORY \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_LIBEXECDIR}/ferrix\")
    file(CREATE_LINK ${CMAKE_INSTALL_FULL_BINDIR}/ferrix-site \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_LIBEXECDIR}/ferrix/ferrix-webapps-bridge\" SYMBOLIC)")
set(FERRIX_WEBAPPS_BRIDGE "${CMAKE_INSTALL_FULL_LIBEXECDIR}/ferrix/ferrix-webapps-bridge")
configure_file(org.ferrix.webapps.json.in ${CMAKE_CURRENT_BINARY_DIR}/org.ferrix.webapps.json @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.ferrix.webapps.json DESTINATION lib/mozilla/native-messaging-hosts)

# ---- the Make App add-on (packed as the Downloads add-on is: fixed order and times)
set(FERRIX_WA_XPI_FILES manifest.json popup.html popup.css popup.js icons/webapps.svg)
set(FERRIX_WA_XPI_STAGE "${CMAKE_CURRENT_BINARY_DIR}/xpi")
set(FERRIX_WA_XPI_STAGED "")
foreach(file IN LISTS FERRIX_WA_XPI_FILES)
    add_custom_command(OUTPUT ${FERRIX_WA_XPI_STAGE}/${file}
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/extension/${file} ${FERRIX_WA_XPI_STAGE}/${file}
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/extension/${file}
        VERBATIM)
    list(APPEND FERRIX_WA_XPI_STAGED ${FERRIX_WA_XPI_STAGE}/${file})
endforeach()
set(FERRIX_WA_XPI "${CMAKE_CURRENT_BINARY_DIR}/ferrix-webapps.xpi")
add_custom_command(OUTPUT ${FERRIX_WA_XPI}
    COMMAND ${CMAKE_COMMAND} -E rm -f ${FERRIX_WA_XPI}
    COMMAND ${CMAKE_COMMAND} -E env TZ=UTC ${CMAKE_COMMAND} -E tar cf ${FERRIX_WA_XPI} --format=zip "--mtime=2026-01-01 00:00:00 UTC"
            -- ${FERRIX_WA_XPI_FILES}
    WORKING_DIRECTORY ${FERRIX_WA_XPI_STAGE}
    DEPENDS ${FERRIX_WA_XPI_STAGED}
    COMMENT "Packing ferrix-webapps.xpi"
    VERBATIM)
add_custom_target(ferrix-webapps-xpi ALL DEPENDS ${FERRIX_WA_XPI})
install(FILES ${FERRIX_WA_XPI} DESTINATION ${CMAKE_INSTALL_DATADIR}/ferrix/firefox)
