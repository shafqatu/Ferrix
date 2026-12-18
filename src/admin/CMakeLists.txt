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
install(FILES 90-ferrix-power.rules DESTINATION lib/udev/rules.d)
# The power modes on a made-up laptop, and src/common/powerstate.h beside them
# (make tests APP=power)
find_package(Qt6 REQUIRED COMPONENTS Core Test)
add_executable(ferrix-power-tests EXCLUDE_FROM_ALL tests/tst_power.cpp)
add_dependencies(ferrix-power-tests ferrix-power-helper)
target_include_directories(ferrix-power-tests PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_compile_definitions(ferrix-power-tests PRIVATE FERRIX_POWER_HELPER="$<TARGET_FILE:ferrix-power-helper>")
target_link_libraries(ferrix-power-tests PRIVATE Qt6::Core Qt6::Test)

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

# Install Ferrix (src/install-ferrix): lays out a disk, copies Ferrix from the
# install stick and sets up start-up (systemd-repart, bootctl, efibootmgr,
# mokutil, ntfsresize beside Windows). Its own JSON reader, no Qt.
add_executable(ferrix-install-helper install-helper.cpp)
# libcrypt: the one-time code becomes the password hash mokutil queues for MokManager
target_link_libraries(ferrix-install-helper PRIVATE crypt)
install(TARGETS ferrix-install-helper RUNTIME DESTINATION libexec/ferrix)
install(FILES org.ferrix.installsystem.policy DESTINATION share/polkit-1/actions)
# On the install stick its person needs no password for these (only there: see the rule)
install(FILES 50-ferrix-install-stick.rules DESTINATION share/polkit-1/rules.d)

# Welcome (src/welcome), the first start: the first account and this
# computer's setup, for the ferrix-welcome user only, and only while nobody
# has an account (polkit rule 50-ferrix-welcome.rules). The disk's PIN,
# start-up password and recovery key go through ferrix-disk-helper
# (systemd-cryptenroll; it loads libcryptsetup only to check for an empty
# key), which Control Panel also runs, after an administrator's password, to
# make a new recovery key. Its status (no secrets) is also in
# /run/ferrix/disk.json, written at start-up on sealed Ferrix
# (mkosi.profiles/sealed: ferrix-disk-status.service).
add_executable(ferrix-welcome-helper welcome-helper.cpp helperutil.h)
add_executable(ferrix-disk-helper disk-helper.cpp helperutil.h)
target_link_libraries(ferrix-disk-helper PRIVATE ${CMAKE_DL_LIBS})
# The disk's firmware pass (ferrix-disk-helper firmware-pass, before a firmware
# update's restart): the chip's side, in plain C because the initrd runs it too
# (mkosi.images/initrd/mkosi.profiles/sealed/mkosi.build.chroot compiles its own
# copy). libtss2 and libcryptsetup are loaded with dlopen, so no -dev packages.
# Tests on a software TPM: tests/firmware-pass-test.sh.
enable_language(C)
add_executable(ferrix-pass-tpm ferrix-pass-tpm.c firmware-pass-tpm.c firmware-pass-tpm.h)
set_target_properties(ferrix-pass-tpm PROPERTIES C_STANDARD 11 C_EXTENSIONS ON AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_options(ferrix-pass-tpm PRIVATE -Wall -Wextra)
target_link_libraries(ferrix-pass-tpm PRIVATE ${CMAKE_DL_LIBS})
install(TARGETS ferrix-pass-tpm RUNTIME DESTINATION libexec/ferrix)
install(TARGETS ferrix-welcome-helper ferrix-disk-helper RUNTIME DESTINATION libexec/ferrix)
install(FILES org.ferrix.welcome.policy org.ferrix.disk.policy DESTINATION share/polkit-1/actions)
install(FILES 50-ferrix-welcome.rules DESTINATION share/polkit-1/rules.d)

# Disks (src/diskusage): the disk's parts. Looking needs no password; shrinking
# Windows, new places for files, setting up and erasing a disk inside the
# computer, growing Your files and "restart from the stick" need an
# administrator's (org.ferrix.disks.*). Its places open at every start
# (ferrix-places.service). libcryptsetup is loaded with dlopen, as above.
add_executable(ferrix-parts-helper parts-helper.cpp)
target_link_libraries(ferrix-parts-helper PRIVATE ${CMAKE_DL_LIBS})
install(TARGETS ferrix-parts-helper RUNTIME DESTINATION libexec/ferrix)
install(FILES org.ferrix.disks.policy DESTINATION share/polkit-1/actions)
install(FILES ferrix-places.service DESTINATION lib/systemd/system)
