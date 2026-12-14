set(basalt_device_sources "main.cpp" "sd_card.cpp" "../../../core/src/card.cpp"
    "../../../core/src/shell.cpp" "../../../core/src/shell_search.cpp")
# ESP-IDF discovers component requirements before evaluating build options.
set(basalt_device_requires fatfs sdmmc esp_driver_spi esp_driver_sdspi
    esp_wifi esp_event esp_netif nvs_flash mbedtls)
if(BASALT_WIFI_PROTOTYPE)
    list(APPEND basalt_device_sources "wifi_station.cpp")
endif()
idf_component_register(
    SRCS ${basalt_device_sources}
    INCLUDE_DIRS "../../../core/include"
    PRIV_REQUIRES ${basalt_device_requires}
)
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
if(BASALT_WIFI_PROTOTYPE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE BASALT_WIFI_PROTOTYPE=1)
endif()
