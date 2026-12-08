# Ferrix Weather, the window (Qt Quick, in the desktop's look; no GTK or KDE)
qt_add_executable(ferrix-weather
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/places.cpp ${CMAKE_SOURCE_DIR}/common/places.h
)
set_source_files_properties(Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(ferrix-weather
    URI Ferrix.Weather
    VERSION 1.0
    DEPENDENCIES QtQuick
    QML_FILES
        Main.qml
        Look.qml
        IconBtn.qml
        Sidebar.qml
        SkyCard.qml
        HoursChart.qml
        TodayPage.qml
        WeekPage.qml
        RainWindPage.qml
        WarningPage.qml
        AddPlaceSheet.qml
        SettingsSheet.qml
        worldmap.js
    SOURCES
        weatherapp.cpp weatherapp.h
)
target_include_directories(ferrix-weather PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-weather PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus
    ferrix-weather-core
    ferrixuiplugin
)
target_compile_options(ferrix-weather PRIVATE -Wall -Wextra)
install(TARGETS ferrix-weather RUNTIME DESTINATION bin)
install(FILES org.ferrix.Weather.desktop DESTINATION share/applications)
install(FILES org.ferrix.Weather.service DESTINATION share/dbus-1/services)
