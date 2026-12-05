# ferrix-seal: starts Ferrix's walled apps (Ferrix Reader, Mail, Pictures, and
# Files' previews by Pictures and Video) in namespaces of their own, so the
# sockets AppArmor can't guard on Debian's 6.12 kernel (the session bus,
# systemd's) aren't there at all. main.cpp says what each app sees. Plain
# C++, no Qt: it runs before the app does.
#
#   /usr/libexec/ferrix-seal SPEC -- ARGS…   AppArmor: ferrix.seal
#
# The apps start it themselves (src/common/seal.h); ferrix-seal-probe (not
# installed, `ninja ferrix-seal-probe`) tries every way out from inside.
add_executable(ferrix-seal main.cpp)
set_target_properties(ferrix-seal PROPERTIES AUTOMOC OFF)
install(TARGETS ferrix-seal RUNTIME DESTINATION libexec)

add_executable(ferrix-seal-probe EXCLUDE_FROM_ALL tests/probe.cpp)
set_target_properties(ferrix-seal-probe PROPERTIES AUTOMOC OFF)
