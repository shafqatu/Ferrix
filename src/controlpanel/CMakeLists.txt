# Ferrix Control Panel: every setting in one window, in the desktop's look
# (Qt Quick, no GTK or KDE).
qt_add_executable(ferrix-control-panel
    ${CMAKE_SOURCE_DIR}/common/themeicon.cpp ${CMAKE_SOURCE_DIR}/common/themeicon.h
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/activation.cpp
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
        WebAppsPage.qml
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
        RecoveryKeyDialog.qml
        # The disk's PIN, start-up password, level and chip (Security Center),
        # a report and resetting the computer (Updates & Recovery)
        DiskDialog.qml
        ReportDialog.qml
        ResetDialog.qml
        # Network's own pages: VPN, Hotspot, Metered networks, Data used (canvas
        # boards "VPN", "Hotspot" and "Metered networks"), and what they share
        NetFormat.js
        NetHead.qml
        NetPill.qml
        NetIconBox.qml
        NetSpark.qml
        NetGauge.qml
        NetTile.qml
        NetSheet.qml
        NetSwitchCard.qml
        NetSummary.qml
        NetThisNetwork.qml
        NetVpnPage.qml
        NetVpnOne.qml
        NetVpnNew.qml
        NetVpnSheets.qml
        NetQrCamera.qml
        NetHotspotPage.qml
        NetHotspotSettings.qml
        NetMeteredPage.qml
        NetDataPage.qml
        # Post-quantum keys on a WireGuard VPN (Rosenpass) and Tailscale, the
        # add-on (canvas boards "Rosenpass" and "Tailscale")
        PqTs.js
        NetVpnHero.qml
        NetPqCard.qml
        NetPqSheets.qml
        NetPqTrouble.qml
        NetVpnPq.qml
        NetTsHero.qml
        NetTsPage.qml
        NetTsExit.qml
        NetTsReach.qml
        NetTsSignIn.qml
        # AI Assistant, its History, and Security Center's AI engine and AI log
        # (canvas boards AISetup and AIRecords); the walls picture and the
        # examples are Welcome's too
        AiPaint.js
        AiWalls.qml
        AiAsks.qml
        AiButton.qml
        AiMemBar.qml
        AiPage.qml
        AiHistoryView.qml
        AiLog.js
        AiSecurity.qml
        AiLogView.qml
    SOURCES
        cpapp.cpp cpapp.h
        fonts.cpp fonts.h
        environment.cpp environment.h
        hardware.cpp hardware.h
        security.cpp security.h
        sharing.cpp sharing.h
        webapps.cpp webapps.h
        ${CMAKE_SOURCE_DIR}/common/netcontrol.cpp ${CMAKE_SOURCE_DIR}/common/netcontrol.h
        ${CMAKE_SOURCE_DIR}/common/netextras.cpp ${CMAKE_SOURCE_DIR}/common/netextras.h
        # The AI service (Ai) and each person's AI history (AiHistory)
        ${CMAKE_SOURCE_DIR}/common/aiclient.cpp ${CMAKE_SOURCE_DIR}/common/aiclient.h
        ${CMAKE_SOURCE_DIR}/common/aihistory.cpp ${CMAKE_SOURCE_DIR}/common/aihistory.h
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
        # Drivers: system add-ons such as NVIDIA's driver (ferrix-updated's Addons())
        addons.cpp addons.h
        diskkey.cpp diskkey.h
        qrreader.cpp qrreader.h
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
# Network › VPN › Scan a QR code: the camera (Qt Multimedia) and the decoding (ZXing-C++)
find_package(Qt6 REQUIRED COMPONENTS Multimedia)
find_package(ZXing 2.0 REQUIRED)
target_link_libraries(ferrix-control-panel PRIVATE
    OpenSSL::Crypto
    Cups::Cups
    PkgConfig::LIBSECRET
    Qt6::Network
    Qt6::Multimedia
    ZXing::ZXing
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Concurrent
    ferrixuiplugin
)
install(TARGETS ferrix-control-panel RUNTIME DESTINATION bin)
install(FILES org.ferrix.ControlPanel.desktop DESTINATION share/applications)
