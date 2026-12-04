# Ferrix Notes: the text editor, in the shell's look (Qt Quick, no GTK).
qt_add_executable(ferrix-notes
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
)
qt_add_qml_module(ferrix-notes
    URI Ferrix.Notes
    VERSION 1.0
    QML_FILES
        Main.qml
        MenuBar.qml
        FindBar.qml
        FileDialog.qml
    SOURCES
        textdoc.cpp textdoc.h
        dirmodel.cpp dirmodel.h
        notesapp.cpp notesapp.h
)
target_include_directories(ferrix-notes PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
# Print: Ferrix's one print sheet (src/common/print)
if(NOT TARGET ferrixprint)
    add_subdirectory(${CMAKE_SOURCE_DIR}/common/print ${CMAKE_BINARY_DIR}/common/print)
endif()
target_link_libraries(ferrix-notes PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate
    ferrixuiplugin ferrixprint ferrixprintplugin
)
install(TARGETS ferrix-notes RUNTIME DESTINATION bin)
install(FILES org.ferrix.Notes.desktop DESTINATION share/applications)
