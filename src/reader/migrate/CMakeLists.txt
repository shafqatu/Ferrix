# ferrix-migrate: moves a person's settings to names an update changed, once,
# at log-in before the shell starts (wayfire.ini's autostart runs it). 0.21:
# Ferrix PDF became Ferrix Reader (main.cpp lists what moves). QtCore only.
add_executable(ferrix-migrate main.cpp)
target_link_libraries(ferrix-migrate PRIVATE Qt6::Core)
target_compile_options(ferrix-migrate PRIVATE -Wall -Wextra)
install(TARGETS ferrix-migrate RUNTIME DESTINATION libexec)
