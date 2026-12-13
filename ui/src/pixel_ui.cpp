#include "basalt/pixel_ui.hpp"

#include "teide_asset.hpp"

#include <algorithm>

namespace basalt {
namespace {

using Color = std::uint16_t;

constexpr Color rgb(unsigned r, unsigned g, unsigned b) noexcept {
    return static_cast<Color>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

constexpr Color cream = rgb(255, 233, 193);
constexpr Color muted = rgb(165, 173, 202);
constexpr Color dim = rgb(128, 138, 171);
constexpr Color orange = rgb(255, 157, 77);
constexpr Color error = rgb(255, 116, 95);
constexpr Color navy = rgb(13, 19, 40);
constexpr Color panel = rgb(8, 12, 24);
constexpr Color tile = rgb(23, 31, 57);
constexpr Color edge = rgb(47, 57, 91);
constexpr Color selected = rgb(55, 38, 48);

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
constexpr Glyph blank{}, colon{0,0,4,0,4,0,0}, comma{0,0,0,0,0,4,8},
    dot{0,0,0,0,0,0,4}, star{0,4,21,14,21,4,0}, slash{1,1,2,4,8,16,16},
    question{14,17,1,2,4,0,4}, enye{13,22,30,17,17,17,17},
    capital_enye{13,22,17,25,21,19,17}, acute_a{2,4,14,1,15,17,15},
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
    case '/': return slash;
    case 0x00e1: return acute_a;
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

void status(const Row& row) noexcept {
    if (row.y < 6 || row.y > 15) {
        return;
    }
    // Outlines and question mark indicate that live readings are unavailable.
    row.line(189, 9, 192, 7, dim);
    row.line(192, 7, 196, 7, dim);
    row.line(196, 7, 199, 9, dim);
    row.line(191, 11, 193, 10, dim);
    row.line(193, 10, 195, 10, dim);
    row.line(195, 10, 197, 11, dim);
    row.fill(194, 13, 1, 1, dim);

    row.line(207, 6, 207, 14, dim);
    row.line(207, 6, 210, 8, dim);
    row.line(210, 8, 204, 13, dim);
    row.line(204, 7, 210, 12, dim);
    row.line(210, 12, 207, 14, dim);

    row.box(216, 6, 14, 9, dim);
    row.fill(230, 9, 2, 3, dim);
    text(row, 221, 7, "?", dim);
}

void teide(const Row& row) noexcept {
    const auto* packed = detail::teide_asset + palette_bytes + row.y * packed_row_bytes;
    for (int i = 0; i < packed_row_bytes; ++i) {
        row.out[2 * i] = palette(packed[i] >> 4);
        row.out[2 * i + 1] = palette(packed[i] & 15);
    }
}

void padlock(const Row& row, int x, int y, Color color) noexcept {
    row.fill(x + 3, y, 5, 1, color);
    row.fill(x + 2, y + 1, 1, 4, color);
    row.fill(x + 8, y + 1, 1, 4, color);
    row.box(x, y + 4, 11, 8, color);
    row.fill(x + 5, y + 7, 1, 2, color);
}

void lock_screen(const Row& row, const UiState& state) noexcept {
    teide(row);
    text(row, 121, 30, state.clock, panel, 5, true);
    text(row, 120, 29, state.clock, cream, 5, true);
    text(row, 121, 69, state.date, panel, 1, true);
    text(row, 120, 68, state.date, cream, 1, true);
    status(row);

    constexpr int field_x = 42, field_y = 87, field_width = 156, field_height = 24;
    const Color border = state.invalid ? error : orange;
    row.fill(field_x + 2, field_y + 2, field_width, field_height, panel);
    row.fill(field_x, field_y, field_width, field_height, panel);
    row.box(field_x, field_y, field_width, field_height, border);
    padlock(row, 50, 93, border);
    row.fill(67, 93, 1, 12, edge);
    const int count = std::clamp(state.password_length, 0, 19);
    if (row.y >= 95 && row.y < 102) {
        for (int i = 0; i < count; ++i) {
            draw_glyph(row, 73 + i * 6, 95, 1, '*', cream);
        }
    }
    if (state.cursor) {
        row.fill(73 + count * 6, 94, 1, 10, border);
    }

    row.fill(39, 117, 162, 15, panel);
    text(row, 120, 121, state.invalid ? "Contrase\xc3\xb1" "a incorrecta"
                                     : "Introduce tu contrase\xc3\xb1" "a",
         state.invalid ? error : cream, 1, true);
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
    row.fill(0, 0, screen_width, screen_height, navy);
    text(row, 8, 7, "Basalt OS", cream, 2);
    text(row, 151, 8, state.clock, muted);
    status(row);
    row.fill(8, 24, 224, 1, edge);
    row.fill(8, 117, 224, 1, edge);
}

void menu_screen(const Row& row, const UiState& state, int selection) noexcept {
    shell(row, state);
    const int grid_y = row.y - 30;
    if (grid_y >= 0 && grid_y < 82) {
        const int band = grid_y / 42;
        const int top = 30 + band * 42;
        for (int col = 0; col < 4; ++col) {
            const int category = band * 4 + col;
            const int left = 5 + col * 58;
            const bool active = category == selection;
            row.fill(left, top, 56, 38, active ? selected : tile);
            row.box(left, top, 56, 38, active ? orange : edge);
            icon(row, category, left + 18, top + 5, active ? orange : muted);
            text(row, left + 28, top + 26, categories[category], active ? cream : muted, 1, true);
        }
    }
    text(row, 120, 124, "\xe2\x86\x90\xe2\x86\x91\xe2\x86\x93\xe2\x86\x92"
                       " Mover / Enter Abrir / Esc",
         muted, 1, true);
}

void unavailable_screen(const Row& row, const UiState& state, int selection) noexcept {
    shell(row, state);
    icon(row, selection, 110, 36, orange);
    text(row, 120, 62, categories[selection], cream, 2, true);
    text(row, 120, 88, "No implementada", muted, 1, true);
    text(row, 120, 124, "Esc Volver", muted, 1, true);
}

} // namespace

void render_row(const UiState& state, int y, std::uint16_t* out) noexcept {
    if (y < 0 || y >= screen_height || !out) {
        return;
    }
    const Row row{y, out};
    switch (state.screen) {
    case Screen::lock: lock_screen(row, state); break;
    case Screen::menu: menu_screen(row, state, std::clamp(state.selection, 0, last_category)); break;
    case Screen::unavailable:
        unavailable_screen(row, state, std::clamp(state.selection, 0, last_category));
        break;
    }
}

} // namespace basalt
