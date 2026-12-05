# Cloud drives in Files: ferrix-clouds, the per-person service behind Files'
# Cloud drives and Control Panel › Accounts' Files part; the engine is
# Ferrix's own rclone build (scripts/build-rclone.sh, /usr/libexec/ferrix/ferrix-rclone).
#
#   ferrix-clouds             /usr/libexec; a user service (ferrix-clouds.socket/.service)
#   ferrix-clouds-ask         /usr/libexec; one question to the service (tests, checks)
#   ferrix-clouds-client      the apps' side of the socket (Files, Control Panel):
#                             the Clouds singleton, module Ferrix.Clouds
#
# Brought in by Files (and Control Panel), like Ferrix PDF's safe reader.
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Network Qml DBus)

qt_add_executable(ferrix-clouds
    service/main.cpp
    service/service.cpp service/service.h
    service/rclone.cpp service/rclone.h
    service/signin.cpp service/web.cpp
    common/cloudswire.h
    # The Accounts page's list (src/pim) and the keyring client and sign-in
    # helpers Mail's code has, under the service's own name ("org.ferrix.Clouds")
    ${CMAKE_SOURCE_DIR}/pim/core/accountsfile.cpp ${CMAKE_SOURCE_DIR}/pim/core/accountsfile.h
    ${CMAKE_SOURCE_DIR}/mail/secrets.cpp ${CMAKE_SOURCE_DIR}/mail/secrets_keyring.cpp ${CMAKE_SOURCE_DIR}/mail/secrets.h
    ${CMAKE_SOURCE_DIR}/mail/oauth.cpp ${CMAKE_SOURCE_DIR}/mail/oauth.h
    ${CMAKE_SOURCE_DIR}/mail/accounts.cpp ${CMAKE_SOURCE_DIR}/mail/accounts.h
)
target_include_directories(ferrix-clouds PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR}/service
                           ${CMAKE_SOURCE_DIR}/pim/core ${CMAKE_SOURCE_DIR}/mail ${CMAKE_SOURCE_DIR}/common)
target_compile_definitions(ferrix-clouds PRIVATE FERRIX_SECRETS_SCHEMA="org.ferrix.Clouds" FERRIX_SECRETS_LABEL="Ferrix cloud drives: "
                           FERRIX_SECRETS_FOLDER="clouds")
# (Qt DBus: the security service on the system bus, for the firewall's hosts)
target_link_libraries(ferrix-clouds PRIVATE Qt6::Core Qt6::Network Qt6::DBus)
target_compile_options(ferrix-clouds PRIVATE -Wall -Wextra)
install(TARGETS ferrix-clouds RUNTIME DESTINATION libexec)
install(FILES data/ferrix-clouds.service data/ferrix-clouds.socket DESTINATION lib/systemd/user)

qt_add_executable(ferrix-clouds-ask tests/ask.cpp common/cloudswire.h)
target_include_directories(ferrix-clouds-ask PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/common)
target_link_libraries(ferrix-clouds-ask PRIVATE Qt6::Core Qt6::Network)
install(TARGETS ferrix-clouds-ask RUNTIME DESTINATION libexec)

add_library(ferrix-clouds-client STATIC client/cloudsclient.cpp client/cloudsclient.h common/cloudswire.h)
target_include_directories(ferrix-clouds-client PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/client ${CMAKE_CURRENT_SOURCE_DIR}/common PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-clouds-client PUBLIC Qt6::Core Qt6::Network Qt6::Qml)
set_target_properties(ferrix-clouds-client PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(ferrix-clouds-client PRIVATE -Wall -Wextra)
