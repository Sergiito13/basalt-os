#pragma once

#include "basalt/shell.hpp"
#include "basalt/file_browser.hpp"
#include "basalt/remote_terminal.hpp"
#include "basalt/text_editor.hpp"

#include <cstdint>

namespace basalt {

inline constexpr int screen_width = 240, screen_height = 135;

enum class Screen { lock, menu, unavailable, terminal, files, editor, powered_off, remote_terminal };

namespace terminal_layout {
constexpr int prompt_top(ShellOutput output) noexcept {
    switch (output) {
    case ShellOutput::welcome: return 37;
    case ShellOutput::cleared: return 20;
    case ShellOutput::unknown: return 76;
    case ShellOutput::commands: return 111;
    case ShellOutput::listing:
    case ShellOutput::text:
    case ShellOutput::error: return 104;
    case ShellOutput::help: return 108;
    }
    return 20;
}
} // namespace terminal_layout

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
inline constexpr int visible_rows = 4;
inline constexpr lock_layout::Bounds list{41, 22, 200, 109};

constexpr int first_visible(int selection) noexcept {
    return selection < visible_rows ? 0 : selection - visible_rows + 1;
}

constexpr lock_layout::Bounds card(int slot) noexcept {
    const int top = list.top + slot * 22;
    return {list.left, top, list.right, top + 20};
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
    bool menu_demo_status = false;
    const Shell *terminal = nullptr;
    const FileBrowser *files = nullptr;
    const TextEditor *editor = nullptr;
    int brightness = 100;
    const RemoteTerminal::Grid *remote = nullptr;
    const char *remote_caption = nullptr;
    int remote_x = 0, remote_y = 0;
    bool remote_cursor = false;
};

void render_row(const UiState&, int y, std::uint16_t* out) noexcept;

} // namespace basalt
