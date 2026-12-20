#pragma once

#include "basalt/shell.hpp"
#include "basalt/file_browser.hpp"
#include "basalt/file_viewer.hpp"
#include "basalt/text_editor.hpp"
#include "basalt/resource_monitor.hpp"
#include "basalt/apps.hpp"
#include "basalt/wifi_inspector.hpp"

#include <cstdint>

namespace basalt {

inline constexpr int screen_width = 240, screen_height = 135;

enum class Screen { lock, menu, unavailable, terminal, files, editor, viewer, monitor, net_diag, apps, app_tool, app_install, wifi_inspector, powered_off };

namespace terminal_layout {
constexpr int prompt_top(ShellOutput output) noexcept {
    switch (output) {
    case ShellOutput::welcome:
    case ShellOutput::mascot: return 108;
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
inline constexpr int scrollback_prompt_top = 108, suggestion_prompt_top = 108;
inline constexpr int palette_prompt_top = 34;
inline int prompt_top(const Shell &shell) noexcept {
    if (shell.palette_active()) return palette_prompt_top;
    if (shell.history_search_active()) return 42;
    if (shell.suggestion_count()) return suggestion_prompt_top;
    return shell.viewing_output() ? scrollback_prompt_top : prompt_top(shell.output());
}
} // namespace terminal_layout

enum class WelcomeArt { teide, peren };
inline constexpr std::uint32_t welcome_rgb = 0xef8b32;
constexpr std::uint16_t rgb565(unsigned r, unsigned g, unsigned b) noexcept {
    return static_cast<std::uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}
inline constexpr auto welcome_ink = rgb565(welcome_rgb >> 16, (welcome_rgb >> 8) & 255,
                                           welcome_rgb & 255);

enum class LockOverlay { none, help, power };

namespace lock_layout {
// Right and bottom are exclusive.
struct Bounds { int left, top, right, bottom; };
inline constexpr Bounds clock_date{61, 14, 173, 48};
inline constexpr Bounds field{65, 85, 171, 100};
inline constexpr int cursor_top = field.top + 3, cursor_bottom = cursor_top + 9;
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

namespace app_clock_layout {
inline constexpr int top = 57, height = 14;
}

namespace monitor_layout {
// A metric's complete text band (and its stable label) is nine rows high.
inline constexpr int top = 36, pitch = 11, height = 9;
constexpr int row_top(int index) noexcept { return top + index * pitch; }
} // namespace monitor_layout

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
    const FileViewer *viewer = nullptr;
    const Appearance *appearance = nullptr;
    const NetSnapshot *net_diagnostic = nullptr;
    bool net_help = false, wifi_from_red = false;
    const WifiInspector *wifi = nullptr;
    const ResourceMonitor *monitor = nullptr;
    const Apps *apps = nullptr;
    bool app_clock = false, app_clock_changed = false;
    ResourceMonitor::Mask monitor_changed = 0;
    int brightness = 100;
    bool physical_keyboard = false;
    const char *lock_hint = nullptr;
    const char *lock_notice = nullptr;
    WelcomeArt welcome_art = WelcomeArt::teide;
    bool welcome_sd_mounted = false;
};

void render_row(const UiState&, int y, std::uint16_t* out) noexcept;
void render_setup_footer_row(bool can_cancel, int y, std::uint16_t* out) noexcept;

} // namespace basalt
