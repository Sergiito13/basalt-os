#include "basalt/pixel_ui.hpp"

#include <array>
#include <fstream>
#include <iostream>

namespace {
using namespace basalt;

bool bounded_change(UiState before, UiState after, lock_layout::Bounds bounds,
                    lock_layout::Bounds extra = {}) {
    bool changed = false, secondary = false;
    std::array<std::uint16_t, screen_width + 2> a{}, b{};
    for (int y = 0; y < screen_height; ++y) {
        render_row(before, y, a.data() + 1);
        render_row(after, y, b.data() + 1);
        if (a.front() || a.back() || b.front() || b.back()) return false;
        for (int x = 0; x < screen_width; ++x) {
            if (a[x + 1] == b[x + 1]) continue;
            const auto inside = [=](lock_layout::Bounds r) {
                return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
            };
            if (inside(bounds)) changed = true;
            else if (inside(extra)) secondary = true;
            else return false;
        }
    }
    return changed && (!extra.right || secondary);
}



bool check_recovery_layout() {
    UiState normal{};
    normal.screen = Screen::recovery;
    normal.recovery_can_reset = true;
    auto failure = normal;
    auto confirm = normal;
    failure.reset_settings_notice = ResetSettingsNotice::failed;
    confirm.reset_settings_notice = ResetSettingsNotice::confirm;
    for (bool physical : {false, true}) {
        normal.physical_keyboard = failure.physical_keyboard = confirm.physical_keyboard = physical;
        for (int accent = 0; accent < system_accent_count; ++accent) {
            normal.accent_index = failure.accent_index = confirm.accent_index = accent;
            for (const auto code : {RecoveryFault::settings_invalid, RecoveryFault::settings_io, RecoveryFault::settings_recovered,
                                   RecoveryFault::stopwatch, RecoveryFault::wifi}) {
                normal.recovery_fault = failure.recovery_fault = confirm.recovery_fault = code;
                if (!bounded_change(normal, failure, {0, 91, screen_width, 98}) ||
                    !bounded_change(normal, confirm, {0, 48, screen_width, 91},
                                                  {0, 122, screen_width, 132}))
                    return false;
            }
        }
    }
    return true;
}

bool check_sessions_layout() {
    UiState state{};
    state.screen = Screen::sessions;
    state.sessions = {WorkspaceSession::editor, AppsSession::tool, AppId::calculator, false, true, true};
    auto second = state;
    second.sessions.select_apps = true;
    for (bool physical : {false, true}) {
        state.physical_keyboard = second.physical_keyboard = physical;
        for (int accent = 0; accent < system_accent_count; ++accent) {
            state.accent_index = second.accent_index = accent;
            if (!bounded_change(state, second, {8, 48, 232, 109})) return false;
        }
    }
    return true;
}

bool check_safe_boot_layout() {
    UiState normal{};
    normal.screen = Screen::recovery;
    normal.recovery_fault = RecoveryFault::boot_interrupted;
    auto safe = normal;
    safe.safe_boot = true;
    // The safe-mode action is rendered only in the footer, without changing
    // the recovery message or clipping the diagnostic/back keycaps.
    for (bool physical : {false, true}) {
        normal.physical_keyboard = safe.physical_keyboard = physical;
        for (int accent = 0; accent < system_accent_count; ++accent) {
            normal.accent_index = safe.accent_index = accent;
            if (!bounded_change(normal, safe, {83, 122, 175, 132})) return false;
        }
    }
    return true;
}

bool check_reset_settings_layout() {
    UiState system{};
    system.screen = Screen::system_info;
    auto confirm = system;
    auto restored = system;
    auto failed = system;
    confirm.reset_settings_notice = ResetSettingsNotice::confirm;
    restored.reset_settings_notice = ResetSettingsNotice::restored;
    failed.reset_settings_notice = ResetSettingsNotice::failed;
    for (bool physical : {false, true}) {
        system.physical_keyboard = confirm.physical_keyboard =
            restored.physical_keyboard = failed.physical_keyboard = physical;
        for (int accent = 0; accent < system_accent_count; ++accent) {
            system.accent_index = confirm.accent_index = restored.accent_index = failed.accent_index = accent;
            if (!bounded_change(system, confirm, {0, 46, screen_width, 111},
                                                     {0, 122, screen_width, 132}) ||
                !bounded_change(system, restored, {14, 105, 227, 110}) ||
                !bounded_change(restored, failed, {14, 105, 227, 110}))
                return false;
        }
    }
    return true;
}

bool check_terminal_reading_font() {
    Shell terminal;
    UiState compact{};
    compact.screen = Screen::terminal;
    compact.terminal = &terminal;
    auto large = compact;
    large.reading_font = ReadingFont::large;
    // The full welcome artwork and footer stay identical, including on hardware.
    for (bool physical : {false, true}) {
        compact.physical_keyboard = large.physical_keyboard = physical;
        if (!bounded_change(compact, large, {0, 107, screen_width, 118})) return false;
        auto hidden = large;
        hidden.cursor = false;
        if (!bounded_change(large, hidden, {0, 107, screen_width, 118})) return false;
    }

    const auto run = [&](std::u16string_view command) {
        for (auto c : command) if (!terminal.type(c)) return false;
        return terminal.submit() == Shell::Result::redraw;
    };
    if (!run(u"help") || !bounded_change(compact, large, {0, 24, screen_width, 119})) return false;
    std::array<std::uint16_t, screen_width> gutter{};
    for (int y : {37, 38, 104, 105, 117, 118}) {
        render_row(large, y, gutter.data());
        for (auto pixel : gutter) if (pixel != basalt_dark.background) return false;
    }
    for (int i = 0; i < Shell::capacity; ++i) if (!terminal.type(u'x')) return false;
    for (bool at_end : {true, false}) {
        if (!at_end && !terminal.move(false)) return false;
        auto hidden = large;
        hidden.cursor = false;
        const int top = terminal_layout::prompt_top(terminal, large.reading_font);
        const int bottom = top + terminal_layout::prompt_height(terminal, large.reading_font);
        if (bottom > 117 || !bounded_change(large, hidden, {0, top, screen_width, bottom})) return false;
    }
    return true;
}

bool check_unlock_destination_layout() {
    UiState menu{};
    menu.screen = Screen::settings;
    menu.settings_selection = static_cast<int>(SettingsRow::unlock_destination);
    const lock_layout::Bounds value{118, 98, 231, 105};
    for (bool physical : {false, true}) {
        menu.physical_keyboard = physical;
        for (int accent = 0; accent < system_accent_count; ++accent) {
            menu.accent_index = accent;
            auto terminal = menu;
            terminal.unlock_destination = UnlockDestination::terminal;
            auto apps = menu;
            apps.unlock_destination = UnlockDestination::apps;
            if (!bounded_change(menu, terminal, value) || !bounded_change(terminal, apps, value))
                return false;
        }
    }
    return true;
}

bool check_settings_palette() {
    UiState menu{};
    menu.screen = Screen::menu;
    UiState settings{};
    settings.screen = Screen::settings;
    const auto sample = [](const UiState &state, int x, int y) {
        std::array<std::uint16_t, screen_width> line{};
        render_row(state, y, line.data());
        return line[x];
    };
    for (int i = 0; i < system_accent_count; ++i) {
        menu.accent_index = settings.accent_index = i;
        const auto color = system_accent_rgb(i);
        const auto ink = rgb565((color >> 16) & 255, (color >> 8) & 255, color & 255);
        if (sample(menu, 45, 22) != ink || sample(settings, 35, 36) != ink) return false;
        UiState apps{};
        apps.screen = Screen::apps;
        apps.accent_index = i;
        if (sample(apps, 23, 33) != ink || sample(apps, 20, 39) != rgb565(89, 180, 246)) return false;
    }
    settings.settings_selection = 1;
    return sample(settings, 35, 48) == sample(menu, 45, 22) &&
           sample(settings, 35, 36) == 0;
}

bool check_theme_across_screens() {
    Shell terminal;
    FileBrowser files;
    files.open();
    TextEditor editor;
    FileViewer viewer{Card{}};
    ResourceMonitor monitor;
    monitor.open(ResourceMonitor::Source::cardputer);
    NetSnapshot net{};
    Apps apps;
    WifiInspector wifi;
    UiState state{};
    state.terminal = &terminal;
    state.files = &files;
    state.editor = &editor;
    state.viewer = &viewer;
    state.monitor = &monitor;
    state.net_diagnostic = &net;
    state.apps = &apps;
    state.wifi = &wifi;
    std::array<std::uint16_t, screen_width> out{};
    const auto contains = [&](std::uint16_t ink, int first = 0, int end = screen_height) {
        for (int y = first; y < end; ++y) {
            render_row(state, y, out.data());
            for (auto pixel : out) if (pixel == ink) return true;
        }
        return false;
    };
    constexpr Screen screens[] = {
        Screen::lock, Screen::menu, Screen::settings, Screen::system_info, Screen::keyboard_test, Screen::terminal_settings, Screen::security_settings, Screen::change_key, Screen::unavailable,
        Screen::terminal, Screen::files, Screen::editor, Screen::viewer, Screen::monitor,
        Screen::net_diag, Screen::apps, Screen::app_tool, Screen::wifi_inspector,
    };
    for (int i = 0; i < system_accent_count; ++i) {
        state.accent_index = i;
        for (auto screen : screens) {
            state.screen = screen;
            // Footer buttons must use the active accent on every screen.
            if (!contains(basalt_dark.accent(i), 119)) {
                std::cerr << "Theme does not reach footer in screen " << static_cast<int>(screen) << '\n';
                return false;
            }
        }
        state.screen = Screen::lock;
        state.invalid = true;
        render_row(state, lock_layout::field.top, out.data());
        if (out[lock_layout::field.left + 5] != basalt_dark.danger) return false;
        state.invalid = false;
    }
    // A second theme is exercised without adding a user-facing light option.
    UiTheme light;
    light.background = ink565(0xf6f5f0);
    light.text = ink565(0x151821);
    light.panel = ink565(0xe4e9ef);
    light.accents[1] = ink565(0x025083);
    state.theme = &light;
    state.accent_index = 1;
    for (auto screen : screens) {
        state.screen = screen;
        if (!contains(light.accent(1), 119)) return false;
        if (screen != Screen::lock && screen != Screen::terminal && screen != Screen::unavailable) {
            render_row(state, 0, out.data());
            if (out[0] != light.background) return false;
        }
    }
    state.screen = Screen::powered_off;
    render_row(state, 10, out.data());
    for (auto pixel : out) if (pixel) return false;
    return true;
}

bool check_mask_dot() {
    UiState empty;
    empty.cursor = false;
    auto masked = empty;
    masked.password_length = 1;
    std::array<std::uint16_t, screen_width> a{}, b{};
    int changes = 0;
    for (int y = lock_layout::field.top; y < lock_layout::field.bottom; ++y) {
        render_row(empty, y, a.data());
        render_row(masked, y, b.data());
        for (int x = 0; x < screen_width; ++x) {
            if (a[x] == b[x]) continue;
            if (x < 86 || x > 87 || y < lock_layout::field.top + 7 ||
                y > lock_layout::field.top + 8) return false;
            ++changes;
        }
    }
    return changes == 4;
}

bool check_device_notice() {
    UiState device;
    device.clock = nullptr;
    device.date = "";
    device.lock_notice = "Fn+1: crear clave local";
    auto other = device;
    other.lock_notice = "Teclado no disponible";
    other.password_length = 4;
    other.invalid = true;
    other.cursor = false;
    if (!bounded_change(device, other, {0, 85, screen_width, 100})) return false;
    device.lock_notice = nullptr;
    device.lock_hint = "Repite la clave";
    other = device;
    other.lock_hint = "12-19: letras y numero o signo";
    return bounded_change(device, other, {0, 103, screen_width, 112});
}

bool check_menu() {
    UiState menu;
    menu.screen = Screen::menu;
    auto moved = menu;
    moved.selection = 1;
    auto before_scroll = menu;
    before_scroll.selection = 3;
    auto scrolled = menu;
    scrolled.selection = 4;
    auto minute = menu;
    minute.clock = "19:43";
    auto demo = menu;
    demo.menu_demo_status = true;
    std::array<std::uint16_t, screen_width> a{}, b{};
    for (int y = 0; y < screen_height; ++y) {
        render_row(menu, y, a.data());
        render_row(minute, y, b.data());
        if (a != b) return false;
    }
    for (int y : {18, 19, 20, 42, 43, 110, 111}) {
        render_row(menu, y, a.data());
        for (auto pixel : a) if (pixel != 0) return false;
    }
    for (int y = 2; y <= 10; ++y) {
        render_row(demo, y, a.data());
        for (int x = screen_width - 4; x < screen_width; ++x) {
            if (a[x] != 0) return false;
        }
    }
    for (int y : {120, 121, 131, 132, 133, 134}) {
        render_row(menu, y, a.data());
        for (auto pixel : a) if (pixel != 0) return false;
    }
    return bounded_change(menu, moved, menu_layout::card(0), menu_layout::card(1)) &&
           bounded_change(before_scroll, scrolled, menu_layout::list) &&
           bounded_change(menu, demo, {188, 2, 236, 11});
}

bool check_floating_notice() {
    UiState base{};
    base.screen = Screen::battery_settings;
    base.battery_percent = 40;
    base.battery_saver_active = true;
    std::array<std::uint16_t, screen_width> row{};
    for (int accent = 0; accent < system_accent_count; ++accent) {
        base.accent_index = accent;
        auto event = base;
        for (auto notice : {HeaderNotice::settings_saved, HeaderNotice::saver_enabled, HeaderNotice::saver_disabled}) {
            event.header_notice = notice;
            if (!bounded_change(base, event, status_layout::notice)) return false;
            render_row(event, status_layout::notice.top, row.data());
            if (row[120] != basalt_dark.accent(accent)) return false;
        }
    }
    return true;
}

bool check_status_icons() {
    UiState state;
    state.screen = Screen::battery_settings;
    std::array<std::uint16_t, screen_width> unknown{}, normal{}, saver{}, empty{}, full{};
    for (int accent = 0; accent < system_accent_count; ++accent) {
        state.accent_index = accent;
        state.battery_saver_active = false;
        state.battery_percent = -1;
        render_row(state, 2, unknown.data());
        state.battery_percent = 40;
        render_row(state, 2, normal.data());
        state.battery_saver_active = true;
        render_row(state, 2, saver.data());
        state.battery_percent = 0;
        render_row(state, 2, empty.data());
        state.battery_percent = 100;
        render_row(state, 2, full.data());
        if (normal[215] != basalt_dark.text || saver[215] != basalt_dark.accent(accent) ||
            normal[231] != unknown[231] || saver[231] != unknown[231] ||
            empty[215] == saver[215] || full[231] != basalt_dark.accent(accent)) return false;
        for (int x : {199,200,201,208,209,210,211,212}) {
            if (saver[x] != basalt_dark.background) return false;
        }
        auto normal_state = state;
        normal_state.battery_saver_active = false;
        if (!bounded_change(normal_state, state, {213, 2, 236, 11})) return false;
    }
    return true;
}

bool check_lock_battery_icon() {
    UiState lock, menu;
    lock.screen = Screen::lock;
    menu.screen = Screen::menu;
    std::array<std::uint16_t, screen_width> a{}, b{};
    for (int accent = 0; accent < system_accent_count; ++accent) {
        lock.accent_index = menu.accent_index = accent;
        for (int percent : {-2, -1, 0, 9, 10, 40, 99, 100, 101}) {
            lock.battery_percent = menu.battery_percent = percent;
            for (bool saving : {false, true}) {
                lock.battery_saver_active = menu.battery_saver_active = saving;
                for (int y = 0; y < 9; ++y) {
                    render_row(lock, y + 6, a.data());
                    render_row(menu, y + 2, b.data());
                    // Compare the shared track and fill. The scenery visible outside a rounded
                    // corner is deliberately different from the plain menu background.
                    const int inset = y == 0 || y == 8 ? 2 : y == 1 || y == 7 ? 1 : 0;
                    for (int x = 213 + inset; x < 234 - inset; ++x)
                        if (a[x] != b[x]) return false;
                    if (y >= 3 && y < 6 && a[235] != b[235]) return false;
                }
            }
        }
        auto before = lock;
        before.battery_percent = 40;
        if (!bounded_change(before, lock, {213, 6, 236, 15})) return false;
    }
    return true;
}

bool check_keycap_geometry() {
    Shell terminal;
    FileBrowser files;
    TextEditor editor;
    FileViewer viewer{Card{}};
    ResourceMonitor monitor;
    NetSnapshot network{};
    struct Example { Screen screen; int x, host_width, device_width; };
    const Example cases[] = {
        {Screen::lock, 8, 21, 25},
        {Screen::menu, 13, 13, 13},
        {Screen::unavailable, 93, 17, 21},
        {Screen::terminal, 8, 13, 21},
        {Screen::files, 8, 25, 25},
        {Screen::editor, 8, 13, 21},
        {Screen::viewer, 8, 9, 9},
        {Screen::monitor, 8, 13, 25},
        {Screen::net_diag, 4, 25, 25},
    };
    const auto shape = [](int x, int w, auto render) {
        std::array<std::uint16_t, screen_width> row{};
        render(122, row.data());
        const auto ink = row[x + 2];
        if (!ink || row[x] == ink || row[x + 1] == ink || row[x + w - 1] == ink) return false;
        for (int col = x + 2; col < x + w - 2; ++col)
            if (row[col] != ink) return false;
        render(123, row.data());
        if (row[x + 1] != ink || row[x + w - 2] != ink) return false;
        render(126, row.data());
        if (row[x] != ink || row[x + w - 1] != ink) return false;
        render(130, row.data());
        if (row[x + 2] != ink || row[x + w - 3] != ink) return false;
        render(131, row.data());
        return row[x + 2] != ink && row[x + w - 3] != ink;
    };
    for (bool device : {false, true}) {
        for (const auto& item : cases) {
            UiState state;
            state.screen = item.screen;
            state.physical_keyboard = device;
            state.terminal = &terminal;
            state.files = &files;
            state.editor = &editor;
            state.viewer = &viewer;
            state.monitor = &monitor;
            state.net_diagnostic = &network;
            if (!shape(item.x, device ? item.device_width : item.host_width,
                       [&](int y, std::uint16_t* out) { render_row(state, y, out); })) {
                std::cerr << "Unexpected footer keycap in screen " << static_cast<int>(item.screen)
                          << " device=" << device << '\n';
                return false;
            }
        }
    }
    for (bool can_cancel : {false, true}) {
        if (!shape(8, 25, [&](int y, std::uint16_t* out) {
                render_setup_footer_row(can_cancel, y, out);
            })) return false;
    }
    return true;
}

bool check_regions() {
    using namespace lock_layout;
    UiState base, typed, blurred, wrong, minute, date, help, power;
    typed.password_length = 19;
    auto shorter = typed;
    shorter.password_length = 18;
    blurred.cursor = false;
    std::array<std::uint16_t, screen_width> on{}, off{};
    for (int y = 0; y < screen_height; ++y) {
        render_row(base, y, on.data());
        render_row(blurred, y, off.data());
        if ((on != off) != (y >= cursor_top && y < cursor_bottom)) return false;
    }
    wrong.invalid = true;
    minute.clock = "19:43";
    date.date = "Dom, 13 Dic 2026";
    help.overlay = LockOverlay::help;
    power.overlay = LockOverlay::power;
    return bounded_change(base, typed, field) && bounded_change(shorter, typed, field) &&
           bounded_change(base, blurred, field) && bounded_change(typed, wrong, field, guidance) &&
           bounded_change(base, minute, clock_date) && bounded_change(base, date, clock_date) &&
           bounded_change(typed, help, overlay) && bounded_change(help, power, overlay) &&
           bounded_change(power, base, overlay);
}
} // namespace

