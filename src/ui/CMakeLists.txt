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
        Stripes.qml
        WindowButtons.qml
        TitleBar.qml
        ContextMenu.qml
        ConfirmDialog.qml
        FileIcon.qml
        ScrollBar.qml
)
