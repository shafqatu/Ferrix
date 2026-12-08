# Ferrix Clocks, the window (Qt Quick, in the desktop's look; no GTK or KDE)
qt_add_executable(ferrix-clocks
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    # The offline places list (GeoNames cities5000), shared with Ferrix Weather
    ${CMAKE_SOURCE_DIR}/common/places.cpp ${CMAKE_SOURCE_DIR}/common/places.h
)
set_source_files_properties(Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(ferrix-clocks
    URI Ferrix.Clocks
    VERSION 1.0
    DEPENDENCIES QtQuick
    QML_FILES
        Main.qml
        Look.qml
        Sun.js
        WorldLand.js
        Sidebar.qml
        IconBtn.qml
        DayDots.qml
        ClockFace.qml
        Dial24.qml
        RingProgress.qml
        WorldMap.qml
        AlarmsPage.qml
        AlarmSheet.qml
        TimersPage.qml
        TimerSheet.qml
        StopwatchPage.qml
        WorldPage.qml
        CitySheet.qml
        WakePage.qml
    SOURCES
        clocksapp.cpp clocksapp.h
)
target_include_directories(ferrix-clocks PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-clocks PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Network
    ferrix-clocks-client
    ferrixuiplugin
)
target_compile_options(ferrix-clocks PRIVATE -Wall -Wextra)
install(TARGETS ferrix-clocks RUNTIME DESTINATION bin)
install(FILES org.ferrix.Clocks.desktop DESTINATION share/applications)
install(FILES org.ferrix.Clocks.service DESTINATION share/dbus-1/services)
