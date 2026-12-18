# Travel mode (CONTRACT.md): what you don't need on the trip stays at home,
# sealed on a drive, and comes back when you do.
#
#   core/                                            the trip itself: copied, compared, taken off, unpacked
#   /usr/libexec/ferrix/ferrix-travel-engine         org.ferrix.Travel, in the session: does it, window or not
#   /usr/bin/ferrix-travel                           the windows (org.ferrix.Travel)
#   /usr/libexec/ferrix/ferrix-travel-sweep          root's part: the empty space, the journal, TRIM
find_package(Qt6 REQUIRED COMPONENTS DBus Network Test)

add_library(ferrixtravelcore STATIC
    core/files.cpp core/files.h core/tarstream.cpp core/tarstream.h core/erase.cpp core/erase.h
    core/restic.cpp core/restic.h core/trip.cpp core/trip.h core/tracestext.cpp core/tracestext.h
)
target_include_directories(ferrixtravelcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrixtravelcore PUBLIC Qt6::Core)
target_compile_options(ferrixtravelcore PRIVATE -Wall -Wextra)

# Tests (not installed): make tests APP=travel. The trial is one trip's step as a
# program that can be killed anywhere; the hooks for that are in it only.
set(FERRIX_TRAVEL_CORE core/files.cpp core/tarstream.cpp core/erase.cpp core/restic.cpp core/trip.cpp core/tracestext.cpp)
foreach(program ferrix-travel-trial ferrix-travel-tests ferrix-travel-kills-tests)
    qt_add_executable(${program} EXCLUDE_FROM_ALL ${FERRIX_TRAVEL_CORE} tests/fakehelpers.h)
    target_include_directories(${program} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core ${CMAKE_CURRENT_SOURCE_DIR}/tests ${CMAKE_SOURCE_DIR}/common)
    target_link_libraries(${program} PRIVATE Qt6::Core Qt6::Test)
    target_compile_definitions(${program} PRIVATE FERRIX_TRAVEL_TESTHOOKS)
    target_compile_options(${program} PRIVATE -Wall -Wextra)
endforeach()
target_sources(ferrix-travel-trial PRIVATE tests/trial.cpp)
# (the locks are ferrix-securityd's: src/securityd)
foreach(program ferrix-travel-tests ferrix-travel-kills-tests)
    target_sources(${program} PRIVATE tests/tst_travel.cpp locks/locks.cpp locks/locks.h)
    add_dependencies(${program} ferrix-travel-trial)
endforeach()
# (killing a trip at every step: minutes, in a program of its own)
target_compile_definitions(ferrix-travel-kills-tests PRIVATE FERRIX_TRAVEL_KILLS)
# (older versions against a stand-in service, on a bus of its own)
qt_add_executable(ferrix-travel-versions-tests EXCLUDE_FROM_ALL tests/tst_versions.cpp engine/olderversions.cpp engine/olderversions.h ${FERRIX_TRAVEL_CORE})
target_include_directories(ferrix-travel-versions-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core ${CMAKE_CURRENT_SOURCE_DIR}/engine ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-travel-versions-tests PRIVATE Qt6::Core Qt6::DBus Qt6::Test)
target_compile_options(ferrix-travel-versions-tests PRIVATE -Wall -Wextra)

# The engine, in the session
find_package(PkgConfig REQUIRED)
pkg_check_modules(TRAVEL_SQLITE REQUIRED IMPORTED_TARGET sqlite3>=3.40)
if(NOT TARGET ferrix-keyring-client)
    find_package(OpenSSL 3.2 REQUIRED COMPONENTS Crypto)
    add_library(ferrix-keyring-client STATIC
        ${CMAKE_SOURCE_DIR}/keyring/client/keyringclient.cpp ${CMAKE_SOURCE_DIR}/keyring/client/keyringclient.h
        ${CMAKE_SOURCE_DIR}/keyring/client/sessioncrypto.cpp ${CMAKE_SOURCE_DIR}/keyring/client/sessioncrypto.h)
    target_include_directories(ferrix-keyring-client PUBLIC ${CMAKE_SOURCE_DIR}/keyring/client)
    target_link_libraries(ferrix-keyring-client PUBLIC Qt6::Core Qt6::DBus OpenSSL::Crypto)
