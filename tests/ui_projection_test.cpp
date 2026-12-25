#include "basalt/lock_flow.hpp"
#include "demo_wifi.hpp"
#include "preview_state.hpp"
#include "runtime_snapshot.hpp"

#include <cstdint>
#include <iostream>
#include <string_view>

namespace {
using namespace basalt;
using Key = LockKey;

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            std::cerr << __LINE__ << ": " #condition "\n";                                         \
            return false;                                                                          \
        }                                                                                          \
    } while (false)

constexpr char version[] = "test-build";
constexpr char notice[] = "test-notice";

bool verify(const void *, std::u16string_view key) noexcept { return key == u"x"; }

bool submit(LockFlow &flow, std::u16string_view text) {
    for (auto c : text)
        if (!flow.type(c))
            return false;
    return flow.press(Key::enter);
}

bool open_row(LockFlow &flow, int row) {
    for (int i = 0; i < row; ++i)
        if (!flow.press(Key::down))
            return false;
    return flow.press(Key::enter);
}

bool common(const UiState &s, const LockFlow &flow, Screen screen) {
    CHECK(s.screen == screen);
    CHECK(s.selection == flow.selection() && s.password_length == flow.password_length());
    CHECK(s.invalid == flow.invalid() && s.header_notice == flow.header_notice());
    CHECK(s.battery_percent == flow.battery_percent());
    CHECK(s.battery_saver_active == flow.battery_saver_active());
    CHECK(s.battery_saver_pending == flow.battery_saver());
    CHECK(s.settings_selection == flow.settings_selection());
    CHECK(s.display_timeout == flow.display_timeout() && s.dim_before_off == flow.dim_before_off());
    CHECK(s.key_repeat == flow.key_repeat_mode() && s.auto_lock == flow.auto_lock());
    CHECK(s.quick_lock == flow.quick_lock() && s.can_change_key == flow.can_change_key());
    CHECK(s.key_change_stage == flow.key_change_stage());
    CHECK(s.security_selection == flow.security_selection());
    CHECK(s.security_notice == flow.security_notice() &&
          s.key_change_length == flow.key_change_length());
    CHECK(s.terminal_start == flow.terminal_start() && s.reading_font == flow.reading_font());
    CHECK(s.unlock_destination == flow.unlock_destination() && s.app_order == flow.app_order());
    CHECK(s.history_notice == flow.history_notice() && s.keep_history == flow.keep_history());
    CHECK(s.terminal_settings_selection == flow.terminal_settings_selection());
    CHECK(s.history_store_available == flow.shell().has_history_store());
    CHECK(s.last_test_key == flow.last_test_key() && s.test_key_count == flow.test_key_count());
    CHECK(s.settings_status == flow.settings_status());
    CHECK(s.reset_settings_notice == flow.reset_settings_notice());
    CHECK(s.recovery_fault == flow.recovery_fault() &&
          s.recovery_can_reset == flow.recovery_can_reset() && s.safe_boot == flow.safe_boot());
    CHECK(s.accent_index == flow.accent_index() && s.appearance == &flow.appearance());
    CHECK(s.apps == &flow.apps() && s.app_clock == flow.app_clock() && s.supervisor == &flow.app_lifecycle());
    CHECK(s.wifi == flow.wifi() && s.wifi_from_red == flow.wifi_from_red());
    CHECK(s.net_diagnostic == (screen == Screen::net_diag ? &flow.net_diagnostic() : nullptr));
    CHECK(s.net_help == (screen == Screen::net_diag && flow.net_help()));
    CHECK(s.firmware_version == (screen == Screen::system_info ? version : nullptr));
    return true;
}

bool inspect(const LockFlow &flow, Screen screen, bool demo) {
    const auto adv = device::snapshot(flow, false, notice);
    const auto host = preview::ui_state(flow, WelcomeArt::peren);
    CHECK(common(adv, flow, screen) && common(host, flow, screen));
    CHECK(adv.physical_keyboard && !adv.cursor && adv.lock_notice == notice);
    CHECK(!adv.clock && adv.date && !*adv.date && !adv.menu_demo_status);
    CHECK(adv.welcome_art == WelcomeArt::teide && !adv.settings_sd_available);
    CHECK(adv.brightness == 100);
    CHECK(adv.settings_brightness == (screen == Screen::settings ? flow.brightness() : 100));
    CHECK(adv.terminal == &flow.shell() && adv.files == &flow.files());
    CHECK(adv.editor == &flow.editor() && adv.viewer == &flow.viewer());
    CHECK(adv.monitor == &flow.monitor());
    CHECK(!host.physical_keyboard && host.cursor && !host.lock_notice);
    CHECK(host.clock && host.date && *host.date && host.menu_demo_status == demo);
    CHECK(host.welcome_art == WelcomeArt::peren && host.brightness == flow.effective_brightness());
    CHECK(host.settings_brightness == flow.brightness());
    CHECK(host.settings_sd_available ==
          (screen == Screen::system_info && flow.files().available()));
    CHECK(host.terminal == (screen == Screen::terminal ? &flow.shell() : nullptr));
    CHECK(host.files == (screen == Screen::files ? &flow.files() : nullptr));
    CHECK(host.editor == (screen == Screen::editor ? &flow.editor() : nullptr));
    CHECK(host.viewer == (screen == Screen::viewer ? &flow.viewer() : nullptr));
    CHECK(host.monitor == (screen == Screen::monitor ? &flow.monitor() : nullptr));
    return true;
}

