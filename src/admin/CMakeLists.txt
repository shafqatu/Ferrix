# Ferrix's root helpers, each run only through pkexec after an administrator's
# password (polkit). Kept small and free of Qt.
add_executable(ferrix-software-helper software-helper.cpp)
# debversion.h: Debian version and dependency parsing, shared with PackageInfo
target_include_directories(ferrix-software-helper PRIVATE ${CMAKE_SOURCE_DIR}/common)
install(TARGETS ferrix-software-helper RUNTIME DESTINATION libexec/ferrix)
install(FILES org.ferrix.software.policy DESTINATION share/polkit-1/actions)

# Accounts (Control Panel › Users) and power settings (› Power & Battery)
add_executable(ferrix-users-helper users-helper.cpp helperutil.h)
add_executable(ferrix-power-helper power-helper.cpp helperutil.h)
install(TARGETS ferrix-users-helper ferrix-power-helper RUNTIME DESTINATION libexec/ferrix)
install(FILES org.ferrix.users.policy org.ferrix.power.policy DESTINATION share/polkit-1/actions)
install(FILES ferrix-power.service DESTINATION lib/systemd/system)

# Everyday system-wide settings (Control Panel › Language & Region, Privacy,
# Updates & Recovery), and the one-time recovery start
add_executable(ferrix-settings-helper settings-helper.cpp helperutil.h)
install(TARGETS ferrix-settings-helper RUNTIME DESTINATION libexec/ferrix)
install(FILES org.ferrix.settings.policy DESTINATION share/polkit-1/actions)
install(PROGRAMS ferrix-recovery-start DESTINATION libexec/ferrix)
install(FILES ferrix-recovery.service DESTINATION lib/systemd/system)
install(FILES rescue.service.d/ferrix.conf DESTINATION lib/systemd/system/rescue.service.d)

# Files > Network: Windows/Samba shared folders (mount.cifs needs root);
# no password for the person at the computer, as with a stick
add_executable(ferrix-netmount-helper netmount-helper.cpp helperutil.h)
install(TARGETS ferrix-netmount-helper RUNTIME DESTINATION libexec/ferrix)
install(FILES org.ferrix.netmount.policy DESTINATION share/polkit-1/actions)