int main(int argc, char **argv) {
    using namespace basalt;
    if (argc != 2) {
        return 1;
    }
    constexpr int palette_size = 16 * 2;
    constexpr int row_size = screen_width / 2;
    std::array<unsigned char, palette_size + row_size * screen_height> asset{};
    std::ifstream input(argv[1], std::ios::binary);
    if (!input.read(reinterpret_cast<char *>(asset.data()), asset.size()) ||
        input.peek() != std::char_traits<char>::eof()) {
        std::cerr << "Unexpected packed asset size\n";
        return 1;
    }
    UiState state;
    constexpr std::uint16_t sentinel = 0x1234;
    std::array<std::uint16_t, screen_width + 2> row{};
    row.fill(sentinel);
    for (int y : {-1, screen_height}) {
        render_row(state, y, row.data() + 1);
    }
    for (auto pixel : row) {
        if (pixel != sentinel) {
            return 1;
        }
    }
    for (int y : {0, 36, 49, 60, 77, 84, 101, 120, screen_height - 1}) {
        render_row(state, y, row.data() + 1);
        if (row.front() != sentinel || row.back() != sentinel) {
            return 1;
        }
        for (int x = 0; x < screen_width; ++x) {
            const unsigned packed = asset[palette_size + y * row_size + x / 2];
            const unsigned palette = (x % 2 ? packed & 15 : packed >> 4) * 2;
            const auto expected = asset[palette] | (asset[palette + 1] << 8);
            if (row[x + 1] != expected) {
                std::cerr << "Packed wallpaper mismatch at " << x << ", " << y << '\n';
                return 1;
            }
        }
    }
    if (!check_recovery_layout() || !check_sessions_layout() || !check_safe_boot_layout() || !check_reset_settings_layout() || !check_terminal_reading_font() || !check_theme_across_screens() || !check_settings_palette() || !check_unlock_destination_layout() || !check_regions() || !check_mask_dot() || !check_menu() || !check_status_icons() || !check_lock_battery_icon() || !check_floating_notice() || !check_device_notice() || !check_keycap_geometry()) {
        std::cerr << "Missing pixel change or change beyond dirty bounds\n";
        return 1;
    }
    return 0;
}
