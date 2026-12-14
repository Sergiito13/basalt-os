idf_component_register(
    SRCS "main.cpp" "sd_card.cpp" "../../../core/src/card.cpp" "../../../core/src/shell.cpp" "../../../core/src/shell_search.cpp"
    INCLUDE_DIRS "../../../core/include"
    PRIV_REQUIRES fatfs sdmmc esp_driver_spi esp_driver_sdspi
)
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
