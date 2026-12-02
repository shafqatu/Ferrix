qt_add_executable(ferrix-shell
    main.cpp
    shell.cpp shell.h
    wayfire.cpp wayfire.h
    apps.cpp apps.h
    layer.cpp layer.h
    iconprovider.cpp iconprovider.h
    desktop.cpp desktop.h
    drives.cpp drives.h
    polkitagent.cpp polkitagent.h
    uninstall.cpp uninstall.h
    status.cpp status.h
    security.cpp security.h
    remotedesktop.cpp remotedesktop.h
    capture.cpp capture.h
    wifiagent.cpp wifiagent.h
    btagent.cpp btagent.h
    appprogress.cpp appprogress.h
    sessionsettings.cpp sessionsettings.h
    ${CMAKE_SOURCE_DIR}/common/shortcuts.h ${CMAKE_SOURCE_DIR}/common/wayfireini.h
    ${CMAKE_SOURCE_DIR}/common/netcontrol.cpp ${CMAKE_SOURCE_DIR}/common/netcontrol.h
    ${CMAKE_SOURCE_DIR}/common/btcontrol.cpp ${CMAKE_SOURCE_DIR}/common/btcontrol.h
    ${CMAKE_SOURCE_DIR}/common/audiocontrol.cpp ${CMAKE_SOURCE_DIR}/common/audiocontrol.h
    notifications.cpp notifications.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/common/installedpackages.cpp ${CMAKE_SOURCE_DIR}/common/installedpackages.h
    ${CMAKE_SOURCE_DIR}/common/wallpapers.cpp ${CMAKE_SOURCE_DIR}/common/wallpapers.h
)
qt_add_qml_module(ferrix-shell
    URI Ferrix.Shell
    VERSION 1.0
    QML_FILES
        Main.qml
        TopBar.qml
        BarButton.qml
        Dock.qml
        DockItem.qml
        Launcher.qml
        AppTile.qml
        Popup.qml
        QuickSettings.qml
        LookPanel.qml
        ClockPanel.qml
        SecurityPanel.qml
        AppMenu.qml
        SnapPicker.qml
        DesktopIcons.qml
        Overlay.qml
        AppDrag.qml
        StatusArea.qml
        MorePanel.qml
        SecurityPrompts.qml
        NotificationCard.qml
        PowerMenu.qml
        ScreenSharedPanel.qml
        CaptureLight.qml
        CapturePanel.qml
)
target_include_directories(ferrix-shell PRIVATE ${CMAKE_SOURCE_DIR}/common)
# The session's password prompt for administrator actions (polkit agent)
find_package(Qt6 REQUIRED COMPONENTS Network)   # remote desktop's door
find_package(PkgConfig REQUIRED)
pkg_check_modules(POLKIT_AGENT REQUIRED IMPORTED_TARGET polkit-agent-1)
target_link_libraries(ferrix-shell PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Svg Qt6::Concurrent Qt6::Network
    PkgConfig::POLKIT_AGENT
    LayerShellQt::Interface
    ferrixuiplugin
)
install(TARGETS ferrix-shell RUNTIME DESTINATION bin)
install(FILES org.ferrix.Shell.desktop DESTINATION share/applications)
