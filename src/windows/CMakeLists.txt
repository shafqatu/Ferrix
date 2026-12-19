# Windows apps (CONTRACT.md): Windows programs open, install and run like any
# Ferrix app. People never see the runtime underneath (ferrix-windows-runtime,
# /usr/lib/ferrix/windows; mkosi/wine builds it).
#
#   /usr/bin/ferrix-windows                 install, keep, open, run, remove, list, set…
#   /usr/libexec/ferrix-windows-wall        an app's walls (namespaces, its C: drive overlay,
#                                           Landlock, seccomp); started by ferrix-windows only
#   /usr/libexec/ferrix-windows-link        (the same program) links the app opens, from inside
qt_add_executable(ferrix-windows
    main.cpp
    regfile.h
    peglue.cpp peglue.h
    ${CMAKE_SOURCE_DIR}/common/peinfo.cpp ${CMAKE_SOURCE_DIR}/common/peinfo.h
    ${CMAKE_SOURCE_DIR}/common/packagekind.h ${CMAKE_SOURCE_DIR}/common/windowsdrive.h
)
target_include_directories(ferrix-windows PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
target_link_libraries(ferrix-windows PRIVATE Qt6::Core Qt6::Gui OpenSSL::Crypto)
install(TARGETS ferrix-windows RUNTIME DESTINATION bin)

# Plain C++, no Qt: it runs before the app does
add_executable(ferrix-windows-wall wall.cpp crash.h)
set_target_properties(ferrix-windows-wall PROPERTIES AUTOMOC OFF)
install(TARGETS ferrix-windows-wall RUNTIME DESTINATION libexec)
install(CODE "execute_process(COMMAND ${CMAKE_COMMAND} -E create_symlink ferrix-windows-wall \$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/libexec/ferrix-windows-link)")

# Tests of the text rules (not installed): make tests APP=windows
find_package(Qt6 REQUIRED COMPONENTS Test)
qt_add_executable(ferrix-windows-tests EXCLUDE_FROM_ALL tests/tst_windows.cpp regfile.h winrules.h crash.h)
target_include_directories(ferrix-windows-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-windows-tests PRIVATE Qt6::Core Qt6::Test)
