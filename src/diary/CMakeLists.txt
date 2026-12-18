# The locker diary and its ways back (CONTRACT.md): what every app in a locker
# did, and its whole locker put back to an earlier day.
#
#   ferrix-diary-core    the records and the ways back, for all of them and the tests
#   ferrix-diaryd        /usr/libexec/ferrix; root, started at boot: keeps the records
#   ferrix-diary         /usr/bin; as the person: what the pages ask, and the ways back
#   ferrix-diary-tests   `ninja ferrix-diary-tests`, not installed
find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus Qml Test)

add_library(ferrix-diary-core STATIC core/keys.cpp core/keys.h core/book.cpp core/book.h core/tree.cpp core/tree.h core/ways.cpp core/ways.h)
target_include_directories(ferrix-diary-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-diary-core PUBLIC Qt6::Core)
set_target_properties(ferrix-diary-core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(ferrix-diary-core PRIVATE -Wall -Wextra)

# Whose a process is, the app firewall's way (src/securityd/identity.cpp), and
# the shell told apart by the kernel (src/capture/trust.cpp)
add_executable(ferrix-diaryd service/main.cpp service/service.cpp service/service.h service/opens.cpp service/opens.h service/who.cpp service/who.h
               ${CMAKE_SOURCE_DIR}/securityd/identity.cpp ${CMAKE_SOURCE_DIR}/securityd/identity.h
               ${CMAKE_SOURCE_DIR}/capture/trust.cpp ${CMAKE_SOURCE_DIR}/common/protectedcaller.cpp)
set_target_properties(ferrix-diaryd PROPERTIES AUTOMOC ON)
target_include_directories(ferrix-diaryd PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-diaryd PRIVATE ferrix-diary-core Qt6::DBus)
target_compile_options(ferrix-diaryd PRIVATE -Wall -Wextra)
install(TARGETS ferrix-diaryd RUNTIME DESTINATION libexec/ferrix)
install(FILES data/ferrix-diaryd.service DESTINATION lib/systemd/system)
install(FILES data/org.ferrix.Diary.conf DESTINATION share/dbus-1/system.d)
install(FILES data/org.ferrix.diary.policy DESTINATION share/polkit-1/actions)

add_executable(ferrix-diary tool/main.cpp tool/lockers.cpp tool/lockers.h tool/sample.cpp tool/sample.h
               ${CMAKE_SOURCE_DIR}/lockers/boxuse.cpp ${CMAKE_SOURCE_DIR}/lockers/boxuse.h)
target_link_libraries(ferrix-diary PRIVATE ferrix-diary-core Qt6::DBus)
target_compile_options(ferrix-diary PRIVATE -Wall -Wextra)
install(TARGETS ferrix-diary RUNTIME DESTINATION bin)
install(FILES data/ferrix-diary-tidy.service data/ferrix-diary-tidy.timer DESTINATION lib/systemd/user)

add_executable(ferrix-diary-tests EXCLUDE_FROM_ALL tests/tests.cpp)
set_target_properties(ferrix-diary-tests PROPERTIES AUTOMOC ON)
target_link_libraries(ferrix-diary-tests PRIVATE ferrix-diary-core Qt6::Test)
