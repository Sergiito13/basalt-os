#include "render_internal.hpp"

#include <cstdio>
#include <cstring>
#include <iterator>

namespace basalt::render_detail {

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

void text(const Row& row, int x, int top, const char* value, Color color, int scale,
          bool centered) noexcept {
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
void key_hint(const Row& row, int x, const char* cap, const char* label) noexcept {
    key_hint(row, x, cap, label, row.highlight, row.theme.text);
}

} // namespace basalt::render_detail
