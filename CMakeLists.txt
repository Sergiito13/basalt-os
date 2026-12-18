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
target_sources(basalt_core PRIVATE core/src/lock_flow.cpp)

option(BASALT_BUILD_PIXEL_UI "Build the shared pixel UI and desktop preview" ON)
if(BASALT_BUILD_PIXEL_UI)
    add_subdirectory(ui)
endif()
add_subdirectory(simulator)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
