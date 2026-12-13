# Ask Professor (canvas boards AIDesktop "An answer" and "Handing it things",
# AIRecords "Past answers"): the window where a person asks the built-in
# assistant (src/ai, ferrix-aid on the system bus), hands it selected text or a
# text file, uses its suggestions and rereads past answers.
#
#   ferrix-ask                  /usr/bin; one window (a socket in $XDG_RUNTIME_DIR)
#   org.ferrix.Ask.desktop      the app
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick DBus)
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)    # the history's sealing (aihistory.cpp)

qt_add_executable(ferrix-ask
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/activation.cpp ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/instancesocket.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/common/themeicon.cpp ${CMAKE_SOURCE_DIR}/common/themeicon.h
)
set_source_files_properties(Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(ferrix-ask
    URI Ferrix.Ask
    VERSION 1.0
    DEPENDENCIES QtQuick
    QML_FILES
        Main.qml
        Look.qml
        ChatView.qml
        Turn.qml
        AnswerText.qml
        Suggestions.qml
        HandedChip.qml
        StateCard.qml
        FilePicker.qml
        HistoryView.qml
        IconButton.qml
        Sparkle.qml
    SOURCES
        askapp.cpp askapp.h
        # The assistant (Ai) and the person's kept answers (AiHistory)
        ${CMAKE_SOURCE_DIR}/common/aiclient.cpp ${CMAKE_SOURCE_DIR}/common/aiclient.h
        ${CMAKE_SOURCE_DIR}/common/aihistory.cpp ${CMAKE_SOURCE_DIR}/common/aihistory.h
)
target_include_directories(ferrix-ask PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-ask PRIVATE
    Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus
    OpenSSL::Crypto
    ferrixuiplugin
)
target_compile_options(ferrix-ask PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>)
install(TARGETS ferrix-ask RUNTIME DESTINATION bin)
install(FILES org.ferrix.Ask.desktop DESTINATION share/applications)
