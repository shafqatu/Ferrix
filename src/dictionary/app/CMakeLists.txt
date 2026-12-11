# Ferrix Dictionary, the window (Qt Quick, in the desktop's look; no GTK or KDE)
qt_add_executable(ferrix-dictionary
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
)
set_source_files_properties(Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(ferrix-dictionary
    URI Ferrix.Dictionary
    VERSION 1.0
    DEPENDENCIES QtQuick
    QML_FILES
        Main.qml
        Look.qml
        IconBtn.qml
        Sidebar.qml
        EntryView.qml
        SettingsSheet.qml
    SOURCES
        dictapp.cpp dictapp.h
)
target_include_directories(ferrix-dictionary PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-dictionary PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus
    ferrix-dictionary-core
    ferrixuiplugin
)
target_compile_options(ferrix-dictionary PRIVATE -Wall -Wextra)
install(TARGETS ferrix-dictionary RUNTIME DESTINATION bin)
install(FILES org.ferrix.Dictionary.desktop DESTINATION share/applications)
install(FILES org.ferrix.Dictionary.service DESTINATION share/dbus-1/services)
