# PDFMason: read, mark up, fill, sign, redact and reshape PDFs, and read
# Markdown, in the desktop's look (Qt Quick, no GTK or KDE). Poppler shows
# the pages and edits annotations and forms; qpdf changes the pages.
find_package(PkgConfig REQUIRED)
pkg_check_modules(POPPLER_QT6 REQUIRED IMPORTED_TARGET poppler-qt6)
pkg_check_modules(QPDF REQUIRED IMPORTED_TARGET libqpdf)
find_package(Qt6 6.8 REQUIRED COMPONENTS Network)

qt_add_executable(pdfmason
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
)
qt_add_qml_module(pdfmason
    URI Ferrix.PDFMason
    VERSION 1.0
    QML_FILES
        Main.qml
        Icons.js
        ToolButton.qml
        Toolbar.qml
        ToolRail.qml
        Thumbnails.qml
        DocumentPane.qml
        PageView.qml
        PageItem.qml
        AnnotationEditor.qml
        Inspector.qml
        Swatches.qml
        SectionLabel.qml
        DocTabs.qml
        FindBar.qml
        FileChooser.qml
        PagesGrid.qml
        FinalizeSheet.qml
        CombineSheet.qml
        SignatureSheet.qml
        MarkdownPane.qml
        Sheet.qml
        CheckRow.qml
    SOURCES
        pdfapp.cpp pdfapp.h
        doccore.cpp doccore.h
        pdfdocument.cpp pdfdocument.h
        pageprovider.cpp pageprovider.h
        pdfops.cpp pdfops.h
        markdownview.cpp markdownview.h
        filemodel.cpp filemodel.h
        testevents.cpp testevents.h
)
target_include_directories(pdfmason PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pdfmason PRIVATE
    Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Concurrent Qt6::Network
    PkgConfig::POPPLER_QT6 PkgConfig::QPDF
    ferrixuiplugin
)
install(TARGETS pdfmason RUNTIME DESTINATION bin)
install(FILES org.ferrix.PDFMason.desktop DESTINATION share/applications)
