add_executable(basalt_boot_diagnostics_test boot_diagnostics_test.cpp)
target_link_libraries(basalt_boot_diagnostics_test PRIVATE basalt_core)
add_test(NAME core.boot_diagnostics COMMAND basalt_boot_diagnostics_test)

add_executable(basalt_event_log_test event_log_test.cpp)
target_link_libraries(basalt_event_log_test PRIVATE basalt_core)
add_test(NAME core.event_log COMMAND basalt_event_log_test)

add_executable(basalt_degraded_mode_test degraded_mode_test.cpp)
target_link_libraries(basalt_degraded_mode_test PRIVATE basalt_core)
add_test(NAME core.degraded_mode COMMAND basalt_degraded_mode_test)

add_executable(basalt_network_test network_diagnostics_test.cpp)
target_link_libraries(basalt_network_test PRIVATE basalt_core)
add_test(NAME core.network_diagnostics COMMAND basalt_network_test)

if(TARGET basalt_windows_network)
    add_executable(basalt_windows_network_test windows_network_test.cpp)
    target_link_libraries(basalt_windows_network_test PRIVATE basalt_windows_network)
    add_test(NAME simulator.windows_ipv4_loopback COMMAND basalt_windows_network_test)
endif()

add_executable(basalt_ssh_test ssh_client_test.cpp)
target_link_libraries(basalt_ssh_test PRIVATE basalt_core)
add_test(NAME core.ssh_client COMMAND basalt_ssh_test)

if(TARGET basalt_windows_ssh)
    add_executable(basalt_ssh_lab_test windows_ssh_lab_test.cpp)
    target_link_libraries(basalt_ssh_lab_test PRIVATE basalt_windows_ssh)
    add_test(NAME simulator.ssh_identity_selection COMMAND basalt_ssh_lab_test --identity)
    if(MINGW)
        target_link_options(basalt_ssh_lab_test PRIVATE -municode)
    endif()
endif()

add_executable(basalt_core_test system_identity_test.cpp)
target_link_libraries(basalt_core_test PRIVATE basalt_core)
add_test(NAME core.system_identity COMMAND basalt_core_test "${PROJECT_VERSION}")

