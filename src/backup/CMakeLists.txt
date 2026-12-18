# Ferrix Backup's background program (no window; Control Panel › Backup is
# its face). ferrix-backup runs restic: a backup when one is due (an hourly
# check by a systemd user timer), thinning out old backups by the keeping
# rule, and the Control Panel's restic runs (listing, finding and restoring
# files) with the password from the login keyring.
#
#   ferrix-backup             /usr/bin
#   ferrix-backup.service     user unit: one backup if one is due
#   ferrix-backup.timer       user timer, every 15 minutes; enabled by the page while backups are on
#
# backupcore.* and backupsecret.* are also built into the Control Panel.
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBSECRET REQUIRED IMPORTED_TARGET libsecret-1)

qt_add_executable(ferrix-backup
    main.cpp
    runner.cpp runner.h
    backupcore.cpp backupcore.h
    backupsecret.cpp backupsecret.h
)
target_include_directories(ferrix-backup PRIVATE ${CMAKE_SOURCE_DIR}/common)   # travelstate.h
target_link_libraries(ferrix-backup PRIVATE Qt6::Core PkgConfig::LIBSECRET)
install(TARGETS ferrix-backup RUNTIME DESTINATION bin)
install(FILES ferrix-backup.service ferrix-backup.timer DESTINATION lib/systemd/user)
