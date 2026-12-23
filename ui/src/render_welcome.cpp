#include "render_text.hpp"

#include <iterator>
#include <string_view>

namespace basalt::render_detail {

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

} // namespace basalt::render_detail
