# "Open it just this once" (CONTRACT.md): any program, document, archive or
# link in a locker that sees only it, without the internet, thrown away when
# it closes.
#
#   /usr/bin/ferrix-once                      the command; and the keeper of one (its user service)
#   /usr/bin/ferrix-once-window               its windows: the question, "Opening…", "Gone"
#   /usr/libexec/ferrix/ferrix-once-wall      the walls (namespaces) for Windows programs, documents, links
#   /usr/libexec/ferrix/ferrix-once-net       the name lookup inside, which notes what it tries
#
# Linux apps run in a fresh Podman box (ferrix-apps-box once-image, src/lockers).
find_package(Qt6 REQUIRED COMPONENTS Network DBus Test)
add_executable(ferrix-once-wall wall.cpp)
set_target_properties(ferrix-once-wall PROPERTIES AUTOMOC OFF)
find_package(Threads REQUIRED)
add_executable(ferrix-once-net net.cpp)
set_target_properties(ferrix-once-net PROPERTIES AUTOMOC OFF)
target_link_libraries(ferrix-once-net PRIVATE Threads::Threads)
install(TARGETS ferrix-once-wall ferrix-once-net RUNTIME DESTINATION libexec/ferrix)

qt_add_executable(ferrix-once
    main.cpp
    keeper.cpp keeper.h
    made.cpp made.h
    store.h
    ${CMAKE_SOURCE_DIR}/common/once.h ${CMAKE_SOURCE_DIR}/common/windowsdrive.h
    ${CMAKE_SOURCE_DIR}/common/packagekind.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/chromiumflags.cpp ${CMAKE_SOURCE_DIR}/common/chromiumflags.h
)
target_include_directories(ferrix-once PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-once PRIVATE Qt6::Core Qt6::Network Qt6::DBus)
install(TARGETS ferrix-once RUNTIME DESTINATION bin)

qt_add_executable(ferrix-once-window
    window/main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/common/activation.cpp ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/themeicon.cpp ${CMAKE_SOURCE_DIR}/common/themeicon.h
)
set_source_files_properties(window/Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
foreach(qml Main Look OnceIcon DashedBox AskView OpeningView GoneView)
    set_source_files_properties(window/${qml}.qml PROPERTIES QT_RESOURCE_ALIAS ${qml}.qml)
endforeach()
qt_add_qml_module(ferrix-once-window
    URI Ferrix.Once
    VERSION 1.0
    DEPENDENCIES QtQuick
    QML_FILES
        window/Main.qml
        window/Look.qml
        window/OnceIcon.qml
        window/DashedBox.qml
        window/AskView.qml
        window/OpeningView.qml
        window/GoneView.qml
    SOURCES
        window/oncewindow.cpp window/oncewindow.h
)
target_include_directories(ferrix-once-window PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/window ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-once-window PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus
    ferrixuiplugin
)
install(TARGETS ferrix-once-window RUNTIME DESTINATION bin)
install(FILES org.ferrix.Once.desktop DESTINATION share/applications)

# Tests (not installed): make tests APP=once; tests/trial.sh tries it for real on a test machine
qt_add_executable(ferrix-once-tests EXCLUDE_FROM_ALL tests/tst_once.cpp made.cpp made.h store.h ${CMAKE_SOURCE_DIR}/common/once.h)
target_include_directories(ferrix-once-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-once-tests PRIVATE Qt6::Core Qt6::Test)
