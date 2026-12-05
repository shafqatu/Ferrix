# Ferrix Calendar (must-have B, built 4 December 2026): every calendar of every
# account in one week, month, day or agenda, on Ferrix's calendars and contacts
# service (src/pim, ferrix-pim). Qt Quick in the desktop's look; no GTK or KDE.
#
#   /usr/bin/ferrix-calendar      the window (org.ferrix.Calendar, one per session)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick DBus)

qt_add_executable(ferrix-calendar
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
)
set_source_files_properties(Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(ferrix-calendar
    URI Ferrix.Calendar
    VERSION 1.0
    DEPENDENCIES QtQuick
    QML_FILES
        Main.qml
        Look.qml
        IconBtn.qml
        Face.qml
        Sidebar.qml
        MiniMonth.qml
        Toolbar.qml
        WeekView.qml
        MonthView.qml
        AgendaView.qml
        EventCard.qml
        EditorSheet.qml
        ScopeSheet.qml
        ImportSheet.qml
        Sheet.qml
    SOURCES
        calapp.cpp calapp.h
)
target_include_directories(ferrix-calendar PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-calendar PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus
    ferrix-pim-client
    ferrixuiplugin
)
target_compile_options(ferrix-calendar PRIVATE -Wall -Wextra)
install(TARGETS ferrix-calendar RUNTIME DESTINATION bin)
install(FILES org.ferrix.Calendar.desktop DESTINATION share/applications)
install(FILES org.ferrix.Calendar.service DESTINATION share/dbus-1/services)
