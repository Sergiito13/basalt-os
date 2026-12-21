#pragma once

#include "basalt/lock_flow.hpp"
#include "basalt/pixel_ui.hpp"

#include <string_view>

namespace basalt::preview {

constexpr WelcomeArt welcome_option(std::wstring_view args) noexcept {
    return args == L"--peren" ? WelcomeArt::peren : WelcomeArt::teide;
}

// Restore the original palette value lost during RGB565 quantization.
constexpr std::uint32_t preview_rgb(std::uint16_t color) noexcept {
    if (color == welcome_ink) return welcome_rgb;
    return ((color >> 11) * 255 / 31 << 16) |
           (((color >> 5) & 63) * 255 / 63 << 8) | ((color & 31) * 255 / 31);
}

enum class TerminalView { live, scrollback, suggestions, search, palette };

inline TerminalView terminal_view(const Shell &shell) noexcept {
    if (shell.palette_active()) return TerminalView::palette;
    if (shell.history_search_active()) return TerminalView::search;
    if (shell.suggestion_count()) return TerminalView::suggestions;
    return shell.viewing_output() ? TerminalView::scrollback : TerminalView::live;
}

constexpr bool terminal_prompt_only(bool editing, TerminalView previous, TerminalView current) noexcept {
    return editing && previous == current &&
           (current == TerminalView::live || current == TerminalView::scrollback);
}

enum class PanelKey { control, escape, enter, other };
enum class PanelAction { pass, consume, close_preview };

inline PanelAction handle_panel(LockOverlay &panel, PanelKey key) noexcept {
    if (panel == LockOverlay::power && key == PanelKey::enter) {
        return PanelAction::close_preview;
    }
    if (key == PanelKey::escape) {
        panel = panel == LockOverlay::none ? LockOverlay::power : LockOverlay::none;
    } else if (key == PanelKey::control && panel != LockOverlay::power) {
        panel = panel == LockOverlay::none ? LockOverlay::help : LockOverlay::none;
    } else if (panel == LockOverlay::none) {
        return PanelAction::pass;
    }
    return PanelAction::consume;
}

inline UiState ui_state(const LockFlow &flow, WelcomeArt art = WelcomeArt::teide) noexcept {
    UiState state;
    state.welcome_art = art;
    state.appearance = &flow.appearance();
    state.apps = &flow.apps();
    state.wifi = flow.wifi();
    state.wifi_from_red = flow.wifi_from_red();
    state.app_clock = flow.app_clock();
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
    case LockScreen::recovery: state.screen = Screen::recovery; state.menu_demo_status = true; break;
    case LockScreen::wifi_inspector: state.screen = Screen::wifi_inspector; state.menu_demo_status = true; break;
    case LockScreen::apps: state.screen = Screen::apps; state.menu_demo_status = true; break;
    case LockScreen::app_tool: state.screen = Screen::app_tool; state.menu_demo_status = true; break;
    case LockScreen::terminal:
        state.screen = Screen::terminal;
        state.terminal = &flow.shell();
        break;
    case LockScreen::files:
        state.screen = Screen::files;
        state.files = &flow.files();
        state.menu_demo_status = true;
        break;
    case LockScreen::editor:
        state.screen = Screen::editor;
        state.editor = &flow.editor();
        state.menu_demo_status = true;
        break;
    case LockScreen::viewer:
        state.screen = Screen::viewer;
        state.viewer = &flow.viewer();
        break;
    case LockScreen::net_diag:
        state.screen = Screen::net_diag;
        state.net_diagnostic = &flow.net_diagnostic();
        state.net_help = flow.net_help();
        break;
    case LockScreen::monitor:
        state.screen = Screen::monitor;
        state.monitor = &flow.monitor();
        break;
    case LockScreen::powered_off:
        state.screen = Screen::powered_off;
        break;
    case LockScreen::lock:
        state.screen = Screen::lock;
        state.menu_demo_status = true;
        break;
    case LockScreen::menu:
        state.screen = Screen::menu;
        state.menu_demo_status = true;
        break;
    case LockScreen::unavailable:
        state.screen = Screen::unavailable;
        break;
    }
    state.brightness = flow.effective_brightness();
    state.settings_brightness = flow.brightness();
    state.settings_sd_available = state.screen == Screen::system_info && flow.files().available();
    if (state.screen == Screen::settings || state.screen == Screen::battery_settings || state.screen == Screen::system_info || state.screen == Screen::keyboard_test || state.screen == Screen::terminal_settings)
        state.menu_demo_status = true;
    state.selection = flow.selection();
    state.password_length = flow.password_length();
    state.invalid = flow.invalid();
    return state;
}

} // namespace basalt::preview
