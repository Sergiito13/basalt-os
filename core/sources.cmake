# The firmware places the renderer between two groups of interactive sources.
# Keep the original archive order on each target, including the smaller SD smoke build.
get_filename_component(basalt_src "${CMAKE_CURRENT_LIST_DIR}/src" ABSOLUTE)
set(basalt_shell
    "${basalt_src}/card.cpp"
    "${basalt_src}/shell.cpp"
    "${basalt_src}/system_clock.cpp"
    "${basalt_src}/shell_search.cpp"
    "${basalt_src}/shell_tools.cpp"
    "${basalt_src}/sha256.cpp"
    "${basalt_src}/integrity.cpp")
set(basalt_identity "${basalt_src}/system_identity.cpp")
set(basalt_appearance "${basalt_src}/appearance.cpp")
set(basalt_files "${basalt_src}/file_browser.cpp" "${basalt_src}/text_editor.cpp")
set(basalt_viewer "${basalt_src}/file_viewer.cpp")
set(basalt_monitor "${basalt_src}/resource_monitor.cpp" "${basalt_src}/support_report.cpp")
set(basalt_apps "${basalt_src}/apps.cpp")
set(basalt_flow
    "${basalt_src}/lock_flow.cpp"
    "${basalt_src}/lock_settings.cpp"
    "${basalt_src}/lock_workspace.cpp"
    "${basalt_src}/lock_navigation.cpp" "${basalt_src}/lock_sessions.cpp")
set(BASALT_CORE_WIFI "${basalt_src}/wifi_inspector.cpp" "${basalt_src}/ble_inspector.cpp")

set(BASALT_CORE_DESKTOP
    ${basalt_identity} ${basalt_shell} ${basalt_files} ${basalt_viewer}
    ${basalt_monitor} ${basalt_appearance} ${basalt_apps} ${BASALT_CORE_WIFI} ${basalt_flow})
set(BASALT_CORE_SD ${basalt_shell} ${basalt_identity} ${basalt_appearance})
set(BASALT_CORE_SESSION
    ${basalt_flow} ${basalt_apps} ${basalt_files} ${basalt_monitor} ${basalt_viewer})
