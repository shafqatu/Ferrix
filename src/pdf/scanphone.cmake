# Phone scanning and the scan helper link, for Ferrix PDF. include()d from
# src/pdf/CMakeLists.txt after qt_add_qml_module(ferrix-pdf …), so PhoneLink
# (QML_ELEMENT) joins the Ferrix.PDF module. The helper program itself is
# scanhelper/ (add_subdirectory(scanhelper)).
#
# libsodium opens the pages the phone locked (nacl.secretbox ↔
# crypto_secretbox_open_easy); libqrencode draws the code.
find_package(PkgConfig REQUIRED)
pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)
pkg_check_modules(QRENCODE REQUIRED IMPORTED_TARGET libqrencode)
target_sources(ferrix-pdf PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/helperlink.cpp ${CMAKE_CURRENT_LIST_DIR}/helperlink.h
    ${CMAKE_CURRENT_LIST_DIR}/phonelink.cpp ${CMAKE_CURRENT_LIST_DIR}/phonelink.h)
target_link_libraries(ferrix-pdf PRIVATE PkgConfig::SODIUM PkgConfig::QRENCODE)
