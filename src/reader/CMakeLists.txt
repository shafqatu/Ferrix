# Ferrix Reader: read, mark up, fill, sign, redact and reshape PDFs, and read
# Markdown, in the desktop's look (Qt Quick, no GTK or KDE). Poppler shows
# the pages and edits annotations and forms, and qpdf changes the pages, but
# never in this program: each document lives in its own safe reader,
# ferrix-pdf-render (render/), which ferrix-reader talks to and doesn't trust.
# ferrix-reader links neither Poppler nor qpdf.
find_package(PkgConfig REQUIRED)
if(NOT TARGET ferrix-pdf-render)
    add_subdirectory(render)   # Files may have brought it in already (it comes first)
endif()
# Searchable text in scans (the same Tesseract Screenshot uses)
pkg_check_modules(TESSERACT REQUIRED IMPORTED_TARGET tesseract)
find_package(Qt6 6.8 REQUIRED COMPONENTS Network)

qt_add_executable(ferrix-reader
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/activation.cpp ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
)
qt_add_qml_module(ferrix-reader
    URI Ferrix.Reader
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
        BookView.qml
        BookPage.qml
        BookScroll.qml
        BookLook.qml
        BookSide.qml
        BookCover.qml
        BookInfo.qml
        LibraryView.qml
        LibrarySide.qml
        LockedSheet.qml
        WelcomeCard.qml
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
        bookdocument.cpp bookdocument.h
        booklibrary.cpp booklibrary.h
)
# Finding, straightening and cleaning scanned and photographed pages (scanimaging.h)
target_compile_definitions(ferrix-reader PRIVATE FERRIX_READER_SCANIMAGING)
target_include_directories(ferrix-reader PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
# Print: Ferrix's one print sheet (src/common/print); its pages come from the same safe reader
if(NOT TARGET ferrixprint)
    add_subdirectory(${CMAKE_SOURCE_DIR}/common/print ${CMAKE_BINARY_DIR}/common/print)
endif()
target_link_libraries(ferrix-reader PRIVATE
    Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Concurrent Qt6::Network
    PkgConfig::TESSERACT
    ferrixuiplugin ferrixpdfrender ferrixprint ferrixprintplugin
)
# Phone scanning (PhoneLink, HelperLink) and the confined helper that does
# Ferrix Reader's networking: scanimage for network scanners, and the phone's page
include(${CMAKE_CURRENT_SOURCE_DIR}/scanphone.cmake)
add_subdirectory(scanhelper)
# Books: the safe book reader (MuPDF, sealed), as the safe PDF reader is for PDFs
add_subdirectory(book)
# A program running from a build tree uses that tree's book reader (bookdocument.cpp)
target_compile_definitions(ferrix-reader PRIVATE
    FERRIX_READER_BOOK_DEV="$<TARGET_FILE:ferrix-reader-book>"
    FERRIX_BUILD_DIR="${CMAKE_BINARY_DIR}")
add_dependencies(ferrix-reader ferrix-reader-book)
# ferrix-migrate: moves pdf.conf, signatures, "Open with" choices and the dock
# pin to Ferrix Reader's names at the first log-in after the update (wayfire.ini)
add_subdirectory(migrate)
install(TARGETS ferrix-reader RUNTIME DESTINATION bin)
install(FILES org.ferrix.Reader.desktop DESTINATION share/applications)
