cmake_minimum_required(VERSION 3.21)
project(BasaltOS VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(core)
add_subdirectory(simulator)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
