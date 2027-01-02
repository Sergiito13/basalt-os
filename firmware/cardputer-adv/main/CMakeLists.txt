include("${CMAKE_CURRENT_LIST_DIR}/../../../core/sources.cmake")
set(ui "../../../ui")
set(wifi_components "")
set(sources main.cpp sd_card.cpp ${BASALT_CORE_SD})
if(NOT CONFIG_BASALT_SD_SMOKE)
    if(CONFIG_BASALT_BATTERY_MV)
        list(APPEND sources battery.cpp)
        if(CONFIG_BASALT_MOCK_NETWORK)
            list(APPEND sources diagnostic_telemetry.cpp)
            list(APPEND wifi_components esp_driver_usb_serial_jtag esp_driver_tsens)
        endif()
    endif()
    list(APPEND wifi_components esp_wifi esp_event esp_netif app_update esp_driver_i2s bt)
    include("${CMAKE_CURRENT_LIST_DIR}/${ui}/render_sources.cmake")
    list(APPEND sources runtime.cpp runtime_snapshot.cpp display.cpp wifi_survey.cpp audio_driver.cpp ble_survey.cpp motion_driver.cpp
         ${BASALT_CORE_WIFI} ${BASALT_RENDER_SOURCES} ${BASALT_CORE_SESSION})
endif()

idf_component_register(
    SRCS ${sources}
    INCLUDE_DIRS "../../../core/include" "${ui}/include"
    PRIV_REQUIRES fatfs sdmmc esp_driver_spi esp_driver_sdspi esp_driver_i2c esp_driver_gpio esp_lcd
                  esp_driver_ledc nvs_flash esp_timer esp_system esp_hw_support bootloader_support mbedtls esp_adc esp_app_format heap ${wifi_components}
)
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
if(CONFIG_BASALT_BATTERY_MV AND CONFIG_BASALT_MOCK_NETWORK AND NOT CONFIG_BASALT_SD_SMOKE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE BASALT_DIAGNOSTIC_TELEMETRY=1)
endif()
# Local product/component diagnostics; do not change global ESP-IDF SDK policy.
target_compile_options(${COMPONENT_LIB} PRIVATE -Wformat=2 -Wswitch -Werror=format -Werror=return-type)
if(NOT CONFIG_BASALT_SD_SMOKE)
    include("${CMAKE_CURRENT_LIST_DIR}/${ui}/teide.cmake")
    target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
endif()
