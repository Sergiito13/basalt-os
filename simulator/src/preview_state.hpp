#pragma once

#include "basalt/pixel_ui.hpp"
#include "basalt/session_ui.hpp"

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
    auto state = session_ui_state(flow);
    state.welcome_art = art;
    state.brightness = flow.effective_brightness();
    state.settings_brightness = flow.brightness();
    state.settings_sd_available = state.screen == Screen::system_info && flow.files().available();

    // The preview exposes only the active tool and draws synthetic status on selected screens.
    switch (state.screen) {
    case Screen::terminal:
        state.terminal = &flow.shell();
        break;
    case Screen::viewer:
        state.viewer = &flow.viewer();
        break;
    case Screen::monitor:
        state.monitor = &flow.monitor();
        break;
    case Screen::files:
        state.files = &flow.files();
        state.menu_demo_status = true;
        break;
    case Screen::editor:
        state.editor = &flow.editor();
        state.menu_demo_status = true;
        break;
    case Screen::lock:
    case Screen::menu:
    case Screen::settings:
    case Screen::battery_settings:
    case Screen::system_info:
    case Screen::keyboard_test:
    case Screen::terminal_settings:
    case Screen::recovery:
    case Screen::sensor_manager:
    case Screen::ble_inspector:
    case Screen::wifi_inspector:
    case Screen::apps:
    case Screen::sessions:
    case Screen::global_search:
    case Screen::notifications:
    case Screen::quick_settings:
    case Screen::app_tool:
        state.menu_demo_status = true;
        break;
    default:
        break;
    }
    return state;
}

} // namespace basalt::preview
