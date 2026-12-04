# Ferrix Console: logs in plain words and crash reports, in the desktop's
# look (Qt Quick, no GTK or KDE).
qt_add_executable(ferrix-console
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/common/rowsmodel.cpp ${CMAKE_SOURCE_DIR}/common/rowsmodel.h
)
qt_add_qml_module(ferrix-console
    URI Ferrix.Console
    VERSION 1.0
    QML_FILES
        Main.qml
        CrashesView.qml
        LogsView.qml
    SOURCES
        logs.cpp logs.h
        crashes.cpp crashes.h
        explain.cpp explain.h
)
target_include_directories(ferrix-console PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-console PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Concurrent
    ferrixuiplugin
)
install(TARGETS ferrix-console RUNTIME DESTINATION bin)
install(FILES org.ferrix.Console.desktop DESTINATION share/applications)
