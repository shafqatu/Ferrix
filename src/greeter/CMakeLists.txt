qt_add_executable(ferrix-greeter
    main.cpp
    greeter.cpp greeter.h
)
qt_add_qml_module(ferrix-greeter
    URI Ferrix.Greeter
    VERSION 1.0
    QML_FILES
        Main.qml
)
target_include_directories(ferrix-greeter PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-greeter PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Svg
    ferrixuiplugin
)
install(TARGETS ferrix-greeter RUNTIME DESTINATION bin)
