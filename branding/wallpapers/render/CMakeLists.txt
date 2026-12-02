cmake_minimum_required(VERSION 3.16)
project(wallrender CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Gui)

add_executable(wallrender main.cpp renderer.cpp scenes.cpp)
target_compile_options(wallrender PRIVATE -O3 -fno-math-errno -fno-trapping-math)
target_link_libraries(wallrender PRIVATE Qt6::Gui)

# styler: classic (Unix / Gray / Mono) versions of any picture.
# WebP input is decoded with the system libwebp when it is present (no headers needed).
add_executable(styler styler.cpp)
target_compile_options(styler PRIVATE -O3)
target_link_libraries(styler PRIVATE Qt6::Gui)
find_library(WEBP_LIB NAMES webp libwebp.so.7)
if(WEBP_LIB)
    target_compile_definitions(styler PRIVATE HAVE_WEBP)
    target_link_libraries(styler PRIVATE ${WEBP_LIB})
endif()
