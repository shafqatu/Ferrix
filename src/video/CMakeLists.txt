# Ferrix Video (canvas board VideoPlayer): plays every video and piece of music
# Debian 13's FFmpeg decodes, through libmpv drawn inside Qt Quick, with
# styled subtitles, audio tracks, chapters, the folder as a playlist, A–B
# loops, frame steps, saved frames and clips, picture-in-picture, media keys
# (MPRIS) and the screen kept awake while playing.
#
#   ferrix-video                   /usr/bin; one copy runs (D-Bus org.ferrix.Video, Open(paths))
#   org.ferrix.Video.desktop       the app; videos and music open in it (mimeapps.list)
#
#   ferrix-video --selftest DIR    checks without a screen (makes its sample media in DIR with ffmpeg)
#   ferrix-video --screenshot OUT.png --theme NAME [--dark] --step STEP [--sample FILE]
#                                  the window as a step of the design shows it, drawn offscreen
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick DBus OpenGL Concurrent)
find_package(PkgConfig REQUIRED)
pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv>=2.0)
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
pkg_get_variable(WAYLAND_PROTOCOLS wayland-protocols pkgdatadir)
pkg_get_variable(WAYLAND_SCANNER wayland-scanner wayland_scanner)
if(NOT WAYLAND_SCANNER)
    find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
endif()
if(NOT WAYLAND_PROTOCOLS)
    set(WAYLAND_PROTOCOLS /usr/share/wayland-protocols)
endif()
enable_language(C)   # wayland-scanner writes C

# Keeping the screen awake while a video plays: the Wayland idle-inhibit protocol
set(VIDEO_GEN ${CMAKE_CURRENT_BINARY_DIR}/protocol)
set(IDLE_XML ${WAYLAND_PROTOCOLS}/unstable/idle-inhibit/idle-inhibit-unstable-v1.xml)
file(MAKE_DIRECTORY ${VIDEO_GEN})
add_custom_command(OUTPUT ${VIDEO_GEN}/idle-inhibit-unstable-v1-client-protocol.h
    COMMAND ${WAYLAND_SCANNER} client-header ${IDLE_XML} ${VIDEO_GEN}/idle-inhibit-unstable-v1-client-protocol.h
    DEPENDS ${IDLE_XML} COMMENT "wayland-scanner client-header idle-inhibit")
add_custom_command(OUTPUT ${VIDEO_GEN}/idle-inhibit-unstable-v1-protocol.c
    COMMAND ${WAYLAND_SCANNER} private-code ${IDLE_XML} ${VIDEO_GEN}/idle-inhibit-unstable-v1-protocol.c
    DEPENDS ${IDLE_XML} COMMENT "wayland-scanner private-code idle-inhibit")

qt_add_executable(ferrix-video
    main.cpp
    selftest.cpp selftest.h
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/appactivation.cpp ${CMAKE_SOURCE_DIR}/common/appactivation.h ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/activation.cpp
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${VIDEO_GEN}/idle-inhibit-unstable-v1-client-protocol.h
    ${VIDEO_GEN}/idle-inhibit-unstable-v1-protocol.c
)
set_source_files_properties(Tokens.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(ferrix-video
    URI Ferrix.Video
    VERSION 1.0
    QML_FILES
        Main.qml
        Tokens.qml
        VideoIcons.js
        IconButton.qml
        ControlBar.qml
        SeekBar.qml
        TopInfo.qml
        SidePanel.qml
        PanelTitle.qml
        PanelSlider.qml
        PanelSwitch.qml
        RadioRow.qml
        ChoiceRow.qml
        SubtitlesPanel.qml
        SoundPanel.qml
        UpNextPanel.qml
        LoopPanel.qml
        PicturePanel.qml
        ResumeCard.qml
        NextCard.qml
        EmptyState.qml
        AboutSheet.qml
        AddressSheet.qml
        PipWindow.qml
        Toast.qml
        OpenSheet.qml
        SubtitleFileSheet.qml
    SOURCES
        player.cpp player.h
        videoview.cpp videoview.h
        thumbnailer.cpp thumbnailer.h
        app.cpp app.h
        mpris.cpp mpris.h
        idleinhibit.cpp idleinhibit.h
        layer.cpp layer.h
)
target_include_directories(ferrix-video PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR} ${VIDEO_GEN})
target_link_libraries(ferrix-video PRIVATE
    Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::OpenGL Qt6::Concurrent
    LayerShellQt::Interface
    PkgConfig::MPV PkgConfig::WAYLAND_CLIENT
    ferrixuiplugin
)
target_compile_options(ferrix-video PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>)
install(TARGETS ferrix-video RUNTIME DESTINATION bin)
install(FILES org.ferrix.Video.desktop DESTINATION share/applications)
