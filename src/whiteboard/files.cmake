# What Ferrix Whiteboard is made of: the one list both builds read, so a file
# added here is in both.
#   CMakeLists.txt beside this      Ferrix's own program, ferrix-whiteboard
#   ~/work/whiteboard               the Mac app, Whiteboard.app (its own main,
#                                   window frame, menu bar and print dialog)
# Paths are from this folder. main.cpp (one copy over D-Bus) is Ferrix's alone.
set(WHITEBOARD_QML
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
)
set(WHITEBOARD_SOURCES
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
# --selftest, the same checks in both
set(WHITEBOARD_TESTS selftest.cpp selftest.h uitest.cpp)
