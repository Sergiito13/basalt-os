include(teide.cmake)
include(render_sources.cmake)

add_library(basalt_pixel_ui STATIC ${BASALT_RENDER_SOURCES})
target_link_libraries(basalt_pixel_ui PUBLIC basalt_core)
target_compile_features(basalt_pixel_ui PUBLIC cxx_std_17)
target_include_directories(basalt_pixel_ui
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
