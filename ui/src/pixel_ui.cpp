#include "render_internal.hpp"

namespace basalt {
using namespace render_detail;

void render_setup_footer_row(bool can_cancel, int y, std::uint16_t* out, int accent_index) noexcept {
    if (y < 0 || y >= screen_height || !out) return;
    const Row row{y, out, basalt_dark, basalt_dark.accent(accent_index)};
    row.fill(0, y, screen_width, 1, row.theme.background);
    row.fill(4, 117, 232, 1, row.theme.text);
    key_hint(row, 8, "ENTER", "Continuar");
    key_hint(row, 145, "ESC", can_cancel ? "Cancelar" : "Cerrar");
}

void render_row(const UiState& state, int y, std::uint16_t* out) noexcept {
    if (y < 0 || y >= screen_height || !out) {
        return;
    }
    const auto &theme = state.theme ? *state.theme : basalt_dark;
    const Row row{y, out, theme, theme.accent(state.accent_index), state.accent_index != 0,
                  state.battery_percent, state.battery_saver_active, state.header_notice};
    switch (state.screen) {
    case Screen::terminal: {
        static constexpr Shell welcome{};
        terminal_screen(row, state.terminal ? *state.terminal : welcome, state);
        break;
    }
    case Screen::wifi_inspector: wifi_screen(row, state); break;
    case Screen::apps: apps_screen(row, state); break;
    case Screen::app_tool: app_tool_screen(row, state); break;
    case Screen::files: files_screen(row, state); break;
    case Screen::editor: editor_screen(row, state); break;
    case Screen::viewer: viewer_screen(row, state); break;
    case Screen::net_diag: net_diag_screen(row, state); break;
    case Screen::monitor: monitor_screen(row, state); break;
    case Screen::powered_off: row.fill(0, 0, screen_width, screen_height, 0); break;
    case Screen::lock: lock_screen(row, state); break;
    case Screen::settings: settings_screen(row, state, false); break;
    case Screen::battery_settings: battery_settings_screen(row, state); break;
    case Screen::system_info: settings_screen(row, state, true); break;
    case Screen::recovery: recovery_screen(row, state); break;
    case Screen::security_settings: security_screen(row, state, false); break;
    case Screen::change_key: security_screen(row, state, true); break;
    case Screen::terminal_settings: terminal_settings_screen(row, state); break;
    case Screen::keyboard_test: keyboard_test_screen(row, state); break;
    case Screen::menu: menu_screen(row, state, bounded_category(state.selection)); break;
    case Screen::unavailable:
        unavailable_screen(row, state, bounded_category(state.selection));
        break;
    }
    if (state.brightness >= 100) return;
    const auto level = static_cast<unsigned>(std::clamp(state.brightness, 10, 100));
    // Scale only the row already being rendered; no extra framebuffer or timer.
    for (int x = 0; x < screen_width; ++x) out[x] = scale_ink(out[x], level);
}

} // namespace basalt
