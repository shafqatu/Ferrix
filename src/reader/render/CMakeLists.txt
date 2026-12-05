# ferrix-pdf-render: Ferrix's safe PDF reader (main.cpp says what it is and
# how it seals itself), and the client Ferrix Reader and Files talk to it with
# (src/common/pdfrender, library ferrixpdfrender). Poppler and qpdf are linked
# here and nowhere else: ferrix-reader and ferrix-files parse no PDF themselves.
#
#   /usr/libexec/ferrix-pdf-render   started by Ferrix Reader (one per document) and
#                                    Files (one for previews); AppArmor: ferrix.pdf-render
#
#   ferrix-pdf-render --check-sandbox      what a taken-over reader would try, refused
#   ferrix-pdf-render-bench FILE [scale]   drawing pages in-process vs. through the
#                                          reader (-DFERRIX_PDF_RENDER_BENCH=ON; not installed)
#
# Built from src/reader, or from src/files when Ferrix Reader isn't being built
# (FERRIX_ONLY=files), into <build>/reader/render either way; a program running
# from that build tree uses the reader built next to it.
find_package(PkgConfig REQUIRED)
pkg_check_modules(RENDER_POPPLER REQUIRED IMPORTED_TARGET poppler-qt6)
pkg_check_modules(RENDER_QPDF REQUIRED IMPORTED_TARGET libqpdf)
set(pdfrender_dir ${CMAKE_SOURCE_DIR}/common/pdfrender)

add_executable(ferrix-pdf-render
    main.cpp
    server.cpp server.h
    popplerdoc.cpp popplerdoc.h
    qpdfops.cpp qpdfops.h
    sandbox.cpp sandbox.h
    warmup.cpp warmup.h
    ${pdfrender_dir}/wire.h)
target_include_directories(ferrix-pdf-render PRIVATE ${pdfrender_dir})
# QtCore and QtGui (pictures) only: no Qt Quick, network or D-Bus
target_link_libraries(ferrix-pdf-render PRIVATE Qt6::Core Qt6::Gui PkgConfig::RENDER_POPPLER PkgConfig::RENDER_QPDF)
target_compile_options(ferrix-pdf-render PRIVATE -Wall -Wextra)
install(TARGETS ferrix-pdf-render RUNTIME DESTINATION libexec)

add_library(ferrixpdfrender STATIC ${pdfrender_dir}/client.cpp ${pdfrender_dir}/client.h ${pdfrender_dir}/wire.h)
target_include_directories(ferrixpdfrender PUBLIC ${pdfrender_dir})
target_link_libraries(ferrixpdfrender PUBLIC Qt6::Core Qt6::Gui)
target_compile_definitions(ferrixpdfrender PRIVATE
    FERRIX_PDF_RENDER_DEV="$<TARGET_FILE:ferrix-pdf-render>"
    FERRIX_BUILD_DIR="${CMAKE_BINARY_DIR}")
target_compile_options(ferrixpdfrender PRIVATE -Wall -Wextra)
# Building an app that uses the reader builds the reader
add_dependencies(ferrixpdfrender ferrix-pdf-render)

option(FERRIX_PDF_RENDER_BENCH "Build ferrix-pdf-render-bench (links Poppler; never installed)" OFF)
if(FERRIX_PDF_RENDER_BENCH)
    add_executable(ferrix-pdf-render-bench bench.cpp)
    target_link_libraries(ferrix-pdf-render-bench PRIVATE ferrixpdfrender PkgConfig::RENDER_POPPLER)
endif()
