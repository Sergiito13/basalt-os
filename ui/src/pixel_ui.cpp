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

namespace {
void boot_trace(const Row &row, const BootTrace &boot) noexcept {
    constexpr auto green = rgb(98, 215, 132);
    constexpr auto amber = rgb(255, 170, 61);
    constexpr auto red = rgb(244, 98, 96);
    constexpr auto white = rgb(225, 228, 230);
    row.fill(0, 0, screen_width, screen_height, 0);
    text(row, 5, 6, "BasaltOS  |  Boot", amber);
    text(row, 5, 16, boot.simulated ? "Modo simulador - RAM" : "Cardputer ADV / ESP32-S3", white);
    row.fill(4, 27, 232, 1, rgb(55, 55, 55));
    const BootDiagnostics empty{};
    const auto &d = boot.diagnostics ? *boot.diagnostics : empty;
    const auto item = [&](int index, CheckState state, const char *label) {
        if (boot.visible <= index) return;
        const int y = 30 + index * 10;
        const char *status = state == CheckState::ok ? "[ OK ]" :
            state == CheckState::failed ? "[FAIL]" : state == CheckState::warning ? "[WARN]" :
            state == CheckState::simulated ? "[SIM ]" : state == CheckState::deferred ? "[INFO]" : "[ -- ]";
        const Color ink = state == CheckState::ok ? green : state == CheckState::failed ? red :
            state == CheckState::unknown ? rgb(126, 128, 132) : amber;
        text(row, 5, y, status, ink);
        text(row, 53, y, label, white);
    };
    item(0, CheckState::ok, "Nucleo iniciado");
    item(1, d.display, boot.simulated ? "LCD virtual" : "Transferencia LCD");
    item(2, d.memory, "Margen RAM / pila");
    item(3, d.flash, "Particion firmware");
    item(4, d.nvs, boot.simulated ? "Almacen temporal" : "Almacen NVS");
    const char *config = d.configuration == ConfigurationIntegrity::crc_valid ? "Ajustes CRC32 valido" :
        d.configuration == ConfigurationIntegrity::recovered ? "Copia ajustes en RAM" :
        d.configuration == ConfigurationIntegrity::legacy ? "Ajustes antiguos sin CRC" :
        d.configuration == ConfigurationIntegrity::defaults ? "Ajustes por defecto" :
        d.configuration == ConfigurationIntegrity::invalid ? "Ajustes invalidos" :
        d.configuration == ConfigurationIntegrity::unreadable ? "Ajustes no legibles" : "Ajustes sin comprobar";
    item(5, configuration_status(d.configuration), config);
    item(6, d.keyboard, boot.simulated ? "Entrada virtual" : "Controlador teclado");
    item(7, media_status(d.storage), boot.simulated ? "microSD simulada" : "microSD tras desbloqueo");
    item(8, d.access, d.access == CheckState::failed ? "Acceso bloqueado" :
        boot.simulated ? "Iniciando demo" : "Pantalla de acceso");
    row.fill(4, 120, 232, 1, rgb(55, 55, 55));
    row.fill(4, 125, 232, 5, rgb(35, 38, 40));
    row.fill(4, 125, 232 * std::clamp(boot.visible, 0, BootTrace::lines) / BootTrace::lines, 5, amber);
}
} // namespace

void render_row(const UiState& state, int y, std::uint16_t* out) noexcept {
    if (y < 0 || y >= screen_height || !out) {
        return;
    }
    const auto &theme = state.theme ? *state.theme : basalt_dark;
    const Row row{y, out, theme, theme.accent(state.accent_index), state.accent_index != 0,
                  state.battery_percent, state.battery_saver_active, state.header_notice};
    if (state.boot) { boot_trace(row, *state.boot); return; }
    switch (state.screen) {
    case Screen::terminal: {
        static constexpr Shell welcome{};
        terminal_screen(row, state.terminal ? *state.terminal : welcome, state);
        break;
    }
    case Screen::wifi_inspector: wifi_screen(row, state); break;
    case Screen::ble_inspector: ble_screen(row, state); break;
    case Screen::sensor_manager: sensor_screen(row,state); break;
    case Screen::apps: apps_screen(row, state); break;
    case Screen::sessions: sessions_screen(row, state); break;
    case Screen::global_search: global_search_screen(row, state); break;
    case Screen::notifications: notification_screen(row, state); break;
    case Screen::quick_settings: quick_settings_screen(row, state); break;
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
