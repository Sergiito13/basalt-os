set(core "../../../core/src")
set(ui "../../../ui")
set(wifi_components "")
set(sources main.cpp sd_card.cpp "${core}/card.cpp" "${core}/shell.cpp" "${core}/shell_search.cpp" "${core}/shell_tools.cpp" "${core}/system_identity.cpp" "${core}/appearance.cpp")
if(NOT CONFIG_BASALT_SD_SMOKE)
    if(CONFIG_BASALT_BATTERY_MV)
        list(APPEND sources battery.cpp)
    endif()
    list(APPEND wifi_components esp_wifi esp_event)
    include("${CMAKE_CURRENT_LIST_DIR}/${ui}/render_sources.cmake")
    list(APPEND sources runtime.cpp runtime_snapshot.cpp display.cpp wifi_survey.cpp "${core}/wifi_inspector.cpp" ${BASALT_RENDER_SOURCES}
         "${core}/lock_flow.cpp" "${core}/apps.cpp" "${core}/file_browser.cpp" "${core}/text_editor.cpp" "${core}/resource_monitor.cpp" "${core}/file_viewer.cpp")
endif()

idf_component_register(
    SRCS ${sources}
    INCLUDE_DIRS "../../../core/include" "${ui}/include"
    PRIV_REQUIRES fatfs sdmmc esp_driver_spi esp_driver_sdspi esp_driver_i2c esp_driver_gpio esp_lcd
                  esp_driver_ledc nvs_flash esp_timer esp_hw_support bootloader_support mbedtls esp_adc esp_app_format heap app_update ${wifi_components}
)
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
if(NOT CONFIG_BASALT_SD_SMOKE)
    include("${CMAKE_CURRENT_LIST_DIR}/${ui}/teide.cmake")
    target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
endif()
