# Ferrix Workflows, the window (Qt Quick in the desktop's look; no GTK or KDE)
qt_add_executable(ferrix-workflows
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/aiclient.cpp ${CMAKE_SOURCE_DIR}/common/aiclient.h
)
set_source_files_properties(Tokens.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(ferrix-workflows
    URI Ferrix.Workflows
    VERSION 1.0
    DEPENDENCIES QtQuick
    QML_FILES
        Main.qml
        Tokens.qml
        Icons.js
        Sidebar.qml
        Palette.qml
        Inspector.qml
        LibraryPage.qml
        WorkflowCard.qml
        MiniDiagram.qml
        Pill.qml
        EditorPage.qml
        Board.qml
        NodeBox.qml
        Picker.qml
        StickyNote.qml
        HazardStripes.qml
        TryStrip.qml
        RunsList.qml
        RunReport.qml
        ReachPanel.qml
        StartersSheet.qml
        DescribeSheet.qml
        Toast.qml
    SOURCES
        workflowsapp.cpp workflowsapp.h
        editor.cpp editor.h
        words.h
)
target_include_directories(ferrix-workflows PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-workflows PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Concurrent
    ferrix-workflows-core
    ferrixuiplugin
)
target_compile_options(ferrix-workflows PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra -Wno-missing-field-initializers>)
install(TARGETS ferrix-workflows RUNTIME DESTINATION bin)
install(FILES org.ferrix.Workflows.desktop DESTINATION share/applications)
