# Ferrix Clocks: alarms, timers, a stopwatch, world clocks (designed and built
# 6 December 2026, canvas "Next: Clocks and Weather").
#
#   /usr/bin/ferrix-clocks                the app (org.ferrix.Clocks)
#   /usr/libexec/ferrix-clocks-agent      per person, with the session: keeps and rings
#                                         alarms and timers (sealed: spec "clocks")
#   /usr/libexec/ferrix-wake-helper       root, from ferrix-wake.socket: the one timer that
#                                         wakes the computer (ferrix-wake.timer, "Wake for alarms")
#   /usr/share/sounds/ferrix/alarms       Ferrix's five alarm sounds (sounds/make-sounds.py)
#
# The arithmetic (common/) and the socket's client (client/) are shared with
# the shell and the lock screen:  ninja ferrix-clocks-tests && ./clocks/ferrix-clocks-tests
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Network Qml)

add_library(ferrix-clocks-core STATIC common/clockscore.cpp common/clockscore.h common/clockswire.h)
target_include_directories(ferrix-clocks-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/common)
target_link_libraries(ferrix-clocks-core PUBLIC Qt6::Core)
set_target_properties(ferrix-clocks-core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(ferrix-clocks-core PRIVATE -Wall -Wextra)

add_library(ferrix-clocks-client STATIC client/clocksclient.cpp client/clocksclient.h)
target_include_directories(ferrix-clocks-client PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/client)
target_link_libraries(ferrix-clocks-client PUBLIC ferrix-clocks-core Qt6::Network Qt6::Qml)
set_target_properties(ferrix-clocks-client PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(ferrix-clocks-client PRIVATE -Wall -Wextra)

add_executable(ferrix-clocks-agent agent/main.cpp agent/agent.cpp agent/agent.h)
target_include_directories(ferrix-clocks-agent PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-clocks-agent PRIVATE ferrix-clocks-core Qt6::Network)

add_executable(ferrix-wake-helper wake/helper.cpp)
target_link_libraries(ferrix-wake-helper PRIVATE Qt6::Core)

foreach(tool ferrix-clocks-agent ferrix-wake-helper)
    target_compile_options(${tool} PRIVATE -Wall -Wextra)
endforeach()
install(TARGETS ferrix-clocks-agent ferrix-wake-helper RUNTIME DESTINATION libexec)
install(FILES data/ferrix-clocks-agent.service DESTINATION lib/systemd/user)
install(FILES data/ferrix-wake.socket data/ferrix-wake-helper.service data/ferrix-wake.timer data/ferrix-wake.service data/ferrix-wake-apply.service
        DESTINATION lib/systemd/system)
install(FILES sounds/harbour-bell.oga sounds/steel-chime.oga sounds/beacon.oga sounds/soft-rise.oga sounds/classic-bell.oga
        DESTINATION share/sounds/ferrix/alarms)

# The app
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/app/CMakeLists.txt)
    add_subdirectory(app)
endif()

find_package(Qt6 REQUIRED COMPONENTS Test)
add_executable(ferrix-clocks-tests EXCLUDE_FROM_ALL tests/tst_clocks.cpp)
target_link_libraries(ferrix-clocks-tests PRIVATE ferrix-clocks-client Qt6::Test)
