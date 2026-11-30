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

add_subdirectory(ui)
add_subdirectory(shell)
add_subdirectory(greeter)
add_subdirectory(decoration)
add_subdirectory(files)
add_subdirectory(notes)

# Branding shared by the shell and the greeter.
set(FERRIX_BRANDING_DIR "${CMAKE_SOURCE_DIR}/../branding" CACHE PATH "Folder with the logo SVGs")
install(FILES ${FERRIX_BRANDING_DIR}/ferrix-mark-metal.svg
              ${FERRIX_BRANDING_DIR}/ferrix-mark-flat.svg
        DESTINATION share/ferrix)
