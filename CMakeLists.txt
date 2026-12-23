cmake_minimum_required(VERSION 3.21)
project(BasaltOS VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Standalone Windows binaries from LLVM-MinGW must run without the
# toolchain's bin folder on PATH (including when launched from Explorer).
if(WIN32 AND MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    add_link_options(-static)
endif()

add_subdirectory(core)

option(BASALT_BUILD_PIXEL_UI "Build the shared pixel UI and desktop preview" ON)
if(BASALT_BUILD_PIXEL_UI)
    add_subdirectory(ui)
endif()
# Host-only review profile. Keep SDK, consumers and external headers out of the policy.
option(BASALT_REVIEW_WARNINGS "Check shared host targets for format, switch and return diagnostics" OFF)
if(BASALT_REVIEW_WARNINGS AND NOT MSVC AND CMAKE_CXX_COMPILER_ID MATCHES "^(Clang|GNU)$")
    foreach(target IN ITEMS basalt_core basalt_pixel_ui)
        if(TARGET ${target})
            target_compile_options(${target} PRIVATE -Wformat=2 -Wswitch -Werror=return-type)
        endif()
    endforeach()
endif()
add_subdirectory(simulator)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
