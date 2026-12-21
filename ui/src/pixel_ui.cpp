#include <cstdio>
#include <cstring>
#include "basalt/pixel_ui.hpp"
#include "basalt/lock_flow.hpp"
#include "basalt/system_identity.hpp"

#include "teide_asset.hpp"

#include <algorithm>
#include <iterator>

namespace basalt {
namespace {

using Color = std::uint16_t;

constexpr Color rgb(unsigned r, unsigned g, unsigned b) noexcept {
    return rgb565(r, g, b);
}

constexpr Color scale_ink(Color color, unsigned percent) noexcept {
    return static_cast<Color>((((color >> 11) * percent / 100) << 11) |
        ((((color >> 5) & 63) * percent / 100) << 5) | ((color & 31) * percent / 100));
}

constexpr int palette_bytes = 32;
constexpr int packed_row_bytes = screen_width / 2;
static_assert(sizeof(detail::teide_asset) == palette_bytes + packed_row_bytes * screen_height);

constexpr Color palette(unsigned index) noexcept {
    return static_cast<Color>(detail::teide_asset[2 * index] |
                              (detail::teide_asset[2 * index + 1] << 8));
}

struct Row {
    int y;
    Color* out;
    const UiTheme &theme = basalt_dark;
    Color highlight = basalt_dark.accent(0);
    bool custom_accent = false;
    int battery_percent = -1;
    bool battery_saver_active = false;
    HeaderNotice header_notice = HeaderNotice::none;

    void fill(int x, int top, int width, int height, Color color) const noexcept {
        if (y < top || y >= top + height) {
            return;
        }
        const int left = std::max(0, x);
        const int right = std::min(screen_width, x + width);
        if (left < right) {
            std::fill(out + left, out + right, color);
        }
    }

    void box(int x, int top, int width, int height, Color color) const noexcept {
        fill(x, top, width, 1, color);
        fill(x, top + height - 1, width, 1, color);
        fill(x, top + 1, 1, height - 2, color);
        fill(x + width - 1, top + 1, 1, height - 2, color);
    }

