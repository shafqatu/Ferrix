# Ferrix's installer: the window a software package opens in. It shows the
# app inside (its own name and icon, read from the package), asks one
# question in plain words, and installs it: for you (single-file apps, copied
# into ~/Applications) or for everyone (Debian packages, through the
# Software helper in src/admin after an administrator's password).
#   ferrix-installer FILE             the package's window
#   ferrix-installer --install FILE   straight to the question (a package dropped on Applications)
#   ferrix-installer --probe FILE     what Ferrix reads from it, as JSON (no window)
qt_add_executable(ferrix-installer
    ${CMAKE_SOURCE_DIR}/common/installedpackages.cpp ${CMAKE_SOURCE_DIR}/common/installedpackages.h
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/common/packageinfo.cpp ${CMAKE_SOURCE_DIR}/common/packageinfo.h
    ${CMAKE_SOURCE_DIR}/common/packagekind.h ${CMAKE_SOURCE_DIR}/common/debversion.h
    ${CMAKE_SOURCE_DIR}/common/themeicon.cpp ${CMAKE_SOURCE_DIR}/common/themeicon.h
)
qt_add_qml_module(ferrix-installer
    URI Ferrix.Installer
    VERSION 1.0
    QML_FILES
        Main.qml
        PackageView.qml
        AskView.qml
        Header.qml
        PackageIcon.qml
        ProgressBar.qml
        Radio.qml
    SOURCES
        installer.cpp installer.h
)
target_include_directories(ferrix-installer PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-installer PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Concurrent
    ferrixuiplugin
)
install(TARGETS ferrix-installer RUNTIME DESTINATION bin)
install(FILES org.ferrix.Installer.desktop DESTINATION share/applications)
