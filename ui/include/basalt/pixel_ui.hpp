#pragma once

#include <cstdint>

namespace basalt {

inline constexpr int screen_width = 240, screen_height = 135;

enum class Screen { lock, menu, unavailable };

struct UiState {
    Screen screen = Screen::lock;
    int selection = 0;
    int password_length = 0;
    bool invalid = false;
    bool cursor = true;
    const char* clock = "19:42";
    const char* date = "Sab, 12 Dic 2026";
};

void render_row(const UiState&, int y, std::uint16_t* out) noexcept;

} // namespace basalt
