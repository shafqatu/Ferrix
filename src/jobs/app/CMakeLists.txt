# Ferrix Jobs, the window (Qt Quick, in the desktop's look; no GTK or KDE)
qt_add_executable(ferrix-jobs
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
)
set_source_files_properties(Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(ferrix-jobs
    URI Ferrix.Jobs
    VERSION 1.0
    DEPENDENCIES QtQuick
    QML_FILES
        Main.qml
        Look.qml
        Sidebar.qml
        IconBtn.qml
        Tag.qml
        Bars.qml
        JobRow.qml
        NextPage.qml
        Timeline.qml
        WeekPage.qml
        ListPage.qml
        JobPage.qml
        EditPage.qml
        ImportSheet.qml
    SOURCES
        jobsapp.cpp jobsapp.h
        systemdwatch.cpp systemdwatch.h
)
target_include_directories(ferrix-jobs PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-jobs PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Concurrent
    ferrix-jobs-core
    ferrixuiplugin
)
target_compile_options(ferrix-jobs PRIVATE -Wall -Wextra)
install(TARGETS ferrix-jobs RUNTIME DESTINATION bin)
install(FILES org.ferrix.Jobs.desktop DESTINATION share/applications)
install(FILES org.ferrix.Jobs.service DESTINATION share/dbus-1/services)
