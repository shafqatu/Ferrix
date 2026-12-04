# Ferrix PDF: read, mark up, fill, sign, redact and reshape PDFs, and read
# Markdown, in the desktop's look (Qt Quick, no GTK or KDE). Poppler shows
# the pages and edits annotations and forms, and qpdf changes the pages, but
# never in this program: each document lives in its own safe reader,
# ferrix-pdf-render (render/), which ferrix-pdf talks to and doesn't trust.
# ferrix-pdf links neither Poppler nor qpdf.
find_package(PkgConfig REQUIRED)
if(NOT TARGET ferrix-pdf-render)
    add_subdirectory(render)   # Files may have brought it in already (it comes first)
endif()
# Searchable text in scans (the same Tesseract Screenshot uses)
pkg_check_modules(TESSERACT REQUIRED IMPORTED_TARGET tesseract)
find_package(Qt6 6.8 REQUIRED COMPONENTS Network)

qt_add_executable(ferrix-pdf
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/activation.cpp ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
)
qt_add_qml_module(ferrix-pdf
    URI Ferrix.PDF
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
        StraightenSheet.qml
        ScanTile.qml
        ScanColumn.qml
        ScanStage.qml
        ScanSettings.qml
        ScanPhone.qml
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
        folderdoc.cpp folderdoc.h
        selftest.cpp selftest.h
        scanner.cpp scanner.h
        scansession.cpp scansession.h
        scanocr.cpp scanocr.h
        scanimaging.cpp scanimaging.h
        filemodel.cpp filemodel.h
        testevents.cpp testevents.h
)
# Finding, straightening and cleaning scanned and photographed pages (scanimaging.h)
target_compile_definitions(ferrix-pdf PRIVATE FERRIX_PDF_SCANIMAGING)
target_include_directories(ferrix-pdf PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
# Print: Ferrix's one print sheet (src/common/print); its pages come from the same safe reader
if(NOT TARGET ferrixprint)
    add_subdirectory(${CMAKE_SOURCE_DIR}/common/print ${CMAKE_BINARY_DIR}/common/print)
endif()
target_link_libraries(ferrix-pdf PRIVATE
    Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Concurrent Qt6::Network
    PkgConfig::TESSERACT
    ferrixuiplugin ferrixpdfrender ferrixprint ferrixprintplugin
)
# Phone scanning (PhoneLink, HelperLink) and the confined helper that does
# Ferrix PDF's networking: scanimage for network scanners, and the phone's page
include(${CMAKE_CURRENT_SOURCE_DIR}/scanphone.cmake)
add_subdirectory(scanhelper)
install(TARGETS ferrix-pdf RUNTIME DESTINATION bin)
install(FILES org.ferrix.PDF.desktop DESTINATION share/applications)
