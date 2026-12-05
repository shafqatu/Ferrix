# ferrix-open: the one way Ferrix's confined apps (Ferrix Reader, Mail) start
# other apps. It checks what they ask for (links: http, https, mailto; files
# and folders: the home folder's visible folders, the person's drives, Mail's
# opened attachments; never programs) and asks systemd --user to start the
# app in app.slice. Qt Core and D-Bus only. The sealed apps (src/seal) reach it
# through ferrix-open.socket (relay.h). Installed in /usr/libexec, with
# its own AppArmor profile (mkosi.extra/etc/apparmor.d/ferrix.open).

# The checks and the desktop-entry logic, shared with the tests
add_library(ferrix-open-core STATIC
    opencheck.cpp opencheck.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
)
target_include_directories(ferrix-open-core PUBLIC ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-open-core PUBLIC Qt6::Core)

qt_add_executable(ferrix-open main.cpp launch.cpp launch.h relay.cpp relay.h)
target_link_libraries(ferrix-open PRIVATE ferrix-open-core Qt6::DBus)
install(TARGETS ferrix-open RUNTIME DESTINATION libexec)
# The sealed apps' way to it (relay.h): a socket systemd --user listens on, one
# ferrix-open per request (enabled for every account in mkosi.postinst.chroot)
install(FILES ferrix-open.socket ferrix-open@.service DESTINATION lib/systemd/user)

# Tests of the checks, and of ferrix-open itself with --dry-run (nothing is
# started). Build with `ninja ferrix-open-tests`, then run it; it makes its
# own folders. Not installed.
qt_add_executable(ferrix-open-tests EXCLUDE_FROM_ALL tests/tests.cpp)
target_link_libraries(ferrix-open-tests PRIVATE ferrix-open-core)
target_compile_definitions(ferrix-open-tests PRIVATE FERRIX_OPEN_BINARY="$<TARGET_FILE:ferrix-open>")
add_dependencies(ferrix-open-tests ferrix-open)