bool recovery() {
    struct Store : SettingsStore {
        Read read(Record &out) noexcept override {
            SettingsValues values{};
            values.brightness = 40;
            out = encode(values);
            return Read::ready;
        }
        bool write(const Record &) noexcept override { return false; }
    } store;
    LockFlow flow(verify, nullptr);
    flow.load_settings(store, true);
    CHECK(submit(flow, u"x") && flow.screen() == LockScreen::recovery);
    CHECK(flow.safe_boot() && flow.recovery_fault() == RecoveryFault::boot_interrupted &&
          !flow.recovery_can_reset());
    CHECK(inspect(flow, Screen::recovery, true));
    CHECK(flow.press(Key::help) && !flow.safe_boot() && flow.brightness() == 40);
    CHECK(inspect(flow, Screen::menu, true));
    return true;
}

bool dock() {
    LockFlow flow(verify, nullptr);
    CHECK(!flow.session_view().enabled && submit(flow, u"x"));
    CHECK(flow.session_view().enabled && flow.press(Key::enter));
    CHECK(flow.type(u'a') && flow.press(Key::sessions));
    CHECK(inspect(flow, Screen::sessions, true));
    const auto device_state = device::snapshot(flow, false, notice);
    const auto host_state = preview::ui_state(flow, WelcomeArt::peren);
    CHECK(device_state.sessions.workspace == WorkspaceSession::terminal &&
          host_state.sessions.workspace == WorkspaceSession::terminal && host_state.sessions.select_apps);
    CHECK(flow.press(Key::escape) && std::string_view(flow.shell().input()) == "a");
    return true;
}

bool session() {
    LockFlow flow(verify, nullptr);
    flow.set_clocks([]() noexcept -> std::uint64_t { return 1000; }, nullptr);
    CHECK(flow.type(u'z') && inspect(flow, Screen::lock, true));
    CHECK(flow.press(Key::enter) && flow.invalid() && inspect(flow, Screen::lock, true));
    CHECK(submit(flow, u"x"));
    flow.update_battery_percent(10);
    flow.post_header_notice(HeaderNotice::settings_saved);
    CHECK(flow.battery_saver_active() && flow.header_notice() == HeaderNotice::settings_saved);
    CHECK(inspect(flow, Screen::menu, true));
    CHECK(open_row(flow, 4) && inspect(flow, Screen::unavailable, false));
    flow.power_off();
    CHECK(inspect(flow, Screen::powered_off, false));
    return true;
}

bool settings(SettingsRow row, Screen screen, bool present = true) {
    LockFlow flow(verify, nullptr, Card{present});
    flow.set_firmware_version([]() noexcept { return version; });
    flow.set_change_key([](void *, std::u16string_view,
                           std::u16string_view) noexcept { return CredentialChange::denied; },
                        nullptr);
    CHECK(submit(flow, u"x") && open_row(flow, 3));
    CHECK(flow.press(Key::left) && flow.brightness() == 90 &&
          inspect(flow, Screen::settings, true));
    CHECK(open_row(flow, static_cast<int>(row)));
    if (row == SettingsRow::keyboard_test)
        CHECK(flow.press(Key::help));
    if (row == SettingsRow::terminal)
        CHECK(flow.press(Key::down));
    CHECK(inspect(flow, screen, row != SettingsRow::security));
    if (row == SettingsRow::security) {
        CHECK(open_row(flow, 1) && flow.type(u'a'));
        CHECK(inspect(flow, Screen::change_key, false));
    }
    return true;
}

bool files() {
    LockFlow flow(verify, nullptr);
    CHECK(submit(flow, u"x") && open_row(flow, 1) && inspect(flow, Screen::files, true));
    CHECK(flow.press(Key::escape) && flow.press(Key::up) && flow.press(Key::enter));
    CHECK(inspect(flow, Screen::terminal, false));
    CHECK(submit(flow, u"ver /sd/docs/nota.txt") && inspect(flow, Screen::viewer, false));
    CHECK(flow.press(Key::escape) && submit(flow, u"edit /sd/docs/nota.txt"));
    CHECK(inspect(flow, Screen::editor, true));
    CHECK(flow.press(Key::escape) && submit(flow, u"monitor"));
    CHECK(inspect(flow, Screen::monitor, false));
    return true;
}

bool apps() {
    preview::DemoWifi demo;
    WifiInspector inspector;
    LockFlow flow(verify, nullptr);
    flow.set_wifi_inspector(inspector, demo);
    CHECK(submit(flow, u"x") && open_row(flow, 2) && inspect(flow, Screen::apps, true));
    CHECK(flow.press(Key::enter) && inspect(flow, Screen::app_tool, true));
    CHECK(flow.press(Key::escape) && flow.press(Key::right) && flow.press(Key::enter));
    CHECK(flow.recovery_fault() == RecoveryFault::stopwatch &&
          inspect(flow, Screen::recovery, true));
    CHECK(flow.press(Key::escape) && flow.press(Key::left) && open_row(flow, 2));
    CHECK(flow.press(Key::help) && inspect(flow, Screen::net_diag, false));
    CHECK(flow.press(Key::commands) && inspect(flow, Screen::wifi_inspector, true));
    flow.power_off();
    return true;
}
} // namespace

int main() {
    using namespace basalt;
    return session() && dock() && recovery() && files() && apps() &&
                   settings(SettingsRow::information, Screen::system_info) &&
                   settings(SettingsRow::information, Screen::system_info, false) &&
                   settings(SettingsRow::battery, Screen::battery_settings) &&
                   settings(SettingsRow::keyboard_test, Screen::keyboard_test) &&
                   settings(SettingsRow::terminal, Screen::terminal_settings) &&
                   settings(SettingsRow::security, Screen::security_settings)
               ? 0
               : 1;
}
