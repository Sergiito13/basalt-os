# Exercise the real registration arguments without requiring an ESP-IDF installation.
cmake_minimum_required(VERSION 3.21)
get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(component "${root}/firmware/cardputer-adv/main")

function(check_sources profile base)
    set(actual "")
    foreach(source IN LISTS ARGN)
        get_filename_component(path "${source}" ABSOLUTE BASE_DIR "${base}")
        if(NOT EXISTS "${path}")
            message(FATAL_ERROR "${profile}: missing ${path}")
        endif()
        file(RELATIVE_PATH relative "${root}" "${path}")
        list(APPEND actual "${relative}")
    endforeach()
    if(NOT "${actual}" STREQUAL "${expected}")
        message(FATAL_ERROR "${profile} sources changed\nexpected: ${expected}\nactual: ${actual}")
    endif()
endfunction()

set(expected system_identity card shell system_clock shell_search shell_tools sha256 integrity file_browser text_editor
    file_viewer resource_monitor support_report appearance apps wifi_inspector ble_inspector lock_flow lock_settings
    lock_workspace lock_navigation lock_sessions)
list(TRANSFORM expected PREPEND "core/src/")
list(TRANSFORM expected APPEND ".cpp")
check_sources(desktop "${root}/core" ${DESKTOP_SOURCES})

set(renderer ui/src/pixel_ui.cpp ui/src/render_primitives.cpp ui/src/render_chrome.cpp
    ui/src/render_terminal.cpp ui/src/render_welcome.cpp ui/src/render_documents.cpp
    ui/src/render_system.cpp ui/src/render_apps.cpp)
if(PIXEL_UI)
    set(expected ${renderer})
    check_sources(desktop_ui "${root}/ui" ${DESKTOP_UI})
elseif(DESKTOP_UI)
    message(FATAL_ERROR "Unexpected renderer in desktop build without pixel UI")
endif()

# Stop at the registration boundary, before any IDF target or asset generation.
macro(idf_component_register)
    cmake_parse_arguments(reg "" "" "SRCS;INCLUDE_DIRS;PRIV_REQUIRES" ${ARGN})
    check_sources("${profile}" "${component}" ${reg_SRCS})
    if(profile STREQUAL "smoke")
        if("esp_driver_i2s" IN_LIST reg_PRIV_REQUIRES OR "bt" IN_LIST reg_PRIV_REQUIRES)
            message(FATAL_ERROR "smoke must not include audio or BLE driver")
        endif()
    elseif(NOT "esp_driver_i2s" IN_LIST reg_PRIV_REQUIRES OR NOT "bt" IN_LIST reg_PRIV_REQUIRES)
        message(FATAL_ERROR "interactive profile missing I2S or BLE dependency")
    endif()
    if(profile STREQUAL "diagnostics")
        if(NOT "esp_driver_usb_serial_jtag" IN_LIST reg_PRIV_REQUIRES OR NOT "esp_driver_tsens" IN_LIST reg_PRIV_REQUIRES)
            message(FATAL_ERROR "diagnostics missing BSM1 transport/sensor")
        endif()
    elseif("esp_driver_usb_serial_jtag" IN_LIST reg_PRIV_REQUIRES OR "esp_driver_tsens" IN_LIST reg_PRIV_REQUIRES)
        message(FATAL_ERROR "BSM1 dependencies must remain diagnostics only")
    endif()
    set(registered TRUE)
    return()
endmacro()

function(check_variant profile)
    set(CONFIG_BASALT_SD_SMOKE OFF)
    set(CONFIG_BASALT_BATTERY_MV OFF)
    set(CONFIG_BASALT_MOCK_NETWORK OFF)
    set(expected firmware/cardputer-adv/main/main.cpp firmware/cardputer-adv/main/sd_card.cpp
        core/src/card.cpp core/src/shell.cpp core/src/system_clock.cpp core/src/shell_search.cpp core/src/shell_tools.cpp
        core/src/sha256.cpp core/src/integrity.cpp
        core/src/system_identity.cpp core/src/appearance.cpp)
    if(profile STREQUAL "smoke")
        set(CONFIG_BASALT_SD_SMOKE ON)
    else()
        if(profile STREQUAL "diagnostics")
            set(CONFIG_BASALT_BATTERY_MV ON)
            set(CONFIG_BASALT_MOCK_NETWORK ON)
            list(APPEND expected firmware/cardputer-adv/main/battery.cpp firmware/cardputer-adv/main/diagnostic_telemetry.cpp)
        endif()
        list(APPEND expected
            firmware/cardputer-adv/main/runtime.cpp firmware/cardputer-adv/main/runtime_snapshot.cpp
            firmware/cardputer-adv/main/display.cpp firmware/cardputer-adv/main/wifi_survey.cpp
            firmware/cardputer-adv/main/audio_driver.cpp firmware/cardputer-adv/main/ble_survey.cpp firmware/cardputer-adv/main/motion_driver.cpp
            core/src/wifi_inspector.cpp core/src/ble_inspector.cpp ${renderer}
            core/src/lock_flow.cpp core/src/lock_settings.cpp
            core/src/lock_workspace.cpp core/src/lock_navigation.cpp core/src/lock_sessions.cpp
            core/src/apps.cpp core/src/file_browser.cpp
            core/src/text_editor.cpp core/src/resource_monitor.cpp core/src/support_report.cpp core/src/file_viewer.cpp)
    endif()
    set(registered FALSE)
    include("${component}/CMakeLists.txt")
    if(NOT registered)
        message(FATAL_ERROR "${profile}: no component registered")
    endif()
endfunction()

check_variant(interactive)
check_variant(smoke)
check_variant(diagnostics)