endif()
qt_add_executable(ferrix-travel-engine
    engine/main.cpp engine/engine.cpp engine/engine.h engine/helpers.cpp engine/helpers.h
    engine/olderversions.cpp engine/olderversions.h
    ${CMAKE_SOURCE_DIR}/common/travelstate.h
    ${CMAKE_SOURCE_DIR}/common/protectedcaller.cpp ${CMAKE_SOURCE_DIR}/common/protectedcaller.h
    ${CMAKE_SOURCE_DIR}/capture/trust.cpp ${CMAKE_SOURCE_DIR}/capture/trust.hpp
    ${CMAKE_SOURCE_DIR}/backup/backupcore.cpp ${CMAKE_SOURCE_DIR}/backup/backupcore.h
    ${CMAKE_SOURCE_DIR}/pim/core/accountsfile.cpp ${CMAKE_SOURCE_DIR}/pim/core/accountsfile.h
    ${CMAKE_SOURCE_DIR}/mail/secrets.cpp ${CMAKE_SOURCE_DIR}/mail/secrets_keyring.cpp ${CMAKE_SOURCE_DIR}/mail/secrets.h
)
# (cloud drives' key, for a trip that waits in one)
target_compile_definitions(ferrix-travel-engine PRIVATE FERRIX_SECRETS_SCHEMA="org.ferrix.Clouds" FERRIX_SECRETS_LABEL="Ferrix cloud drives: "
                           FERRIX_SECRETS_FOLDER="clouds")
target_include_directories(ferrix-travel-engine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine ${CMAKE_SOURCE_DIR}/backup ${CMAKE_SOURCE_DIR}/clouds/common
                           ${CMAKE_SOURCE_DIR}/pim/core ${CMAKE_SOURCE_DIR}/mail)
target_link_libraries(ferrix-travel-engine PRIVATE ferrixtravelcore ferrix-keyring-client Qt6::DBus Qt6::Network PkgConfig::TRAVEL_SQLITE)
target_compile_options(ferrix-travel-engine PRIVATE -Wall -Wextra)
install(TARGETS ferrix-travel-engine RUNTIME DESTINATION libexec/ferrix)
install(FILES data/ferrix-travel-engine.service data/ferrix-travel-signin.service DESTINATION lib/systemd/user)
install(FILES data/org.ferrix.Travel.service DESTINATION share/dbus-1/services)

# The windows. Cards and tones are those of "Check for viruses" (src/viruscheck/window)
qt_add_executable(ferrix-travel
    window/main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/common/activation.cpp ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/sysfacts.cpp ${CMAKE_SOURCE_DIR}/common/sysfacts.h
    ${CMAKE_SOURCE_DIR}/common/themeicon.cpp ${CMAKE_SOURCE_DIR}/common/themeicon.h
)
set(FERRIX_TRAVEL_QML_FILES)
foreach(qml IN ITEMS Main Plan TravelLook Line TopRound StepHead StepPage Door TripIcon SuitcaseFrame HouseFrame PackTile TileGrid PackPage KeyRing KeyCard KeyPicker KeysPage
                     WhereArt WhereCard WherePage SealPage ReadyPage HomeArt HomePage DonePage InsidePage BackSheet PaperSheet)
    set_source_files_properties(window/${qml}.qml PROPERTIES QT_RESOURCE_ALIAS ${qml}.qml)
    list(APPEND FERRIX_TRAVEL_QML_FILES window/${qml}.qml)
endforeach()
set_source_files_properties(window/TravelLook.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
foreach(qml IN ITEMS VirusLook VirusArt VirusPath HeroCard PlainCard IconBox TwoLines ProgressLine LinkText RadioDot)
    set_source_files_properties(${CMAKE_SOURCE_DIR}/viruscheck/window/${qml}.qml PROPERTIES QT_RESOURCE_ALIAS ${qml}.qml)
    list(APPEND FERRIX_TRAVEL_QML_FILES ${CMAKE_SOURCE_DIR}/viruscheck/window/${qml}.qml)
endforeach()
set_source_files_properties(${CMAKE_SOURCE_DIR}/viruscheck/window/VirusLook.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(ferrix-travel
    URI Ferrix.Travel
    VERSION 1.0
    DEPENDENCIES QtQuick
    QML_FILES ${FERRIX_TRAVEL_QML_FILES}
    SOURCES window/travelstart.h client/travelinfo.cpp client/travelinfo.h client/tripwords.h ${CMAKE_SOURCE_DIR}/common/travelstate.h
)
target_include_directories(ferrix-travel PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/window ${CMAKE_CURRENT_SOURCE_DIR}/client ${CMAKE_SOURCE_DIR}/common ${CMAKE_SOURCE_DIR}/language)
target_link_libraries(ferrix-travel PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus ferrixuiplugin)
install(TARGETS ferrix-travel RUNTIME DESTINATION bin)
install(FILES data/org.ferrix.Travel.desktop DESTINATION share/applications)

# Root's part
add_executable(ferrix-travel-sweep sweep/main.cpp)
target_compile_options(ferrix-travel-sweep PRIVATE -Wall -Wextra)
target_link_libraries(ferrix-travel-sweep PRIVATE ${CMAKE_DL_LIBS})
install(TARGETS ferrix-travel-sweep RUNTIME DESTINATION libexec/ferrix)
install(FILES data/ferrix-travel-sweep.service DESTINATION lib/systemd/system)
install(FILES data/60-ferrix-travel.rules DESTINATION share/polkit-1/rules.d)
