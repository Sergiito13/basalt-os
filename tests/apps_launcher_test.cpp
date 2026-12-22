#include "basalt/lock_flow.hpp"
#include "basalt/pixel_ui.hpp"
#include "input.hpp"
#include "display.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

using namespace basalt;

namespace {
std::uint64_t clock_ms = 0;
std::uint64_t now() noexcept { return clock_ms; }
bool verify(const void *, std::u16string_view pin) noexcept { return pin == u"ok"; }
using Pixels = std::array<std::uint16_t, screen_width>;
Pixels render(UiState state, int y) {
    Pixels pixels{};
    render_row(state, y, pixels.data());
    return pixels;
}

bool write_bitmap(const char *path, const UiState &state) {
    std::ofstream out(path, std::ios::binary);
    auto little = [&](std::uint32_t value, int bytes) {
        while (bytes--) { out.put(static_cast<char>(value & 255)); value >>= 8; }
    };
    constexpr int stride = screen_width * 3;
    out.write("BM", 2);
    little(54 + stride * screen_height, 4); little(0, 4); little(54, 4);
    little(40, 4); little(screen_width, 4); little(screen_height, 4);
    little(1, 2); little(24, 2); little(0, 4); little(stride * screen_height, 4);
    for (int i = 0; i < 4; ++i) little(0, 4);
    for (int y = screen_height - 1; y >= 0; --y) {
        for (auto pixel : render(state, y)) {
            little((pixel & 31) * 255 / 31, 1);
            little(((pixel >> 5) & 63) * 255 / 63, 1);
            little((pixel >> 11) * 255 / 31, 1);
        }
    }
    return out.good();
}

int raw_for(int pos, bool down) {
    for (int raw = 1; raw <= 68; ++raw)
        if (device::position(static_cast<unsigned>(raw)) == pos) return down ? raw | 128 : raw;
    return 0;
}

#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr << '\n'; return false; } } while (false)

bool exercise(const char *image) {
    LockFlow flow(verify, nullptr);
    flow.set_clocks(now, nullptr);
    CHECK(!flow.press(LockKey::commands) && flow.screen() == LockScreen::lock);
    CHECK(flow.type(u'o') && flow.type(u'k') && flow.press(LockKey::enter));
    CHECK(flow.press(LockKey::down) && flow.press(LockKey::down));
    CHECK(flow.press(LockKey::enter) && flow.screen() == LockScreen::apps);
    CHECK(flow.selection() == 2 && flow.apps().selection() == 0);
    UiState state{};
    state.screen = Screen::apps;
    state.apps = &flow.apps();
    state.physical_keyboard = true;
    if (image) CHECK(write_bitmap(image, state));

    const auto first_card = render(state, 35);
    const auto icon = render(state, 45);
    constexpr auto accent = rgb565(255, 133, 0);
    CHECK(first_card[8] == accent && first_card[120] != accent);
    CHECK(render(state, 35)[232] == accent);
    CHECK(flow.press(LockKey::right));
    CHECK(render(state, 35)[8] != accent && render(state, 35)[120] == accent);
    const auto same_icon = render(state, 45);
    CHECK(std::equal(icon.begin() + 14, icon.begin() + 38, same_icon.begin() + 14));

    device::Keyboard keyboard;
    keyboard.apply(raw_for(28, true), flow);
    CHECK(!keyboard.apply(raw_for(2, true), flow) && flow.screen() == LockScreen::apps);
    keyboard.apply(raw_for(2, false), flow);
    keyboard.apply(raw_for(28, false), flow);
    CHECK(flow.apps().selection() == 1);

    CHECK(flow.press(LockKey::enter) && flow.screen() == LockScreen::app_tool);
    clock_ms = 900;
    CHECK(flow.press(LockKey::enter) && flow.apps().running());
    clock_ms = 1899;
    CHECK(!flow.poll_app());
    clock_ms++;
    CHECK(flow.poll_app() && flow.apps().seconds() == 1);
    device::Refresh refresh;
    UiState stopwatch_state{};
    stopwatch_state.screen = Screen::app_tool;
    CHECK(refresh.update(0, false, stopwatch_state) == device::Redraw::full);
    stopwatch_state.app_clock_changed = true;
    const auto clock_redraw = refresh.update(1000, false, stopwatch_state);
    CHECK(clock_redraw == device::Redraw::app_clock);
    int sent_rows = 0;
    CHECK(device::send_frame(clock_redraw, stopwatch_state, [](int, int) {},
        [&](int from, int to) {
            if (from != app_clock_layout::top + sent_rows) return false;
            sent_rows += to - from;
            return true;
        }, [] { return true; }));
    CHECK(sent_rows == app_clock_layout::height);
    CHECK(flow.press(LockKey::enter) && !flow.apps().running());
    clock_ms = 9999;
    CHECK(!flow.poll_app() && flow.apps().seconds() == 1);
    CHECK(flow.press(LockKey::commands) && flow.apps().seconds() == 0);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::apps);
    CHECK(flow.press(LockKey::left) && flow.press(LockKey::enter));
    for (auto ch : std::u16string_view(u"2*(3+4)")) CHECK(flow.type(ch));
    CHECK(flow.press(LockKey::enter) && std::string_view(flow.apps().result()) == "14");
    CHECK(!flow.type(u'a') && flow.press(LockKey::commands));
    for (auto ch : std::u16string_view(u"1/0")) CHECK(flow.type(ch));
    CHECK(flow.press(LockKey::enter) && flow.apps().result_error());
    CHECK(flow.press(LockKey::escape) && flow.press(LockKey::down));
    CHECK(flow.press(LockKey::enter) && flow.type(u'0') && flow.press(LockKey::enter));
    CHECK(std::string_view(flow.apps().result()) == "32.0 F");
    CHECK(flow.press(LockKey::commands) && flow.press(LockKey::enter));
    CHECK(std::string_view(flow.apps().result()) == "-17.7 C");
    CHECK(flow.press(LockKey::escape) && flow.press(LockKey::right));
    CHECK(flow.press(LockKey::enter) && flow.screen() == LockScreen::monitor);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::apps);
    CHECK(flow.press(LockKey::down) && flow.apps().selection() == 5 && flow.apps().first_row() == 1);
    CHECK(!flow.press(LockKey::down));
    CHECK(flow.press(LockKey::left) && flow.apps().selection() == 4);
    CHECK(render(state, 35)[232] != accent && render(state, 105)[232] == accent);
    if (image) {
        const std::string path = std::string(image) + ".scroll.bmp";
        CHECK(write_bitmap(path.c_str(), state));
    }
    CHECK(flow.press(LockKey::enter) && flow.screen() == LockScreen::net_diag);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::apps && flow.apps().selection() == 4);
    CHECK(flow.press(LockKey::right) && flow.apps().selection() == 5 && flow.apps().first_row() == 1);
    CHECK(flow.apps().selected() == AppId::subnet && render(state, 75)[120] == accent);
    if (image) {
        const auto path = std::string(image) + ".subnet-card.bmp";
        CHECK(write_bitmap(path.c_str(), state));
    }
    const auto tap = [&](int position) {
        const bool changed = keyboard.apply(raw_for(position, true), flow);
        keyboard.apply(raw_for(position, false), flow);
        return changed;
    };
    CHECK(tap(41) && flow.screen() == LockScreen::app_tool);
    CHECK(flow.apps().input()[0] == 0 && !flow.apps().subnet() && !flow.apps().result_error());
    auto tool = state;
    tool.screen = Screen::app_tool;
    const auto initial = render(tool, 96);
    CHECK(!tap(41) && !flow.apps().result_error());
    CHECK(render(tool, 67 + 2) != render(tool, 65)); // small example is drawn
    if (image) {
        const auto path = std::string(image) + ".subnet-empty.bmp";
        CHECK(write_bitmap(path.c_str(), tool));
    }
    for (const char digit : std::string_view("192.168.10.37/27")) {
        const int pos = digit == '.' ? 53 : digit == '/' ? 54 : digit == '0' ? 10 : digit - '0';
        CHECK(tap(pos));
    }
    CHECK(std::string_view(flow.apps().input()) == "192.168.10.37/27");
    CHECK(tap(41) && flow.apps().subnet() && flow.apps().subnet()->address_count == 30);
    CHECK(render(tool, 96) != initial);
    if (image) {
        const auto path = std::string(image) + ".subnet-result.bmp";
        CHECK(write_bitmap(path.c_str(), tool));
    }
    CHECK(tap(7) && !flow.apps().subnet()); // typing invalidates the displayed result immediately
    CHECK(tap(41) && flow.apps().result_error() && !flow.apps().subnet());
    keyboard.apply(raw_for(28, true), flow);
    CHECK(tap(2) && flow.apps().input()[0] == 0 && !flow.apps().result_error());
    CHECK(tap(0) && flow.screen() == LockScreen::apps && flow.apps().selection() == 5);
    keyboard.apply(raw_for(28, false), flow);
    CHECK(tap(41) && !flow.apps().subnet() && flow.apps().input()[0] == 0);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::apps);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::menu && flow.selection() == 2);
    CHECK(flow.press(LockKey::enter) && flow.apps().selection() == 0 && flow.apps().first_row() == 0);
    flow.power_off();
    CHECK(flow.screen() == LockScreen::powered_off && !flow.press(LockKey::enter));
    return true;
}

