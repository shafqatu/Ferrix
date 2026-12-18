# Ferrix Pictures (canvas boards PicturesView and PicturesEdit): the picture
# viewer and editor. Every common kind of picture, iPhone HEIC and camera raw
# included; editing without AI; details and location removed for privacy.
#
#   ferrix-pictures                 /usr/bin; one copy runs (D-Bus org.ferrix.Pictures, Open(paths))
#   org.ferrix.Pictures.desktop     the app; pictures open in it (mimeapps.list)
#   --thumbnail IN OUT [SIZE]       previews for Files, behind this app's AppArmor walls
#   --selftest DIR, --engine-selftest DIR, --screenshot OUT --theme T --step S PICTURE…
#
# Readers: Qt's image plugins plus KDE's image-format plugins (kimageformat6-plugins,
# a library: HEIC, AVIF, JPEG XL, PSD, raw …), LibRaw (raw previews), librsvg (SVG),
# Exiv2 (details), TurboJPEG (lossless turns); printing is Ferrix.Print (src/common/print).
# Mark-up reuses Ferrix.Draw (src/draw), so draw comes first in the program list.
if(NOT TARGET ferrixdraw)
    if(FERRIX_ONLY AND NOT "draw" IN_LIST FERRIX_ONLY)
        add_subdirectory(${CMAKE_SOURCE_DIR}/draw ${CMAKE_BINARY_DIR}/draw-for-pictures EXCLUDE_FROM_ALL)
    else()
        message(FATAL_ERROR "Pictures needs Ferrix.Draw: put pictures after draw in FERRIX_PROGRAMS")
    endif()
endif()
find_package(Qt6 6.8 REQUIRED COMPONENTS Svg DBus Concurrent)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBRAW REQUIRED IMPORTED_TARGET libraw_r)
pkg_check_modules(RSVG REQUIRED IMPORTED_TARGET librsvg-2.0)
pkg_check_modules(TURBOJPEG REQUIRED IMPORTED_TARGET libturbojpeg)
if(NOT TARGET PkgConfig::EXIV2)
    pkg_check_modules(EXIV2 REQUIRED IMPORTED_TARGET exiv2)
endif()

# The editing engine (and Exiv2's details), a library of its own so its tests build alone
include(${CMAKE_CURRENT_SOURCE_DIR}/engine.cmake)

set_source_files_properties(Tokens.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_executable(ferrix-pictures
    main.cpp
    selftest.cpp selftest.h
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/activation.cpp
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
)
qt_add_qml_module(ferrix-pictures
    URI Ferrix.Pictures
    VERSION 1.0
    QML_FILES
        Main.qml
        Tokens.qml
        PicIcons.js
        WorldMap.js
        PillBar.qml
        PillButton.qml
        PillSep.qml
        Stage.qml
        FilmStrip.qml
        FolderGrid.qml
        FoundPane.qml
        InfoPanel.qml
        ComparePane.qml
        FramesBar.qml
        Slideshow.qml
        FormatsSheet.qml
        RenameSheet.qml
        Toast.qml
        EditPanel.qml
        EditSlider.qml
        EditChip.qml
        EditStage.qml
        CropOverlay.qml
        RetouchOverlay.qml
        BatchSheet.qml
        Histogram.qml
        PanelSwitch.qml
        EmptyState.qml
    SOURCES
        app.cpp app.h
        editsession.cpp editsession.h
        folder.cpp folder.h
        foundphotos.cpp foundphotos.h       # search by meaning, through its narrow door (src/search/service/picturesdoor.h)
        images.cpp images.h
        loader.cpp loader.h
        lossless.cpp lossless.h
        pictureview.cpp pictureview.h
        printing.cpp printing.h
)
# The app's icon per theme (branding/icons, from FxIcon.dc.html), for the empty window
set(pictures_icons "")
foreach(theme frosted glass gel unix gray mono)
    set(icon "${CMAKE_SOURCE_DIR}/../branding/icons/${theme}/imageviewer.svg")
    if(EXISTS "${icon}")
        set_source_files_properties("${icon}" PROPERTIES QT_RESOURCE_ALIAS "${theme}.svg")
        list(APPEND pictures_icons "${icon}")
    endif()
endforeach()
if(pictures_icons)
    qt_add_resources(ferrix-pictures "pictures_icons" PREFIX "/pictures/icons" FILES ${pictures_icons})
endif()

set_source_files_properties(loader.cpp pictureview.cpp PROPERTIES COMPILE_OPTIONS "-O2")
target_include_directories(ferrix-pictures PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
# Print: Ferrix's one print sheet (src/common/print), which brings CUPS and the safe PDF reader
if(NOT TARGET ferrixprint)
    add_subdirectory(${CMAKE_SOURCE_DIR}/common/print ${CMAKE_BINARY_DIR}/common/print)
endif()
target_link_libraries(ferrix-pictures PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::Svg Qt6::DBus Qt6::Concurrent
    ferrixuiplugin ferrixdraw ferrixdrawplugin picturesengine ferrixprint ferrixprintplugin
    PkgConfig::LIBRAW PkgConfig::RSVG PkgConfig::TURBOJPEG PkgConfig::EXIV2
)
target_compile_options(ferrix-pictures PRIVATE -Wall -Wextra)
install(TARGETS ferrix-pictures RUNTIME DESTINATION bin)
install(FILES org.ferrix.Pictures.desktop DESTINATION share/applications)
