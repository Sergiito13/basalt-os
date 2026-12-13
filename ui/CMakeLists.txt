set(teide_asset "${CMAKE_CURRENT_SOURCE_DIR}/../assets/basalt-teide-stars-4bpp.bin")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${teide_asset}")
file(SIZE "${teide_asset}" teide_size)
if(NOT teide_size EQUAL 16232)
    message(FATAL_ERROR "Unexpected size for the Teide RGB565/4bpp asset")
endif()

file(READ "${teide_asset}" teide_hex HEX)
string(REGEX REPLACE "(..)" "0x\\1," teide_bytes "${teide_hex}")
string(REPEAT "0x[0-9a-f][0-9a-f]," 16 teide_line)
string(REGEX REPLACE "(${teide_line})" "\\1\n" teide_bytes "${teide_bytes}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/teide_asset.hpp"
    CONTENT "#pragma once\n#include <cstdint>\nnamespace basalt::detail {\ninline constexpr std::uint8_t teide_asset[] = {\n@teide_bytes@\n};\n}\n"
    @ONLY)

add_library(basalt_pixel_ui STATIC src/pixel_ui.cpp)
target_link_libraries(basalt_pixel_ui PUBLIC basalt_core)
target_compile_features(basalt_pixel_ui PUBLIC cxx_std_17)
target_include_directories(basalt_pixel_ui
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
