# Ferrix.Draw: the marks engine shared by the screenshot editor and the
# coming whiteboard. A drawing (DrawDocument) of marks over an optional
# picture, one QPainter renderer for the screen and the saved file, the
# on-screen DrawCanvas, and small themed controls (tool rail, colours, widths).
# Apps link ferrixdrawplugin and `import Ferrix.Draw`; C++ can include
# drawdocument.h, renderer.h and shapes.h.
qt_add_library(ferrixdraw STATIC)
qt_add_qml_module(ferrixdraw
    URI Ferrix.Draw
    VERSION 1.0
    QML_FILES
        DrawIcons.js
        RailButton.qml
        ToolRail.qml
        ColourSwatches.qml
        ChoiceGroup.qml
        WidthPicker.qml
        FillPicker.qml
        StylePicker.qml
        IconButton.qml
    SOURCES
        mark.cpp mark.h
        sketch.cpp sketch.h
        shapes.cpp shapes.h
        renderer.cpp renderer.h
        drawdocument.cpp drawdocument.h
        drawcanvas.cpp drawcanvas.h
)
target_include_directories(ferrixdraw PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrixdraw PUBLIC Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick)
target_compile_options(ferrixdraw PRIVATE -Wall -Wextra)

# ferrix-draw-demo (not installed): tests without a screen, and the screenshot
# editor on a picture before the app exists.
#   ferrix-draw-demo --render DIR       a drawing of every kind of mark, both styles, saved as PNGs
#   ferrix-draw-demo --shapes           shape recognition on made-up strokes
#   ferrix-draw-demo --ocr PICTURE      the editor's text reading
#   ferrix-draw-demo --editor PICTURE   the editor window (--text: in Copy text; --marks: with sample marks)
#   ferrix-draw-demo --interact PICTURE DIR   the editor driven by synthetic pointer and keys, with checks
set(FERRIX_EDITOR_DIR "${CMAKE_SOURCE_DIR}/screenshot/editor")
if(EXISTS "${FERRIX_EDITOR_DIR}/files.cmake")
    include("${FERRIX_EDITOR_DIR}/files.cmake")
    set(demo_qml "")
    foreach(f IN LISTS SCREENSHOT_EDITOR_QML)
        set(abs "${CMAKE_SOURCE_DIR}/screenshot/${f}")
        set_source_files_properties("${abs}" PROPERTIES QT_RESOURCE_ALIAS "${f}")
        list(APPEND demo_qml "${abs}")
    endforeach()
    set(demo_sources "")
    foreach(f IN LISTS SCREENSHOT_EDITOR_SOURCES)
        list(APPEND demo_sources "${CMAKE_SOURCE_DIR}/screenshot/${f}")
    endforeach()
    qt_add_executable(ferrix-draw-demo
        demo/main.cpp
        ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    )
    qt_add_qml_module(ferrix-draw-demo
        URI Ferrix.DrawDemo
        VERSION 1.0
        QML_FILES ${demo_qml}
        SOURCES ${demo_sources}
    )
    target_include_directories(ferrix-draw-demo PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_SOURCE_DIR}/screenshot ${SCREENSHOT_EDITOR_INCLUDES})
    target_link_libraries(ferrix-draw-demo PRIVATE
        Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick Qt6::QuickPrivate
        ferrixdraw ${SCREENSHOT_EDITOR_LIBS} ferrixuiplugin
    )
endif()
