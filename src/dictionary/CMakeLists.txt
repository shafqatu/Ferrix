# Ferrix Dictionary (designed 10 December 2026: design A "Reader" with C "Look
# up anywhere"; built the same day): English meanings, similar words,
# opposites, word families and Webster's 1913, from dictionaries on this
# computer; other languages as FreeDict add-ons; Wiktionary for words not
# found here (on unless switched off).
#
#   /usr/bin/ferrix-dictionary                   the window (org.ferrix.Dictionary); never goes online
#   /usr/libexec/ferrix-dictionary-lookup        the shell's Look up card and the tests; offline
#   /usr/libexec/ferrix-dictionary-fetch         the only part that goes online: one word to
#                                                en.wiktionary.org; sealed (ferrix-seal
#                                                "dictionary" + AppArmor ferrix.dictionary-fetch)
#
# The words: /usr/share/ferrix/dictionary (wordnet/, gcide.*, freedict/ from
# add-ons), copied from Debian's wordnet-base and dict-gcide by
# mkosi.build.chroot (dict-gcide's dictd server is never installed).
# Tests: ferrix-dictionary-lookup --selftest (FERRIX_DICTIONARY_DATA=DIR).
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Network)
find_package(ZLIB REQUIRED)

add_library(ferrix-dictionary-core STATIC
    core/dictd.cpp core/dictd.h
    core/wordnet.cpp core/wordnet.h
    core/gcide.cpp core/gcide.h
    core/engine.cpp core/engine.h
    core/speech.cpp core/speech.h
)
target_include_directories(ferrix-dictionary-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-dictionary-core PUBLIC Qt6::Core PRIVATE ZLIB::ZLIB)
set_target_properties(ferrix-dictionary-core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(ferrix-dictionary-core PRIVATE -Wall -Wextra)

add_executable(ferrix-dictionary-lookup lookup/main.cpp)
target_link_libraries(ferrix-dictionary-lookup PRIVATE ferrix-dictionary-core)
target_compile_options(ferrix-dictionary-lookup PRIVATE -Wall -Wextra)
set_target_properties(ferrix-dictionary-lookup PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/app)
install(TARGETS ferrix-dictionary-lookup RUNTIME DESTINATION libexec)

add_executable(ferrix-dictionary-fetch fetch/main.cpp ${CMAKE_SOURCE_DIR}/common/seal.h)
target_include_directories(ferrix-dictionary-fetch PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-dictionary-fetch PRIVATE Qt6::Core Qt6::Network)
target_compile_options(ferrix-dictionary-fetch PRIVATE -Wall -Wextra)
set_target_properties(ferrix-dictionary-fetch PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/app)
install(TARGETS ferrix-dictionary-fetch RUNTIME DESTINATION libexec)

add_subdirectory(app)
