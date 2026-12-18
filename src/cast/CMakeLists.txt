# Cast: the screen, a window, a video or photos on a TV (canvas board Cast).
# Google Cast written here (CASTV2 over TLS with the genuine-device check),
# Miracast through iwd's Wi-Fi Direct and over the network; ffmpeg, Avahi and
# iwd from the image do the rest. See docs/design.md "Cast".
#
#   ferrix-cast                    /usr/bin; the service (D-Bus org.ferrix.Cast), started on demand
#   ferrix-cast-mirror             /usr/libexec, setgid ferrix-capture: the screen or a window as
#                                  live fragmented MP4 (the shell starts it, hands its output to ferrix-cast)
#   ferrix-cast.service            user unit (Type=dbus), quits when there's nothing to do
#   org.ferrix.Cast.service        D-Bus activation file for the session bus
#   roots/                         Google's Cast root certificates (from openscreen, BSD-3-Clause)
#
#   ferrix-cast --list | --play FILE --to TV | --photos F... --to TV | --plan FILE   (tests)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network DBus Concurrent)
find_package(OpenSSL 3 REQUIRED)

qt_add_library(ferrix-cast-core STATIC
    pb.h
    deviceauth.cpp deviceauth.h
    channel.cpp channel.h
    discovery.cpp discovery.h
    pipereader.cpp pipereader.h
    livestream.cpp livestream.h
    httpserver.cpp httpserver.h
    media.cpp media.h
    door.cpp door.h
    googlecast.cpp googlecast.h
    miracast/p2p.cpp miracast/p2p.h
    miracast/wfd.cpp miracast/wfd.h
    miracast/miracast.cpp miracast/miracast.h
)
qt_add_resources(ferrix-cast-core cast_roots
    PREFIX /cast
    FILES roots/cast-root-ca.pem roots/eureka-root-ca.pem
)
target_include_directories(ferrix-cast-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-cast-core PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::DBus Qt6::Concurrent OpenSSL::Crypto)
target_compile_options(ferrix-cast-core PRIVATE -Wall -Wextra)

qt_add_executable(ferrix-cast
    main.cpp
    service.cpp service.h
    ${CMAKE_SOURCE_DIR}/capture/trust.cpp ${CMAKE_SOURCE_DIR}/capture/trust.hpp
    ${CMAKE_SOURCE_DIR}/common/protectedcaller.cpp ${CMAKE_SOURCE_DIR}/common/protectedcaller.h
)
target_include_directories(ferrix-cast PRIVATE ${CMAKE_SOURCE_DIR}/capture)
target_compile_definitions(ferrix-cast PRIVATE FERRIX_HAVE_TRUST)
target_link_libraries(ferrix-cast PRIVATE ferrix-cast-core)
target_compile_options(ferrix-cast PRIVATE -Wall -Wextra)
install(TARGETS ferrix-cast RUNTIME DESTINATION bin)
install(FILES ferrix-cast.service DESTINATION lib/systemd/user)
install(FILES org.ferrix.Cast.service DESTINATION share/dbus-1/services)
install(FILES roots/LICENSE.openscreen DESTINATION share/doc/ferrix-cast)

# The screen or a window as a live picture: one of Ferrix's capture programs,
# installed setgid ferrix-capture (mkosi.postinst.chroot) and listed in the
# capture plugin's gate (src/capture/gate.cpp); only the shell starts it
if(TARGET ferrix-capture-client)
    qt_add_executable(ferrix-cast-mirror mirror/main.cpp)
    target_link_libraries(ferrix-cast-mirror PRIVATE Qt6::Gui ferrix-capture-client)
    target_compile_options(ferrix-cast-mirror PRIVATE -Wall -Wextra)
    # Help from a friend: the same picture as VP8 (src/friend/mirror), with libvpx
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(CAST_VPX IMPORTED_TARGET vpx)
    if(CAST_VPX_FOUND)
        target_sources(ferrix-cast-mirror PRIVATE ../friend/mirror/vp8out.cpp ../friend/mirror/vp8out.h)
        target_include_directories(ferrix-cast-mirror PRIVATE ../friend/mirror)
        target_compile_definitions(ferrix-cast-mirror PRIVATE FERRIX_FRIEND_VP8)
        target_link_libraries(ferrix-cast-mirror PRIVATE PkgConfig::CAST_VPX)
    elseif(FERRIX_WHOLE)
        message(FATAL_ERROR "src/cast: the picture for a friend can't be built, it needs libvpx-dev")
    endif()
    install(TARGETS ferrix-cast-mirror RUNTIME DESTINATION libexec)
endif()

# Tests (not installed): tests/casttests.cpp and the pretend TV tests/fakecast.py
qt_add_executable(ferrix-cast-tests tests/casttests.cpp)
target_link_libraries(ferrix-cast-tests PRIVATE ferrix-cast-core)
