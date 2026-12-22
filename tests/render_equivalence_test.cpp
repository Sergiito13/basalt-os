#include "basalt/pixel_ui.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <iterator>

namespace {
using namespace basalt;

constexpr Screen screens[] = {
    Screen::lock, Screen::menu, Screen::settings, Screen::system_info, Screen::recovery,
    Screen::battery_settings, Screen::keyboard_test, Screen::terminal_settings,
    Screen::security_settings, Screen::change_key, Screen::unavailable, Screen::terminal,
    Screen::files, Screen::editor, Screen::viewer, Screen::monitor, Screen::net_diag,
    Screen::apps, Screen::app_tool, Screen::wifi_inspector, Screen::powered_off
};

// FNV-1a over RGB565 pixels in a defined byte order, not native object representation.
std::uint64_t digest(Screen screen) {
    Shell terminal;
    FileBrowser files;
    TextEditor editor;
    FileViewer viewer(Card{});
    ResourceMonitor monitor;
    Apps apps;
    WifiInspector wifi;
    NetSnapshot network{};
    Appearance appearance{};
    std::uint64_t hash = 14695981039346656037ull;
    std::array<std::uint16_t, screen_width + 2> pixels{};
    for (bool physical : {false, true}) {
        for (int accent = 0; accent < system_accent_count; ++accent) {
            for (int variant = 0; variant < 3; ++variant) {
                UiState state{};
                state.screen = screen;
                state.accent_index = accent;
                state.physical_keyboard = physical;
                state.selection = variant;
                state.settings_selection = variant;
                state.battery_percent = variant == 0 ? -1 : 42;
                state.battery_saver_active = variant == 2;
                state.header_notice = variant == 2 ? HeaderNotice::settings_saved : HeaderNotice::none;
                state.brightness = variant == 2 ? 40 : 100;
                state.cursor = variant != 1;
                state.password_length = variant * 3;
                state.invalid = variant == 2;
                state.overlay = variant == 1 ? LockOverlay::help : LockOverlay::none;
                state.reading_font = variant == 2 ? ReadingFont::large : ReadingFont::compact;
                state.recovery_fault = RecoveryFault::settings_invalid;
                state.recovery_can_reset = true;
                state.reset_settings_notice = variant == 2 ? ResetSettingsNotice::confirm : ResetSettingsNotice::none;
                state.terminal = &terminal;
                state.files = &files;
                state.editor = &editor;
                state.viewer = &viewer;
                state.monitor = &monitor;
                state.apps = &apps;
                state.wifi = &wifi;
                state.net_diagnostic = &network;
                state.appearance = &appearance;
                for (int y = 0; y < screen_height; ++y) {
                    pixels.fill(0x5a5a);
                    render_row(state, y, pixels.data() + 1);
                    if (pixels.front() != 0x5a5a || pixels.back() != 0x5a5a) return 0;
                    for (int x = 1; x <= screen_width; ++x) {
                        hash ^= pixels[x] & 255u;
                        hash *= 1099511628211ull;
                        hash ^= pixels[x] >> 8;
                        hash *= 1099511628211ull;
                    }
                }
            }
        }
    }
    return hash;
}
} // namespace

int main() {
    // Captured from the pre-refactor renderer at develop 771d8ee, before extraction.
    // Monitor alone is updated for the deliberate 1/3 page indicator.
    constexpr std::uint64_t expected[] = {
        0x13a3b032550e9ed5ull,
        0xc0302f64f7ce3765ull,
        0xb03954e08995a913ull,
        0x30c6df4e8d0a985full,
        0x1bca3d97adaeccf7ull,
        0x376251501570b56dull,
        0xc885fdd9a2f9b807ull,
        0x62ae0c51a6d66883ull,
        0x1ae231eb8e94bb23ull,
        0xeeb9285f0b831337ull,
        0xf112f85cc848cfabull,
        0x416a3d6f82050235ull,
        0xd878d5dff3d03fcbull,
        0x9aa1f8f06147283full,
        0xcde2d0b27784c92bull,
        0xeb4dc4e50643994dull,
        0xbb84bd030d686835ull,
        0x59107f12bf32979dull,
        0xa8309f65fd3328edull,
        0x13ad49f0d796acdfull,
        0xd8b9f1a223dd3f25ull,
    };
    static_assert(std::size(expected) == std::size(screens));
    for (std::size_t i = 0; i < std::size(screens); ++i) {
        const auto value = digest(screens[i]);
        if (value != expected[i]) {
            std::cerr << "Frame digest mismatch for screen " << i << ": " << std::hex
                      << value << " expected " << expected[i] << '\n';
            return 1;
        }
    }
}
