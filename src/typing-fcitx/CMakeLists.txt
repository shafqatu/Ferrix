# Ferrix's add-on inside Fcitx 5 (ferrixtyping.cpp): the shell's private link
# to the typing service. No Qt. Installed beside Fcitx's own add-ons.
find_package(Fcitx5Core REQUIRED)
include(GNUInstallDirs)

add_library(ferrix-typing-fcitx MODULE ferrixtyping.cpp)
set_target_properties(ferrix-typing-fcitx PROPERTIES AUTOMOC OFF PREFIX "" OUTPUT_NAME "libferrix")
target_link_libraries(ferrix-typing-fcitx PRIVATE Fcitx5::Core)
target_compile_options(ferrix-typing-fcitx PRIVATE -Wall -Wextra)

install(TARGETS ferrix-typing-fcitx LIBRARY DESTINATION ${FCITX_INSTALL_ADDONDIR})
install(FILES ferrix.conf DESTINATION ${FCITX_INSTALL_PKGDATADIR}/addon)
