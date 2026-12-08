# Ferrix Office (designed 6 Dec 2026, the canvas row "Next: Documents, like
# office"): Ferrix's home for documents, which hands editing to Debian's
# LibreOffice walled by Ferrix (a signed add-on fetched the first time someone
# edits), and the sealed readers that let Files, Quick Look and the safe
# viewer show office files without it.
#
#   /usr/bin/ferrix-office               the window (home, templates, getting the
#                                        editor, the safe read-only viewer)
#   /usr/libexec/ferrix-office-peek      the sealed reader: facts, pages drawn from
#                                        the words, thumbnails, copies without macros
#   /usr/libexec/ferrix-office-edit      starts LibreOffice behind ferrix-seal's walls
#                                        (spec "office") with Ferrix's settings
#   /usr/libexec/ferrix-office-ai        Ferrix AI's door for the editor (one socket shown in
#                                        its walls; asks ferrix-aid as "Ferrix Office")
#   /usr/libexec/ferrix-office-render    LibreOffice without a window in its own walls
#                                        (spec "office-render"): a copy in, a PDF out
#   qt6/plugins/styles/libferrixstyle.so Ferrix's style for Qt Widgets apps (LibreOffice's
#                                        Qt 6 windows): each theme's colours and shapes
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Qml Quick DBus Concurrent)
find_package(PkgConfig REQUIRED)
pkg_check_modules(OFFICE_ARCHIVE REQUIRED IMPORTED_TARGET libarchive)

# ---- the sealed reader: QtCore and QtGui (drawing), libarchive; no network or D-Bus ----
add_executable(ferrix-office-peek
    peek/main.cpp
    peek/model.cpp peek/model.h
    peek/draw.cpp peek/draw.h
    peek/strip.cpp peek/strip.h
    peek/sandbox.cpp peek/sandbox.h)
target_link_libraries(ferrix-office-peek PRIVATE Qt6::Core Qt6::Gui PkgConfig::OFFICE_ARCHIVE)
target_compile_options(ferrix-office-peek PRIVATE -Wall -Wextra)
install(TARGETS ferrix-office-peek RUNTIME DESTINATION libexec)

# ---- the editor's door and its exact pages: plain C++, sealed by ferrix-seal ----
add_executable(ferrix-office-edit edit/main.cpp)
target_include_directories(ferrix-office-edit PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_compile_options(ferrix-office-edit PRIVATE -Wall -Wextra)
add_executable(ferrix-office-render render/main.cpp)
target_include_directories(ferrix-office-render PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_compile_options(ferrix-office-render PRIVATE -Wall -Wextra)
install(TARGETS ferrix-office-edit ferrix-office-render RUNTIME DESTINATION libexec)

# ---- Ferrix AI inside the editor: LibreOffice's one door to the AI service ----
# (the extension itself, src/office/ai/extension, is built into the signed office
# add-on by scripts/build-addon.sh, never into the image)
add_executable(ferrix-office-ai
    ai/helper/main.cpp
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h)
set_target_properties(ferrix-office-ai PROPERTIES AUTOMOC ON)
target_include_directories(ferrix-office-ai PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-office-ai PRIVATE Qt6::Core Qt6::DBus)
target_compile_options(ferrix-office-ai PRIVATE -Wall -Wextra)
install(TARGETS ferrix-office-ai RUNTIME DESTINATION libexec)
install(FILES ai/helper/ferrix-office-ai.socket ai/helper/ferrix-office-ai@.service DESTINATION lib/systemd/user)

# ---- "Open this website?" for links in the editor (runs inside its walls) ----
qt_add_executable(ferrix-office-link
    link/main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/askopener.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h)
qt_add_qml_module(ferrix-office-link
    URI Ferrix.OfficeLink
    VERSION 1.0
    DEPENDENCIES QtQuick
    QML_FILES link/Link.qml)
target_include_directories(ferrix-office-link PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-office-link PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate ferrixuiplugin)
target_compile_options(ferrix-office-link PRIVATE -Wall -Wextra)
install(TARGETS ferrix-office-link RUNTIME DESTINATION libexec)

# ---- Ferrix's style for Qt Widgets (LibreOffice's Qt 6 windows) ----
qt_add_plugin(ferrixstyle CLASS_NAME FerrixStylePlugin style/ferrixstyle.cpp style/ferrixstyle.h)
target_link_libraries(ferrixstyle PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
target_compile_options(ferrixstyle PRIVATE -Wall -Wextra)
install(TARGETS ferrixstyle LIBRARY DESTINATION ${QT6_INSTALL_PLUGINS}/styles)
# Pictures of the style in each theme (not installed): ferrix-style-gallery THEME DARK OUT.png
add_executable(ferrix-style-gallery style/gallery.cpp style/ferrixstyle.cpp style/ferrixstyle.h)
target_link_libraries(ferrix-style-gallery PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)

# ---- the window ----
qt_add_executable(ferrix-office
    app/main.cpp
    app/officeapp.cpp app/officeapp.h
    ${CMAKE_SOURCE_DIR}/common/officepeek.cpp ${CMAKE_SOURCE_DIR}/common/officepeek.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
)
set_source_files_properties(app/Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE QT_RESOURCE_ALIAS Look.qml)
foreach(q Main Sidebar HomePage TemplatesPage GettingPage ViewerPage FileCard OfficeIcon Sheet IconBtn)
    set_source_files_properties(app/${q}.qml PROPERTIES QT_RESOURCE_ALIAS ${q}.qml)
endforeach()
qt_add_qml_module(ferrix-office
    URI Ferrix.Office
    VERSION 1.0
    DEPENDENCIES QtQuick
    QML_FILES
        app/Main.qml app/Look.qml app/Sidebar.qml app/HomePage.qml app/TemplatesPage.qml app/GettingPage.qml
        app/ViewerPage.qml app/FileCard.qml app/OfficeIcon.qml app/Sheet.qml app/IconBtn.qml
)
if(NOT TARGET ferrixprint)
    add_subdirectory(${CMAKE_SOURCE_DIR}/common/print ${CMAKE_BINARY_DIR}/common/print)
endif()
target_include_directories(ferrix-office PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR}/app)
target_link_libraries(ferrix-office PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Concurrent
    ferrixuiplugin ferrixprint ferrixprintplugin)
target_compile_options(ferrix-office PRIVATE -Wall -Wextra)
install(TARGETS ferrix-office RUNTIME DESTINATION bin)
install(FILES app/org.ferrix.Office.desktop app/org.ferrix.Office.Viewer.desktop DESTINATION share/applications)
install(FILES app/org.ferrix.Office.service DESTINATION share/dbus-1/services)
file(GLOB OFFICE_TEMPLATES templates/*.docx templates/*.odt templates/*.xlsx templates/*.ods templates/*.pptx templates/*.odp templates/templates.json)
install(FILES ${OFFICE_TEMPLATES} DESTINATION share/ferrix/office/templates)
# LibreOffice's "xdg-open", inside the editor's walls: Ferrix's link question
install(PROGRAMS edit/xdg-open DESTINATION lib/ferrix/office)
