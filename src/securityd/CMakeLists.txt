# Ferrix's security service (ferrix-securityd): answers OpenSnitch's engine,
# keeps the firewall's switches, asks about apps accepting connections,
# counts traffic for Network Monitor, and runs VPNs (with post-quantum keys:
# Rosenpass), Tailscale (an add-on), the hotspot and metered networks
# (Control Panel › Network). Licensed GPL-3.0-or-later: it is built
# from OpenSnitch's protocol (proto/ui.proto, GPL-3.0-or-later).
find_package(Qt6 REQUIRED COMPONENTS Network)
find_package(Protobuf REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GRPCPP REQUIRED IMPORTED_TARGET grpc++)
find_program(GRPC_CPP_PLUGIN grpc_cpp_plugin REQUIRED)

set(GEN ${CMAKE_CURRENT_BINARY_DIR}/gen)
file(MAKE_DIRECTORY ${GEN})
add_custom_command(
    OUTPUT ${GEN}/ui.pb.cc ${GEN}/ui.pb.h ${GEN}/ui.grpc.pb.cc ${GEN}/ui.grpc.pb.h
    COMMAND protobuf::protoc --proto_path=${CMAKE_CURRENT_SOURCE_DIR}/proto --cpp_out=${GEN} --grpc_out=${GEN}
            --plugin=protoc-gen-grpc=${GRPC_CPP_PLUGIN} ${CMAKE_CURRENT_SOURCE_DIR}/proto/ui.proto
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/proto/ui.proto
    COMMENT "OpenSnitch's protocol (proto/ui.proto)")
add_library(ferrix-opensnitch-proto STATIC ${GEN}/ui.pb.cc ${GEN}/ui.grpc.pb.cc)
set_target_properties(ferrix-opensnitch-proto PROPERTIES AUTOMOC OFF POSITION_INDEPENDENT_CODE ON)
target_include_directories(ferrix-opensnitch-proto PUBLIC ${GEN})
target_link_libraries(ferrix-opensnitch-proto PUBLIC protobuf::libprotobuf PkgConfig::GRPCPP)

add_executable(ferrix-securityd main.cpp service.cpp service.h remote.cpp remote.h snitch.cpp snitch.h identity.cpp identity.h
               traffic.cpp traffic.h netfilter.cpp netfilter.h tools.h vpn.cpp vpn.h hotspot.cpp hotspot.h netuse.cpp netuse.h
               downloadwatch.cpp downloadwatch.h rosenpass.cpp rosenpass.h tailscale.cpp tailscale.h)
target_link_libraries(ferrix-securityd PRIVATE Qt6::Core Qt6::DBus Qt6::Network ferrix-opensnitch-proto)
install(TARGETS ferrix-securityd RUNTIME DESTINATION libexec/ferrix)
install(FILES ferrix-securityd.service DESTINATION lib/systemd/system)
# VPNs: one OpenVPN unit per VPN (started by the service), and its names script
install(FILES ferrix-vpn@.service DESTINATION lib/systemd/system)
install(PROGRAMS ferrix-vpn-names DESTINATION libexec/ferrix)
# Post-quantum keys for a WireGuard VPN: one Rosenpass unit per VPN (started by the service)
install(FILES ferrix-rosenpass@.service DESTINATION lib/systemd/system)
install(FILES ferrix-rosenpass.sysusers DESTINATION lib/sysusers.d RENAME ferrix-rosenpass.conf)
install(FILES org.ferrix.Security.conf DESTINATION share/dbus-1/system.d)
install(FILES org.ferrix.security.policy DESTINATION share/polkit-1/actions)
