#pragma once

// Private row-level renderer contract. No editor or device APIs.
#include "basalt/pixel_ui.hpp"

#include <algorithm>

namespace basalt::render_detail {
using Color = std::uint16_t;

constexpr Color rgb(unsigned r, unsigned g, unsigned b) noexcept {
    return rgb565(r, g, b);
}

constexpr Color scale_ink(Color color, unsigned percent) noexcept {
    return static_cast<Color>((((color >> 11) * percent / 100) << 11) |
        ((((color >> 5) & 63) * percent / 100) << 5) | ((color & 31) * percent / 100));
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

void draw_glyph(const Row&, int x, int top, int scale, unsigned ch, Color) noexcept;
unsigned next_character(const char*&) noexcept;
void text(const Row&, int x, int top, const char*, Color, int scale = 1, bool centered = false) noexcept;
void reading_glyph(const Row&, int x, int top, unsigned ch, Color, ReadingFont) noexcept;
void reading_text(const Row&, int x, int top, const char*, Color, ReadingFont) noexcept;
void description(const Row&, int x, int top, const char*, Color) noexcept;
void outline(const Row&, lock_layout::Bounds, Color) noexcept;
void key_hint(const Row&, int x, const char* cap, const char* label, Color key_ink,
              Color label_ink, int top = 122, int label_gap = 4) noexcept;
void key_hint(const Row&, int x, const char* cap, const char* label) noexcept;
void launcher_header(const Row&, bool demo, Color highlight, Color base) noexcept;
void launcher_header(const Row&, bool demo) noexcept;
void apps_footer(const Row&, const UiState&, const char* primary, const char* secondary) noexcept;

int bounded_category(int selection) noexcept;
void lock_screen(const Row&, const UiState&) noexcept;
void menu_screen(const Row&, const UiState&, int selection) noexcept;
void sessions_screen(const Row&, const UiState&) noexcept;
void unavailable_screen(const Row&, const UiState&, int selection) noexcept;
void terminal_screen(const Row&, const Shell&, const UiState&) noexcept;
void editor_screen(const Row&, const UiState&) noexcept;
void viewer_screen(const Row&, const UiState&) noexcept;
void net_diag_screen(const Row&, const UiState&) noexcept;
void monitor_screen(const Row&, const UiState&) noexcept;
void files_screen(const Row&, const UiState&) noexcept;
void settings_screen(const Row&, const UiState&, bool info) noexcept;
void recovery_screen(const Row&, const UiState&) noexcept;
void battery_settings_screen(const Row&, const UiState&) noexcept;
void keyboard_test_screen(const Row&, const UiState&) noexcept;
void terminal_settings_screen(const Row&, const UiState&) noexcept;
void security_screen(const Row&, const UiState&, bool changing) noexcept;
void global_search_screen(const Row&, const UiState&) noexcept;
void notification_screen(const Row&, const UiState&) noexcept;
void quick_settings_screen(const Row&, const UiState&) noexcept;
void apps_screen(const Row&, const UiState&) noexcept;
void app_tool_screen(const Row&, const UiState&) noexcept;
void wifi_screen(const Row&, const UiState&) noexcept;
void ble_screen(const Row&, const UiState&) noexcept;
void sensor_screen(const Row&, const UiState&) noexcept;
} // namespace basalt::render_detail
