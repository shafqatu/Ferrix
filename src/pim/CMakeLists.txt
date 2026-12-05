# Calendars and contacts: ferrix-pim, the per-person service behind Ferrix
# Calendar, Ferrix Contacts, Control Panel › Accounts, Mail's invitations and
# address completion, the clock panel's Today and the top bar's next event.
#
#   ferrix-pim                /usr/libexec/ferrix; started by its sockets (ferrix-pim.socket),
#                             sealed (src/seal, spec "pim"): the network and the keyring's socket
#   ferrix-pim-core           what the service does, as a library its tests link
#   ferrix-pim-client         the apps' side of the socket (Calendar, Contacts, Control Panel,
#                             the shell, Nearby; Mail uses its narrow socket)
#   ferrix-pim-tests          `ninja ferrix-pim-tests`, not installed
#
# iCalendar is libical's (libical3t64); vCard, CalDAV/CardDAV, Microsoft Graph,
# holidays and the store (SQLite) are Ferrix's own code.
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PIM_ICAL REQUIRED IMPORTED_TARGET libical>=3.0)
pkg_check_modules(PIM_SQLITE REQUIRED IMPORTED_TARGET sqlite3>=3.40)

add_library(ferrix-pim-core STATIC
    core/wire.h
    core/accountsfile.cpp core/accountsfile.h
    core/ical.cpp core/ical.h
    core/vcard.cpp core/vcard.h
    core/store.cpp core/store.h
    core/holidays.cpp core/holidays.h
    core/dav.cpp core/dav.h
    core/graph.cpp core/graph.h
    core/signin.h
    # Mail's keyring client and sign-in code, under the service's own name ("org.ferrix.Pim")
    ${CMAKE_SOURCE_DIR}/mail/secrets.cpp ${CMAKE_SOURCE_DIR}/mail/secrets_keyring.cpp ${CMAKE_SOURCE_DIR}/mail/secrets.h
    ${CMAKE_SOURCE_DIR}/mail/oauth.cpp ${CMAKE_SOURCE_DIR}/mail/oauth.h
    ${CMAKE_SOURCE_DIR}/mail/accounts.cpp ${CMAKE_SOURCE_DIR}/mail/accounts.h
)
target_include_directories(ferrix-pim-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core ${CMAKE_SOURCE_DIR}/mail ${CMAKE_SOURCE_DIR}/common)
target_compile_definitions(ferrix-pim-core PRIVATE FERRIX_SECRETS_SCHEMA="org.ferrix.Pim" FERRIX_SECRETS_LABEL="Ferrix calendars and contacts: "
                           FERRIX_SECRETS_FOLDER="pim")
target_link_libraries(ferrix-pim-core PUBLIC Qt6::Core Qt6::Gui Qt6::Network PkgConfig::PIM_ICAL PkgConfig::PIM_SQLITE)

target_compile_options(ferrix-pim-core PRIVATE -Wall -Wextra)
set_target_properties(ferrix-pim-core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# The service
qt_add_executable(ferrix-pim
    service/main.cpp
    service/service.cpp service/service.h
    service/sync.cpp service/calendar.cpp service/contacts.cpp service/invites.cpp service/reminders.cpp
)
target_include_directories(ferrix-pim PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/service)
target_link_libraries(ferrix-pim PRIVATE ferrix-pim-core)
target_compile_options(ferrix-pim PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
install(TARGETS ferrix-pim RUNTIME DESTINATION libexec)
install(FILES data/ferrix-pim.service DESTINATION lib/systemd/user)

# One question from a shell, for tests and the image's checks
qt_add_executable(ferrix-pim-ask tests/ask.cpp core/wire.h)
target_include_directories(ferrix-pim-ask PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ferrix-pim-ask PRIVATE Qt6::Core Qt6::Network)
install(TARGETS ferrix-pim-ask RUNTIME DESTINATION libexec)

# The apps' side of the socket (and contact pictures for QML)
find_package(Qt6 6.8 REQUIRED COMPONENTS Qml Quick)
add_library(ferrix-pim-client STATIC client/pimclient.cpp client/pimclient.h core/wire.h)
target_include_directories(ferrix-pim-client PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/client ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ferrix-pim-client PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick)
set_target_properties(ferrix-pim-client PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(ferrix-pim-client PRIVATE -Wall -Wextra)

# CalDAV/CardDAV against a pretend server, with hostile answers (run it under AddressSanitizer)
qt_add_executable(ferrix-pim-davtest EXCLUDE_FROM_ALL tests/davtest.cpp)
target_link_libraries(ferrix-pim-davtest PRIVATE ferrix-pim-core)

qt_add_executable(ferrix-pim-tests EXCLUDE_FROM_ALL tests/tests.cpp)
target_link_libraries(ferrix-pim-tests PRIVATE ferrix-pim-core)
