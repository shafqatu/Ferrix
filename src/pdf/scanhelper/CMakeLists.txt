# ferrix-pdf-scanhelper: Ferrix PDF's way to the network, under its own
# AppArmor profile (ferrix.pdf-scanhelper): SANE's scanimage for scanners, the
# eSCL probe of USB scanners, and the door phones send pages through. Ferrix
# PDF has no network at all and starts this as a child (README.md), or, sealed
# (src/seal), connects to ferrix-pdf-scan.socket and systemd --user starts it.
#
# Built from src/pdf (add_subdirectory(scanhelper)), or on its own with its
# tests: cmake -S src/pdf/scanhelper -B build -G Ninja && ninja -C build
cmake_minimum_required(VERSION 3.25)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(ferrix-pdf-scanhelper LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_AUTOMOC ON)
    set(scanhelper_alone ON)
else()
    set(scanhelper_alone OFF)
endif()
option(FERRIX_PDF_SCANHELPER_TESTS "Build the scan helper's tests" ${scanhelper_alone})

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Network DBus)

set(phone_dir ${CMAKE_CURRENT_SOURCE_DIR}/../phone)
add_library(ferrix-pdf-scanhelper-core STATIC
    helper.cpp helper.h
    phonedoor.cpp phonedoor.h
    scanargs.cpp scanargs.h
    trustednet.cpp trustednet.h)
target_include_directories(ferrix-pdf-scanhelper-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-pdf-scanhelper-core PUBLIC Qt6::Core Qt6::Network Qt6::DBus)
# The page the phone opens, served from inside the helper (nothing on disk to swap)
qt_add_resources(ferrix-pdf-scanhelper-core phonepage
    PREFIX /phone
    BASE ${phone_dir}
    FILES ${phone_dir}/index.html ${phone_dir}/phone.css ${phone_dir}/phone.js ${phone_dir}/nacl-fast.min.js ${phone_dir}/mark.svg)

add_executable(ferrix-pdf-scanhelper main.cpp)
target_link_libraries(ferrix-pdf-scanhelper PRIVATE ferrix-pdf-scanhelper-core)
if(NOT scanhelper_alone)
    # Next to ferrix-pdf in a build folder, where Ferrix PDF looks first
    set_target_properties(ferrix-pdf-scanhelper PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/..)
endif()
install(TARGETS ferrix-pdf-scanhelper RUNTIME DESTINATION bin)
# Sealed Ferrix PDF (src/seal) reaches it as a service of the session, one per
# connection on this socket (enabled for every account in mkosi.postinst.chroot)
install(FILES ferrix-pdf-scan.socket ferrix-pdf-scan@.service DESTINATION lib/systemd/user)

if(FERRIX_PDF_SCANHELPER_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
