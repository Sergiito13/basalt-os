#pragma once
#include "basalt/audio_control.hpp"

#include "basalt/shell.hpp"
#include "basalt/file_browser.hpp"
#include "basalt/file_viewer.hpp"
#include "basalt/text_editor.hpp"
#include "basalt/resource_monitor.hpp"
#include "basalt/storage_manager.hpp"
#include "basalt/apps.hpp"
#include "basalt/app_lifecycle.hpp"
#include "basalt/settings_store.hpp"
#include "basalt/power_manager.hpp"
#include "basalt/header_notice.hpp"
#include "basalt/wifi_inspector.hpp"
#include "basalt/ble_inspector.hpp"
#include "basalt/sensor_manager.hpp"
#include "basalt/session_dock.hpp"
#include "basalt/global_search.hpp"
#include "basalt/notification_center.hpp"

#include <cstdint>

namespace basalt {

inline constexpr int screen_width = 240, screen_height = 135;

enum class Screen { lock, menu, settings, system_info, recovery, battery_settings, keyboard_test, terminal_settings, security_settings, change_key, unavailable, terminal, files, editor, viewer, monitor, net_diag, apps, app_tool, wifi_inspector, powered_off, sessions, global_search, notifications, quick_settings, ble_inspector, sensor_manager };

namespace terminal_layout {
inline constexpr int footer_top = 119;
inline constexpr int large_output_prompt_top = 106;
inline constexpr int large_welcome_prompt_top = 107; // Teide divider is at y=105.
constexpr int prompt_top(ShellOutput output, ReadingFont font = ReadingFont::compact) noexcept {
    switch (output) {
    case ShellOutput::welcome:
    case ShellOutput::mascot: return font == ReadingFont::large ? large_welcome_prompt_top : 108;
    case ShellOutput::cleared: return 20;
    case ShellOutput::unknown: return 76;
    case ShellOutput::commands: return font == ReadingFont::large ? large_output_prompt_top : 111;
    case ShellOutput::listing:
    case ShellOutput::text:
    case ShellOutput::error: return font == ReadingFont::large ? large_output_prompt_top : 104;
    case ShellOutput::help: return font == ReadingFont::large ? large_output_prompt_top : 108;
    }
    return 20;
}
inline constexpr int scrollback_prompt_top = 108, suggestion_prompt_top = 108;
inline constexpr int palette_prompt_top = 34;
inline int prompt_height(const Shell &shell, ReadingFont font) noexcept {
    return shell.palette_active() ? 8 : reading_height(font) + 1;
}
inline int prompt_top(const Shell &shell, ReadingFont font = ReadingFont::compact) noexcept {
    if (shell.palette_active()) return palette_prompt_top;
    if (shell.history_search_active()) return 42;
    if (shell.suggestion_count() || shell.viewing_output()) {
        if (font == ReadingFont::large) return large_output_prompt_top;
        return shell.suggestion_count() ? suggestion_prompt_top : scrollback_prompt_top;
    }
    return prompt_top(shell.output(), font);
}
} // namespace terminal_layout

enum class WelcomeArt { teide, peren };
inline constexpr std::uint32_t welcome_rgb = 0xef8b32;
constexpr std::uint16_t rgb565(unsigned r, unsigned g, unsigned b) noexcept {
    return static_cast<std::uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}
inline constexpr auto welcome_ink = rgb565(welcome_rgb >> 16, (welcome_rgb >> 8) & 255,
                                           welcome_rgb & 255);

// The renderer consumes semantic roles, not screen-specific theme choices.
constexpr std::uint16_t ink565(std::uint32_t color) noexcept {
    return rgb565(color >> 16, (color >> 8) & 255, color & 255);
}

struct UiTheme {
    std::uint16_t background = ink565(0x000000);
    std::uint16_t text = ink565(0xffffff);
    std::uint16_t soft_text = ink565(0xffe9c1);
    std::uint16_t muted = ink565(0xa5adca);
    std::uint16_t subdued = ink565(0x808aab);
    std::uint16_t neutral_text = ink565(0xb7b7b7);
    std::uint16_t emphasis = ink565(0xff9d4d);
    std::uint16_t danger = ink565(0xff745f);
    std::uint16_t panel = ink565(0x0d1328);
    std::uint16_t deep_panel = ink565(0x080c18);
    std::uint16_t border = ink565(0x2f395b);
    std::uint16_t field_text = ink565(0xfff6e0);
    std::uint16_t field_border = ink565(0xc9caeb);
    std::uint16_t selection = ink565(0x291b10);
    std::uint16_t app_card = ink565(0x10131b);
    std::uint16_t selected_app_card = ink565(0x27180f);
    std::uint16_t viewer_divider = ink565(0x353535);
    std::uint16_t viewer_hint = ink565(0x9c9c9c);
    std::uint16_t viewer_selection = ink565(0x181818);
    std::uint16_t syntax_string = ink565(0x7bd4ab);
    std::uint16_t accents[system_accent_count] = {
        ink565(system_accent_rgb(0)), ink565(system_accent_rgb(1)),
        ink565(system_accent_rgb(2)), ink565(system_accent_rgb(3)),
    };

