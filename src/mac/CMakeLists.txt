# Ferrix for Mac, Ferrix's side: ferrix-mac, the root service that talks to
# the Mac app over vsock and passes the clipboard, dropped files and the
# window's state to the shell (macd.h). Runs only in Apple's virtual machines.
find_package(Qt6 REQUIRED COMPONENTS Core Network)
qt_add_executable(ferrix-mac
    main.cpp macd.cpp macd.h
    ${CMAKE_SOURCE_DIR}/capture/trust.cpp ${CMAKE_SOURCE_DIR}/capture/trust.hpp
)
target_include_directories(ferrix-mac PRIVATE ${CMAKE_SOURCE_DIR}/capture)
target_link_libraries(ferrix-mac PRIVATE Qt6::Core Qt6::Network)
target_compile_options(ferrix-mac PRIVATE -Wall -Wextra)
install(TARGETS ferrix-mac RUNTIME DESTINATION libexec/ferrix)
install(FILES ferrix-mac.service DESTINATION lib/systemd/system)