    void line(int x, int top, int end_x, int end_y, Color color) const noexcept {
        if (y < std::min(top, end_y) || y > std::max(top, end_y)) {
            return;
        }
        if (top == end_y) {
            fill(std::min(x, end_x), top, std::max(x, end_x) - std::min(x, end_x) + 1, 1, color);
            return;
        }
        const int dx = std::max(x, end_x) - std::min(x, end_x);
        const int dy = std::min(top, end_y) - std::max(top, end_y);
        const int sx = x < end_x ? 1 : -1;
        const int sy = top < end_y ? 1 : -1;
        int balance = dx + dy;
        while (true) {
            fill(x, top, 1, 1, color);
            if (x == end_x && top == end_y) {
                return;
            }
            const int twice = 2 * balance;
            if (twice >= dy) {
                balance += dy;
                x += sx;
            }
            if (twice <= dx) {
                balance += dx;
                top += sy;
            }
        }
    }
};

using Glyph = std::uint8_t[7];

// Each value is one row of five pixels, with the left pixel in bit 4.
constexpr Glyph uppercase[] = {
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},
    {30,17,17,17,17,17,30}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
    {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14},
    {7,2,2,2,18,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4}, {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
};
constexpr Glyph lowercase[] = {
    {0,0,14,1,15,17,15}, {16,16,30,17,17,17,30}, {0,0,14,17,16,17,14},
    {1,1,15,17,17,17,15}, {0,0,14,17,31,16,14}, {6,9,8,28,8,8,8},
    {0,0,15,17,15,1,14}, {16,16,30,17,17,17,17}, {4,0,12,4,4,4,14},
    {2,0,6,2,2,18,12}, {16,16,18,20,24,20,18}, {12,4,4,4,4,4,14},
    {0,0,26,21,21,21,21}, {0,0,30,17,17,17,17}, {0,0,14,17,17,17,14},
    {0,0,30,17,30,16,16}, {0,0,15,17,15,1,1}, {0,0,22,25,16,16,16},
    {0,0,15,16,14,1,30}, {8,8,28,8,8,9,6}, {0,0,17,17,17,17,15},
    {0,0,17,17,17,10,4}, {0,0,17,17,21,21,10}, {0,0,17,10,4,10,17},
    {0,0,17,17,15,1,14}, {0,0,31,2,4,8,31},
};
constexpr Glyph digits[] = {
    {14,17,17,17,17,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
    {14,17,17,15,1,1,14},
};
constexpr Glyph percent{24,25,2,4,8,19,3};
constexpr Glyph backslash{16,16,8,4,2,1,1}, underscore{0,0,0,0,0,0,31},
    less{1,2,4,8,4,2,1}, left_paren{2,4,8,8,8,4,2}, right_paren{8,4,2,2,2,4,8},
    bar{4,4,4,4,4,4,4}, dash{0,0,0,31,0,0,0};
constexpr Glyph greater{16,8,4,2,4,8,16}, quote{4,4,8,0,0,0,0};
constexpr Glyph blank{}, colon{0,0,4,0,4,0,0}, comma{0,0,0,0,0,4,8},
    dot{0,0,0,0,0,0,4}, star{0,4,21,14,21,4,0}, slash{1,1,2,4,8,16,16},
    question{14,17,1,2,4,0,4}, enye{13,22,30,17,17,17,17},
    capital_enye{13,22,17,25,21,19,17}, acute_a{2,4,14,1,15,17,15},
    acute_e{2,4,14,17,31,16,14}, acute_i{2,4,12,4,4,4,14}, inverted_question{4,0,4,8,16,17,14},
    left_arrow{0,4,8,31,8,4,0}, right_arrow{0,4,2,31,2,4,0},
    up_arrow{0,4,14,21,4,4,0}, down_arrow{0,4,4,21,14,4,0};

const Glyph& glyph(unsigned ch) noexcept {
    if (ch >= 'A' && ch <= 'Z') {
        return uppercase[ch - 'A'];
    }
    if (ch >= 'a' && ch <= 'z') {
        return lowercase[ch - 'a'];
    }
    if (ch >= '0' && ch <= '9') {
        return digits[ch - '0'];
    }
    switch (ch) {
    case ' ': return blank;
    case ':': return colon;
    case ',': return comma;
    case '.': return dot;
    case '*': return star;
    case '#': { static constexpr Glyph hash{10,31,10,10,31,10,0}; return hash; }
    case '+': { static constexpr Glyph plus{0,4,4,31,4,4,0}; return plus; }
    case 0x60: { static constexpr Glyph grave{8,4,0,0,0,0,0}; return grave; }
    case '/': return slash;
    case '\\': return backslash;
    case '_': return underscore;
    case '<': return less;
    case '(': return left_paren;
    case ')': return right_paren;
    case '|': return bar;
    case '-': return dash;
    case '%': return percent;
    case '>': return greater;
    case 39: return quote;
    case 0x00bf: return inverted_question;
    case 0x00e9: return acute_e;
    case 0x00ed: return acute_i;
    case 0x00e1: return acute_a;
    case 0x00f3: { static constexpr Glyph g{2,4,14,17,17,17,14}; return g; }
    case 0x00fa: { static constexpr Glyph g{2,4,17,17,17,19,13}; return g; }
    case 0x00fc: { static constexpr Glyph g{0,10,17,17,17,19,13}; return g; }
    case 0x00c1: { static constexpr Glyph g{2,4,14,17,31,17,17}; return g; }
    case 0x00c9: { static constexpr Glyph g{2,4,31,16,30,16,31}; return g; }
    case 0x00cd: { static constexpr Glyph g{2,4,14,4,4,4,14}; return g; }
    case 0x00d3: { static constexpr Glyph g{2,4,14,17,17,17,14}; return g; }
    case 0x00da: { static constexpr Glyph g{2,4,17,17,17,17,14}; return g; }
    case 0x00dc: { static constexpr Glyph g{10,0,17,17,17,17,14}; return g; }
    case '"': { static constexpr Glyph g{10,10,0,0,0,0,0}; return g; }
    case '=': { static constexpr Glyph g{0,0,31,0,31,0,0}; return g; }
    case ';': { static constexpr Glyph g{0,0,4,0,4,4,8}; return g; }
    case '[': { static constexpr Glyph g{14,8,8,8,8,8,14}; return g; }
    case ']': { static constexpr Glyph g{14,2,2,2,2,2,14}; return g; }
    case '{': { static constexpr Glyph g{6,4,4,8,4,4,6}; return g; }
    case '}': { static constexpr Glyph g{12,4,4,2,4,4,12}; return g; }
    case '!': { static constexpr Glyph g{4,4,4,4,4,0,4}; return g; }
    case 0x00f1: return enye;
    case 0x00d1: return capital_enye;
    case 0x2190: return left_arrow;
    case 0x2191: return up_arrow;
    case 0x2192: return right_arrow;
    case 0x2193: return down_arrow;
    default: return question;
    }
}

unsigned next_character(const char*& text) noexcept {
    const auto first = static_cast<unsigned char>(*text++);
    if (first < 0x80) {
        return first;
    }
    if (first < 0xc2 || first > 0xf4) {
        return '?';
    }
    const int tails = first < 0xe0 ? 1 : (first < 0xf0 ? 2 : 3);
    unsigned value = first & (0x7f >> (tails + 1));
    for (int i = 0; i < tails; ++i) {
        const auto next = static_cast<unsigned char>(*text);
        if ((next & 0xc0) != 0x80) {
            return '?';
        }
        ++text;
        value = (value << 6) | (next & 0x3f);
    }
    return value;
}

void draw_glyph(const Row& row, int x, int top, int scale, unsigned ch, Color color) noexcept {
    const int glyph_y = (row.y - top) / scale;
    const unsigned bits = glyph(ch)[glyph_y];
    for (int col = 0; col < 5; ++col) {
        if (bits & (16u >> col)) {
            row.fill(x + col * scale, row.y, scale, 1, color);
        }
    }
}

void text(const Row& row, int x, int top, const char* value, Color color, int scale = 1,
          bool centered = false) noexcept {
    if (row.y < top || row.y >= top + 7 * scale || !value) {
        return;
    }
    if (centered) {
        int count = 0;
        for (const char* scan = value; *scan; ++count) {
            next_character(scan);
        }
        x -= (count * 6 - 1) * scale / 2;
    }
    for (; *value && x < screen_width; x += 6 * scale) {
        draw_glyph(row, x, top, scale, next_character(value), color);
    }
}

// Enlarge the reading surface vertically, without changing its monospace
// advance or scaling the surrounding controls. No extra font table or buffer.
void reading_glyph(const Row& row, int x, int top, unsigned ch, Color color,
                   ReadingFont font) noexcept {
    const int height = reading_height(font);
    if (row.y < top || row.y >= top + height) return;
    const int glyph_y = (2 * (row.y - top) + 1) * 7 / (2 * height);
    const unsigned bits = glyph(ch)[glyph_y];
    for (int col = 0; col < 5; ++col)
        if (bits & (16u >> col)) row.fill(x + col, row.y, 1, 1, color);
}

void reading_text(const Row& row, int x, int top, const char* value, Color color,
                  ReadingFont font) noexcept {
    if (row.y < top || row.y >= top + reading_height(font)) return;
    for (; *value && x + 5 <= screen_width; x += 6)
        reading_glyph(row, x, top, next_character(value), color, font);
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
    if (percent >= 0) std::snprintf(digits, sizeof digits, "%u", static_cast<unsigned>(percent));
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

void key_hint(const Row& row, int x, const char* cap, const char* label,
              Color key_ink, Color label_ink,
              int top = 122, int label_gap = 4) noexcept;

void key_hint(const Row& row, int x, const char* cap, const char* label) noexcept {
    key_hint(row, x, cap, label, row.highlight, row.theme.text);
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

constexpr unsigned small_glyph(char ch) noexcept {
    switch (ch) {
    case 'C': return 0b111100100100111;
    case 'E': return 0b111100110100111;
    case 'A': return 0b010101111101101;
    case 't': return 0b010111010010011;
    case 'r': return 0b000000110101100;
    case 'l': return 0b110010010010111;
    case 'y': return 0b000101101011110;
    case 'u': return 0b000000101101011;
    case 'd': return 0b001001011101011;
    case 'a': return 0b000110001111111;
    case 's': return 0b000111110001110;
    case 'c': return 0b000000111100111;
    case 'p': return 0b000110101110100;
    case 'g': return 0b000011101011110;
    default: return 0;
    }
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

unsigned compact_glyph(unsigned ch) noexcept {
    // Additional 3x5 glyphs for descriptions; the original lock hints are unchanged.
    switch (ch) {
    case '-': return 0b000000111000000;
    case '4': return 0b101101111001001;
    case '5': return 0b111100111001111;
    case '9': return 0b111101111001111;
    case '8': return 0b111101111101111;
    case '7': return 0b111001010010010;
    case '6': return 0b111100111101111;
    case '0': return 0b111101101101111;
    case ':': return 0b000010000010000;
    case '.': return 0b000000000000010;
    case 'K': return 0b101110100110101;
    case 'B': return 0b110101110101110;
    case 'G': return 0b111100101101111;
    case 'H': return 0b101101111101101;
    case 'I': return 0b111010010010111;
    case 'L': return 0b100100100100111;
    case 'M': return 0b101111111101101;
    case 'N': return 0b101111111111101;
    case 'O': return 0b111101101101111;
    case 'P': return 0b110101110100100;
    case 'R': return 0b110101110101101;
    case 'S': return 0b111100111001111;
    case 'T': return 0b111010010010010;
    case 'V': return 0b101101101101010;
    case 'D': return 0b110101101101110;
    case 'F': return 0b111100110100100;
    case '1': return 0b010110010010111;
    case '2': return 0b111001111100111;
    case '3': return 0b111001111001111;
    case 'b': return 0b100110101101110;
    case 'e': return 0b000111110100111;
    case 'f': return 0b011010111010010;
    case 'h': return 0b100110101101101;
    case 'i': return 0b010000110010111;
    case 'j': return 0b001000001101111;
    case 'm': return 0b000111111101101;
    case 'n': return 0b000110101101101;
    case 'o': return 0b000111101101111;
    case 'q': return 0b000011101011001;
    case 'v': return 0b000101101101010;
    case 'x': return 0b000101010101101;
    case 'z': return 0b000111010100111;
    case '+': return 0b000010111010000;
    case '^': return 0b010111010010000;
    case '/': return 0b001001010100100;
    case 'U': return 0b101101101101111;
    case '`': return 0b100010000000000;
    case 0x00f3: return 0b001010111101111;
    default: return ch < 128 ? small_glyph(static_cast<char>(ch)) : 0;
    }
}

void description(const Row& row, int x, int top, const char* label, Color ink) noexcept {
    if (row.y < top || row.y >= top + 5) return;
    const int shift = (4 - (row.y - top)) * 3;
    while (*label) {
        const auto bits = compact_glyph(next_character(label)) >> shift;
        for (int col = 0; col < 3; ++col) {
            if (bits & (4u >> col)) row.fill(x + col, row.y, 1, 1, ink);
        }
        x += 4;
    }
}

void outline(const Row& row, lock_layout::Bounds b, Color ink) noexcept {
    if (row.y < b.top || row.y >= b.bottom) return;
    const int d = std::min(row.y - b.top, b.bottom - 1 - row.y);
    if (d == 0) {
        row.fill(b.left + 2, row.y, b.right - b.left - 4, 1, ink);
    } else {
        const int inset = d == 1 ? 1 : 0;
        row.fill(b.left + inset, row.y, 1, 1, ink);
        row.fill(b.right - 1 - inset, row.y, 1, 1, ink);
    }
}

// The launcher is the reference: the same outline, baseline and glyphs on every screen.
void key_hint(const Row& row, int x, const char* cap, const char* label,
              Color key_ink, Color label_ink, int top, int label_gap) noexcept {
    const auto width = 5 + 4 * static_cast<int>(std::strlen(cap));
    outline(row, {x, top, x + width, top + 9}, key_ink);
    description(row, x + 3, top + 2, cap, key_ink);
    description(row, x + width + label_gap, top + 2, label, label_ink);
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
    default: return;
    }
    // A longer future label must be shortened rather than covering status or title.
    if (std::strlen(label) * 6 > width - 8) return;
    const int d = std::min(row.y - badge.top, badge.bottom - 1 - row.y);
    const int inset = d == 0 ? 2 : d == 1 ? 1 : 0;
    const auto tint = scale_ink(row.highlight, 21);
    row.fill(badge.left + inset, row.y, width - 2*inset, 1, tint);
    outline(row, badge, row.highlight);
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

struct TerminalColors {
    Color prompt, text_color, result, failure, art;
    bool original_error, original_text;
};

constexpr TerminalColors terminal_colors(const Row &row, const Appearance &appearance) noexcept {
    const auto get = [&](Tone role) {
        const auto color = tone_rgb(appearance, role);
        return rgb((color >> 16) & 255, (color >> 8) & 255, color & 255);
    };
    const auto inherited = [&](Tone role) { return appearance.source(role) == 0; };
    const bool native_surface = &row.theme == &basalt_dark;
    return {row.custom_accent || inherited(Tone::prompt) || !native_surface ? row.highlight : get(Tone::prompt),
            inherited(Tone::text) || !native_surface ? row.theme.text : get(Tone::text),
            inherited(Tone::result) || !native_surface ? row.theme.text : get(Tone::result),
            !native_surface ? row.theme.danger : get(Tone::error), get(Tone::art),
            appearance.source(Tone::error) == 0,
            appearance.source(Tone::text) == 0 && appearance.source(Tone::result) == 0 &&
            appearance.source(Tone::prompt) == 0};
}

void teide_welcome(const Row& row, const UiState& state) noexcept {
    static constexpr std::string_view art[] = {
        "  .      __       *",
        "     .--(__)--.     .",
        " *    " "\x60" "------'    _",
        R"(             /\    (_))",
        R"(            /##\)",
        R"(    .    __/####\_   .)",
        R"(        /#/\#####\_)",
        R"(     __/#/  \###+++#\)",
        R"(  __/###/    \#+::::#\)",
        R"(_/_____/______\_______\_)",
    };
    static constexpr int art_x = 6, art_y = 19, pitch = 6, line_height = 8, divider_x = 152;
    static_assert([] {
        for (auto line : art)
            if (art_x + static_cast<int>(line.size()) * pitch > divider_x) return false;
        return art_y + static_cast<int>(std::size(art)) * line_height <
               terminal_layout::prompt_top(ShellOutput::welcome);
    }());
    // Only the original volcanic orange changes. Keep the sky and system labels neutral.
    constexpr auto sky = rgb(83, 118, 140), stars = rgb(120, 148, 163);
    constexpr auto divider = rgb(45, 41, 36), title = rgb(255, 243, 230);
    constexpr auto labels = rgb(145, 168, 181);
    const bool original = !row.custom_accent && &row.theme == &basalt_dark;
    const auto accent = original ? welcome_ink : row.highlight;
    const auto lava = original ? rgb(199, 108, 41) : scale_ink(accent, 80);
    const auto glow = original ? rgb(255, 175, 85) : accent;
    const auto shade = original ? rgb(186, 85, 28) : scale_ink(accent, 60);
    const auto rule = original ? rgb(96, 66, 34) : scale_ink(accent, 48);
    constexpr int panel_x = 157;
    if (row.y >= art_y && row.y < art_y + line_height * static_cast<int>(std::size(art))) {
        const auto line = (row.y - art_y) / line_height;
        const int top = art_y + line_height * line;
        if (row.y < top + 7) {
            for (std::size_t column = 0; column < art[line].size(); ++column) {
                const auto ch = art[line][column];
                if (ch == ' ') continue;
                auto ink = accent;
                if (ch == '*') ink = stars;
                else if (line < 3 || ch == '.' || (line == 3 && column > 16)) ink = sky;
                else if (ch == '#') ink = lava;
                else if (ch == '+') ink = glow;
                else if (ch == ':') ink = shade;
                draw_glyph(row, art_x + pitch * static_cast<int>(column), top, 1, ch, ink);
            }
        }
    }

    // Compact 4-by-5 letterforms leave space for the 13-column device label.
    static constexpr unsigned logo[][5] = {
        {14,9,14,9,14}, {6,9,15,9,9}, {7,8,6,1,14}, {6,9,15,9,9},
        {8,8,8,8,15}, {15,6,6,6,6}, {6,9,9,9,6}, {7,8,6,1,14}
    };
    constexpr int logo_top = 25;
    static_assert(panel_x + 10 * static_cast<int>(std::size(logo)) <= screen_width);
    static_assert(panel_x + pitch * 13 <= screen_width);
    if (row.y >= logo_top && row.y < logo_top + 10) {
        const auto letter_row = (row.y - logo_top) / 2;
        for (std::size_t i = 0; i < std::size(logo); ++i) {
            for (int bit = 0; bit < 4; ++bit) {
                if (logo[i][letter_row] & (8u >> bit)) {
                    row.fill(panel_x + 10 * static_cast<int>(i) + 2 * bit, row.y, 2, 1, i < 6 ? title : accent);
                }
            }
        }
    }
    row.fill(divider_x, 22, 1, 74, divider);
    row.fill(panel_x, 42, 78, 1, rule);
    row.fill(6, 105, 229, 1, divider);
    text(row, panel_x, 50, "CARDPUTER ADV", rgb(239, 226, 212));
    text(row, panel_x, 63, "ESP32-S3", rgb(183, 190, 196));
    text(row, panel_x, 79, "WI-FI    --", labels);
    text(row, panel_x, 90, state.welcome_sd_mounted ? "MICROSD    SI" : "MICROSD  --", labels);
}

void peren_welcome(const Row& row, TerminalColors colors) noexcept {
    static constexpr const char* peren[] = {
        R"(        _______)",
        R"(       (O)___(O))",
        R"( \|/    \_v_/    \|/)",
        R"(  *-----/   \-----*)",
        R"(       (     ))",
        R"(  *----/     \----*)",
        R"( /|\   \_____/   /|\    ____)",
        R"(          \  \        /  __ \)",
        R"(           \  \______/  (  )/)",
        R"(            \__________/ \_/)",
    };
    const auto draw = [&](const auto& lines) {
        const int top = 55 - 4 * static_cast<int>(std::size(lines));
        if (row.y < top) return;
        const auto line = static_cast<unsigned>(row.y - top) / 8;
        if (line < std::size(lines))
            text(row, 33, top + 8 * static_cast<int>(line), lines[line], colors.art);
    };
    draw(peren);
    text(row, 185, 97, "BasaltOS", colors.text_color);
}

void scrollback_view(const Row& row, const Shell& session, TerminalColors colors,
                     ReadingFont font) noexcept {
    const bool large = font == ReadingFont::large;
    const int top = large ? 28 : 33, pitch = large ? 11 : 9;
    static_assert(28 + (Shell::output_rows(ReadingFont::large) - 1) * 11 + 10 <=
                  terminal_layout::large_output_prompt_top - 2);
    const int first = session.scrollback_first(font), end = session.scrollback_end();
    if (row.y >= 19 && row.y < 26) {
        char label[32]{};
        std::snprintf(label, sizeof label, "Historial %d-%d/%d",
                      first + 1, end, session.scrollback_size());
        text(row, 8, 19, label, colors.prompt);
    }
    const int index = row.y < top ? end : first + (row.y - top) / pitch;
    if (index >= end) return;
    if (const auto* line = session.scrollback_line(index)) {
        const auto color = line->ink == Shell::HistoryInk::command ? colors.prompt :
                           line->ink == Shell::HistoryInk::error ? (colors.original_error ? row.theme.danger : colors.failure) : colors.result;
        reading_text(row, 8, top + (index - first) * pitch, line->value.data(), color, font);
    }
}

void completion_view(const Row& row, const Shell& session, TerminalColors colors,
                     ReadingFont font) noexcept {
    constexpr int top = 38, pitch = 14, max_columns = 35;
    static_assert(top + (Shell::suggestion_limit - 1) * pitch + 9 <
                  terminal_layout::suggestion_prompt_top);
    if (row.y >= 19 && row.y < 26) {
        char label[32]{};
        std::snprintf(label, sizeof label, "Sugerencias %d/%d%s",
                      session.suggestion_selected() + 1, session.suggestion_count(),
                      session.more_suggestions() ? "+" : "");
        text(row, 8, 19, label, colors.prompt);
        if (session.has_suggestion_prefix()) text(row, 157, 19, "Tab: prefijo", row.theme.neutral_text);
    }
    if (row.y < top - 1) return;
    const int index = (row.y - (top - 1)) / pitch;
    if (index >= session.suggestion_count()) return;
    const int y = top + index * pitch;
    const bool selected = index == session.suggestion_selected();
    if (selected) {
        row.fill(6, y - 1, 228, font == ReadingFont::large ? 11 : 9, row.theme.selection);
        reading_text(row, 10, y, ">", colors.prompt, font);
    }
    const auto *candidate = session.suggestion(index);
    const auto count = std::strlen(candidate);
    if (count > max_columns) {
        reading_text(row, 20, y, "<", row.theme.neutral_text, font);
        candidate += count - (max_columns - 1);
    }
    reading_text(row, count > max_columns ? 26 : 20, y, candidate, colors.text_color, font);
}

void history_search_view(const Row& row, const Shell& session, TerminalColors colors,
                         ReadingFont font) noexcept {
    text(row, 8, 24, "Buscar en historial", colors.prompt);
    const char *query = session.history_query();
    reading_text(row, 8, 42, "?", colors.prompt, font);
    reading_text(row, 20, 42, query, colors.text_color, font);
    if (*session.history_match()) {
        text(row, 8, 68, "Coincidencia", row.theme.neutral_text);
        const auto candidate = std::string_view(session.history_match());
        if (row.y >= 82 && row.y < 82 + reading_height(font)) {
            for (std::size_t i = 0; i < std::min(candidate.size(), std::size_t{36}); ++i)
                reading_glyph(row, 8 + 6 * static_cast<int>(i), 82, candidate[i], colors.text_color, font);
            if (candidate.size() > 36) reading_text(row, 229, 82, ">", colors.prompt, font);
        }
    } else {
        text(row, 8, 68, "Sin coincidencias", row.theme.neutral_text);
    }
}

void command_palette_view(const Row& row, const Shell& session, TerminalColors colors,
                          bool cursor, bool physical) noexcept {
    constexpr int top = terminal_layout::palette_prompt_top;
    text(row, 8, 19, "Buscar comandos", colors.prompt);
    if (row.y >= 19 && row.y < 26) {
        char label[15]{};
        std::snprintf(label, sizeof label, "%d/%d",
                      session.palette_count() ? session.palette_selected() + 1 : 0, session.palette_count());
        text(row, 195, 19, label, row.theme.neutral_text);
    }
    outline(row, {6, 30, 234, 45}, colors.prompt);
    text(row, 10, top, "/", colors.prompt);
    text(row, 22, top, session.palette_query(), colors.text_color);
    if (cursor) row.fill(22 + 6 * static_cast<int>(std::strlen(session.palette_query())), top, 5, 8, colors.prompt);
    row.fill(4, 119, 232, 1, colors.text_color);
    if (row.y >= 122 && row.y < 133) {
        key_hint(row, 8, physical ? "FN+^v" : "^v", "Mover", colors.prompt, colors.text_color);
        key_hint(row, 87, "ENTER", "Poner", colors.prompt, colors.text_color);
        key_hint(row, 170, physical ? "FN+`" : "ESC", "Salir", colors.prompt, colors.text_color);
    }
    if (!session.palette_count()) {
        text(row, 8, 58, "Sin coincidencias", row.theme.neutral_text);
        return;
    }
    const int first = std::max(0, session.palette_selected() - Shell::palette_rows + 1);
    constexpr int list_top = 49, pitch = 9;
    if (row.y >= list_top && row.y < list_top + Shell::palette_rows * pitch) {
        const int slot = (row.y - list_top) / pitch;
        const int index = first + slot;
        const int y = list_top + 1 + slot * pitch;
        const auto hit = session.palette_hit(index);
        if (!hit.name) return;
        if (index == session.palette_selected()) {
            row.fill(6, y - 1, 228, pitch, row.theme.selection);
            text(row, 9, y, ">", colors.prompt);
        }
        text(row, 20, y, hit.name, colors.text_color);
        if (hit.alternate) text(row, 129, y, hit.alternate, row.theme.neutral_text);
    }
    if (row.y >= 96 && row.y < 115) {
        const auto hit = session.palette_hit(session.palette_selected());
        if (!hit.name) return;
        text(row, 8, 96, hit.summary, row.theme.neutral_text);
        if (row.y >= 107 && row.y < 114) {
            char usage[38]{};
            const auto written = std::snprintf(usage, sizeof usage, "%s%s", hit.name, hit.example ? hit.example : hit.arguments);
            if (written >= static_cast<int>(sizeof usage)) std::memcpy(usage + 34, "...", 3);
            text(row, 8, 107, usage, colors.prompt);
        }
    }
}

void terminal_screen(const Row& row, const Shell& session, const UiState& state) noexcept {
    const auto &appearance = state.appearance ? *state.appearance : session.appearance();
    const auto colors = terminal_colors(row, appearance);
    const auto art = appearance.welcome == WelcomeChoice::initial ? state.welcome_art :
                     appearance.welcome == WelcomeChoice::peren ? WelcomeArt::peren : WelcomeArt::teide;
    const auto font = state.reading_font;
    const bool large = font == ReadingFont::large;
    const int height = reading_height(font);
    constexpr int large_echo_top = 27, large_lines_top = 39, large_pitch = 11;
    constexpr auto big = ReadingFont::large;
    static_assert(large_echo_top + reading_height(big) < large_lines_top);
    static_assert(large_lines_top + (Shell::rows - 1) * large_pitch + reading_height(big)
                  <= terminal_layout::large_output_prompt_top - 2);
    static_assert(terminal_layout::large_welcome_prompt_top + reading_height(big) + 1
                  < terminal_layout::footer_top);
    const bool physical = state.physical_keyboard;
    if (session.palette_active()) {
        launcher_header(row, !physical, colors.prompt, colors.text_color);
        if (row.y >= 14) command_palette_view(row, session, colors, state.cursor, physical);
        return;
    }
    const bool history = session.history_search_active();
    const bool completing = session.suggestion_count() != 0;
    const bool teide_start = !history && !completing && session.output() == ShellOutput::welcome &&
                             art == WelcomeArt::teide;
    if (teide_start) row.fill(0, row.y, screen_width, 1, row.y < 107 ? 0 : row.theme.background); // Keep the illustrated Teide surface dark.
    else launcher_header(row, !physical, colors.prompt, colors.text_color);
    if (row.y < 14) return;
    if (row.y >= terminal_layout::footer_top) {
        row.fill(4, terminal_layout::footer_top, 232, 1, colors.text_color);
        const auto key = [&](int x, const char* cap, const char* label) {
            key_hint(row, x, cap, label, colors.prompt, colors.text_color);
        };
        const auto back = physical ? "Fn+`" : "ESC";
        if (history) {
            key(8, physical ? "Fn+R" : "Ctrl+R", "Buscar");
            key(87, "ENTER", "Aceptar");
            key(170, back, "Cancelar");
            return;
        }
        if (completing) {
            key(8, "Tab", "Completar");
            key(73, physical ? "Fn+^v" : "^v", "Mover");
            key(132, "ENTER", "OK");
            key(181, back, "Cancelar");
            return;
        }
        if (session.viewing_output()) {
            key(8, physical ? "Fn+4/5" : "PgUp/Dn", "Historial");
            key(114, physical ? "Fn+6" : "End", "Final");
            return;
        }
        key(8, physical ? "Fn+1" : "F1", "Ayuda");
        key(63, physical ? "Fn+2" : "F2", "Buscar");
        key(120, physical ? "Fn+3" : "F3", "Limpiar");
        const bool cancels = session.searching() || session.paging() || session.ping_pending() ||
                             session.utility_pending() ||
                             session.ssh_active() || session.confirming_remove() ||
                             session.confirming_poweroff();
        key(181, back, cancels ? "Cancelar" : "Salir");
        return;
    }

    if (history) {
        history_search_view(row, session, colors, font);
        if (state.cursor) {
            const auto cursor = 20 + 6 * static_cast<int>(std::strlen(session.history_query()));
            row.fill(cursor, 42, 5, height + 1, colors.prompt);
        }
        return;
    }
    const auto output = session.output();
    if (completing) {
        completion_view(row, session, colors, font);
    } else if (session.viewing_output()) {
        scrollback_view(row, session, colors, font);
    } else if (output == ShellOutput::welcome || output == ShellOutput::mascot) {
        if (teide_start) teide_welcome(row, state);
        else peren_welcome(row, colors);
    } else if (output != ShellOutput::cleared) {
        text(row, 8, 19, "Basalt Shell", colors.text_color);
        text(row, 83, 19, "v0.1.0", row.theme.neutral_text);
        if (session.scrollback_size())
            text(row, 151, 19, physical ? "Fn+4 Historial" : "PgUp Historial", row.theme.neutral_text);
        if (!large) {
            text(row, 8, 27, "Escribe '", row.theme.neutral_text);
            text(row, 62, 27, "help", colors.prompt);
            text(row, 86, 27, "' para ver los comandos.", row.theme.neutral_text);
        }
    }
    const auto prompt = [&](int y, std::string_view value) {
        reading_text(row, 8, y, "bs>", colors.prompt, font);
        if (row.y < y || row.y >= y + height) return;
        const auto visible = value.substr(0, Shell::visible_input);
        for (std::size_t i = 0; i < visible.size(); ++i)
            reading_glyph(row, 32 + 6 * static_cast<int>(i), y, visible[i], colors.text_color, font);
        if (value.size() > visible.size()) reading_glyph(row, 230, y, '>', colors.prompt, font);
    };
    if (!completing && !session.viewing_output() && output != ShellOutput::mascot && *session.submitted())
        prompt(large ? large_echo_top : 37, session.submitted());
    switch (completing || session.viewing_output() ? ShellOutput::cleared : output) {
    case ShellOutput::help:
    case ShellOutput::commands:
    case ShellOutput::error:
    case ShellOutput::text:
    case ShellOutput::listing: {
        static_assert(25 + 6 * Card::name_limit <= screen_width);
        int y = large ? large_lines_top : 47;
        for (const auto& line : session.lines()) {
            constexpr int x = 10;
            if (line.icon == Shell::Icon::none) {
                reading_text(row, x, y, line.value.data(), output == ShellOutput::error ? colors.failure : colors.result, font);
            } else {
                if (line.icon == Shell::Icon::directory) {
                    row.fill(x, y, 4, 2, colors.text_color);
                    row.box(x, y + 1, 10, 6, colors.text_color);
                } else {
                    row.box(x, y - 1, 7, 9, colors.text_color);
                    row.fill(x + 2, y + 2, 3, 1, colors.text_color);
                    row.fill(x + 2, y + 4, 3, 1, colors.text_color);
                }
                reading_text(row, x + 15, y, line.value.data(), colors.result, font);
            }
            y += large ? large_pitch : 9;
        }
        break;
    }
    case ShellOutput::unknown:
        reading_text(row, 8, 61, "Comando desconocido. Prueba 'help'.", colors.original_error ? row.theme.neutral_text : colors.failure, font);
        break;
    default: break;
    }
    const int top = terminal_layout::prompt_top(session, font);
    if (row.y < top || row.y >= top + height + 1) return;
    // Keep at least 18 input columns on the Cardputer, even inside deep paths.
    constexpr int path_columns = 14, glyph_width = 6, right_marker = 230;
    const char* path = session.cwd();
    const char* scan = path;
    int count = 0;
    while (*scan) {
        next_character(scan);
        ++count;
    }
    const bool shortened = count > path_columns;
    if (shortened) {
        for (int skip = count - (path_columns - 3); skip > 0; --skip)
            next_character(path);
        count = path_columns;
    }

    reading_text(row, 8, top, shortened ? "bs:..." : "bs:", colors.prompt, font);
    reading_text(row, shortened ? 44 : 26, top, path, colors.prompt, font);
    const int separator = 26 + glyph_width * count;
    const int input_x = separator + 2 * glyph_width;
    const int columns = (right_marker - input_x) / glyph_width;
    const int first = std::clamp(session.first_visible(), std::max(0, session.cursor() - columns),
                                 std::min(session.cursor(), std::max(0, session.length() - columns)));
    reading_text(row, separator, top, ">", colors.prompt, font);
    if (first) reading_text(row, separator + glyph_width, top, "<", colors.prompt, font);
    if (row.y < top + height) {
        const auto visible = std::string_view(session.input() + first).substr(0, columns);
        for (std::size_t i = 0; i < visible.size(); ++i)
            reading_glyph(row, input_x + glyph_width * static_cast<int>(i), top, visible[i], colors.text_color, font);
        if (session.length() - first > columns) reading_text(row, right_marker, top, ">", colors.prompt, font);
    }
    if (!state.cursor) return;
    const int cursor_x = input_x + glyph_width * (session.cursor() - first);
    if (session.cursor() == session.length()) row.fill(cursor_x, top, 5, height + 1, colors.prompt);
    else row.fill(cursor_x, top + height, 5, 1, colors.prompt);
}

void editor_screen(const Row& row, const UiState& state) noexcept {
    static constexpr Appearance original{};
    const auto colors = terminal_colors(row, state.appearance ? *state.appearance : original);
    launcher_header(row, state.menu_demo_status, colors.prompt, colors.text_color);
    const auto *editor = state.editor;
    if (!editor) return;
    const auto *last = std::strrchr(editor->path(), '/');
    text(row, 8, 21, last ? last + 1 : editor->path(), colors.text_color);
    if (editor->dirty()) text(row, 225, 21, "*", colors.prompt);
    row.fill(4, 31, 232, 1, row.theme.border);

    using Mode = TextEditor::Mode;
    if (editor->mode() == Mode::help) {
        const char *card[] = {"Fn+1 Ayuda  Fn+2 Guardar", "Fn+F Buscar  Fn+N Siguiente",
            "Fn+H Reemplazar  Fn+G Ir a linea", "Fn+C Copia X Corta V Pega",
            "Fn+Z Deshace Y Rehace", "Fn+Espacio / Fn+Mayus+flechas",
            "Fn+A/E/I/O/U/J/K: \xc3\xa1\xc3\xa9\xc3\xad\xc3\xb3\xc3\xba\xc3\xb1\xc3\xbc"};
        const char *host[] = {"F1 Ayuda  F2 Guardar  Esc Volver", "Ctrl+F Busca  F3 Siguiente",
            "Ctrl+H Reemplazar  Ctrl+G Ir a linea", "Ctrl+C Copia X Corta V Pega",
            "Ctrl+Z Deshace Y Rehace", "Mayus+flechas para seleccionar",
            "Inicio/Fin  RePag/AvPag Navegan"};
        for (int i = 0; i < TextEditor::rows; ++i)
            text(row, 8, 39 + i * 10, state.physical_keyboard ? card[i] : host[i], i ? colors.text_color : colors.prompt);
    } else if (editor->ready() && (editor->mode() == Mode::edit || editor->mode() == Mode::confirm_exit)) {
        const int view_row = (row.y - 36) / 9;
        if (row.y >= 36 && view_row < TextEditor::rows) {
            const int y = 36 + view_row * 9;
            const int number = editor->first_line() + view_row;
            if (number <= editor->line_count()) {
                char id[12]{};
                std::snprintf(id, sizeof id, "%02d", number);
                text(row, 4, y, id, row.theme.muted);
            }
            row.fill(28, y, 1, 8, row.theme.border);
            TextEditor::Cells cells{};
            editor->cells(view_row, cells);
            for (int i = 0; i < TextEditor::columns; ++i) {
                const auto &cell = cells[i];
                const int x = 33 + i * 6;
                if (cell.selected) row.fill(x - 1, y - 1, 6, 9, row.theme.panel);
                if (cell.ch && row.y < y + 7) {
                    const auto ink = cell.ink == TextEditor::Ink::comment ? row.theme.subdued :
                        cell.ink == TextEditor::Ink::keyword ? (colors.original_text ? row.theme.emphasis : colors.prompt) : cell.ink == TextEditor::Ink::number ? row.theme.soft_text :
                        cell.ink == TextEditor::Ink::string ? (colors.original_text ? row.theme.syntax_string : colors.result) :
                        cell.ink == TextEditor::Ink::delimiter ? row.theme.muted : colors.text_color;
                    draw_glyph(row, x, y, 1, cell.ch, ink);
                }
            }
            if (editor->first_column() > 1) text(row, 233, y, "<", row.theme.muted);
            if (state.cursor && editor->cursor_row() == view_row)
                row.fill(33 + 6 * editor->cursor_col(), y + 7, 5, 1, colors.prompt);
        }
    } else if (editor->ready()) {
        const auto mode = editor->mode();
        if (mode == Mode::confirm_save) {
            text(row, 8, 42, "Confirmar guardado", colors.prompt);
        } else if (mode == Mode::confirm_all) {
            char count[28]{};
            std::snprintf(count, sizeof count, "%u coincidencias", editor->match_count());
            text(row, 8, 42, "Confirmar reemplazo global", colors.prompt);
            text(row, 8, 59, count, colors.text_color);
        } else if (mode == Mode::replace_choice) {
            text(row, 8, 42, "Reemplazar texto", colors.prompt);
            text(row, 8, 59, editor->pattern(), colors.text_color);
        } else {
            const char *title = mode == Mode::find ? "Buscar texto" :
                                mode == Mode::replace_find ? "Texto a reemplazar" :
                                mode == Mode::replace_text ? "Nuevo texto (vacio: borrar)" : "Ir a linea";
            text(row, 8, 42, title, colors.prompt);
            text(row, 8, 60, ">", colors.prompt);
            text(row, 20, 60, editor->input(), colors.text_color);
            if (state.cursor && row.y == 67) {
                int x = 20;
                for (auto scan = editor->input(); *scan; x += 6) next_character(scan);
                row.fill(x, 67, 5, 1, colors.prompt);
            }
        }
    }
    char position[36]{};
    if (editor->ready()) {
        std::snprintf(position, sizeof position, "Ln %d  Col %d", editor->line(), editor->column());
        text(row, 8, 101, position, row.theme.muted);
        text(row, 168, 101, editor->dirty() ? "Modificado" : editor->writable() ? "Sin cambios" : "Solo RAM",
             editor->dirty() ? colors.prompt : row.theme.muted);
    }
    if (editor->mode() != Mode::confirm_save && editor->mode() != Mode::confirm_exit)
        text(row, 8, 112, editor->status(),
             !editor->ready() ? colors.failure : editor->dirty() ? colors.prompt : colors.text_color);
    row.fill(4, 119, 232, 1, row.theme.border);
    const auto key = [&](int x, const char* cap, const char* label) {
        key_hint(row, x, cap, label, colors.prompt, colors.text_color);
    };
    const auto back = state.physical_keyboard ? "Fn+`" : "ESC";
    switch (editor->mode()) {
    case Mode::help:
        key(8, back, "Volver");
        break;
    case Mode::confirm_exit:
        key(8, back, "Descartar");
        key(125, "ENTER", "Continuar");
        break;
    case Mode::confirm_save:
    case Mode::confirm_all:
        key(8, "ENTER", editor->mode() == Mode::confirm_save ? "Guardar" : "Aplicar");
        key(125, back, "Cancelar");
        break;
    case Mode::replace_choice:
        key(8, "ENTER", "Uno");
        key(92, "A", "Todos");
        key(170, back, "Salir");
        break;
    case Mode::find:
    case Mode::replace_find:
    case Mode::replace_text:
    case Mode::go_to:
        key(8, "ENTER", "Aceptar");
        key(125, back, "Cancelar");
        break;
    default:
        key(8, state.physical_keyboard ? "Fn+1" : "F1", "Ayuda");
        key(87, state.physical_keyboard ? "Fn+2" : "F2", "Guardar");
        key(170, back, "Volver");
        break;
    }
}

void viewer_screen(const Row &row, const UiState &state) noexcept {
    // Both targets reuse a scanline; fully paint it before adding any glyphs.
    row.fill(0, row.y, screen_width, 1, row.theme.background);
    const auto *viewer = state.viewer;
    if (!viewer) return;
    static constexpr Appearance original{};
    const auto colors = terminal_colors(row, state.appearance ? *state.appearance : original);
    const auto divider = row.theme.viewer_divider;
    const auto secondary = row.theme.viewer_hint;
    const auto selected = row.theme.viewer_selection;

    text(row, 8, 6, "ver", colors.prompt);
    std::string_view name = viewer->path();
    const auto slash = name.rfind('/');
    if (slash != name.npos) name.remove_prefix(slash + 1);
    text(row, 32, 6, name.data(), colors.text_color);
    text(row, 8, 17, "SOLO LECTURA", secondary);
    row.fill(4, 27, 232, 1, divider);

    const auto font = viewer->font();
    const bool large = font == ReadingFont::large;
    const int pitch = large ? 12 : 8;
    static_assert(31 + (FileViewer::page_rows(ReadingFont::large) - 1) * 12 + 10 <= 105 - 4);
    static_assert(31 + (FileViewer::rows - 1) * 8 + 7 <= 105);
    for (int i = 0; i < viewer->visible_rows(); ++i) {
        const int y = 31 + i * pitch;
        if (viewer->marked(i)) {
            row.fill(4, y - 1, 232, large ? pitch - 1 : 9, selected);
            row.fill(4, y - 1, 2, large ? pitch - 1 : 9, colors.prompt);
        }
        reading_text(row, 8, y, viewer->row(i), viewer->marked(i) ? row.theme.soft_text : colors.text_color, font);
        if (viewer->clipped(i)) reading_text(row, 230, y, ">", colors.prompt, font);
    }

    row.fill(4, 105, 232, 1, divider);
    if (viewer->finding()) {
        row.fill(5, 106, 230, 14, selected);
        outline(row, {4, 105, 236, 120}, colors.prompt);
        reading_text(row, 10, 109, "/", colors.prompt, font);
        constexpr int input_left = 22;
        reading_text(row, input_left, 109, viewer->query(), colors.text_color, font);
        int caret = input_left;
        for (auto scan = viewer->query(); *scan; caret += 6) next_character(scan);
        row.fill(caret, font == ReadingFont::large ? 118 : 117, 5, 1, colors.prompt);
    } else if (*viewer->status()) {
        text(row, 8, 110, viewer->status(), viewer->error() == Card::Error::none ? secondary : colors.failure);
    } else if (viewer->size() != 0) {
        char position[48]{};
        const auto n = std::snprintf(position, sizeof position, "%llu/%llu B",
                                     static_cast<unsigned long long>(viewer->offset() + 1),
                                     static_cast<unsigned long long>(viewer->size()));
        if (n > 0) text(row, std::max(8, 232 - n * 6), 110, position, secondary);
    }

    row.fill(4, 120, 232, 1, divider);
    const auto key = [&](int x, const char* cap, const char* label) {
        key_hint(row, x, cap, label, colors.prompt, colors.text_color);
    };
    const auto back = state.physical_keyboard ? "Fn+`" : "ESC";
    if (viewer->finding() || viewer->searching()) {
        if (viewer->finding()) key(8, "ENTER", "Buscar");
        key(125, back, "Cancelar");
    } else {
        key(8, "/", "Buscar");
        key(75, "n", "Siguiente");
        key(155, back, "Salir");
    }
}

void net_diag_screen(const Row& row, const UiState& state) noexcept {
    row.fill(0, row.y, screen_width, 1, row.theme.background);
    const auto *snapshot = state.net_diagnostic;
    if (!snapshot) return;
    text(row, 8, 8, "BasaltOS / RED", row.theme.text);
    if (snapshot->simulated) text(row, 183, 8, "SIMULADO", row.highlight);
    row.fill(4, 20, 232, 1, row.highlight);
    text(row, 8, 27, "Diagnostico de red", row.highlight);
    if (state.net_help) {
        text(row, 8, 46, "Lee solo el estado local.", row.theme.text);
        text(row, 8, 62, "No envia paquetes.", row.theme.text);
        text(row, 8, 78, "IP, puerta y DNS configurados", row.theme.text);
        text(row, 8, 90, "no prueban acceso a Internet.", row.theme.text);
    } else {
        static constexpr const char *names[] = {"Wi-Fi", "IP", "Gateway", "DNS"};
        static constexpr const char *present[] = {"Conectado", "Asignada", "Configurado", "Configurado"};
        static constexpr const char *absent[] = {"Sin conexion", "Sin IP", "Sin gateway", "Sin DNS"};
        for (int i = 0; i < 4; ++i) {
            const int y = 44 + 17 * i;
            const auto v = snapshot->states[i];
            text(row, 12, y, names[i], row.theme.text);
            text(row, 106, y, v == NetState::present ? present[i] : v == NetState::absent ?
                absent[i] : v == NetState::error ? "Error de lectura" : "No disponible",
                v == NetState::present ? row.theme.text : v == NetState::error ? row.theme.danger : row.theme.soft_text);
            row.fill(8, y + 11, 224, 1, row.theme.border);
        }
    }
    if (state.wifi_from_red) {
        row.fill(8, 117, 224, 1, row.theme.text);
        key_hint(row, 10, "OK", "Repetir", row.highlight, row.theme.text, 122, 6);
        key_hint(row, 83, state.physical_keyboard ? "Fn+2" : "F2", "Wi-Fi", row.highlight, row.theme.text, 122, 6);
        key_hint(row, 179, state.physical_keyboard ? "Fn+`" : "ESC", "Volver", row.highlight, row.theme.text, 122, 6);
    } else {
        key_hint(row, 4, "ENTER", "Repetir");
        key_hint(row, 98, state.physical_keyboard ? "Fn+`" : "ESC", "Salir");
        key_hint(row, 172, state.physical_keyboard ? "Fn+1" : "F1", "Ayuda");
    }
}

void monitor_screen(const Row &row, const UiState &state) noexcept {
    row.fill(0, row.y, screen_width, 1, row.theme.background);
    const auto *monitor = state.monitor;
    if (!monitor) return;
    text(row, 8, 10, monitor->title(), row.highlight);
    static_assert(ResourceMonitor::pages == 2);
    text(row, 208, 10, monitor->page() == 0 ? "1/2" : "2/2", row.theme.muted);
    row.fill(4, 25, 232, 1, row.theme.border);
    for (int i = 0; i < ResourceMonitor::rows; ++i) {
        const int y = monitor_layout::row_top(i);
        text(row, 8, y, monitor->label(i), row.theme.muted);
        const auto *value = monitor->value(i);
        text(row, 102, y, value, std::strcmp(value, "No disponible") == 0 ? row.theme.subdued : row.theme.text);
    }
    row.fill(4, 117, 232, 1, row.theme.border);
    key_hint(row, 8, state.physical_keyboard ? "Fn+^v" : "^v", "Pagina");
    key_hint(row, 145, state.physical_keyboard ? "Fn+`" : "ESC", "Volver");
}

void files_screen(const Row& row, const UiState& state) noexcept {
    launcher_header(row, state.menu_demo_status);
    const auto *files = state.files;
    if (!files) return;
    text(row, 8, 19, "Archivos", row.highlight);
    text(row, 8, 30, files->path(), row.theme.text);
    if (files->error() != Card::Error::none) {
        using Error = Card::Error;
        const auto error = files->error();
        text(row, 8, 54, error == Error::missing ? "Sin tarjeta SD"
                       : error == Error::binary ? "Archivo no es texto legible"
                       : "No se puede leer esta ruta", row.theme.danger);
    } else if (files->reading()) {
        text(row, 8, 45, files->selected_name(), row.highlight);
        int y = 55;
        for (const auto& line : files->preview()) {
            text(row, 8, y, line.data(), row.theme.text);
            y += 11;
        }
    } else if (files->empty()) {
        text(row, 8, 54, "Directorio vacio", row.theme.neutral_text);
    } else {
        for (int i = 0; i < FileBrowser::rows; ++i) {
            const auto& line = files->lines()[i];
            if (!line.name[0]) break;
            const int y = 44 + i * 11;
            if (i == files->selected()) outline(row, {5, y - 2, 235, y + 9}, row.highlight);
            text(row, 10, y, line.directory ? "/" : " ", row.theme.neutral_text);
            text(row, 22, y, line.name.data(), row.theme.text);
        }
    }
    row.fill(4, 119, 232, 1, row.theme.text);
    key_hint(row, 8, "ENTER", "Abrir");
    key_hint(row, 87, "BACK", "Subir");
    key_hint(row, 170, state.physical_keyboard ? "Fn+`" : "ESC", "Volver");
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
        description(row, 80, top + 12, descriptions[category], row.theme.neutral_text);
        for (int dx : {0, 1}) {
            row.line(187 + dx, top + 6, 190 + dx, top + 9, row.theme.text);
            row.line(190 + dx, top + 9, 187 + dx, top + 12, row.theme.text);
        }
    }

    row.fill(8, 117, 224, 1, row.theme.text);
    key_hint(row, 13, "OK", "Abrir", highlight, row.theme.text, 122, 6);
    const int y = row.y - 124;
    if (y >= 0 && y < 4) {
        row.fill(93 - y, row.y, 1 + 2 * y, 1, highlight);
        row.fill(99 + y, row.y, 7 - 2 * y, 1, highlight);
    }
    description(row, 111, 124, "Navegar", row.theme.text);
    key_hint(row, 174, "ESC", "Bloquear", highlight, row.theme.text, 122, 7);
}

void app_icon(const Row &row, AppId id, int x, int y) noexcept {
    constexpr Color colors[] {rgb(89, 180, 246), rgb(107, 218, 173), rgb(194, 155, 250),
                             rgb(247, 151, 92), rgb(105, 206, 219), rgb(113, 199, 255)};
    const auto ink = colors[static_cast<unsigned>(id)];
    row.fill(x, y, 24, 24, rgb(19, 25, 34));
    outline(row, {x, y, x + 24, y + 24}, ink);
    switch (id) {
    case AppId::subnet:
        row.fill(x + 10, y + 5, 4, 4, ink);
        row.line(x + 11, y + 9, x + 11, y + 12, row.theme.text);
        row.line(x + 6, y + 12, x + 17, y + 12, row.theme.text);
        for (const int dx : {6, 11, 17}) {
            row.line(x + dx, y + 12, x + dx, y + 15, row.theme.text);
            row.fill(x + dx - 1, y + 15, 3, 3, ink);
        }
        break;
    case AppId::calculator:
        row.box(x + 6, y + 5, 12, 14, ink);
        row.fill(x + 8, y + 8, 8, 2, ink);
        for (int dy : {12, 15}) for (int dx : {8, 11, 14})
            row.fill(x + dx, y + dy, 2, 1, row.theme.text);
        break;
    case AppId::stopwatch:
        row.box(x + 6, y + 7, 12, 12, ink);
        row.fill(x + 10, y + 4, 4, 2, ink);
        row.line(x + 12, y + 9, x + 12, y + 13, row.theme.text);
        row.line(x + 12, y + 13, x + 15, y + 15, row.theme.text);
        break;
    case AppId::converter:
        row.line(x + 5, y + 9, x + 18, y + 9, ink);
        row.line(x + 15, y + 6, x + 18, y + 9, row.theme.text);
        row.line(x + 18, y + 9, x + 15, y + 12, row.theme.text);
        row.line(x + 5, y + 15, x + 18, y + 15, ink);
        row.line(x + 8, y + 12, x + 5, y + 15, row.theme.text);
        row.line(x + 5, y + 15, x + 8, y + 18, row.theme.text);
        break;
    case AppId::monitor:
        row.fill(x + 6, y + 13, 3, 5, ink);
        row.fill(x + 10, y + 9, 3, 9, ink);
        row.fill(x + 14, y + 5, 3, 13, ink);
        row.fill(x + 4, y + 19, 16, 1, row.theme.text);
        break;
    case AppId::network:
        row.line(x + 5, y + 10, x + 9, y + 6, ink);
        row.line(x + 9, y + 6, x + 14, y + 6, ink);
        row.line(x + 14, y + 6, x + 18, y + 10, ink);
        row.line(x + 8, y + 13, x + 11, y + 10, ink);
        row.line(x + 11, y + 10, x + 15, y + 13, ink);
        row.fill(x + 11, y + 15, 2, 2, row.theme.text);
        break;
    }
}

void apps_footer(const Row &row, const UiState &state, const char *primary, const char *secondary) noexcept {
    const auto highlight = row.highlight;
    row.fill(8, 117, 224, 1, row.theme.text);
    if (primary) key_hint(row, 10, "OK", primary, highlight, row.theme.text, 122, 6);
    if (secondary) key_hint(row, 76, state.physical_keyboard ? "Fn+2" : "F2", secondary, highlight, row.theme.text, 122, 6);
    key_hint(row, 179, state.physical_keyboard ? "Fn+`" : "ESC", "Volver", highlight, row.theme.text, 122, 6);
}

void apps_screen(const Row &row, const UiState &state) noexcept {
    const auto highlight = row.highlight;
    launcher_header(row, state.menu_demo_status);
    static constexpr Apps fallback{};
    const auto &apps = state.apps ? *state.apps : fallback;
    text(row, 9, 19, apps.favorite_save_failed() ? "No se pudo guardar" : "Apps instaladas",
         apps.favorite_save_failed() ? row.theme.danger : row.theme.text);
    char count[32]{};
    std::snprintf(count, sizeof count, "%d/%d", apps.selection() + 1, Apps::count);
    text(row, 207, 19, count, row.theme.muted);
    for (int slot = 0; slot < Apps::columns * Apps::visible_rows; ++slot) {
        const int index = apps.first_row() * Apps::columns + slot;
        if (index >= Apps::count) break;
        const int x = 8 + (slot % Apps::columns) * 112;
        const int y = 33 + (slot / Apps::columns) * 40;
        const bool selected = index == apps.selection();
        const auto &app = apps.at(index);
        row.fill(x + 1, y + 1, 104, 35, selected && state.accent_index == 0 ? row.theme.selected_app_card : row.theme.app_card);
        outline(row, {x, y, x + 107, y + 37}, selected ? highlight : row.theme.border);
        app_icon(row, app.id, x + 6, y + 6);
        text(row, x + 34, y + 8, app.name, row.theme.text);
        description(row, x + 34, y + 22, app.category, row.theme.muted);
        if (apps.favorite(app.id)) text(row, x + 95, y + 22, "*", highlight);
    }
    if (Apps::rows > Apps::visible_rows) {
        constexpr int track = 77;
        constexpr int thumb = track * Apps::visible_rows / Apps::rows;
        row.fill(232, 33, 2, track, row.theme.border);
        row.fill(232, 33 + (track - thumb) * apps.first_row() / (Apps::rows - Apps::visible_rows),
                 2, thumb, highlight);
    }
    apps_footer(row, state, "Abrir", apps.favorite(apps.selected()) ? "Desmarcar" : "Favorito");
}

void draw_reset_confirmation(const Row &row, const UiState &state) noexcept {
    text(row, 120, 48, "Restablecer ajustes?", row.theme.text, 1, true);
    text(row, 120, 68, "Vuelven los valores de fabrica.", row.theme.muted, 1, true);
    text(row, 120, 84, "Conserva PIN, historial y microSD.", row.theme.muted, 1, true);
    key_hint(row, 8, "OK", "Restablecer", row.highlight, row.theme.text, 122);
    key_hint(row, 149, state.physical_keyboard ? "Fn+`" : "ESC", "Cancelar", row.highlight, row.theme.text, 122);
}

void recovery_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    text(row, 10, 21, "Recuperacion", row.theme.text, 2);
    row.fill(8, 117, 224, 1, row.theme.text);
    if (state.reset_settings_notice == ResetSettingsNotice::confirm) {
        draw_reset_confirmation(row, state);
        return;
    }
    const char *fault = "Diagnostico local";
    const char *detail = "Vuelve para seguir usando BasaltOS.";
    switch (state.recovery_fault) {
    case RecoveryFault::settings_invalid:
        fault = "Ajustes no validos";
        detail = "Usando ajustes de fabrica en RAM.";
        break;
    case RecoveryFault::settings_io:
        fault = "No se pudo leer Ajustes";
        detail = "Usando ajustes de fabrica en RAM.";
        break;
    case RecoveryFault::stopwatch:
        fault = "No se puede abrir Cronometro";
        detail = "Reloj del sistema no disponible.";
        break;
    case RecoveryFault::wifi:
        fault = "No se puede abrir Wi-Fi";
        detail = "No se pudo iniciar el escaneo.";
        break;
    case RecoveryFault::none: break;
    }
    if (state.reset_settings_notice == ResetSettingsNotice::restored &&
        (state.recovery_fault == RecoveryFault::settings_invalid || state.recovery_fault == RecoveryFault::settings_io)) {
        fault = "Ajustes restablecidos";
        detail = "Guardados en el dispositivo.";
    }
    text(row, 120, 48, fault, row.theme.text, 1, true);
    text(row, 120, 69, detail, row.theme.muted, 1, true);
    if (state.reset_settings_notice == ResetSettingsNotice::failed)
        text(row, 120, 91, "No se pudo guardar. Sin cambios.", row.theme.danger, 1, true);
    if (state.reset_settings_notice == ResetSettingsNotice::restored &&
        (state.recovery_fault == RecoveryFault::stopwatch || state.recovery_fault == RecoveryFault::wifi))
        text(row, 120, 91, "Ajustes restablecidos.", row.theme.muted, 1, true);
    key_hint(row, 8, "OK", "Diagnostico", row.highlight, row.theme.text, 122);
    if (state.recovery_can_reset)
        key_hint(row, 83, state.physical_keyboard ? "Fn+2" : "F2", "Restablecer", row.highlight, row.theme.text, 122);
    key_hint(row, 175, state.physical_keyboard ? "Fn+`" : "ESC", "Volver", row.highlight, row.theme.text, 122);
}

void settings_screen(const Row &row, const UiState &state, bool info) noexcept {
    const auto highlight = row.highlight;
    launcher_header(row, state.menu_demo_status);
    text(row, 10, 21, info ? "Sistema" : "Ajustes", row.theme.text, 2);
    row.fill(8, 117, 224, 1, row.theme.text);
    if (info) {
        if (state.reset_settings_notice == ResetSettingsNotice::confirm) {
            draw_reset_confirmation(row, state);
            return;
        }
        char version[24]{};
        const auto host = system_identity().version;
        if (state.firmware_version && *state.firmware_version) {
            std::snprintf(version, sizeof version, "%.20s", state.firmware_version);
        } else {
            std::snprintf(version, sizeof version, "%.*s", static_cast<int>(std::min<std::size_t>(20, host.size())), host.data());
        }
        const char *names[] = {"Firmware", "Dispositivo", "microSD"};
        const char *values[] = {version, state.menu_demo_status ? "Simulador" : "Cardputer ADV",
            state.settings_sd_available ? (state.menu_demo_status ? "Simulada" : "Solo lectura") : "Sin montar"};
        for (int i = 0; i < 3; ++i) {
            const int y = 46 + i * 19;
            text(row, 14, y, names[i], row.theme.text);
            text(row, 111, y, values[i], row.theme.muted);
            if (i < 2) row.fill(12, y + 12, 216, 1, row.theme.border);
        }
        const auto notice = state.reset_settings_notice;
        description(row, 14, 105, notice == ResetSettingsNotice::restored ? "Ajustes restablecidos" :
            notice == ResetSettingsNotice::failed ? "No se pudo guardar. Sin cambios." :
            "Memoria, microSD y bateria en vivo", notice == ResetSettingsNotice::failed ? row.theme.danger : row.theme.muted);
        key_hint(row, 8, "OK", "Diagnostico", highlight, row.theme.text, 122);
        key_hint(row, 83, state.physical_keyboard ? "Fn+2" : "F2", "Restablecer", highlight, row.theme.text, 122);
    } else {
        const int accent_id = std::clamp(state.accent_index, 0, system_accent_count - 1);
        const int selected = std::clamp(state.settings_selection, 0, settings_row_count - 1);
        char value[22]{};
        char color[22]{};
        std::snprintf(value, sizeof value, "< %d%% >", state.settings_brightness);
        std::snprintf(color, sizeof color, "< %s >", system_accent_names[accent_id]);
        const char *names[] = {"Brillo", "Color de acento", "Sistema", "Restaurar aspecto",
                               "Apagar pantalla", "Atenuar antes", "Repetir flechas", "Prueba de teclas",
                               "Orden de Apps", "Al desbloquear", "Bateria", "Terminal", "Seguridad"};
        char timeout[20]{};
        const int timeout_index = std::clamp(static_cast<int>(state.display_timeout), 0, display_timeout_count - 1);
        std::snprintf(timeout, sizeof timeout, "< %s >", display_timeout_labels[timeout_index]);
        char repeat[22]{};
        const int repeat_index = std::clamp(static_cast<int>(state.key_repeat), 0, key_repeat_count - 1);
        std::snprintf(repeat, sizeof repeat, "< %s >", key_repeat_labels[repeat_index]);
        constexpr const char *destinations[] = {"< Men\xc3\xba principal >", "< Terminal >", "< Apps >"};
        static_assert(std::size(destinations) == static_cast<int>(UnlockDestination::count));
        const int destination = std::clamp(static_cast<int>(state.unlock_destination), 0,
                                           static_cast<int>(std::size(destinations)) - 1);
        constexpr const char *orders[] = {"< Original >", "< A-Z >", "< Favoritas >"};
        static_assert(std::size(orders) == static_cast<int>(AppOrder::count));
        const int order = std::clamp(static_cast<int>(state.app_order), 0, static_cast<int>(AppOrder::count) - 1);
        const char *values[] = {value, color, ">", "OK", timeout,
                               !timeout_index ? "No aplica" : state.dim_before_off ? "< Si >" : "< No >",
                               repeat, ">", orders[order], destinations[destination], ">", ">", ">"};
        static_assert(std::size(names) == settings_row_count && std::size(values) == settings_row_count);
        constexpr int visible = 6;
        const int first = std::max(0, selected - visible + 1);
        for (int i = first; i < first + visible; ++i) {
            const int y = 36 + (i - first) * 12;
            const bool enabled = i != 5 || timeout_index;
            if (i == selected) outline(row, {8, y, 232, y + 12}, highlight);
            text(row, 15, y + 2, names[i], enabled ? row.theme.text : row.theme.subdued);
            const int value_x = i == static_cast<int>(SettingsRow::unlock_destination) ? 118 : 142;
            text(row, value_x, y + 2, values[i], i == selected && enabled ? highlight : row.theme.muted);
        }
        row.fill(235, 36, 1, 72, row.theme.border);
        row.fill(235, 36 + (first * 72) / settings_row_count, 1,
                 visible * 72 / settings_row_count, highlight);
        const auto status = state.settings_status;
        const char *notice = status == SettingsStatus::failed ? "No se pudo guardar" :
                             status == SettingsStatus::saved ? "Ajustes guardados" :
                             status == SettingsStatus::dirty ? "Cambios sin guardar" :
                             selected == 5 && !timeout_index ? "Elige un tiempo de apagado" :
                             selected == static_cast<int>(SettingsRow::unlock_destination) ? "Izq / der: pantalla tras el PIN" :
                             selected == static_cast<int>(SettingsRow::app_order) ? "Izq / der: ordenar las apps" :
                             selected == 2 || selected == 3 || selected >= 7 ? "OK para abrir o restaurar" : "Izq / der: cambiar";
        description(row, 13, 108, notice, status == SettingsStatus::failed ? row.theme.danger : row.theme.muted);
        key_hint(row, 8, state.physical_keyboard ? "Fn+^v" : "^v", "Mover", highlight, row.theme.text, 122);
        key_hint(row, 83, state.physical_keyboard ? "Fn+2" : "F2", "Guardar", highlight, row.theme.text, 122);
    }
    key_hint(row, 175, state.physical_keyboard ? "Fn+`" : "ESC", "Volver", highlight, row.theme.text, 122);
}

void battery_settings_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    text(row, 10, 21, "BATERIA", row.theme.text, 2);
    outline(row, {8, 41, 232, 60}, row.highlight);
    text(row, 15, 47, "Modo de ahorro", row.theme.text);
    const auto mode = state.battery_saver_pending;
    const int threshold = battery_threshold(mode);
    char automatic[18]{};
    if (threshold) std::snprintf(automatic, sizeof automatic, "Auto al %d%%", threshold);
    const char *label = threshold ? automatic : mode == BatterySaver::manual ? "Manual" : "Desactivado";
    text(row, 221 - static_cast<int>(std::strlen(label)) * 6, 47, label, row.highlight);
    if (threshold && state.battery_percent < 0)
        text(row, 15, 66, "Nivel de bateria no disponible", row.theme.muted);
    const bool enabled = mode != BatterySaver::off;
    text(row, 15, 80, "Brillo max. con ahorro", row.theme.muted);
    text(row, enabled ? 199 : 170, 80, enabled ? "35%" : "Normal", row.theme.text);
    text(row, 15, 93, "Apagar pantalla", row.theme.muted);
    text(row, enabled ? 193 : 170, 93, enabled ? "30 s" : "Normal", row.theme.text);
    const bool failed = state.settings_status == SettingsStatus::failed;
    const char *notice = failed ? "No se pudo guardar" : state.settings_status == SettingsStatus::saved
        ? "Ajustes guardados" : state.settings_status == SettingsStatus::dirty
        ? "Cambios sin guardar" : "OK para cambiar";
    description(row, 13, 108, notice, failed ? row.theme.danger : row.theme.muted);
    row.fill(8, 117, 224, 1, row.theme.text);
    key_hint(row, 8, state.physical_keyboard ? "Fn+2" : "F2", "Guardar", row.highlight, row.theme.text, 122);
    key_hint(row, 160, state.physical_keyboard ? "Fn+`" : "ESC", "Volver", row.highlight, row.theme.text, 122);
}

void keyboard_test_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    text(row, 10, 21, "Prueba de teclas", row.theme.text, 2);
    text(row, 120, 45, "Pulsa una tecla o un atajo", row.theme.muted, 1, true);
    const auto *label = state.test_key_count && state.last_test_key ? state.last_test_key : "--";
    text(row, 120, 63, label, row.highlight, 2, true);
    char count[24]{};
    std::snprintf(count, sizeof count, "Pulsaciones: %u", state.test_key_count);
    text(row, 120, 91, count, row.theme.muted, 1, true);
    apps_footer(row, state, nullptr, nullptr);
}

void terminal_settings_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    text(row, 10, 21, "Terminal", row.theme.text, 2);
    row.fill(8, 117, 224, 1, row.theme.text);
    const auto back = state.physical_keyboard ? "Fn+`" : "ESC";
    if (state.history_notice == HistoryNotice::confirm) {
        text(row, 120, 55, "Borrar historial guardado?", row.theme.text, 1, true);
        text(row, 120, 75, "No borra archivos ni ajustes.", row.theme.muted, 1, true);
        key_hint(row, 8, "OK", "Borrar", row.highlight, row.theme.text, 122);
        key_hint(row, 149, back, "Cancelar", row.highlight, row.theme.text, 122);
        return;
    }
    const char *names[] = {"Carpeta inicial", "Guardar historial", "Letra", "Borrar guardado"};
    const char *starts[] = {"< Inicio >", "< microSD >", "< Ultima >"};
    const int idx = std::clamp(static_cast<int>(state.terminal_start), 0, 2);
    const char *values[] = {starts[idx], !state.history_store_available ? "No disponible" :
                            state.keep_history ? "< Si >" : "< No >",
                            state.reading_font == ReadingFont::large ? "< Grande >" : "< Compacta >",
                            state.history_store_available ? "OK" : "--"};
    for (int i = 0; i < 4; ++i) {
        const int y = 39 + i * 16;
        if (state.terminal_settings_selection == i) outline(row, {8, y, 232, y + 15}, row.highlight);
        text(row, 14, y + 4, names[i], row.theme.text);
        if (i == 2) reading_text(row, 143, y + 3, values[i], row.theme.muted, state.reading_font);
        else text(row, 143, y + 4, values[i], row.theme.muted);
    }
    const auto notice = state.history_notice;
    const auto status = state.settings_status;
    const char *message = notice == HistoryNotice::erased ? "Historial borrado" :
                          notice == HistoryNotice::error ? "No se pudo borrar" :
                          status == SettingsStatus::failed ? "No se pudo guardar" :
                          status == SettingsStatus::saved ? "Ajustes guardados" :
                          status == SettingsStatus::dirty ? "Cambios sin guardar" :
                          notice == HistoryNotice::load_error ? "No se pudo leer el historial" :
                          state.terminal_settings_selection == 0 ? "Ultima: solo en esta sesion" :
                          state.terminal_settings_selection == 1 ? "Solo comandos sin argumentos" :
                          state.terminal_settings_selection == 3 ? "OK para borrar" : "Terminal y visor de archivos";
    const bool failed = notice == HistoryNotice::error || notice == HistoryNotice::load_error ||
                        status == SettingsStatus::failed;
    description(row, 13, 106, message, failed ? row.theme.danger : row.theme.muted);
    key_hint(row, 8, state.physical_keyboard ? "Fn+^v" : "^v", "Mover", row.highlight, row.theme.text, 122);
    key_hint(row, 83, state.physical_keyboard ? "Fn+2" : "F2", "Guardar", row.highlight, row.theme.text, 122);
    key_hint(row, 175, back, "Volver", row.highlight, row.theme.text, 122);
}

void security_screen(const Row &row, const UiState &state, bool changing) noexcept {
    launcher_header(row, state.menu_demo_status);
    text(row, 10, 21, changing ? "Cambiar clave" : "Seguridad", row.theme.text, 2);
    row.fill(8, 117, 224, 1, row.theme.text);
    const auto back = state.physical_keyboard ? "Fn+`" : "ESC";
    const auto notice = state.security_notice;
    if (changing) {
        const auto stage = state.key_change_stage;
        text(row, 15, 44, stage == KeyChangeStage::current ? "Clave actual" :
             stage == KeyChangeStage::replacement ? "Nueva clave" : "Repite la nueva clave", row.theme.text);
        outline(row, {12, 57, 228, 74}, row.highlight);
        for (int i = 0, n = std::clamp(state.key_change_length, 0, static_cast<int>(LockInput::capacity)); i < n; ++i)
            row.fill(18 + i * 7, 64, 3, 3, row.highlight);
        const char *message = notice == SecurityNotice::denied ? "Clave incorrecta o espera activa" :
             notice == SecurityNotice::io ? "No se pudo guardar la clave" :
             notice == SecurityNotice::mismatch ? "Las claves no coinciden" :
             notice == SecurityNotice::too_long ? "Clave demasiado larga. Reintenta" :
             notice == SecurityNotice::weak || stage == KeyChangeStage::replacement ? "12-19: letras y numero o signo" :
             "La clave no se muestra";
        description(row, 13, 87, message, notice == SecurityNotice::none ? row.theme.muted : row.theme.danger);
        key_hint(row, 8, "OK", "Continuar", row.highlight, row.theme.text, 122);
        key_hint(row, 147, back, "Cancelar", row.highlight, row.theme.text, 122);
        return;
    }
    const char *labels[] = {"< Nunca >", "< 1 min >", "< 5 min >", "< 15 min >"};
    const auto selected = std::clamp(state.security_selection, 0, 2);
    const auto timeout = std::clamp(static_cast<int>(state.auto_lock), 0, 3);
    const char *names[] = {"Bloqueo automático", "Cambiar clave", "Bloqueo rápido"};
    const char *values[] = {labels[timeout], state.can_change_key ? ">" : "No disponible",
                            state.quick_lock ? "< Sí >" : "< No >"};
    for (int i = 0; i < 3; ++i) {
        const int y = 41 + i * 16;
        if (i == selected) outline(row, {8, y, 232, y + 15}, row.highlight);
        text(row, 14, y + 4, names[i], row.theme.text);
        text(row, 145, y + 4, values[i], i == selected ? row.highlight : row.theme.muted);
    }
    const auto status = state.settings_status;
    const char *message = notice == SecurityNotice::saved ? "Clave actualizada" :
         status == SettingsStatus::failed ? "No se pudo guardar" :
         status == SettingsStatus::saved ? "Ajustes guardados" :
         status == SettingsStatus::dirty ? "Cambios sin guardar" : "Independiente de apagar pantalla";
    if (selected == 2) description(row, 13, 93,
        state.physical_keyboard ? "Atajo: Fn+9" : "Atajo: F9", row.theme.text);
    description(row, 13, 105, message, status == SettingsStatus::failed ? row.theme.danger : row.theme.muted);
    key_hint(row, 8, state.physical_keyboard ? "Fn+^v" : "^v", "Mover", row.highlight, row.theme.text, 122);
    key_hint(row, 83, state.physical_keyboard ? "Fn+2" : "F2", "Guardar", row.highlight, row.theme.text, 122);
    key_hint(row, 175, back, "Volver", row.highlight, row.theme.text, 122);
}

void format_ipv4(char (&out)[16], std::uint32_t address) noexcept {
    std::snprintf(out, sizeof out, "%u.%u.%u.%u",
                  static_cast<unsigned>((address >> 24) & 255), static_cast<unsigned>((address >> 16) & 255),
                  static_cast<unsigned>((address >> 8) & 255), static_cast<unsigned>(address & 255));
}

void subnet_screen(const Row &row, const UiState &state, const Apps &apps) noexcept {
    text(row, 200, 30, "IPv4", row.theme.muted);
    row.box(10, 48, 220, 14, row.highlight);
    const auto *input = apps.input();
    if (*input) text(row, 15, 52, input, row.theme.text);
    else text(row, 21, 52, "IP/prefijo", row.theme.muted);
    row.fill(15 + static_cast<int>(std::strlen(input)) * 6, 52, 1, 7, row.highlight);

    if (apps.result_error()) {
        text(row, 120, 83, "IP/prefijo no válido", row.theme.danger, 1, true);
        description(row, 15, 67, "Ej: 192.168.10.37/27", row.theme.muted);
    } else if (const auto &subnet = apps.subnet()) {
        char mask[16], network[16], broadcast[16], first[16], last[16], range[34], hosts[32];
        format_ipv4(mask, subnet->mask);
        format_ipv4(network, subnet->network);
        format_ipv4(broadcast, subnet->broadcast);
        format_ipv4(first, subnet->first);
        format_ipv4(last, subnet->last);
        if (subnet->first == subnet->last) std::snprintf(range, sizeof range, "%s", first);
        else std::snprintf(range, sizeof range, "%s - %s", first, last);
        if (subnet->prefix == 31) std::snprintf(hosts, sizeof hosts, "2 endpoints (P2P)");
        else if (subnet->prefix == 32) std::snprintf(hosts, sizeof hosts, "1 IP");
        else std::snprintf(hosts, sizeof hosts, "%llu IPs útiles", static_cast<unsigned long long>(subnet->address_count));

        text(row, 12, 66, "Máscara", row.theme.muted);
        text(row, 12, 75, "Red", row.theme.muted);
        text(row, 12, 84, "Broadcast", row.theme.muted);
        text(row, 12, 93, "Rango", row.theme.muted);
        text(row, 12, 102, "Hosts", row.theme.muted);
        text(row, 72, 66, mask, row.theme.text);
        text(row, 72, 75, network, row.theme.text);
        text(row, 72, 84, subnet->has_broadcast() ? broadcast : "No aplica", row.theme.text);
        if (std::strlen(range) <= 29) text(row, 62, 93, range, row.theme.text);
        else description(row, 72, 94, range, row.theme.text);
        text(row, 72, 102, hosts, row.highlight);
    } else {
        description(row, 15, 67, "Ej: 192.168.10.37/27", row.theme.muted);
        text(row, 120, 94, "Pulsa OK para calcular", row.theme.text, 1, true);
    }
    apps_footer(row, state, "Calcular", "Limpiar");
}

void app_tool_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    if (!state.apps) return;
    const auto &apps = *state.apps;
    const auto &app = apps.at(apps.selection());
    app_icon(row, app.id, 12, 22);
    text(row, 44, 27, app.name, row.theme.text, 2);
    if (app.id == AppId::subnet) {
        subnet_screen(row, state, apps);
        return;
    }
    if (app.id == AppId::stopwatch) {
        const auto seconds = apps.seconds();
        char clock[24]{};
        std::snprintf(clock, sizeof clock, "%02llu:%02u:%02u", static_cast<unsigned long long>(seconds / 3600),
                      static_cast<unsigned>(seconds / 60 % 60), static_cast<unsigned>(seconds % 60));
        text(row, 120, app_clock_layout::top, clock, row.theme.text, 2, true);
        text(row, 120, 84, !state.app_clock ? "Reloj no disponible" : apps.running() ? "En marcha" : "En pausa",
             row.theme.muted, 1, true);
        apps_footer(row, state, state.app_clock ? (apps.running() ? "Pausar" : "Iniciar") : nullptr,
                    state.app_clock && !apps.running() ? "Cero" : nullptr);
    } else {
        const bool convert = app.id == AppId::converter;
        text(row, 12, 52, convert ? (apps.to_fahrenheit() ? "Celsius a Fahrenheit" : "Fahrenheit a Celsius")
                                  : "Operacion con enteros", row.theme.muted);
        row.box(10, 64, 220, 18, row.theme.border);
        text(row, 15, 70, apps.input()[0] ? apps.input() : "Escribe aqui", apps.input()[0] ? row.theme.text : row.theme.muted);
        text(row, 15, 94, apps.result()[0] ? apps.result() : "-", apps.result_error() ? row.theme.danger : row.highlight);
        apps_footer(row, state, convert ? "Convertir" : "Calcular", convert ? "Cambiar" : "Limpiar");
    }
}

