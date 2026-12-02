cmake_minimum_required(VERSION 3.25)
project(ferrix VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(FERRIX_VERSION "${PROJECT_VERSION}" CACHE STRING "Version shown in the UI")

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick DBus Svg Concurrent)
# Qt6::QuickPrivate (used for whole-frame painting) comes with Qt6Quick in Qt 6.8;
# its headers with the qt6-declarative-private-dev package.
find_package(LayerShellQt REQUIRED)
qt_standard_project_setup(REQUIRES 6.8)
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)
# All QML modules land under build/qml/<URI path>, where tooling expects them.
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")

# FERRIX_ONLY=<folder>[;<folder>…] builds the shared QML and those programs
# (for working on some apps while others are half-written); empty builds them
# all. A folder not on the list yet (still being written) builds only this way.
set(FERRIX_ONLY "" CACHE STRING "Build only these program folders (and src/ui)")
set(FERRIX_PROGRAMS shell greeter decoration desktop-plugin files notes terminal controlpanel taskmanager console diskusage
                    calculator pdfmason mail admin keyring passwords passwords-firefox installer securityd netmonitor
                    downloads downloads-firefox
                    # Backup: the hourly backups (ferrix-backup, restic) behind Control Panel › Backup
                    backup
                    # Screenshot: the capture plugin and its client library first, then the
                    # marks engine (Ferrix.Draw), the app and the portal backend that use them
                    capture draw screenshot portal
                    # Whiteboard: reuses Ferrix.Draw (shape detection), so after draw
                    whiteboard)
add_subdirectory(ui)
foreach(extra IN LISTS FERRIX_ONLY)
    if(NOT extra IN_LIST FERRIX_PROGRAMS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${extra}/CMakeLists.txt")
        list(APPEND FERRIX_EXTRA ${extra})
    endif()
endforeach()
foreach(program IN LISTS FERRIX_PROGRAMS FERRIX_EXTRA)
    if(FERRIX_ONLY AND NOT program IN_LIST FERRIX_ONLY)
        continue()
    endif()
    # Apps still being written appear once they have a build file.
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${program}/CMakeLists.txt")
        add_subdirectory(${program})
    endif()
endforeach()

# Branding shared by the shell and the greeter.
set(FERRIX_BRANDING_DIR "${CMAKE_SOURCE_DIR}/../branding" CACHE PATH "Folder with the logo SVGs")
install(FILES ${FERRIX_BRANDING_DIR}/ferrix-mark-metal.svg
              ${FERRIX_BRANDING_DIR}/ferrix-mark-steelgold.svg
              ${FERRIX_BRANDING_DIR}/ferrix-mark-flat.svg
        DESTINATION share/ferrix)
