# Ferrix Network Monitor: which apps use the network, how much, and where to,
# in the desktop's look (Qt Quick, no GTK or KDE). Reads Ferrix's security
# service over D-Bus; looks up countries and companies on this computer only.
qt_add_executable(ferrix-network-monitor
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/rowsmodel.cpp ${CMAKE_SOURCE_DIR}/common/rowsmodel.h
    ${CMAKE_SOURCE_DIR}/common/themeicon.cpp ${CMAKE_SOURCE_DIR}/common/themeicon.h
)
set_source_files_properties(Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(ferrix-network-monitor
    URI Ferrix.NetworkMonitor
    VERSION 1.0
    DEPENDENCIES QtQuick
    QML_FILES
        Main.qml
        Look.qml
        AppList.qml
        MapPanel.qml
        OverviewCards.qml
        SitesCard.qml
        WhatIsThis.qml
        LaterCard.qml
        AppTile.qml
        NetSwitch.qml
        LinkText.qml
        RangePicker.qml
    SOURCES
        networkdata.cpp networkdata.h
        lookup.cpp lookup.h
        worldmap.cpp worldmap.h
)
# The dotted map (Natural Earth land, public domain; scripts/world-dots.py) and
# the list of well-known services, built in: nothing to find or fetch at run time.
qt_add_resources(ferrix-network-monitor "netmonitor-data"
    PREFIX "/netmonitor"
    BASE data
    FILES data/world-dots.json data/services.json
)
target_include_directories(ferrix-network-monitor PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-network-monitor PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Concurrent
    ferrixuiplugin
)
install(TARGETS ferrix-network-monitor RUNTIME DESTINATION bin)
install(FILES org.ferrix.NetworkMonitor.desktop DESTINATION share/applications)
