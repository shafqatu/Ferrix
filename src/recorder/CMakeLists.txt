# Ferrix Recorder (canvas board "Recorder"): records voice, calls and music
# from PipeWire into small files (Opus with DTX by default), with markers,
# trims, cuts and splits that don't re-encode Opus or AAC, noise reduction
# (FFmpeg's afftdn, no AI), and playback with libmpv.
#
#   ferrix-recorder                 /usr/bin; one window (a socket in $XDG_RUNTIME_DIR, no D-Bus)
#   org.ferrix.Recorder.desktop     the app
#
#   ferrix-recorder --selftest DIR  checks without a microphone (sample sound made in DIR)
#   ferrix-recorder --screenshot OUT.png --theme NAME [--dark] --step STEP
#                                   the window as a step of the design shows it, offscreen
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick Concurrent DBus)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
pkg_check_modules(OPUS REQUIRED IMPORTED_TARGET opus)
pkg_check_modules(LIBAV REQUIRED IMPORTED_TARGET libavformat libavcodec libavfilter libswresample libavutil)
pkg_check_modules(TAGLIB REQUIRED IMPORTED_TARGET taglib>=2.0)
pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv>=2.0)

qt_add_executable(ferrix-recorder
    main.cpp
    selftest.cpp selftest.h
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/activation.cpp ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
)
set_source_files_properties(Tokens.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(ferrix-recorder
    URI Ferrix.Recorder
    VERSION 1.0
    QML_FILES
        Main.qml
        Tokens.qml
        RecorderIcons.js
        IconButton.qml
        BarButton.qml
        RecordButton.qml
        LevelMeter.qml
        RecordingsList.qml
        LeftoversCard.qml
        Stage.qml
        ControlBar.qml
        EditBar.qml
        SidePanel.qml
        SourcesPanel.qml
        QualityPanel.qml
        NoisePanel.qml
        DetailsPanel.qml
        ConsentCard.qml
        Chip.qml
        PanelSwitch.qml
        Toast.qml
    SOURCES
        basics.cpp basics.h
        presets.cpp presets.h
        writer.cpp writer.h
        media.cpp media.h
        tags.cpp tags.h
        trash.cpp trash.h
        edits.cpp edits.h
        capture.cpp capture.h
        sources.cpp sources.h
        recorder.cpp recorder.h
        library.cpp library.h
        editor.cpp editor.h
        player.cpp player.h
        waveform.cpp waveform.h
        app.cpp app.h
)
target_include_directories(ferrix-recorder PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(ferrix-recorder PRIVATE FERRIX_VERSION_STRING="${FERRIX_VERSION}")
target_link_libraries(ferrix-recorder PRIVATE
    Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::Concurrent Qt6::DBus
    PkgConfig::PIPEWIRE PkgConfig::OPUS PkgConfig::LIBAV PkgConfig::TAGLIB PkgConfig::MPV
    ferrixuiplugin
)
target_compile_options(ferrix-recorder PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra -Wno-missing-field-initializers>)
install(TARGETS ferrix-recorder RUNTIME DESTINATION bin)
install(FILES org.ferrix.Recorder.desktop DESTINATION share/applications)
