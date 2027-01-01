#pragma once

#include "basalt/lock_flow.hpp"
#include "basalt/pixel_ui.hpp"

namespace basalt {

namespace detail {
// Keep the domain and renderer enums independent of each other's numeric order.
constexpr Screen session_screen(LockScreen screen) noexcept {
    switch (screen) {
    case LockScreen::security_settings:
        return Screen::security_settings;
    case LockScreen::change_key:
        return Screen::change_key;
    case LockScreen::terminal_settings:
        return Screen::terminal_settings;
    case LockScreen::keyboard_test:
        return Screen::keyboard_test;
    case LockScreen::settings:
        return Screen::settings;
    case LockScreen::battery_settings:
        return Screen::battery_settings;
    case LockScreen::system_info:
        return Screen::system_info;
    case LockScreen::recovery:
        return Screen::recovery;
    case LockScreen::lock:
        return Screen::lock;
    case LockScreen::menu:
        return Screen::menu;
    case LockScreen::wifi_inspector:
        return Screen::wifi_inspector;
    case LockScreen::ble_inspector:
        return Screen::ble_inspector;
    case LockScreen::sensor_manager:
        return Screen::sensor_manager;
    case LockScreen::apps:
        return Screen::apps;
    case LockScreen::app_tool:
        return Screen::app_tool;
    case LockScreen::unavailable:
        return Screen::unavailable;
    case LockScreen::terminal:
        return Screen::terminal;
    case LockScreen::files:
        return Screen::files;
    case LockScreen::editor:
        return Screen::editor;
    case LockScreen::viewer:
        return Screen::viewer;
    case LockScreen::net_diag:
        return Screen::net_diag;
    case LockScreen::monitor:
        return Screen::monitor;
    case LockScreen::powered_off:
        return Screen::powered_off;
    case LockScreen::sessions:
        return Screen::sessions;
    case LockScreen::global_search:
        return Screen::global_search;
    case LockScreen::notifications:
        return Screen::notifications;
    case LockScreen::quick_settings:
        return Screen::quick_settings;
    }
    return Screen::lock;
}

inline void project_settings(UiState &state, const LockFlow &flow) noexcept {
    state.settings_selection = flow.settings_selection();
    state.audio_status = flow.audio_status();
    state.audio_volume = static_cast<std::uint8_t>(flow.audio_volume());
    state.battery_saver_pending = flow.battery_saver();
    state.standby_available = flow.standby_available();
    state.display_timeout = flow.display_timeout();
    state.dim_before_off = flow.dim_before_off();
    state.key_repeat = flow.key_repeat_mode();
    state.auto_lock = flow.auto_lock();
    state.quick_lock = flow.quick_lock();
    state.key_change_stage = flow.key_change_stage();
    state.security_notice = flow.security_notice();
    state.security_selection = flow.security_selection();
    state.key_change_length = flow.key_change_length();
    state.can_change_key = flow.can_change_key();
    state.terminal_start = flow.terminal_start();
    state.reading_font = flow.reading_font();
    state.unlock_destination = flow.unlock_destination();
    state.app_order = flow.app_order();
    state.history_notice = flow.history_notice();
    state.terminal_settings_selection = flow.terminal_settings_selection();
    state.keep_history = flow.keep_history();
    state.history_store_available = flow.shell().has_history_store();
    state.last_test_key = flow.last_test_key();
    state.test_key_count = flow.test_key_count();
    state.settings_status = flow.settings_status();
    state.reset_settings_notice = flow.reset_settings_notice();
    state.recovery_fault = flow.recovery_fault();
    state.recovery_can_reset = flow.recovery_can_reset();
    state.safe_boot = flow.safe_boot();
    state.accent_index = flow.accent_index();
}
} // namespace detail

// The snapshot borrows its models from flow. Render before mutating or ending the session.
// Adapters supply the clock display, keyboard, brightness and platform-specific model links.
// Keep this single call per adapter in its caller's frame even in size-optimized builds.
#if __has_cpp_attribute(gnu::always_inline)
[[gnu::always_inline]]
#endif
inline UiState session_ui_state(const LockFlow &flow) noexcept {
    UiState state{};
    detail::project_settings(state, flow);
    state.battery_percent = flow.battery_percent();
    state.battery_saver_active = flow.battery_saver_active();
    state.header_notice = flow.header_notice();
    state.degraded = flow.degraded_mode();
    state.hardware_capabilities = &flow.hardware_capabilities();
    state.selection = flow.selection();
    state.password_length = flow.password_length();
    state.invalid = flow.invalid();
    state.appearance = &flow.appearance();
    state.apps = &flow.apps();
    state.supervisor = &flow.app_lifecycle();
    state.sessions = flow.session_view();
    if (flow.screen() == LockScreen::ble_inspector) state.ble = flow.ble();
    else if (flow.screen()==LockScreen::sensor_manager) state.sensors=flow.sensors();
    else state.wifi = flow.wifi();
    state.sensors_available=flow.sensors_available();
    state.ble_from_red = flow.ble_from_red();
    state.wifi_from_red = flow.wifi_from_red();
    state.app_clock = flow.app_clock();
    state.app_requirement = flow.selected_app_requirement();
    state.document_requirement = flow.document_requirement();
    state.app_memory_state = flow.app_memory_state();

    state.screen = detail::session_screen(flow.screen());
    if (state.screen == Screen::global_search) state.global_search = &flow.global_search();
    state.global_search_available = flow.can_global_search();
    state.notifications_available = flow.can_notifications();
    if (state.screen == Screen::notifications) state.notifications = &flow.notifications();
    if (state.screen == Screen::monitor) state.storage = &flow.storage();
    if (state.screen == Screen::system_info)
        state.firmware_version = flow.firmware_version();
    if (state.screen == Screen::net_diag) {
        state.net_diagnostic = &flow.net_diagnostic();
        state.net_help = flow.net_help();
    }
    return state;
}

} // namespace basalt
