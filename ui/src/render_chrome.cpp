#include "render_internal.hpp"
#include "teide_asset.hpp"

#include <cstdio>
#include <cstring>
#include <iterator>

namespace basalt::render_detail {

constexpr int palette_bytes = 32;
constexpr int packed_row_bytes = screen_width / 2;
static_assert(sizeof(detail::teide_asset) == palette_bytes + packed_row_bytes * screen_height);

constexpr Color palette(unsigned index) noexcept {
    return static_cast<Color>(detail::teide_asset[2 * index] |
                              (detail::teide_asset[2 * index + 1] << 8));
}

void battery_icon(const Row& row, bool demo, int top) noexcept {
    if (row.y < top || row.y >= top + 9) return;
    constexpr Color track = ink565(0x858585);
    const Color level = row.battery_saver_active ? row.highlight : row.theme.text;
    constexpr int left = 213, width = 21, height = 9;
    const int percent = row.battery_percent >= 0 && row.battery_percent <= 100
        ? row.battery_percent : demo ? 92 : -1;
    const int filled = percent < 0 ? 0 : (width * percent + 50) / 100;
    if (row.y >= top && row.y < top + height) {
        const int edge = std::min(row.y - top, top + height - 1 - row.y);
        const int inset = edge == 0 ? 2 : edge == 1 ? 1 : 0;
        row.fill(left+inset, row.y, width-2*inset, 1, track);
        if (percent >= 0) {
            row.fill(left+inset, row.y, std::max(0, std::min(filled-inset, width-2*inset)), 1, level);
        } else if (row.battery_saver_active) {
            // An accent outline signals the mode, not a fictional charge level.
            if (edge == 0) row.fill(left+inset, row.y, width-2*inset, 1, level);
            else {
                row.fill(left+inset, row.y, 1, 1, level);
                row.fill(left+width-1-inset, row.y, 1, 1, level);
            }
        }
    }
    row.fill(left+width+1, top+3, 1, 3, track);
    char digits[4] = "?";
    if (percent >= 0) std::snprintf(digits, sizeof digits, "%u", static_cast<unsigned>(static_cast<unsigned char>(percent)));
    text(row, left + width/2, top + 1, digits, ink565(0x000000), 1, true);
}

void status(const Row& row, bool demo = false) noexcept {
    if (row.y < 6 || row.y > 15) {
        return;
    }
    // Radio readings on this surface are not live.
    row.line(186, 9, 189, 7, row.theme.subdued);
    row.line(189, 7, 193, 7, row.theme.subdued);
    row.line(193, 7, 196, 9, row.theme.subdued);
    row.line(188, 11, 190, 10, row.theme.subdued);
    row.line(190, 10, 192, 10, row.theme.subdued);
    row.line(192, 10, 194, 11, row.theme.subdued);
    row.fill(191, 13, 1, 1, row.theme.subdued);

    row.line(204, 6, 204, 14, row.theme.subdued);
    row.line(204, 6, 207, 8, row.theme.subdued);
    row.line(207, 8, 201, 13, row.theme.subdued);
    row.line(201, 7, 207, 12, row.theme.subdued);
    row.line(207, 12, 204, 14, row.theme.subdued);

    battery_icon(row, demo, 6);
}

void teide(const Row& row) noexcept {
    const auto* packed = detail::teide_asset + palette_bytes + row.y * packed_row_bytes;
    for (int i = 0; i < packed_row_bytes; ++i) {
        row.out[2 * i] = palette(packed[i] >> 4);
        row.out[2 * i + 1] = palette(packed[i] & 15);
    }
}

// Eight bits per row, doubled in both directions. The colon uses two columns.
constexpr std::uint8_t clock_digits[][10] = {
    {0x3c,0x7e,0xe7,0xc3,0xc3,0xc3,0xc3,0xe7,0x7e,0x3c},
    {0x18,0x38,0x78,0x18,0x18,0x18,0x18,0x18,0x7e,0x7e},
    {0x7c,0xfe,0xc7,0x03,0x0e,0x3c,0x70,0xe0,0xff,0xff},
    {0xfe,0xff,0x03,0x06,0x3c,0x3e,0x07,0x03,0xff,0xfe},
    {0x0e,0x1e,0x36,0x66,0xc6,0xff,0xff,0x06,0x06,0x06},
    {0xff,0xff,0xc0,0xfc,0xfe,0x07,0x03,0xc7,0xfe,0x7c},
    {0x3e,0x7e,0xe0,0xc0,0xfc,0xfe,0xc3,0xe7,0x7e,0x3c},
    {0xff,0xff,0x03,0x06,0x0c,0x18,0x30,0x30,0x30,0x30},
    {0x3c,0x7e,0xc3,0xe7,0x7e,0x7e,0xe7,0xc3,0x7e,0x3c},
    {0x3c,0x7e,0xe7,0xc3,0x7f,0x3f,0x03,0x07,0x7e,0x7c},
};

void clock_face(const Row& row, const char* time, int offset, Color color) noexcept {
    const int dy = row.y - lock_layout::clock_date.top - offset;
    if (!time || dy < 0 || dy >= 20) return;
    int x = 74 + offset;
    for (int i = 0; i < 5 && time[i]; ++i) {
        if (time[i] == ':') {
            row.fill(x, 18 + offset, 4, 4, color);
            row.fill(x, 26 + offset, 4, 4, color);
            x += 8;
        } else if (time[i] >= '0' && time[i] <= '9') {
            const unsigned bits = clock_digits[time[i] - '0'][dy / 2];
            for (int j = 0; j < 8; ++j) {
                if (bits & (128u >> j)) row.fill(x + 2 * j, row.y, 2, 1, color);
            }
            x += 20;
        }
    }
}

void stepped_box(const Row& row, lock_layout::Bounds b, Color border) noexcept {
    if (row.y < b.top || row.y >= b.bottom) return;
    const int d = std::min(row.y - b.top, b.bottom - 1 - row.y);
    const int inset = d == 0 ? 2 : d == 1 ? 1 : 0;
    const int width = b.right - b.left - 2 * inset;
    row.fill(b.left + inset, row.y, width, 1, border);
    if (d) row.fill(b.left + inset + 1, row.y, width - 2, 1, row.theme.panel);
}

void lock_panel(const Row& row, LockOverlay mode) noexcept {
    const bool help = mode == LockOverlay::help;
    stepped_box(row, lock_layout::overlay, row.theme.field_border);
    text(row, 118, 72, help ? "Ayuda" : "\xc2\xbf" "Cerrar la vista previa?", row.theme.field_text, 1, true);
    row.fill(34, 82, 168, 1, row.theme.border);
    text(row, 118, 86, help ? "Escribe tu contrase\xc3\xb1" "a" : "Solo se cerrar\xc3\xa1 Basalt.", row.theme.field_border, 1, true);
    text(row, 118, 96, help ? "y pulsa Enter para entrar" : "Apagado f\xc3\xadsico pendiente", row.theme.field_border, 1, true);
    key_hint(row, 36, help ? "Ctrl" : "ENTER", help ? "Volver" : "Cerrar", row.highlight, row.theme.field_text, 107);
    key_hint(row, 121, "ESC", help ? "Volver" : "Cancelar", row.highlight, row.theme.field_text, 107);
}

void lock_screen(const Row& row, const UiState& state) noexcept {
    using namespace lock_layout;
    teide(row);
    status(row, state.menu_demo_status);
    if (state.clock) {
        clock_face(row, state.clock, 1, basalt_dark.deep_panel);
        clock_face(row, state.clock, 0, basalt_dark.field_text);
    }
    if (state.date && *state.date) {
        for (int i : {1, 0}) {
            const Color ink = i ? basalt_dark.deep_panel : basalt_dark.field_text;
            row.box(63 + i, 41 + i, 9, 6, ink);
            row.fill(65 + i, 40 + i, 1, 2, ink);
            row.fill(69 + i, 40 + i, 1, 2, ink);
            row.fill(64 + i, 43 + i, 7, 1, ink);
            text(row, 123 + i, 40 + i, state.date, ink, 1, true);
        }
    }

    if (state.lock_notice) {
        text(row, 120, field.top, state.lock_notice, basalt_dark.field_text, 1, true);
        return;
    }
    if (state.overlay != LockOverlay::none && row.y >= overlay.top && row.y < overlay.bottom) {
        lock_panel(row, state.overlay);
        return;
    }
    if (row.y >= field.top && row.y < field.bottom) {
        const Color border = state.invalid ? row.theme.danger :
            row.custom_accent ? row.highlight : row.theme.field_border;
        stepped_box(row, field, border);
        row.box(71, field.top + 3, 5, 6, border);
        row.fill(70, field.top + 7, 7, 5, border);
        row.fill(73, field.top + 8, 1, 2, row.theme.panel);
        row.fill(81, field.top + 3, 1, 9, row.theme.subdued);
        const int count = std::clamp(state.password_length, 0, 19);
        if (row.y == field.top + 7 || row.y == field.top + 8) {
            for (int i = 0; i < count; ++i) row.fill(86 + 4 * i, row.y, 2, 1, row.theme.field_text);
        }
        if (state.cursor) row.fill(86 + 4 * count, cursor_top, 1, cursor_bottom - cursor_top, border);
    }

    const char* hint = state.invalid ? "Contrase\xc3\xb1" "a incorrecta" : "Enter para desbloquear";
    if (state.lock_hint) hint = state.lock_hint;
    text(row, 119, guidance.top + 1, hint, basalt_dark.deep_panel, 1, true);
    text(row, 118, guidance.top, hint, state.invalid ? basalt_dark.danger : basalt_dark.field_text, 1, true);

    if (!state.physical_keyboard) {
        key_hint(row, 8, "Ctrl", "Ayuda");
        key_hint(row, 175, "ESC", "Apagar");
    } else {
        key_hint(row, 8, "ENTER", state.lock_hint ? "Continuar" : "Desbloquear");
    }
}

constexpr const char* categories[] = {
    "Terminal", "Archivos", "Apps", "Ajustes", "Radio", "Hardware", "Extras", "Acerca de",
};
constexpr int last_category = static_cast<int>(sizeof(categories) / sizeof(*categories)) - 1;

int bounded_category(int selection) noexcept {
    return std::clamp(selection, 0, last_category);
}

void icon(const Row& row, int category, int x, int y, Color color) noexcept {
    if (row.y < y || row.y >= y + 16) {
        return;
    }
    // Each icon is drawn in a 20 by 16 pixel area.
    const auto line = [&](int x1, int y1, int x2, int y2) {
        row.line(x + x1, y + y1, x + x2, y + y2, color);
    };
    const auto box = [&](int left, int top, int w, int h) {
        row.box(x + left, y + top, w, h, color);
    };
    switch (category) {
    case 0:
        box(0, 1, 20, 14);
        line(4, 5, 7, 8);
        line(7, 8, 4, 11);
        line(10, 11, 15, 11);
        break;
    case 1:
        line(0, 4, 7, 4);
        line(7, 4, 9, 6);
        line(9, 6, 19, 6);
        line(0, 4, 0, 14);
        line(0, 14, 18, 14);
        line(18, 14, 19, 6);
        line(1, 9, 16, 9);
        break;
    case 2:
        box(3, 1, 6, 6);
        box(11, 1, 6, 6);
        box(3, 9, 6, 6);
        box(11, 9, 6, 6);
        break;
    case 3:
        line(3, 3, 16, 3);
        line(3, 8, 16, 8);
        line(3, 13, 16, 13);
        line(6, 1, 6, 5);
        line(13, 6, 13, 10);
        line(8, 11, 8, 15);
        break;
    case 4:
        box(1, 6, 18, 9);
        line(4, 6, 15, 1);
        box(4, 9, 4, 4);
        line(11, 9, 16, 9);
        line(11, 12, 16, 12);
        break;
    case 5:
        box(4, 3, 12, 10);
        box(8, 6, 4, 4);
        for (int pin = 5; pin <= 11; pin += 3) {
            line(1, pin, 3, pin);
            line(16, pin, 18, pin);
        }
        line(7, 1, 7, 2);
        line(12, 1, 12, 2);
        line(7, 13, 7, 14);
        line(12, 13, 12, 14);
        break;
    case 6:
        box(1, 6, 18, 9);
        box(6, 2, 8, 5);
        line(1, 9, 18, 9);
        line(9, 8, 9, 11);
        line(10, 8, 10, 11);
        break;
    case 7:
        line(6, 1, 13, 1);
        line(13, 1, 16, 4);
        line(16, 4, 16, 11);
        line(16, 11, 13, 14);
        line(13, 14, 6, 14);
        line(6, 14, 3, 11);
        line(3, 11, 3, 4);
        line(3, 4, 6, 1);
        line(9, 4, 9, 4);
        line(9, 7, 9, 11);
        break;
    }
}

void shell(const Row& row, const UiState& state) noexcept {
    row.fill(0, 0, screen_width, screen_height, row.theme.panel);
    text(row, 8, 7, "Basalt OS", row.theme.soft_text, 2);
    if (state.clock) text(row, 151, 8, state.clock, row.theme.muted);
    status(row);
    row.fill(8, 24, 224, 1, row.theme.border);
    row.fill(8, 117, 224, 1, row.theme.border);
}

constexpr const char* descriptions[] = {
    "Consola del sistema", "Explora la microSD", "Lanzador de aplicaciones",
    "Configuraci\xc3\xb3" "n del sistema", "Herramientas de radio",
    "Estado del dispositivo", "Utilidades adicionales", "Informaci\xc3\xb3" "n del sistema",
};
static_assert(sizeof(descriptions) / sizeof(*descriptions) == last_category + 1);

constexpr std::uint16_t menu_symbols[][12] = {
    {0b00000000000000, 0b00110000000000, 0b00011000000000, 0b00001100000000, 0b00000110000000, 0b00001100000000, 0b00011000000000, 0b00110001111110, 0b00000000000000, 0b00000000000000, 0b00000000000000, 0b00000000000000},
    {0b00000000000000, 0b01111100000000, 0b11000111111110, 0b11000000000011, 0b11000000000011, 0b11000000000011, 0b11000000000011, 0b11000000000011, 0b11000000000011, 0b01111111111110, 0b00000000000000, 0b00000000000000},
    {0x0f3c, 0x1122, 0x1122, 0x1122, 0x0f3c, 0, 0, 0x0f3c, 0x1122, 0x1122, 0x1122, 0x0f3c},
    {0b00000111000000, 0b00110111011000, 0b00111111111000, 0b00011101110000, 0b01111000111100, 0b01110000011100, 0b01110000011100, 0b01111000111100, 0b00011101110000, 0b00111111111000, 0b00110111011000, 0b00000111000000},
};

void launcher_icon(const Row& row, int category, int x, int top, Color ink) noexcept {
    if (category >= 4) {
        icon(row, category, x - 3, top - 2, ink);
        return;
    }
    const int y = row.y - top;
    if (y < 0 || y >= 12) return;
    const auto bits = menu_symbols[category][y];
    for (int col = 0; col < 14; ++col) {
        if (bits & (1u << (13 - col))) row.fill(x + col, row.y, 1, 1, ink);
    }
}

void launcher_status(const Row& row, bool demo, Color base, Color highlight) noexcept {
    const auto ink = demo ? base : row.theme.muted;
    row.line(188, 6, 191, 3, ink);
    row.line(191, 3, 195, 3, ink);
    row.line(195, 3, 198, 6, ink);
    row.line(190, 7, 192, 5, ink);
    row.line(192, 5, 194, 5, ink);
    row.line(194, 5, 196, 7, ink);
    row.line(192, 8, 194, 8, ink);
    row.fill(193, 9, 1, 1, ink);
    row.line(204, 2, 204, 10, ink);
    row.line(204, 2, 207, 5, ink);
    row.line(207, 5, 202, 9, ink);
    row.line(202, 3, 207, 7, ink);
    row.line(207, 7, 204, 10, ink);
    battery_icon(row, demo, 2);
}

void floating_notice(const Row& row) noexcept {
    constexpr auto badge = status_layout::notice;
    constexpr int width = badge.right - badge.left;
    if (row.y < badge.top || row.y >= badge.bottom) return;
    const char* label = nullptr;
    switch (row.header_notice) {
    case HeaderNotice::settings_saved: label = "Guardado"; break;
    case HeaderNotice::saver_enabled: label = "Ahorro activo"; break;
    case HeaderNotice::saver_disabled: label = "Sin ahorro"; break;
    case HeaderNotice::sessions_busy: label = "Cierra tarea"; break;
    case HeaderNotice::degraded_sd: label = "Degradado SD"; break;
    case HeaderNotice::degraded_ram: label = "Degradado RAM"; break;
    case HeaderNotice::degraded_wifi: label = "Degradado RED"; break;
    case HeaderNotice::degraded_multiple: label = "Degradado +"; break;
    case HeaderNotice::safe_boot: label = "Modo seguro"; break;
    case HeaderNotice::power_low: label = "Bateria baja"; break;
    case HeaderNotice::power_save_failed: label = "Sin guardar"; break;
    default: return;
    }
    // A longer future label must be shortened rather than covering status or title.
    if (std::strlen(label) * 6 > width - 8) return;
    const int d = std::min(row.y - badge.top, badge.bottom - 1 - row.y);
    const int inset = d == 0 ? 2 : d == 1 ? 1 : 0;
    const auto accent = row.header_notice >= HeaderNotice::degraded_sd ? row.theme.danger : row.highlight;
    const auto tint = scale_ink(accent, 21);
    row.fill(badge.left + inset, row.y, width - 2*inset, 1, tint);
    outline(row, badge, accent);
    text(row, (badge.left + badge.right) / 2, 3, label, row.theme.text, 1, true);
}

void launcher_header(const Row& row, bool demo, Color highlight, Color base) noexcept {
    row.fill(0, 0, screen_width, screen_height, row.theme.background);
    text(row, 9, 3, "Basalt", base);
    text(row, 47, 3, "OS", highlight);
    launcher_status(row, demo, base, highlight);
    floating_notice(row);
    row.fill(4, 13, 232, 1, base);
}

void launcher_header(const Row& row, bool demo) noexcept {
    launcher_header(row, demo, row.highlight, row.theme.text);
}

void menu_screen(const Row& row, const UiState& state, int selection) noexcept {
    const Color highlight = row.highlight;
    launcher_header(row, state.menu_demo_status);

    const int first = menu_layout::first_visible(selection);
    for (int slot = 0; slot < menu_layout::visible_rows; ++slot) {
        const int category = first + slot;
        const auto bounds = menu_layout::card(slot);
        if (row.y < bounds.top || row.y >= bounds.bottom) continue;
        const int top = bounds.top;
        outline(row, bounds, category == selection ? highlight : row.theme.text);
        launcher_icon(row, category, 50, top + 4, row.theme.text);
        row.fill(72, top + 4, 1, 12, row.theme.text);
        text(row, 80, top + 3, categories[category], row.theme.text);
        const char *requirement = category == 1 ? requirement_note(state.document_requirement) : nullptr;
        description(row, 80, top + 12, requirement ? requirement : descriptions[category],
                    requirement && !state.document_requirement.allowed ? row.theme.danger : row.theme.neutral_text);
        for (int dx : {0, 1}) {
            row.line(187 + dx, top + 6, 190 + dx, top + 9, row.theme.text);
            row.line(190 + dx, top + 9, 187 + dx, top + 12, row.theme.text);
        }
    }

    row.fill(8, 117, 224, 1, row.theme.text);
    if (state.notifications_available && state.global_search_available && state.sessions.enabled) {
        key_hint(row,2,"OK","Ir",highlight,row.theme.text,122,1);
        key_hint(row,26,"TAB","Buscar",highlight,row.theme.text,122,1);
        key_hint(row,70,state.physical_keyboard?"Fn+1":"F1","Avisos",highlight,row.theme.text,122,1);
        key_hint(row,118,state.physical_keyboard?"Fn+2":"F2","Rap.",highlight,row.theme.text,122,1);
        key_hint(row,158,state.physical_keyboard?"Fn+8":"F8","Ses.",highlight,row.theme.text,122,1);
        key_hint(row,198,"ESC","Bloq",highlight,row.theme.text,122,1);
        return;
    }
    if (state.global_search_available && state.sessions.enabled) {
        key_hint(row, 4, "OK", "Abrir", highlight, row.theme.text, 122, 3);
        key_hint(row, 48, "TAB", "Buscar", highlight, row.theme.text, 122, 3);
        key_hint(row, 108, state.physical_keyboard ? "Fn+8" : "F8", "Sesiones", highlight, row.theme.text, 122, 3);
        key_hint(row, 183, "ESC", "Bloquear", highlight, row.theme.text, 122, 2);
        return;
    }
    key_hint(row, 13, "OK", "Abrir", highlight, row.theme.text, 122, 6);
    if (state.sessions.enabled) {
        key_hint(row, 79, state.physical_keyboard ? "Fn+8" : "F8", "Sesiones", highlight, row.theme.text, 122, 4);
    } else {
        const int y = row.y - 124;
        if (y >= 0 && y < 4) {
            row.fill(93 - y, row.y, 1 + 2 * y, 1, highlight);
            row.fill(99 + y, row.y, 7 - 2 * y, 1, highlight);
        }
        description(row, 111, 124, "Navegar", row.theme.text);
    }
    key_hint(row, 174, "ESC", "Bloquear", highlight, row.theme.text, 122, 7);
}

void sessions_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    text(row, 10, 21, "Sesiones", row.theme.text, 2);
    text(row, 10, 37, "Una activa; sin tareas de fondo", row.theme.muted);
    const auto &s = state.sessions;
    const char *workspace = "Abrir Terminal";
    switch (s.workspace) {
    case WorkspaceSession::terminal: workspace = "Terminal"; break;
    case WorkspaceSession::files: workspace = "Archivos"; break;
    case WorkspaceSession::editor: workspace = s.editor_dirty ? "Editor - borrador" : "Editor"; break;
    case WorkspaceSession::viewer: workspace = "Visor"; break;
    case WorkspaceSession::none: break;
    }
    const char *app = "Abrir Apps";
    if (s.apps == AppsSession::launcher) app = "Apps";
    if (s.apps == AppsSession::tool) {
        for (const auto &entry : installed_apps) if (entry.id == s.app) { app = entry.name; break; }
    }
    const char *title[] = {"Trabajo", "Aplicaciones"};
    const char *labels[] = {workspace, app};
    const bool saved[] = {s.workspace != WorkspaceSession::none, s.apps != AppsSession::none};
    for (int i = 0; i < 2; ++i) {
        const int top = 48 + i * 32;
        const bool selected = s.select_apps == (i == 1);
        row.fill(8, top, 224, 29, selected ? row.theme.selected_app_card : row.theme.app_card);
        row.box(8, top, 224, 29, selected ? row.highlight : row.theme.border);
        text(row, 14, top + 5, title[i], row.theme.text);
        text(row, 14, top + 16, labels[i], row.theme.muted);
        text(row, 163, top + 10, saved[i] ? "Reanudar" : "Nuevo", selected ? row.highlight : row.theme.muted);
    }
    row.fill(8, 117, 224, 1, row.theme.text);
    key_hint(row, 8, "OK", "Abrir", row.highlight, row.theme.text);
    key_hint(row, 81, state.physical_keyboard ? "Fn+^v" : "^v", "Elegir", row.highlight, row.theme.text);
    key_hint(row, 170, state.physical_keyboard ? "Fn+`" : "ESC", "Volver", row.highlight, row.theme.text);
}

void unavailable_screen(const Row& row, const UiState& state, int selection) noexcept {
    shell(row, state);
    icon(row, selection, 110, 36, row.highlight);
    text(row, 120, 62, categories[selection], row.theme.soft_text, 2, true);
    text(row, 120, 88, "No implementada", row.theme.muted, 1, true);
    key_hint(row, 93, state.physical_keyboard ? "Fn+`" : "ESC", "Volver");
}

void apps_footer(const Row &row, const UiState &state, const char *primary, const char *secondary) noexcept {
    const auto highlight = row.highlight;
    row.fill(8, 117, 224, 1, row.theme.text);
    if (primary) key_hint(row, 10, "OK", primary, highlight, row.theme.text, 122, 6);
    if (secondary) key_hint(row, 76, state.physical_keyboard ? "Fn+2" : "F2", secondary, highlight, row.theme.text, 122, 6);
    key_hint(row, 179, state.physical_keyboard ? "Fn+`" : "ESC", "Volver", highlight, row.theme.text, 122, 6);
}

} // namespace basalt::render_detail
