# Older versions of people's files: ferrix-versiond, the system service that
# sets a file's old state aside whenever a program is about to change it
# (fanotify), and its client, the Versions singleton behind Files' "Older
# versions" view and Control Panel › Backup's card.
#
#   ferrix-versiond          /usr/libexec/ferrix; root, started at boot
#   ferrix-versions-core     the store and the rules, for the service and its tests
#   ferrix-versions-compare  what's different between two versions: words, cells
#   ferrix-versions-client   the apps' side (D-Bus)
#   ferrix-versions-tests    `ninja ferrix-versions-tests`, not installed
#   ferrix-versions-trial    the watching, tried on a folder by hand; not installed
find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus Qml Test)
find_package(PkgConfig REQUIRED)
pkg_check_modules(VERSIONS_SQLITE REQUIRED IMPORTED_TARGET sqlite3>=3.43)

add_library(ferrix-versions-core STATIC core/rules.cpp core/rules.h core/store.cpp core/store.h core/opens.cpp core/opens.h)
target_include_directories(ferrix-versions-core PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-versions-core PUBLIC Qt6::Core PkgConfig::VERSIONS_SQLITE)
target_compile_options(ferrix-versions-core PRIVATE -Wall -Wextra)

add_library(ferrix-versions-watch STATIC EXCLUDE_FROM_ALL service/gate.cpp service/gate.h service/watch.cpp service/watch.h)
target_link_libraries(ferrix-versions-watch PUBLIC ferrix-versions-core)
target_compile_options(ferrix-versions-watch PRIVATE -Wall -Wextra)

add_executable(ferrix-versiond service/main.cpp service/service.cpp service/service.h ${CMAKE_SOURCE_DIR}/capture/trust.cpp)
target_include_directories(ferrix-versiond PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-versiond PRIVATE ferrix-versions-watch Qt6::DBus)
target_compile_options(ferrix-versiond PRIVATE -Wall -Wextra)
install(TARGETS ferrix-versiond RUNTIME DESTINATION libexec/ferrix)
install(FILES data/ferrix-versiond.service DESTINATION lib/systemd/system)
install(FILES data/org.ferrix.Versions.conf DESTINATION share/dbus-1/system.d)
install(FILES data/org.ferrix.versions.policy DESTINATION share/polkit-1/actions)

# What's different between two versions (Files and the tests)
add_library(ferrix-versions-compare STATIC EXCLUDE_FROM_ALL client/compare.cpp client/compare.h)
target_include_directories(ferrix-versions-compare PUBLIC client)
target_link_libraries(ferrix-versions-compare PUBLIC Qt6::Core)
target_compile_options(ferrix-versions-compare PRIVATE -Wall -Wextra)

# The Versions singleton (module Ferrix.Versions): Files, Control Panel
add_library(ferrix-versions-client STATIC EXCLUDE_FROM_ALL client/versionsclient.cpp client/versionsclient.h)
target_include_directories(ferrix-versions-client PUBLIC client PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-versions-client PUBLIC Qt6::Core Qt6::DBus Qt6::Qml)
set_target_properties(ferrix-versions-client ferrix-versions-compare PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(ferrix-versions-client PRIVATE -Wall -Wextra)

add_executable(ferrix-versions-tests EXCLUDE_FROM_ALL tests/tests.cpp tests/compare.cpp)
target_link_libraries(ferrix-versions-tests PRIVATE ferrix-versions-core ferrix-versions-compare Qt6::Test)
add_executable(ferrix-versions-trial EXCLUDE_FROM_ALL tests/trial.cpp)
target_link_libraries(ferrix-versions-trial PRIVATE ferrix-versions-watch)
