# Ferrix Whiteboard (canvas boards Whiteboard and WhiteboardMore): an endless
# board with sketchy or normal shapes, fills, shape detection, joined arrows,
# pictures, frames and Present, templates, shape libraries and mind maps.
#
#   ferrix-whiteboard                  /usr/bin; one copy runs (D-Bus org.ferrix.Whiteboard)
#   org.ferrix.Whiteboard.desktop      the app, and what opens .fxboard files
#   ferrix-whiteboard.xml              the board file's type (application/x-ferrix-board)
#
# Shape detection and the smoothing of freehand lines come from Ferrix.Draw
# (src/draw, shared with Screenshot), so draw must be built too.
if(NOT TARGET ferrixdraw)
    message(STATUS "Whiteboard left out: it needs Ferrix.Draw (add draw to FERRIX_ONLY)")
    return()
endif()
find_package(Qt6 6.8 REQUIRED COMPONENTS Svg DBus)

set_source_files_properties(Tokens.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_executable(ferrix-whiteboard
    main.cpp
    selftest.cpp selftest.h uitest.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
)
qt_add_qml_module(ferrix-whiteboard
    URI Ferrix.Whiteboard
    VERSION 1.0
    QML_FILES
        Main.qml
        WbIcons.js
        ToolButton.qml
        Popover.qml
        StyleRow.qml
        StylePanel.qml
        PenCard.qml
        DetectCard.qml
        FramesPanel.qml
        ShapesPanel.qml
        PictureBar.qml
        TextEditor.qml
        Sheet.qml
        NewBoardSheet.qml
        OpenSheet.qml
        ExportSheet.qml
        PicturePicker.qml
        PresentWindow.qml
        BoardChip.qml
        Choice.qml
        Tokens.qml
        CodeArea.qml
        MermaidPanel.qml
        MermaidMenu.qml
        MermaidSheet.qml
        MermaidFileSheet.qml
        DiagramBar.qml
    SOURCES
        roughpen.cpp roughpen.h
        element.cpp element.h
        board.cpp board.h
        templates.cpp
        render.cpp render.h
        canvas.cpp canvas.h
        canvasedit.cpp
        canvasmermaid.cpp
        mermaidedit.cpp mermaidedit.h
        views.cpp views.h
        export.cpp export.h
        app.cpp app.h
        graphlayout.cpp graphlayout.h
        mermaid.cpp mermaid.h
        mermaidboard.cpp mermaidboard.h
        mm_graph.cpp
        mm_sequence.cpp
        mm_charts.cpp
        mm_plans.cpp
)
target_include_directories(ferrix-whiteboard PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
# Print: Ferrix's one print sheet (src/common/print)
if(NOT TARGET ferrixprint)
    add_subdirectory(${CMAKE_SOURCE_DIR}/common/print ${CMAKE_BINARY_DIR}/common/print)
endif()
target_link_libraries(ferrix-whiteboard PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::Svg Qt6::DBus
    ferrixuiplugin ferrixdraw ferrixdrawplugin ferrixprint ferrixprintplugin
)
target_compile_options(ferrix-whiteboard PRIVATE -Wall -Wextra)
install(TARGETS ferrix-whiteboard RUNTIME DESTINATION bin)
install(FILES org.ferrix.Whiteboard.desktop DESTINATION share/applications)
install(FILES ferrix-whiteboard.xml DESTINATION share/mime/packages)

# wb-mermaid-dev (not installed, -DFERRIX_WHITEBOARD_DEV=ON): the Mermaid
# readers and the drawing engine without the app, for working on the readers.
option(FERRIX_WHITEBOARD_DEV "Build wb-mermaid-dev" OFF)
if(FERRIX_WHITEBOARD_DEV)
    qt_add_executable(wb-mermaid-dev
        dev/mermaid_dev.cpp
        roughpen.cpp element.cpp board.cpp templates.cpp render.cpp export.cpp
        graphlayout.cpp mermaid.cpp mermaidboard.cpp mm_graph.cpp mm_sequence.cpp mm_charts.cpp mm_plans.cpp
    )
    target_include_directories(wb-mermaid-dev PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(wb-mermaid-dev PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Svg ferrixdraw)
endif()

