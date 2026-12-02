# Ferrix Files: the file manager, in the shell's look (Qt Quick, no GTK).
qt_add_executable(ferrix-files
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/common/packageinfo.cpp ${CMAKE_SOURCE_DIR}/common/packageinfo.h
    ${CMAKE_SOURCE_DIR}/common/packagekind.h ${CMAKE_SOURCE_DIR}/common/debversion.h
    ${CMAKE_SOURCE_DIR}/common/themeicon.cpp ${CMAKE_SOURCE_DIR}/common/themeicon.h
    ${CMAKE_SOURCE_DIR}/common/installedpackages.cpp ${CMAKE_SOURCE_DIR}/common/installedpackages.h
)
qt_add_qml_module(ferrix-files
    URI Ferrix.Files
    VERSION 1.0
    QML_FILES
        Main.qml
        Sidebar.qml
        Toolbar.qml
        FileGrid.qml
        FileList.qml
        ItemIcon.qml
        DetailsPane.qml
        EmptyState.qml
        ToolButton.qml
        FormatDialog.qml
        JobPanel.qml
        QuickLook.qml
        QuickLookMedia.qml
        OpenWithDialog.qml
        RenameDialog.qml
        UnlockDialog.qml
        TabBar.qml
        SidePane.qml
        NetworkView.qml
        ConnectDialog.qml
    SOURCES
        folder.cpp folder.h
        fileops.cpp fileops.h fileops-drives.cpp
        jobs.cpp jobs.h
        quicklook.cpp quicklook.h
        archives.cpp archives.h
        recent.cpp recent.h
        places.cpp
        tags.cpp
        network.cpp network.h
        details.cpp details.h
        thumbnails.cpp thumbnails.h
)
target_include_directories(ferrix-files PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-files PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::Concurrent Qt6::DBus
    ferrixuiplugin
)
# PDF previews (a PDF's first page) with Poppler, which PDFMason brings
# anyway; without it PDFs show the document drawing.
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(FILES_POPPLER QUIET IMPORTED_TARGET poppler-qt6)
endif()
# Zip, tar and rar (libarchive): unpacking and making zips; without it,
# archives open in their app
if(PkgConfig_FOUND)
    pkg_check_modules(FILES_ARCHIVE QUIET IMPORTED_TARGET libarchive)
endif()
if(FILES_ARCHIVE_FOUND)
    target_link_libraries(ferrix-files PRIVATE PkgConfig::FILES_ARCHIVE)
    target_compile_definitions(ferrix-files PRIVATE FERRIX_HAVE_ARCHIVE)
endif()
if(FILES_POPPLER_FOUND)
    target_link_libraries(ferrix-files PRIVATE PkgConfig::FILES_POPPLER)
    target_compile_definitions(ferrix-files PRIVATE FERRIX_HAVE_POPPLER)
endif()
install(TARGETS ferrix-files RUNTIME DESTINATION bin)
install(FILES org.ferrix.Files.desktop DESTINATION share/applications)