struct AppSettings final : SettingsStore {
    Record record{};
    bool writes_fail = false;
    int writes = 0;
    Read read(Record &result) noexcept override { result = record; return Read::ready; }
    bool write(const Record &next) noexcept override {
        if (writes_fail) return false;
        record = next;
        ++writes;
        return true;
    }
};

bool exercise_order(const char *image) {
    using K = LockKey;
    using S = LockScreen;
    AppSettings store;
    SettingsValues old{};
    old.brightness = 40;
    old.keep_history = true;
    store.record = SettingsStore::encode(old);
    for (int i = SettingsStore::bytes - 4; i < SettingsStore::bytes; ++i) store.record[i] = 0;
    store.record[4] = 7;
    SettingsValues migration{};
    CHECK(SettingsStore::decode(store.record, migration) && !migration.quick_lock &&
          migration.app_order == AppOrder::original && migration.app_favorites == 0);
    // Migrate Phase 2's v8 quick-lock preference through Phase 3 saves.
    store.record[4] = 8;
    store.record[15] = 1;
    CHECK(SettingsStore::decode(store.record, migration) && migration.quick_lock &&
          migration.app_order == AppOrder::original && migration.app_favorites == 0);

    auto unlock = [](LockFlow &f) {
        return f.type(u'o') && f.type(u'k') && f.press(K::enter) && f.screen() == S::menu;
    };
    auto choose_settings = [](LockFlow &f) {
        for (int i = 0; i < 8 && f.selection() != 3; ++i) if (!f.press(K::down)) return false;
        if (!f.press(K::enter) || f.screen() != S::settings) return false;
        for (int i = 0; i < settings_row_count && f.settings_selection() != static_cast<int>(SettingsRow::app_order); ++i)
            if (!f.press(K::up)) return false;
        return f.settings_selection() == static_cast<int>(SettingsRow::app_order);
    };
    auto open_apps = [](LockFlow &f) {
        for (int i = 0; i < 8 && f.selection() != 2; ++i) if (!f.press(K::down)) return false;
        return f.press(K::enter) && f.screen() == S::apps;
    };
    LockFlow flow(verify, nullptr);
    flow.load_settings(store);
    CHECK(unlock(flow) && flow.app_order() == AppOrder::original && flow.brightness() == 40);
    CHECK(choose_settings(flow) && flow.press(K::right) && flow.app_order() == AppOrder::alphabetical);
    CHECK(flow.press(K::escape) && flow.app_order() == AppOrder::original && store.writes == 0);
    CHECK(choose_settings(flow) && flow.press(K::left) && flow.app_order() == AppOrder::favorites);
    CHECK(flow.press(K::commands) && flow.settings_status() == SettingsStatus::saved);
    if (image) {
        UiState state{};
        state.screen = Screen::settings;
        state.settings_selection = flow.settings_selection();
        state.app_order = flow.app_order();
        state.physical_keyboard = true;
        const auto path = std::string(image) + ".order-settings.bmp";
        CHECK(write_bitmap(path.c_str(), state));
    }
    CHECK(flow.press(K::escape) && open_apps(flow) && flow.apps().selected() == AppId::calculator);
    CHECK(flow.press(K::right) && flow.press(K::down) && flow.press(K::down));
    CHECK(flow.apps().selected() == AppId::subnet && flow.apps().first_row() == 1);

    device::Keyboard keyboard;
    auto toggle = [&] {
        keyboard.apply(raw_for(28, true), flow);
        const bool changed = keyboard.apply(raw_for(2, true), flow);
        keyboard.apply(raw_for(2, false), flow);
        keyboard.apply(raw_for(28, false), flow);
        return changed;
    };
    store.writes_fail = true;
    CHECK(toggle() && flow.apps().favorite_save_failed() && store.writes == 1);
    CHECK(flow.apps().selected() == AppId::subnet && !flow.apps().favorite(AppId::subnet));
    store.writes_fail = false;
    CHECK(toggle() && !flow.apps().favorite_save_failed() && store.writes == 2);
    CHECK(flow.apps().selected() == AppId::subnet && flow.apps().favorite(AppId::subnet));
    CHECK(flow.apps().selection() == 0 && flow.apps().first_row() == 0);
    CHECK(flow.apps().at(1).id == AppId::calculator);
    if (image) {
        UiState state{};
        state.screen = Screen::apps;
        state.apps = &flow.apps();
        state.physical_keyboard = true;
        const auto path = std::string(image) + ".order-favorite.bmp";
        CHECK(write_bitmap(path.c_str(), state));
    }
    CHECK(flow.press(K::enter) && flow.screen() == S::app_tool && flow.apps().selected() == AppId::subnet);
    CHECK(flow.press(K::escape) && flow.apps().selected() == AppId::subnet);
    CHECK(flow.press(K::right) && flow.press(K::commands));
    CHECK(flow.apps().at(0).id == AppId::calculator && flow.apps().at(1).id == AppId::subnet);

    SettingsValues decoded{};
    CHECK(store.record[4] == SettingsStore::version && SettingsStore::decode(store.record, decoded) && decoded.quick_lock);
    CHECK(decoded.app_favorites == (app_bit(AppId::calculator) | app_bit(AppId::subnet)));
    CHECK(decoded.brightness == old.brightness && decoded.keep_history == old.keep_history);
    auto damaged = store.record;
    damaged[17] = static_cast<std::uint8_t>(AppOrder::count);
    CHECK(!SettingsStore::decode(damaged, decoded));
    damaged = store.record;
    damaged[19] = 128;
    CHECK(!SettingsStore::decode(damaged, decoded));

    LockFlow rebooted(verify, nullptr);
    rebooted.load_settings(store);
    CHECK(unlock(rebooted) && open_apps(rebooted));
    CHECK(rebooted.app_order() == AppOrder::favorites && rebooted.apps().favorite(AppId::subnet));
    CHECK(rebooted.press(K::right) && rebooted.apps().selected() == AppId::subnet);
    CHECK(rebooted.press(K::commands) && rebooted.apps().selection() == 5 && rebooted.apps().first_row() == 1);
    CHECK(!rebooted.apps().favorite(AppId::subnet));
    CHECK(rebooted.press(K::escape) && choose_settings(rebooted));
    CHECK(rebooted.press(K::left) && rebooted.app_order() == AppOrder::alphabetical);
    CHECK(rebooted.press(K::commands) && rebooted.press(K::escape) && open_apps(rebooted));
    for (int i = 1; i < Apps::count; ++i)
        CHECK(std::string_view(rebooted.apps().at(i - 1).name) < rebooted.apps().at(i).name);
    CHECK(rebooted.apps().favorite(AppId::calculator)); // A-Z hides no apps or preferences.
    CHECK(rebooted.quick_lock() && rebooted.press(K::quick_lock) && rebooted.screen() == S::lock);
    CHECK(rebooted.type(u'o') && rebooted.type(u'k') && rebooted.press(K::enter));
    CHECK(rebooted.screen() == S::apps && rebooted.apps().favorite(AppId::calculator));

    CHECK(rebooted.press(K::escape) && choose_settings(rebooted));
    for (int i = 0; i < settings_row_count && rebooted.settings_selection() != static_cast<int>(SettingsRow::information); ++i)
        CHECK(rebooted.press(K::up));
    CHECK(rebooted.press(K::enter) && rebooted.screen() == S::system_info);
    CHECK(rebooted.press(K::commands) && rebooted.reset_settings_notice() == ResetSettingsNotice::confirm);
    CHECK(rebooted.press(K::enter) && rebooted.reset_settings_notice() == ResetSettingsNotice::restored);
    CHECK(SettingsStore::decode(store.record, decoded) && decoded == SettingsValues{});
    CHECK(rebooted.press(K::escape) && rebooted.press(K::escape) && open_apps(rebooted));
    CHECK(rebooted.app_order() == AppOrder::original && !rebooted.apps().favorite(AppId::calculator));
    return true;
}
} // namespace

int main(int argc, char **argv) {
    const char *image = argc > 1 ? argv[1] : nullptr;
    return exercise(image) && exercise_order(image) ? 0 : 1;
}
