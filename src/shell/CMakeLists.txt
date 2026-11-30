qt_add_executable(ferrix-shell
    main.cpp
    shell.cpp shell.h
    wayfire.cpp wayfire.h
    apps.cpp apps.h
    layer.cpp layer.h
    iconprovider.cpp iconprovider.h
    desktop.cpp desktop.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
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
        ClockPanel.qml
        SecurityPanel.qml
        AppMenu.qml
        SnapPicker.qml
        DesktopIcons.qml
)
target_include_directories(ferrix-shell PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-shell PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Svg
    LayerShellQt::Interface
    ferrixuiplugin
)
install(TARGETS ferrix-shell RUNTIME DESTINATION bin)
install(FILES org.ferrix.Shell.desktop DESTINATION share/applications)