    constexpr std::uint16_t accent(int index) const noexcept {
        return accents[index >= 0 && index < system_accent_count ? index : 0];
    }
};

inline constexpr UiTheme basalt_dark{};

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

namespace status_layout {
inline constexpr lock_layout::Bounds notice{76, 1, 164, 12};
}

namespace app_clock_layout {
inline constexpr int top = 57, height = 14;
}

namespace monitor_layout {
// A metric's complete text band (and its stable label) is nine rows high.
inline constexpr int top = 36, pitch = 11, height = 9;
constexpr int row_top(int index) noexcept { return top + index * pitch; }
} // namespace monitor_layout

// A bounded, presentation-only boot trace, never a credential or hardware probe.
struct BootTrace {
    static constexpr int lines = 9;
    int visible = 1;
    bool simulated = false;
    const BootDiagnostics *diagnostics = nullptr;
};

struct UiState {
    const BootTrace *boot = nullptr;
    Screen screen = Screen::lock;
    int selection = 0;
    int password_length = 0;
    bool invalid = false;
    bool cursor = true;
    const char* clock = "19:42";
    const char* date = "S\xc3\xa1" "b, 12 Dic 2026";
    LockOverlay overlay = LockOverlay::none;
    bool menu_demo_status = false;
    AudioStatus audio_status = AudioStatus::unavailable;
    std::uint8_t audio_volume = 0;
    int battery_percent = -1; // Unknown; only a validated provider may supply 0–100.
    bool battery_saver_active = false;
    BatterySaver battery_saver_pending = BatterySaver::auto20;
    // Only the desktop energy lab sets this; physical firmware keeps old settings UI.
    bool power_settings_available = false, standby_available = false;
    PowerProfile power_profile{};
    int power_selection = 0;
    SettingsStatus power_status = SettingsStatus::current;
    HeaderNotice header_notice = HeaderNotice::none;
    DegradedMode degraded{};
    const Shell *terminal = nullptr;
    const FileBrowser *files = nullptr;
    const TextEditor *editor = nullptr;
    const FileViewer *viewer = nullptr;
    const Appearance *appearance = nullptr;
    const NetSnapshot *net_diagnostic = nullptr;
    bool net_help = false, wifi_from_red = false, ble_from_red = false, sensors_available = false;
    // The projected screen selects the active inspector; neither borrows the other model.
    union {
        const WifiInspector *wifi = nullptr;
        const BleInspector *ble;
        const SensorManager *sensors;
    };
    const ResourceMonitor *monitor = nullptr;
    const HardwareCapabilities *hardware_capabilities = nullptr;
    const StorageManager *storage = nullptr;
    const Apps *apps = nullptr;
    const GlobalSearch *global_search = nullptr;
    bool global_search_available = false;
    const NotificationCenter *notifications = nullptr;
    bool notifications_available = false;
    const AppLifecycle *supervisor = nullptr;
    SessionView sessions{};
    RequirementCheck app_requirement{}, document_requirement{};
    AppMemoryState app_memory_state = AppMemoryState::unknown;
    bool app_clock = false, app_clock_changed = false;
    ResourceMonitor::Mask monitor_changed = 0;
    int brightness = 100;
    int settings_brightness = 100;
    int settings_selection = 0;
    DisplayTimeout display_timeout = DisplayTimeout::never;
    bool dim_before_off = true;
    AutoLock auto_lock = AutoLock::never;
    bool quick_lock = false;
    KeyChangeStage key_change_stage = KeyChangeStage::current;
    SecurityNotice security_notice = SecurityNotice::none;
    int security_selection = 0, key_change_length = 0;
    bool can_change_key = false;
    TerminalStart terminal_start = TerminalStart::home;
    ReadingFont reading_font = ReadingFont::compact;
    UnlockDestination unlock_destination = UnlockDestination::menu;
    AppOrder app_order = AppOrder::original;
    HistoryNotice history_notice = HistoryNotice::none;
    int terminal_settings_selection = 0;
    bool keep_history = false, history_store_available = false;
    KeyRepeatMode key_repeat = KeyRepeatMode::normal;
    const char *last_test_key = nullptr;
    unsigned test_key_count = 0;
    SettingsStatus settings_status = SettingsStatus::current;
    ResetSettingsNotice reset_settings_notice = ResetSettingsNotice::none;
    RecoveryFault recovery_fault = RecoveryFault::none;
    bool recovery_can_reset = false;
    bool safe_boot = false;
    int accent_index = 0;
    const UiTheme *theme = nullptr; // null uses Basalto dark
    bool settings_sd_available = false;
    const char *firmware_version = nullptr;
    bool physical_keyboard = false;
    const char *lock_hint = nullptr;
    const char *lock_notice = nullptr;
    WelcomeArt welcome_art = WelcomeArt::teide;
    bool welcome_sd_mounted = false;
};

void render_row(const UiState&, int y, std::uint16_t* out) noexcept;
void render_setup_footer_row(bool can_cancel, int y, std::uint16_t* out, int accent_index = 0) noexcept;

} // namespace basalt
