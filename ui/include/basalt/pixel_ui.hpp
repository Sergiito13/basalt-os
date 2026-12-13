#pragma once

#include <cstdint>

namespace basalt {

inline constexpr int screen_width = 240, screen_height = 135;

enum class Screen { lock, menu, unavailable };

enum class LockOverlay { none, help, power };

namespace lock_layout {
// Right and bottom are exclusive.
struct Bounds { int left, top, right, bottom; };
inline constexpr Bounds clock_date{61, 14, 173, 48};
inline constexpr Bounds field{65, 85, 171, 100};
inline constexpr Bounds guidance{50, 103, 187, 111};
inline constexpr Bounds overlay{26, 66, 210, 120};
} // namespace lock_layout

namespace menu_layout {
inline constexpr lock_layout::Bounds clock{151, 8, 180, 15};

constexpr lock_layout::Bounds tile(int selection) noexcept {
    const int left = 14 + (selection % 4) * 60;
    const int top = 26 + (selection / 4) * 44;
    return {left, top, left + 32, top + 26};
}
} // namespace menu_layout

struct UiState {
    Screen screen = Screen::lock;
    int selection = 0;
    int password_length = 0;
    bool invalid = false;
    bool cursor = true;
    const char* clock = "19:42";
    const char* date = "S\xc3\xa1" "b, 12 Dic 2026";
    LockOverlay overlay = LockOverlay::none;
};

void render_row(const UiState&, int y, std::uint16_t* out) noexcept;

} // namespace basalt
