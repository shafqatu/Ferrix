# Ferrix Files: the file manager, in the shell's look (Qt Quick, no GTK).
qt_add_executable(ferrix-files
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
)
qt_add_qml_module(ferrix-files
    URI Ferrix.Files
    VERSION 1.0
    QML_FILES
        Main.qml
        Sidebar.qml
        Toolbar.qml
    SOURCES
        folder.cpp folder.h
        fileops.cpp fileops.h
)
target_include_directories(ferrix-files PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-files PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::Concurrent
    ferrixuiplugin
)
install(TARGETS ferrix-files RUNTIME DESTINATION bin)
install(FILES org.ferrix.Files.desktop DESTINATION share/applications)
