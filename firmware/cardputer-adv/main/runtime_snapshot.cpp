#include "runtime_snapshot.hpp"
#include "basalt/lock_flow.hpp"

namespace basalt::device {
UiState snapshot(const LockFlow &flow, bool cursor, const char *notice) {
    UiState state{};
    state.settings_selection = flow.settings_selection();
    state.battery_percent = flow.battery_percent();
    state.battery_saver_active = flow.battery_saver_active();
    state.battery_saver_pending = flow.battery_saver();
    state.header_notice = flow.header_notice();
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
    state.accent_index = flow.accent_index();
    switch (flow.screen()) {
    case LockScreen::security_settings: state.screen = Screen::security_settings; break;
    case LockScreen::change_key: state.screen = Screen::change_key; break;
    case LockScreen::terminal_settings: state.screen = Screen::terminal_settings; break;
    case LockScreen::keyboard_test: state.screen = Screen::keyboard_test; break;
    case LockScreen::settings: state.screen = Screen::settings; break;
    case LockScreen::battery_settings: state.screen = Screen::battery_settings; break;
    case LockScreen::system_info: state.screen = Screen::system_info; state.firmware_version = flow.firmware_version(); break;
    case LockScreen::recovery: state.screen = Screen::recovery; break;
    case LockScreen::lock: state.screen = Screen::lock; break;
    case LockScreen::menu: state.screen = Screen::menu; break;
    case LockScreen::wifi_inspector: state.screen = Screen::wifi_inspector; break;
    case LockScreen::apps: state.screen = Screen::apps; break;
    case LockScreen::app_tool: state.screen = Screen::app_tool; break;
    case LockScreen::unavailable: state.screen = Screen::unavailable; break;
    case LockScreen::terminal: state.screen = Screen::terminal; break;
    case LockScreen::files: state.screen = Screen::files; break;
    case LockScreen::editor: state.screen = Screen::editor; break;
    case LockScreen::viewer: state.screen = Screen::viewer; break;
    case LockScreen::net_diag:
        state.screen = Screen::net_diag;
        state.net_diagnostic = &flow.net_diagnostic();
        state.net_help = flow.net_help();
        break;
    case LockScreen::monitor: state.screen = Screen::monitor; break;
    case LockScreen::powered_off: state.screen = Screen::powered_off; break;
    }
    state.selection = flow.selection();
    state.password_length = flow.password_length();
    state.invalid = flow.invalid();
    state.cursor = cursor;
    state.physical_keyboard = true;
    state.clock = nullptr;
    state.date = "";
    state.lock_notice = notice;
    state.terminal = &flow.shell();
    state.files = &flow.files();
    state.editor = &flow.editor();
    state.viewer = &flow.viewer();
    state.appearance = &flow.appearance();
    if (state.screen == Screen::settings) state.settings_brightness = flow.brightness();
    state.monitor = &flow.monitor();
    state.apps = &flow.apps();
    state.wifi = flow.wifi();
    state.wifi_from_red = flow.wifi_from_red();
    state.app_clock = flow.app_clock();
    // Hardware PWM replaces simulator pixel dimming.
    return state;
}
} // namespace basalt::device