void wifi_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    const auto *wifi = state.wifi;
    if (!wifi) return;
    constexpr auto aqua = rgb(105, 206, 219);
    const auto panel = row.theme.app_card;
    const auto selected_panel = row.custom_accent ? panel : row.theme.selected_app_card;
    const char *f2 = state.physical_keyboard ? "Fn+2" : "F2";
    const char *back = state.physical_keyboard ? "Fn+`" : "ESC";
    row.fill(8, 117, 224, 1, row.theme.text);
    key_hint(row, wifi->cancelable() ? 165 : 179, back, wifi->cancelable() ? "Cancelar" : "Volver",
             row.highlight, row.theme.text, 122, 6);
    if (!wifi->available()) {
        text(row, 8, 17, "Inspector Wi-Fi", row.theme.text, 2);
        text(row, 120, 63, "Wi-Fi no disponible", row.theme.muted, 1, true);
        return;
    }
    const auto &scan = wifi->scan();
    using View = WifiInspector::View;
    if (wifi->view() == View::networks) {
        text(row, 8, 17, "Inspector Wi-Fi", row.theme.text, 2);
        text(row, 190, 20, state.menu_demo_status ? "DEMO" : "2.4 GHz", row.theme.muted);
        if (!scan.count) {
            text(row, 120, 65, wifi->scanning() ? "Escaneando..." : wifi->failed() ? "Error de escaneo" :
                 wifi->cancelled() ? "Escaneo cancelado" :
                 wifi->measured() ? "No se ven redes" : "Preparando Wi-Fi...", row.theme.muted, 1, true);
        } else {
            for (int i = 0; i < WifiInspector::visible && wifi->first() + i < scan.count; ++i) {
                const auto n = wifi->first() + i;
                const auto &ap = scan.points[n];
                const int y = 33 + i * 25;
                const bool selected = wifi->selected() == n;
                row.fill(9, y + 1, 222, 20, selected ? selected_panel : panel);
                outline(row, {8, y, 232, y + 22}, selected ? row.highlight : row.theme.border);
                char label[25]{}, rssi[16]{}, info[25]{};
                std::snprintf(label, sizeof label, "%.24s", ap.name[0] ? ap.name.data() : "(Sin nombre)");
                std::snprintf(rssi, sizeof rssi, "%d dBm", ap.rssi);
                std::snprintf(info, sizeof info, "%s  C%d", ap.security, ap.channel);
                text(row, 15, y + 3, label, row.theme.text);
                text(row, 15, y + 12, info, row.theme.muted);
                text(row, 174, y + 7, rssi, selected ? aqua : row.theme.text);
            }
            if (scan.count > WifiInspector::visible) {
                const int thumb = std::max(5, 72 * WifiInspector::visible / scan.count);
                row.fill(235, 33, 2, 72, row.theme.border);
                row.fill(235, 33 + (72 - thumb) * wifi->first() / (scan.count - WifiInspector::visible),
                         2, thumb, row.highlight);
            }
        }
        if (scan.count && wifi->cancelled()) description(row, 8, 109, "Escaneo cancelado", row.theme.muted);
        key_hint(row, 10, "OK", scan.count ? "Medir" : "Actualizar", row.highlight, row.theme.text, 122, 6);
        key_hint(row, 89, f2, "Canales", row.highlight, row.theme.text, 122, 6);
    } else if (wifi->view() == View::coverage) {
        text(row, 8, 17, "Medir cobertura", row.theme.text, 2);
        if (state.menu_demo_status) text(row, 200, 20, "DEMO", row.theme.muted);
        const auto &ap = wifi->target();
        char name[21]{}, signal[15]{};
        std::snprintf(name, sizeof name, "%.20s", ap.name[0] ? ap.name.data() : "(Sin nombre)");
        std::snprintf(signal, sizeof signal, "%d dBm", wifi->signal());
        text(row, 8, 34, name, aqua);
        text(row, 146, 34, wifi->signal() == WifiInspector::missing ? "Sin senal" : signal, row.highlight);
        const char *message = wifi->cancelled() ? "Escaneo cancelado" : wifi->paused() ? "En pausa" : wifi->failed() ? "Error de escaneo" :
                              wifi->scanning() ? "Actualizando..." : "Lecturas por escaneo";
        description(row, 8, 47, message, row.theme.muted);
        row.fill(9, 58, 222, 49, panel);
        outline(row, {8, 57, 232, 108}, row.theme.border);
        const auto position = [](int strength) { return 64 + (0 - strength) * 38 / 100; };
        for (const int value : {-25, -50, -75, -100}) {
            const int y = position(value);
            char scale[8]{};
            std::snprintf(scale, sizeof scale, "%d", value);
            text(row, 11, y - 3, scale, row.theme.muted);
            row.fill(38, y, 188, 1, row.theme.border);
        }
        for (int i = 0; i < wifi->reading_count(); ++i) {
            const int reading = wifi->reading(i);
            if (reading == WifiInspector::missing) continue;
            const int x = 225 - (wifi->reading_count() - 1 - i) * 6;
            row.fill(x - 1, position(reading), 3, 2, row.highlight);
            if (i > 0 && wifi->reading(i - 1) != WifiInspector::missing)
                row.line(x - 6, position(wifi->reading(i - 1)), x, position(reading), row.highlight);
        }
        key_hint(row, 10, "OK", wifi->paused() ? "Seguir" : "Pausar", row.highlight, row.theme.text, 122, 6);
        key_hint(row, 83, f2, "Reiniciar", row.highlight, row.theme.text, 122, 6);
    } else {
        text(row, 8, 17, "Canales Wi-Fi", row.theme.text, 2);
        text(row, 190, 20, state.menu_demo_status ? "DEMO" : "2.4 GHz", row.theme.muted);
        text(row, 8, 34, "Solapamiento estimado", row.theme.text);
        if (wifi->scanning() || wifi->failed() || wifi->cancelled())
            description(row, 172, 36, wifi->scanning() ? "ESCANEO" : wifi->failed() ? "ERROR" : "Cancelado",
                        row.theme.muted);
        row.fill(9, 46, 222, 37, panel);
        outline(row, {8, 45, 232, 84}, row.theme.border);
        int peak = 1;
        for (int ch = 1; ch <= 13; ++ch) peak = std::max(peak, wifi->overlap(ch));
        row.fill(13, 73, 213, 1, row.theme.border);
        static constexpr const char *numbers[] = {"1", "2", "3", "4", "5", "6", "7",
                                                   "8", "9", "10", "11", "12", "13"};
        for (int ch = 1; ch <= 13; ++ch) {
            const int x = 17 + (ch - 1) * 16;
            const auto ink = ch == wifi->channel() ? row.highlight : aqua;
            const int height = wifi->overlap(ch) * 23 / peak;
            if (height) row.fill(x - 3, 73 - height, 7, height, ink);
            text(row, x - (ch < 10 ? 2 : 5), 75, numbers[ch - 1],
                 ch == wifi->channel() ? row.highlight : row.theme.muted);
        }
        char channel[24]{}, busy[12]{};
        std::snprintf(channel, sizeof channel, "Ocupacion: canal %d", wifi->channel());
        const int percent = wifi->occupancy();
        std::snprintf(busy, sizeof busy, "%d%%", percent);
        row.fill(9, 90, 222, 22, selected_panel);
        outline(row, {8, 89, 232, 113}, row.theme.border);
        text(row, 14, 93, channel, row.theme.text);
        description(row, 14, 104, percent >= 0 ? "Dato del router" : "Sin dato del router", row.theme.muted);
        text(row, percent >= 0 ? 191 : 147, 94, percent >= 0 ? busy : "No disponible", row.highlight);
        constexpr int x = 10, top = 122;
        const int prefix = state.physical_keyboard ? 12 : 0;
        outline(row, {x, top, x + prefix + 24, top + 9}, row.highlight);
        if (prefix) description(row, x + 3, top + 2, "Fn+", row.highlight);
        const int arrow = x + 4 + prefix;
        row.line(arrow + 2, top + 2, arrow, top + 4, row.highlight);
        row.line(arrow, top + 4, arrow + 2, top + 6, row.highlight);
        row.line(arrow, top + 4, arrow + 5, top + 4, row.highlight);
        row.line(arrow + 13, top + 2, arrow + 15, top + 4, row.highlight);
        row.line(arrow + 15, top + 4, arrow + 13, top + 6, row.highlight);
        row.line(arrow + 10, top + 4, arrow + 15, top + 4, row.highlight);
        description(row, x + prefix + 30, top + 2, "Canal", row.theme.text);
        key_hint(row, 91, "OK", "Actualizar", row.highlight, row.theme.text, 122, 6);
    }
}

void unavailable_screen(const Row& row, const UiState& state, int selection) noexcept {
    shell(row, state);
    icon(row, selection, 110, 36, row.highlight);
    text(row, 120, 62, categories[selection], row.theme.soft_text, 2, true);
    text(row, 120, 88, "No implementada", row.theme.muted, 1, true);
    key_hint(row, 93, state.physical_keyboard ? "Fn+`" : "ESC", "Volver");
}

} // namespace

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
    case Screen::menu: menu_screen(row, state, std::clamp(state.selection, 0, last_category)); break;
    case Screen::unavailable:
        unavailable_screen(row, state, std::clamp(state.selection, 0, last_category));
        break;
    }
    if (state.brightness >= 100) return;
    const auto level = static_cast<unsigned>(std::clamp(state.brightness, 10, 100));
    // Scale only the row already being rendered; no extra framebuffer or timer.
    for (int x = 0; x < screen_width; ++x) out[x] = scale_ink(out[x], level);
}

} // namespace basalt
