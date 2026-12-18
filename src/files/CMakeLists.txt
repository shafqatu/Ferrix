# Ferrix Files: the file manager, in the shell's look (Qt Quick, no GTK).
qt_add_executable(ferrix-files
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/common/activation.cpp ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/packageinfo.cpp ${CMAKE_SOURCE_DIR}/common/packageinfo.h
    ${CMAKE_SOURCE_DIR}/common/peinfo.cpp ${CMAKE_SOURCE_DIR}/common/peinfo.h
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
        # What means the same as what's typed (src/meaning), above the status line
        MeaningStrip.qml
        DetailsPane.qml
        GuidePane.qml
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
        # Cloud drives (src/clouds)
        CloudBadge.qml
        CloudSection.qml
        CloudBanner.qml
        CloudCard.qml
        CloudUploads.qml
        CloudDrives.qml
        CloudBin.qml
        ShareSheet.qml
        # Where a file came from (src/once)
        OriginSheet.qml
        CloudParts.js
        # Older versions (src/versions)
        VersionsView.qml
        VersionsShelf.qml
        VersionsSection.qml
        VersionPage.qml
        VersionTable.qml
        VersionWipe.qml
        VersionPdf.qml
        LittlePage.qml
    SOURCES
        folder.cpp folder.h
        origin.h ${CMAKE_SOURCE_DIR}/common/once.h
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
        pdfpreview.cpp pdfpreview.h
        ${CMAKE_SOURCE_DIR}/common/officepeek.cpp ${CMAKE_SOURCE_DIR}/common/officepeek.h
        fileworkflows.cpp fileworkflows.h
        # Search by meaning (the Meaning singleton asks ferrix-search)
        ${CMAKE_SOURCE_DIR}/meaning/client/meaningclient.cpp ${CMAKE_SOURCE_DIR}/meaning/client/meaningclient.h
        # Older versions of a file (src/versions)
        oldfile.cpp oldfile.h
        olderversions.cpp olderversions.h
        ${CMAKE_SOURCE_DIR}/backup/backupcore.cpp ${CMAKE_SOURCE_DIR}/backup/backupcore.h
)
# (healthwords.h: each drive's health, from Ferrix's disk watcher)
target_include_directories(ferrix-files PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_SOURCE_DIR}/diskhealth ${CMAKE_SOURCE_DIR}/backup ${CMAKE_SOURCE_DIR}/meaning/client ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-files PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::Concurrent Qt6::DBus
    ferrixuiplugin
)
# Windows programs are read by peinfo.cpp (their signatures with OpenSSL)
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
target_link_libraries(ferrix-files PRIVATE OpenSSL::Crypto)
# Cloud drives: the service (ferrix-clouds) and its client, the Clouds
# singleton Files' sidebar, folders and details pane ask (src/clouds)
if(NOT TARGET ferrix-clouds-client)
    add_subdirectory(${CMAKE_SOURCE_DIR}/clouds ${CMAKE_BINARY_DIR}/clouds)
endif()
target_link_libraries(ferrix-files PRIVATE ferrix-clouds-client)
# Older versions: the Versions singleton and the comparing of two of them
if(NOT TARGET ferrix-versions-client)
    add_subdirectory(${CMAKE_SOURCE_DIR}/versions ${CMAKE_BINARY_DIR}/versions)
endif()
target_link_libraries(ferrix-files PRIVATE ferrix-versions-client ferrix-versions-compare)
# (folder.cpp is built by the file picker portal and Pictures too, without them)
target_compile_definitions(ferrix-files PRIVATE FERRIX_FILES_CLOUDS=1)
# PDF previews (a PDF's first page, Quick Look's pages, page counts) come
# from Ferrix's safe reader, ferrix-pdf-render, which Ferrix Reader brings anyway
# (src/reader/render): Files parses no PDF itself and links no Poppler. Files
# comes before Ferrix Reader, so the reader is brought in from here (into the
# same build folder Ferrix Reader would use).
if(NOT TARGET ferrix-pdf-render)
    add_subdirectory(${CMAKE_SOURCE_DIR}/reader/render ${CMAKE_BINARY_DIR}/reader/render)
endif()
target_link_libraries(ferrix-files PRIVATE ferrixpdfrender)
find_package(PkgConfig QUIET)
# Zip, tar and rar (libarchive): unpacking and making zips; without it,
# archives open in their app
if(PkgConfig_FOUND)
    pkg_check_modules(FILES_ARCHIVE QUIET IMPORTED_TARGET libarchive)
endif()
if(FILES_ARCHIVE_FOUND)
    target_link_libraries(ferrix-files PRIVATE PkgConfig::FILES_ARCHIVE)
    target_compile_definitions(ferrix-files PRIVATE FERRIX_HAVE_ARCHIVE)
endif()
install(TARGETS ferrix-files RUNTIME DESTINATION bin)
install(FILES org.ferrix.Files.desktop DESTINATION share/applications)
