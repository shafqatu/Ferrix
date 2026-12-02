# Ferrix Control Panel: every setting in one window, in the desktop's look
# (Qt Quick, no GTK or KDE).
qt_add_executable(ferrix-control-panel
    ${CMAKE_SOURCE_DIR}/common/themeicon.cpp ${CMAKE_SOURCE_DIR}/common/themeicon.h
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/common/sysfacts.cpp ${CMAKE_SOURCE_DIR}/common/sysfacts.h
    ${CMAKE_SOURCE_DIR}/common/wallpapers.cpp ${CMAKE_SOURCE_DIR}/common/wallpapers.h
)
qt_add_qml_module(ferrix-control-panel
    URI Ferrix.ControlPanel
    VERSION 1.0
    QML_FILES
        Main.qml
        Items.js
        Tile.qml
        TopBarCard.qml
        Home.qml
        Nav.qml
        PageHeader.qml
        PickerPopup.qml
        AppearancePage.qml
        FontsPage.qml
        EnvPage.qml
        HardwarePage.qml
        DriversPage.qml
        SecurityPage.qml
        SoftwarePage.qml
        DisplaysPage.qml
        AboutPage.qml
        WallpaperPage.qml
        CertificatesPage.qml
        PlannedPage.qml
        SharingPage.qml
        NetworkPage.qml
        BluetoothPage.qml
        SoundPage.qml
        UsersPage.qml
        PowerPage.qml
        KeyboardPage.qml
        ScreenshotPage.qml
        # The everyday pages and the system ones (canvas boards "Control Panel:
        # Everyday" and "…: hardware and system"), and what they share
        Paint.js
        WorldMap.js
        PageHero.qml
        WorldMapView.qml
        DesktopPage.qml
        NotificationsPage.qml
        LanguagePage.qml
        AccessibilityPage.qml
        UpdatesPage.qml
        PrivacyPage.qml
        PrintersPage.qml
        ScanDialog.qml
        BackupPage.qml
        RestoreDialog.qml
        DialogButton.qml
        DialogField.qml
    SOURCES
        cpapp.cpp cpapp.h
        fonts.cpp fonts.h
        environment.cpp environment.h
        hardware.cpp hardware.h
        security.cpp security.h
        sharing.cpp sharing.h
        ${CMAKE_SOURCE_DIR}/common/netcontrol.cpp ${CMAKE_SOURCE_DIR}/common/netcontrol.h
        ${CMAKE_SOURCE_DIR}/common/btcontrol.cpp ${CMAKE_SOURCE_DIR}/common/btcontrol.h
        ${CMAKE_SOURCE_DIR}/common/audiocontrol.cpp ${CMAKE_SOURCE_DIR}/common/audiocontrol.h
        software.cpp software.h
        displays.cpp displays.h
        certificates.cpp certificates.h
        accounts.cpp accounts.h
        powersettings.cpp powersettings.h
        inputsettings.cpp inputsettings.h
        screenshotsettings.cpp screenshotsettings.h
        notifysettings.cpp notifysettings.h
        region.cpp region.h
        updatesinfo.cpp updatesinfo.h
        privacycenter.cpp privacycenter.h
        printing.cpp printing.h
        scanning.cpp scanning.h
        backupsettings.cpp backupsettings.h
        ${CMAKE_SOURCE_DIR}/backup/backupcore.cpp ${CMAKE_SOURCE_DIR}/backup/backupcore.h
        ${CMAKE_SOURCE_DIR}/backup/backupsecret.cpp ${CMAKE_SOURCE_DIR}/backup/backupsecret.h
        ${CMAKE_SOURCE_DIR}/common/shortcuts.h ${CMAKE_SOURCE_DIR}/common/wayfireini.h
)
target_include_directories(ferrix-control-panel PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_SOURCE_DIR}/backup ${CMAKE_CURRENT_SOURCE_DIR})
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
# Printers & Scanners: printers, queues, ink and toner
find_package(Cups 2.4 REQUIRED)
# Backup: the password in the keyring (libsecret)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBSECRET REQUIRED IMPORTED_TARGET libsecret-1)
find_package(Qt6 REQUIRED COMPONENTS Network)   # Network: addresses of the Wi-Fi and wired links
target_link_libraries(ferrix-control-panel PRIVATE
    OpenSSL::Crypto
    Cups::Cups
    PkgConfig::LIBSECRET
    Qt6::Network
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Concurrent
    ferrixuiplugin
)
install(TARGETS ferrix-control-panel RUNTIME DESTINATION bin)
install(FILES org.ferrix.ControlPanel.desktop DESTINATION share/applications)
