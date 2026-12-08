# Ferrix.Ui: QML pieces shared by the shell, the greeter and the Ferrix apps
# (theme, logo, wallpaper, window buttons).
qt_add_library(ferrixui STATIC)
set_source_files_properties(Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(ferrixui
    URI Ferrix.Ui
    VERSION 1.0
    QML_FILES
        Theme.qml
        Mark.qml
        Wallpaper.qml
        Glass.qml
        FButton.qml
        FSwitch.qml
        Avatar.qml
        Repainter.qml
        PathIcon.qml
        WeatherGlyph.qml
        Stripes.qml
        WindowButtons.qml
        TitleBar.qml
        WindowBackdrop.qml
        Panel.qml
        ContextMenu.qml
        ConfirmDialog.qml
        FileIcon.qml
        ScrollBar.qml
        Card.qml
        SettingRow.qml
        Segmented.qml
        Toggle.qml
        ValueSlider.qml
        PushButton.qml
        Field.qml
        Chip.qml
        Dropdown.qml
        IconTile.qml
        FxIcon.qml
        AppIcon.qml
        BarIcon.qml
        StatusRow.qml
        # "Touch the reader": fingerprint login's ring, for every screen that offers a finger
        FingerZone.qml
        barmodel.js
    SOURCES
        wallpaperindex.cpp wallpaperindex.h
        qrcode.cpp qrcode.h
)
# QR codes (QrCode): the hotspot's join code, a VPN key
find_package(PkgConfig REQUIRED)
pkg_check_modules(QRENCODE REQUIRED IMPORTED_TARGET libqrencode)
target_link_libraries(ferrixui PRIVATE Qt6::Core Qt6::Qml Qt6::Quick PkgConfig::QRENCODE)