add_test(
    NAME simulator.smoke
    COMMAND "${CMAKE_COMMAND}"
        "-DSIMULATOR=$<TARGET_FILE:basalt_simulator>"
        "-DEXPECTED_VERSION=${PROJECT_VERSION}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/simulator_smoke.cmake"
)
if(TARGET basalt_studio_bridge)
    add_executable(basalt_boot_trace_test boot_trace_test.cpp)
    target_link_libraries(basalt_boot_trace_test PRIVATE basalt_pixel_ui)
    add_test(NAME ui.boot_trace COMMAND basalt_boot_trace_test)
    add_test(NAME simulator.studio_bridge COMMAND ${CMAKE_COMMAND}
        -DBRIDGE=$<TARGET_FILE:basalt_studio_bridge> -DWORK=${CMAKE_CURRENT_BINARY_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/studio_bridge_test.cmake)
    add_test(NAME simulator.studio_standby COMMAND ${CMAKE_COMMAND}
        -DBRIDGE=$<TARGET_FILE:basalt_studio_bridge> -DWORK=${CMAKE_CURRENT_BINARY_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/studio_standby_test.cmake)
    add_test(NAME simulator.studio_energy_lab COMMAND ${CMAKE_COMMAND}
        -DBRIDGE=$<TARGET_FILE:basalt_studio_bridge> -DWORK=${CMAKE_CURRENT_BINARY_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/studio_energy_lab_test.cmake)
    add_executable(basalt_studio_recovery_lab_test studio_recovery_lab_test.cpp)
    target_link_libraries(basalt_studio_recovery_lab_test PRIVATE basalt_sim_card)
    add_test(NAME simulator.studio_recovery_lab COMMAND basalt_studio_recovery_lab_test)
    add_test(NAME simulator.studio_performance_bridge COMMAND ${CMAKE_COMMAND}
        -DBRIDGE=$<TARGET_FILE:basalt_studio_bridge> -DWORK=${CMAKE_CURRENT_BINARY_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/studio_performance_bridge_test.cmake)
    add_test(NAME simulator.studio_capabilities_bridge COMMAND ${CMAKE_COMMAND}
        -DBRIDGE=$<TARGET_FILE:basalt_studio_bridge> -DWORK=${CMAKE_CURRENT_BINARY_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/studio_capabilities_bridge_test.cmake)
    add_test(NAME simulator.studio_recovery_bridge COMMAND ${CMAKE_COMMAND}
        -DBRIDGE=$<TARGET_FILE:basalt_studio_bridge> -DWORK=${CMAKE_CURRENT_BINARY_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/studio_recovery_bridge_test.cmake)
    add_test(NAME simulator.studio_storage_lab COMMAND ${CMAKE_COMMAND}
        -DBRIDGE=$<TARGET_FILE:basalt_studio_bridge> -DWORK=${CMAKE_CURRENT_BINARY_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/studio_storage_lab_test.cmake)
endif()

add_executable(basalt_shell_search_test shell_search_test.cpp)
target_link_libraries(basalt_shell_search_test PRIVATE basalt_sim_card)
add_test(NAME simulator.shell_search COMMAND basalt_shell_search_test)

add_executable(basalt_card_write_test card_write_test.cpp)
target_link_libraries(basalt_card_write_test PRIVATE basalt_sim_card)
add_test(NAME simulator.card_write COMMAND basalt_card_write_test)

add_executable(basalt_card_stream_test card_stream_test.cpp)
target_link_libraries(basalt_card_stream_test PRIVATE basalt_core)
add_test(NAME core.card_stream COMMAND basalt_card_stream_test)

add_executable(basalt_lock_flow_test lock_flow_test.cpp)
target_link_libraries(basalt_lock_flow_test PRIVATE basalt_core)
add_test(NAME core.lock_flow COMMAND basalt_lock_flow_test)

add_executable(basalt_cardputer_input_test cardputer_input_test.cpp)
target_include_directories(basalt_cardputer_input_test PRIVATE ../firmware/cardputer-adv/main ../ui/include)
target_link_libraries(basalt_cardputer_input_test PRIVATE basalt_core)
add_test(NAME device.cardputer_input COMMAND basalt_cardputer_input_test)

if(TARGET basalt_pixel_ui)
    add_executable(basalt_text_tools_test text_tools_test.cpp)
    target_link_libraries(basalt_text_tools_test PRIVATE basalt_pixel_ui basalt_sim_card)
    add_test(NAME ui.text_tools COMMAND basalt_text_tools_test)

    add_executable(basalt_text_editor_v2_test text_editor_v2_test.cpp)
    target_link_libraries(basalt_text_editor_v2_test PRIVATE basalt_pixel_ui basalt_sim_card)
    add_test(NAME ui.text_editor_v2 COMMAND basalt_text_editor_v2_test)

    add_executable(basalt_resource_monitor_test resource_monitor_test.cpp)
    target_include_directories(basalt_resource_monitor_test PRIVATE ../firmware/cardputer-adv/main)
    target_link_libraries(basalt_resource_monitor_test PRIVATE basalt_pixel_ui basalt_sim_card)
    add_test(NAME ui.resource_monitor COMMAND basalt_resource_monitor_test)
    add_executable(basalt_storage_manager_test storage_manager_test.cpp)
    target_include_directories(basalt_storage_manager_test PRIVATE ../firmware/cardputer-adv/main)
    target_link_libraries(basalt_storage_manager_test PRIVATE basalt_pixel_ui basalt_sim_card)
    add_test(NAME ui.storage_manager COMMAND basalt_storage_manager_test)
    add_executable(basalt_hardware_self_check_test hardware_self_check_test.cpp)
    target_link_libraries(basalt_hardware_self_check_test PRIVATE basalt_pixel_ui)
    add_test(NAME ui.hardware_self_check COMMAND basalt_hardware_self_check_test)
    add_executable(basalt_hardware_capabilities_test hardware_capabilities_test.cpp)
    target_link_libraries(basalt_hardware_capabilities_test PRIVATE basalt_pixel_ui)
    add_test(NAME ui.hardware_capabilities COMMAND basalt_hardware_capabilities_test)

    add_executable(basalt_app_requirements_test app_requirements_test.cpp)
    target_link_libraries(basalt_app_requirements_test PRIVATE basalt_pixel_ui)
    add_test(NAME ui.app_requirements COMMAND basalt_app_requirements_test)

    add_executable(basalt_canarian_identity_test canarian_identity_test.cpp)
    target_link_libraries(basalt_canarian_identity_test PRIVATE basalt_pixel_ui basalt_sim_card)
    add_test(NAME ui.canarian_identity COMMAND basalt_canarian_identity_test)

    add_executable(basalt_system_controls_test system_controls_test.cpp)
    target_link_libraries(basalt_system_controls_test PRIVATE basalt_pixel_ui basalt_sim_card)
    add_test(NAME ui.system_controls COMMAND basalt_system_controls_test)

    add_executable(basalt_shell_test shell_test.cpp)
    target_include_directories(basalt_shell_test PRIVATE ../simulator/src)
    target_link_libraries(basalt_shell_test PRIVATE basalt_pixel_ui)
    add_test(NAME ui.shell COMMAND basalt_shell_test)
    add_executable(basalt_scrollback_test scrollback_test.cpp)
    target_link_libraries(basalt_scrollback_test PRIVATE basalt_pixel_ui basalt_sim_card)
    add_test(NAME ui.shell_scrollback COMMAND basalt_scrollback_test)
    add_executable(basalt_autocomplete_v2_test autocomplete_v2_test.cpp)
    target_link_libraries(basalt_autocomplete_v2_test PRIVATE basalt_pixel_ui basalt_sim_card)
    add_test(NAME ui.shell_autocomplete_v2 COMMAND basalt_autocomplete_v2_test)
    add_executable(basalt_history_v2_test history_v2_test.cpp)
    target_link_libraries(basalt_history_v2_test PRIVATE basalt_pixel_ui basalt_sim_card)
    add_test(NAME ui.shell_history_v2 COMMAND basalt_history_v2_test)

    add_executable(basalt_command_palette_test command_palette_test.cpp)
    target_include_directories(basalt_command_palette_test PRIVATE ../simulator/src ../firmware/cardputer-adv/main)
    target_link_libraries(basalt_command_palette_test PRIVATE basalt_pixel_ui basalt_sim_card)
    add_test(NAME ui.command_palette COMMAND basalt_command_palette_test)

    add_executable(basalt_file_viewer_test file_viewer_test.cpp)
    target_include_directories(basalt_file_viewer_test PRIVATE ../simulator/src ../firmware/cardputer-adv/main)
    target_link_libraries(basalt_file_viewer_test PRIVATE basalt_pixel_ui basalt_sim_card)
    add_test(NAME ui.file_viewer COMMAND basalt_file_viewer_test)

    add_executable(basalt_pixel_ui_test pixel_ui_test.cpp)
    target_link_libraries(basalt_pixel_ui_test PRIVATE basalt_pixel_ui)
    add_test(NAME ui.asset_rows COMMAND basalt_pixel_ui_test
        "${PROJECT_SOURCE_DIR}/assets/basalt-teide-stars-4bpp.bin")
endif()

if(TARGET basalt_windows_history)
    add_executable(basalt_windows_history_test windows_history_test.cpp)
    target_compile_definitions(basalt_windows_history_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(basalt_windows_history_test PRIVATE basalt_windows_history basalt_core)
    add_test(NAME simulator.history_store COMMAND basalt_windows_history_test)

    add_executable(basalt_windows_settings_test windows_settings_test.cpp)
    target_compile_definitions(basalt_windows_settings_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(basalt_windows_settings_test PRIVATE basalt_windows_history basalt_core)
    add_test(NAME simulator.settings_store COMMAND basalt_windows_settings_test)

    add_executable(basalt_windows_theme_test windows_theme_test.cpp)
    target_compile_definitions(basalt_windows_theme_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(basalt_windows_theme_test PRIVATE basalt_windows_history basalt_core)
    add_test(NAME simulator.theme_store COMMAND basalt_windows_theme_test)
endif()
if(TARGET basalt_preview_credentials)
    add_executable(basalt_preview_test windows_preview_test.cpp)
    target_compile_definitions(basalt_preview_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(basalt_preview_test PRIVATE basalt_preview_credentials basalt_pixel_ui)
    add_test(NAME simulator.preview_flow COMMAND basalt_preview_test)
endif()


# CTest reads the cases from the built host executable, including multi-config builds.
add_executable(basalt_shell_commands_test shell_commands_test.cpp)
target_link_libraries(basalt_shell_commands_test PRIVATE basalt_sim_card)
add_test(NAME shell.catalogue COMMAND basalt_shell_commands_test --catalogue)
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/shell-runner-$<CONFIG>.txt"
    CONTENT "$<TARGET_FILE:basalt_shell_commands_test>")
configure_file(shell_cases.cmake.in shell_cases.cmake @ONLY)
set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES
    "${CMAKE_CURRENT_BINARY_DIR}/shell_cases.cmake")

add_executable(basalt_shell_file_limits_test shell_file_limits_test.cpp)
target_link_libraries(basalt_shell_file_limits_test PRIVATE basalt_core)
add_test(NAME shell.utility_limits COMMAND basalt_shell_file_limits_test)

add_executable(basalt_cardputer_owner_test cardputer_owner_test.cpp)
target_include_directories(basalt_cardputer_owner_test PRIVATE ../firmware/cardputer-adv/main)
target_link_libraries(basalt_cardputer_owner_test PRIVATE basalt_core)
add_test(NAME device.cardputer_owner COMMAND basalt_cardputer_owner_test)

add_executable(basalt_cardputer_status_test cardputer_status_test.cpp)
target_include_directories(basalt_cardputer_status_test PRIVATE ../firmware/cardputer-adv/main)
target_link_libraries(basalt_cardputer_status_test PRIVATE basalt_core)
add_test(NAME device.cardputer_status COMMAND basalt_cardputer_status_test)

if(TARGET basalt_pixel_ui)
    add_executable(basalt_apps_launcher_test apps_launcher_test.cpp)
    target_include_directories(basalt_apps_launcher_test PRIVATE ../firmware/cardputer-adv/main)
    target_link_libraries(basalt_apps_launcher_test PRIVATE basalt_pixel_ui)
    add_test(NAME apps.launcher COMMAND basalt_apps_launcher_test)
endif()

if(TARGET basalt_pixel_ui)
    add_executable(basalt_wifi_inspector_test wifi_inspector_test.cpp)
    target_include_directories(basalt_wifi_inspector_test PRIVATE ../simulator/src ../firmware/cardputer-adv/main)
    target_link_libraries(basalt_wifi_inspector_test PRIVATE basalt_pixel_ui)
    add_test(NAME apps.wifi_inspector COMMAND basalt_wifi_inspector_test)
endif()
add_executable(basalt_ipv4_subnet_test ipv4_subnet_test.cpp)
target_link_libraries(basalt_ipv4_subnet_test PRIVATE basalt_core)
add_test(NAME apps.ipv4_subnet COMMAND basalt_ipv4_subnet_test)

if(TARGET basalt_pixel_ui)
    add_executable(basalt_render_equivalence_test render_equivalence_test.cpp)
    target_link_libraries(basalt_render_equivalence_test PRIVATE basalt_pixel_ui)
    add_test(NAME ui.render_equivalence COMMAND basalt_render_equivalence_test)
endif()

if(TARGET basalt_pixel_ui)
    add_executable(basalt_runtime_snapshot_test runtime_snapshot_test.cpp
        ../firmware/cardputer-adv/main/runtime_snapshot.cpp)
    target_include_directories(basalt_runtime_snapshot_test PRIVATE ../firmware/cardputer-adv/main)
    target_link_libraries(basalt_runtime_snapshot_test PRIVATE basalt_pixel_ui)
    add_test(NAME device.runtime_snapshot COMMAND basalt_runtime_snapshot_test)
endif()

add_executable(basalt_app_lifecycle_test app_lifecycle_test.cpp)
target_link_libraries(basalt_app_lifecycle_test PRIVATE basalt_core)
add_test(NAME core.app_lifecycle COMMAND basalt_app_lifecycle_test)

# Bounded deterministic mixed-session stress and media-removal regression.
add_executable(basalt_system_stability_test system_stability_test.cpp)
target_link_libraries(basalt_system_stability_test PRIVATE basalt_core)
add_test(NAME core.stability_locked_media COMMAND basalt_system_stability_test locked-media)
add_test(NAME core.stability_soak COMMAND basalt_system_stability_test soak)
add_test(NAME core.session_manager COMMAND basalt_system_stability_test sessions)
set_tests_properties(core.stability_locked_media core.stability_soak core.session_manager PROPERTIES TIMEOUT 20)

# Fixed-size settings integrity and reboot-boundary recovery tests.
add_executable(basalt_settings_persistence_test settings_persistence_test.cpp)
target_link_libraries(basalt_settings_persistence_test PRIVATE basalt_core)
add_test(NAME core.settings_integrity COMMAND basalt_settings_persistence_test records)
add_test(NAME core.settings_recovery COMMAND basalt_settings_persistence_test recovery)

add_executable(basalt_safe_boot_test safe_boot_test.cpp)
target_link_libraries(basalt_safe_boot_test PRIVATE basalt_core)
add_test(NAME core.safe_boot COMMAND basalt_safe_boot_test)

# No hardware access: exercise the exact lifetime/backoff logic used by ADV.
add_executable(basalt_peripheral_recovery_test peripheral_recovery_test.cpp)
target_include_directories(basalt_peripheral_recovery_test PRIVATE ../firmware/cardputer-adv/main)
target_link_libraries(basalt_peripheral_recovery_test PRIVATE basalt_core)
add_test(NAME device.peripheral_recovery COMMAND basalt_peripheral_recovery_test)

get_target_property(desktop_sources basalt_core SOURCES)
if(TARGET basalt_pixel_ui)
    get_target_property(desktop_ui basalt_pixel_ui SOURCES)
endif()
add_test(NAME build.source_manifest COMMAND "${CMAKE_COMMAND}"
    "-DDESKTOP_SOURCES=${desktop_sources}" "-DDESKTOP_UI=${desktop_ui}"
    "-DPIXEL_UI=${BASALT_BUILD_PIXEL_UI}" -P "${CMAKE_CURRENT_SOURCE_DIR}/source_manifest_test.cmake")

if(TARGET basalt_pixel_ui)
    add_executable(basalt_ui_projection_test ui_projection_test.cpp
        ../firmware/cardputer-adv/main/runtime_snapshot.cpp)
    target_include_directories(basalt_ui_projection_test PRIVATE
        ../firmware/cardputer-adv/main ../simulator/src)
    target_link_libraries(basalt_ui_projection_test PRIVATE basalt_pixel_ui)
    add_test(NAME ui.session_projection COMMAND basalt_ui_projection_test)
endif()

if(TARGET basalt_pixel_ui)
    add_executable(basalt_text_surfaces_test text_surfaces_test.cpp)
    target_link_libraries(basalt_text_surfaces_test PRIVATE basalt_pixel_ui)
    add_test(NAME ui.text_surfaces COMMAND basalt_text_surfaces_test)
endif()

add_executable(basalt_lock_dispatch_test lock_dispatch_test.cpp)
target_link_libraries(basalt_lock_dispatch_test PRIVATE basalt_core)
add_test(NAME core.lock_dispatch COMMAND basalt_lock_dispatch_test)

add_executable(basalt_local_documents_test local_documents_test.cpp)
target_link_libraries(basalt_local_documents_test PRIVATE basalt_sim_card)
add_test(NAME shell.local_documents COMMAND basalt_local_documents_test)

if(TARGET basalt_preview)
    add_executable(basalt_windows_input_test windows_input_test.cpp)
    target_include_directories(basalt_windows_input_test PRIVATE ../simulator/src)
    target_link_libraries(basalt_windows_input_test PRIVATE basalt_core)
    add_test(NAME simulator.windows_input COMMAND basalt_windows_input_test)
endif()

add_executable(basalt_power_manager_test power_manager_test.cpp)
target_link_libraries(basalt_power_manager_test PRIVATE basalt_core)
add_test(NAME core.power_transitions COMMAND basalt_power_manager_test transitions)
add_test(NAME core.power_inhibitors COMMAND basalt_power_manager_test inhibitors)
add_test(NAME core.power_battery COMMAND basalt_power_manager_test battery)
add_test(NAME core.power_record COMMAND basalt_power_manager_test records)

add_executable(basalt_preview_power_test preview_power_test.cpp)
target_include_directories(basalt_preview_power_test PRIVATE ../simulator/src)
target_link_libraries(basalt_preview_power_test PRIVATE basalt_core)
add_test(NAME simulator.power_settings_checkpoint COMMAND basalt_preview_power_test)

if(TARGET basalt_pixel_ui)
    add_executable(basalt_power_ui_test power_ui_test.cpp)
    target_link_libraries(basalt_power_ui_test PRIVATE basalt_pixel_ui)
    add_test(NAME ui.power_settings COMMAND basalt_power_ui_test)
    add_executable(basalt_integrated_stability_test integrated_stability_test.cpp)
    target_include_directories(basalt_integrated_stability_test PRIVATE ../simulator/src)
    target_link_libraries(basalt_integrated_stability_test PRIVATE basalt_sim_card basalt_pixel_ui)
    foreach(scenario sleep-draft storage-sleep checkpoint recovery degraded-critical endurance support-report memory-admission)
        add_test(NAME core.integrated_${scenario} COMMAND basalt_integrated_stability_test ${scenario})
        set_tests_properties(core.integrated_${scenario} PROPERTIES TIMEOUT 20)
    endforeach()
endif()

add_executable(basalt_integrity_test integrity_test.cpp)
target_link_libraries(basalt_integrity_test PRIVATE basalt_core)
add_test(NAME core.integrity COMMAND basalt_integrity_test)

# Deterministic bounded fuzzing of real portable entry points; also run under host sanitizers.
add_executable(basalt_system_fuzzing_test system_fuzzing_test.cpp)
target_link_libraries(basalt_system_fuzzing_test PRIVATE basalt_core)
foreach(scenario settings commands paths files)
    add_test(NAME core.fuzz_${scenario} COMMAND basalt_system_fuzzing_test ${scenario})
endforeach()
if(TARGET basalt_pixel_ui)
    add_executable(basalt_session_security_test session_security_test.cpp
        ../firmware/cardputer-adv/main/runtime_snapshot.cpp)
    target_include_directories(basalt_session_security_test PRIVATE
        ../firmware/cardputer-adv/main ../simulator/src)
    target_link_libraries(basalt_session_security_test PRIVATE basalt_pixel_ui basalt_sim_card)
    foreach(scenario privacy actions recovery parked-wake tasks-report)
        add_test(NAME core.session_security_${scenario} COMMAND basalt_session_security_test ${scenario})
    endforeach()
endif()
add_executable(basalt_clock_timers_test clock_timers_test.cpp)
target_link_libraries(basalt_clock_timers_test PRIVATE basalt_core)
foreach(scenario wall-clock stopwatch rollback monitor-wrap coincident-deadlines wait-lock)
    add_test(NAME core.clock_${scenario} COMMAND basalt_clock_timers_test ${scenario})
endforeach()
# Additional event-level replay and FIFO fault diagnostics; no hardware.
add_executable(basalt_keyboard_diagnostics_test keyboard_diagnostics_test.cpp)
target_include_directories(basalt_keyboard_diagnostics_test PRIVATE ../firmware/cardputer-adv/main ../simulator/src)
target_link_libraries(basalt_keyboard_diagnostics_test PRIVATE basalt_core)
foreach(scenario rollover modifiers repeat fifo session)
    add_test(NAME device.keyboard_diagnostics_${scenario} COMMAND basalt_keyboard_diagnostics_test ${scenario})
endforeach()
if(WIN32)
    add_test(NAME simulator.keyboard_diagnostics_windows COMMAND basalt_keyboard_diagnostics_test windows)
endif()
# Deterministic simulated power loss at durable boundaries; never access hardware.
add_executable(basalt_power_cut_recovery_test power_cut_recovery_test.cpp)
target_include_directories(basalt_power_cut_recovery_test PRIVATE ../simulator/src)
target_link_libraries(basalt_power_cut_recovery_test PRIVATE basalt_core)
foreach(scenario settings recovery power)
    add_test(NAME core.power_cut_${scenario} COMMAND basalt_power_cut_recovery_test ${scenario})
endforeach()
if(TARGET basalt_windows_history)
    add_executable(basalt_windows_power_cut_test windows_power_cut_test.cpp)
    target_compile_definitions(basalt_windows_power_cut_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(basalt_windows_power_cut_test PRIVATE basalt_windows_history basalt_core)
    add_test(NAME simulator.power_cut_staging COMMAND basalt_windows_power_cut_test)
endif()
if(TARGET basalt_pixel_ui)
    add_executable(basalt_global_search_test global_search_test.cpp)
    target_link_libraries(basalt_global_search_test PRIVATE basalt_pixel_ui)
    add_test(NAME core.global_search COMMAND basalt_global_search_test)
    add_executable(basalt_notification_center_test notification_center_test.cpp)
    target_link_libraries(basalt_notification_center_test PRIVATE basalt_pixel_ui)
    add_test(NAME core.notification_center COMMAND basalt_notification_center_test)
    add_executable(basalt_quick_settings_test quick_settings_test.cpp)
    target_link_libraries(basalt_quick_settings_test PRIVATE basalt_pixel_ui)
    add_test(NAME core.quick_settings COMMAND basalt_quick_settings_test)
    add_executable(basalt_audio_control_test audio_control_test.cpp)
    target_link_libraries(basalt_audio_control_test PRIVATE basalt_pixel_ui)
    add_test(NAME core.audio_control COMMAND basalt_audio_control_test)
endif()
add_executable(basalt_system_clock_test system_clock_test.cpp)
target_link_libraries(basalt_system_clock_test PRIVATE basalt_core)
add_test(NAME core.system_clock COMMAND basalt_system_clock_test)
add_executable(basalt_ble_inspector_test ble_inspector_test.cpp)
target_link_libraries(basalt_ble_inspector_test PRIVATE basalt_core)
add_test(NAME apps.ble_inspector COMMAND basalt_ble_inspector_test)
if(TARGET basalt_pixel_ui)
    add_executable(basalt_ble_ui_test ble_ui_test.cpp)
    target_include_directories(basalt_ble_ui_test PRIVATE ../simulator/src)
    target_link_libraries(basalt_ble_ui_test PRIVATE basalt_pixel_ui)
    add_test(NAME apps.ble_ui COMMAND basalt_ble_ui_test)
endif()
add_executable(basalt_sensor_manager_test sensor_manager_test.cpp)
target_link_libraries(basalt_sensor_manager_test PRIVATE basalt_core)
add_test(NAME apps.sensor_manager COMMAND basalt_sensor_manager_test)
if(TARGET basalt_pixel_ui)
    add_executable(basalt_sensor_ui_test sensor_ui_test.cpp)
    target_include_directories(basalt_sensor_ui_test PRIVATE ../simulator/src)
    target_link_libraries(basalt_sensor_ui_test PRIVATE basalt_pixel_ui)
    add_test(NAME apps.sensor_ui COMMAND basalt_sensor_ui_test)
endif()
add_executable(basalt_motion_driver_test motion_driver_test.cpp ../firmware/cardputer-adv/main/motion_driver.cpp)
target_include_directories(basalt_motion_driver_test PRIVATE imu_fake ../firmware/cardputer-adv/main)
target_link_libraries(basalt_motion_driver_test PRIVATE basalt_core)
add_test(NAME device.motion_driver COMMAND basalt_motion_driver_test)
if(TARGET basalt_pixel_ui)
    add_executable(basalt_advanced_power_test advanced_power_test.cpp)
    target_include_directories(basalt_advanced_power_test PRIVATE ../firmware/cardputer-adv/main)
    target_link_libraries(basalt_advanced_power_test PRIVATE basalt_pixel_ui)
    add_test(NAME device.advanced_power COMMAND basalt_advanced_power_test)
endif()

if(TARGET basalt_pixel_ui)
    add_executable(basalt_safe_sd_write_test safe_sd_write_test.cpp)
    target_include_directories(basalt_safe_sd_write_test PRIVATE ../simulator/src)
    target_link_libraries(basalt_safe_sd_write_test PRIVATE basalt_pixel_ui basalt_sim_card)
    add_test(NAME core.safe_sd_write COMMAND basalt_safe_sd_write_test)
endif()
add_executable(basalt_wifi_lifecycle_test wifi_lifecycle_test.cpp ../firmware/cardputer-adv/main/wifi_survey.cpp)
target_include_directories(basalt_wifi_lifecycle_test PRIVATE wifi_fake ../firmware/cardputer-adv/main)
target_link_libraries(basalt_wifi_lifecycle_test PRIVATE basalt_core)
add_test(NAME device.wifi_lifecycle_clean COMMAND basalt_wifi_lifecycle_test scan none clean)
add_test(NAME device.wifi_lifecycle_link_nominal COMMAND basalt_wifi_lifecycle_test link-nominal none clean)
foreach(stage promiscuous callback stop deinit loop)
    foreach(outcome retry persistent)
        add_test(NAME device.wifi_lifecycle_scan_${stage}_${outcome} COMMAND basalt_wifi_lifecycle_test scan ${stage} ${outcome})
    endforeach()
endforeach()
add_test(NAME device.wifi_lifecycle_cancel_fault COMMAND basalt_wifi_lifecycle_test cancel callback persistent)
add_test(NAME device.wifi_lifecycle_scan_error COMMAND basalt_wifi_lifecycle_test scan-error none clean)
foreach(stage handler stop netif deinit loop)
    foreach(outcome retry persistent)
        add_test(NAME device.wifi_lifecycle_link_${stage}_${outcome} COMMAND basalt_wifi_lifecycle_test link ${stage} ${outcome})
    endforeach()
endforeach()

foreach(mode scan-acq link-acq)
    foreach(stage foreign unknown init-clean init-partial start-clean start-partial)
        add_test(NAME device.wifi_lifecycle_${mode}_${stage} COMMAND basalt_wifi_lifecycle_test ${mode} ${stage} clean)
    endforeach()
endforeach()

# Label tests by subsystem. Keep existing stricter timeouts (e.g. soak).
get_property(basalt_tests DIRECTORY PROPERTY TESTS)
foreach(test IN LISTS basalt_tests)
    string(REGEX REPLACE "[.].*$" "" group "${test}")
    set_property(TEST "${test}" PROPERTY LABELS "${group}")
    get_property(has_timeout TEST "${test}" PROPERTY TIMEOUT SET)
    if(NOT has_timeout)
        set_property(TEST "${test}" PROPERTY TIMEOUT 30)
    endif()
endforeach()
if(WIN32)
    find_program(BASALT_PWSH pwsh REQUIRED)
    add_test(NAME simulator.ssh_identity_script COMMAND "${BASALT_PWSH}"
        -NoProfile -File "${CMAKE_CURRENT_SOURCE_DIR}/ssh_identity_test.ps1")
    set_tests_properties(simulator.ssh_identity_script PROPERTIES LABELS "simulator;windows" TIMEOUT 60)
endif()

add_executable(basalt_application_watchdog_test application_watchdog_test.cpp)
target_include_directories(basalt_application_watchdog_test PRIVATE ../firmware/cardputer-adv/main)
add_test(NAME device.application_watchdog COMMAND basalt_application_watchdog_test)

add_executable(basalt_watchdog_nvs_test watchdog_nvs_test.cpp)
target_include_directories(basalt_watchdog_nvs_test PRIVATE watchdog_fake ../firmware/cardputer-adv/main ../core/include)
add_test(NAME device.watchdog_nvs COMMAND basalt_watchdog_nvs_test)

add_executable(basalt_bsm1_test bsm1_test.cpp)
target_include_directories(basalt_bsm1_test PRIVATE ../firmware/cardputer-adv/main)
add_test(NAME device.bsm1_formatter COMMAND basalt_bsm1_test)

add_executable(basalt_diagnostic_telemetry_test diagnostic_telemetry_test.cpp ../firmware/cardputer-adv/main/diagnostic_telemetry.cpp)
target_include_directories(basalt_diagnostic_telemetry_test PRIVATE telemetry_fake ../firmware/cardputer-adv/main)
add_test(NAME device.diagnostic_telemetry COMMAND basalt_diagnostic_telemetry_test)
