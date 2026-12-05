# Ferrix's disk watcher (ferrix-disk-health, every 10 minutes, as root): the
# disks' own health through udisks2, a history for the charts, and a level for
# each disk that the shell, Control Panel › Hardware › Storage, Disk Usage and
# Files show. And in every session, ferrix-health-notices: the disk warning
# for everyone who signs in (with Back up now), and how a firmware update at
# a restart went.
add_executable(ferrix-disk-health diskhealth.cpp)
target_link_libraries(ferrix-disk-health PRIVATE Qt6::Core Qt6::DBus)
add_executable(ferrix-health-notices notices.cpp healthwords.h ${CMAKE_SOURCE_DIR}/firmware/fwupdbus.h)
target_link_libraries(ferrix-health-notices PRIVATE Qt6::Core Qt6::DBus)
install(TARGETS ferrix-disk-health ferrix-health-notices RUNTIME DESTINATION libexec/ferrix)
install(FILES ferrix-disk-health.service ferrix-disk-health.timer DESTINATION lib/systemd/system)
install(FILES ferrix-disk-health.tmpfiles DESTINATION lib/tmpfiles.d RENAME ferrix-disk-health.conf)
