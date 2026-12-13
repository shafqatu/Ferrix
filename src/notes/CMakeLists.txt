# Ferrix Notes: the text editor, in the shell's look (Qt Quick, no GTK).
# Markdown files also show as a page (mdpreview), a folder as one book (book);
# a note's pictures are read by ferrix-notes-pictures behind walls (ferrix-seal
# "notes-pictures"/"notes-web-pictures" + AppArmor ferrix.notes-pictures).
find_package(Qt6 6.8 REQUIRED COMPONENTS Network)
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
        mdpreview.cpp mdpreview.h
        mdhighlight.cpp mdhighlight.h
        picturehelper.cpp picturehelper.h
        book.cpp book.h
)
target_include_directories(ferrix-notes PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
# Print: Ferrix's one print sheet (src/common/print)
if(NOT TARGET ferrixprint)
    add_subdirectory(${CMAKE_SOURCE_DIR}/common/print ${CMAKE_BINARY_DIR}/common/print)
endif()
target_link_libraries(ferrix-notes PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus
    ferrixuiplugin ferrixprint ferrixprintplugin
)
install(TARGETS ferrix-notes RUNTIME DESTINATION bin)

# The picture helper: beside ferrix-notes in the build folder (Notes finds it
# there when it runs from the build), in /usr/libexec when installed
add_executable(ferrix-notes-pictures pictures/main.cpp ${CMAKE_SOURCE_DIR}/common/seal.h)
target_include_directories(ferrix-notes-pictures PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-notes-pictures PRIVATE Qt6::Core Qt6::Gui Qt6::Network)
target_compile_options(ferrix-notes-pictures PRIVATE -Wall -Wextra)
install(TARGETS ferrix-notes-pictures RUNTIME DESTINATION libexec)
install(FILES org.ferrix.Notes.desktop DESTINATION share/applications)
