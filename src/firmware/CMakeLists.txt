# Firmware updates (fwupd and the LVFS): Ferrix's root helper for installing
# them (ferrix-firmware-helper, through pkexec, an administrator's password
# every time), its polkit actions and Ferrix's rule over fwupd's own, and the
# daily look for updates (only after the person said yes).
add_executable(ferrix-firmware-helper firmware-helper.cpp fwupdbus.h)
target_link_libraries(ferrix-firmware-helper PRIVATE Qt6::Core Qt6::DBus)
install(TARGETS ferrix-firmware-helper RUNTIME DESTINATION libexec/ferrix)
install(FILES org.ferrix.firmware.policy DESTINATION share/polkit-1/actions)
install(FILES 10-ferrix-firmware.rules DESTINATION share/polkit-1/rules.d)
install(FILES ferrix-firmware-check.timer DESTINATION lib/systemd/system)
install(FILES fwupd-refresh.service.d/ferrix.conf DESTINATION lib/systemd/system/fwupd-refresh.service.d)
install(PROGRAMS ferrix-firmware-may-check ferrix-firmware-message DESTINATION lib/ferrix)
install(FILES plymouth-reboot.service.d/ferrix-firmware.conf DESTINATION lib/systemd/system/plymouth-reboot.service.d)
