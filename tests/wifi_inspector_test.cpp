#include "basalt/lock_flow.hpp"
#include "basalt/pixel_ui.hpp"
#include "demo_wifi.hpp"
#include "input.hpp"

#include <algorithm>
#include <array>
#include <iostream>

using namespace basalt;

namespace {
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr << '\n'; return false; } } while (false)
constexpr auto accent = rgb565(255, 133, 0);
std::uint64_t clock_ms = 0;
std::uint64_t now() noexcept { return clock_ms; }
bool verify(const void *, std::u16string_view pin) noexcept { return pin == u"ok"; }
int raw_for(int pos, bool down) {
    for (int raw = 1; raw <= 68; ++raw)
        if (device::position(static_cast<unsigned>(raw)) == pos) return down ? raw | 128 : raw;
    return 0;
}

class Survey final : public WifiSurvey {
public:
    bool start(int channel, const WifiAccessPoint::Address *bssid) noexcept override {
        if (draining) return false;
        ++starts;
        requested = channel;
        target = bssid ? bssid->back() : 0;
        return true;
    }
    Result poll(WifiScan &out) noexcept override {
        ++polls;
        out = scan;
        return response;
    }
    void cancel() noexcept override { ++cancels; }
    WifiScan scan{};
    Result response = Result::ready;
    int requested = -1, target = 0, cancels = 0, starts = 0, polls = 0;
    bool draining = false;
};

WifiAccessPoint ap(int id, int channel, int dbm, int busy = -1) {
    WifiAccessPoint p{};
    p.bssid[5] = static_cast<std::uint8_t>(id);
    p.name[0] = 'A';
    p.name[1] = '\n';
    p.channel = channel;
    p.rssi = dbm;
    p.busy = busy;
    return p;
}

bool model() {
    WifiInspector wifi;
    Survey radio;
    wifi.open(&radio);
    radio.response = WifiSurvey::Result::pending;
    CHECK(wifi.poll(0) && wifi.scanning() && radio.requested == 0);
    CHECK(!wifi.poll(200) && wifi.scanning());
    radio.scan.count = 5;
    radio.scan.points[0] = ap(1, 6, -52, 72);
    radio.scan.points[1] = ap(2, 6, -73, 99);
    radio.scan.points[2] = ap(1, 6, -95, 98);
    radio.scan.points[3] = ap(3, 11, -67, 101);
    radio.scan.points[4] = ap(4, 36, -21);
    radio.response = WifiSurvey::Result::ready;
    CHECK(wifi.poll(200));
    CHECK(wifi.scan().count == 3 && wifi.scan().points[0].name[1] == '?');
    CHECK(wifi.scan().points[1].busy == -1);
    CHECK(wifi.overlap(6) > wifi.overlap(5) && wifi.overlap(5) > wifi.overlap(4));
    CHECK(wifi.overlap(0) == 0 && wifi.overlap(36) == 0);
    CHECK(wifi.secondary() && wifi.channel() == 6 && wifi.occupancy() == 72);
    CHECK(wifi.move(1, 0) && wifi.channel() == 7 && wifi.occupancy() == -1);
    for (int c = 8; c <= 13; ++c) CHECK(wifi.move(1, 0) && wifi.channel() == c);
    CHECK(!wifi.move(1, 0));
    CHECK(wifi.activate() && wifi.poll(225) && radio.requested == 0);
    CHECK(wifi.occupancy() == -1);
    radio.response = WifiSurvey::Result::error;
    CHECK(wifi.poll(226) && wifi.failed() && wifi.occupancy() == -1);
    CHECK(wifi.escape() && wifi.view() == WifiInspector::View::networks);
    CHECK(wifi.activate() && wifi.reading_count() == 1 && wifi.signal() == -52);
    CHECK(wifi.poll(250) && radio.requested == 6 && radio.target == 1);
    radio.scan.count = 1;
    radio.scan.points[0] = ap(9, 6, -21); // different AP on same channel
    radio.response = WifiSurvey::Result::ready;
    CHECK(wifi.poll(251) && wifi.signal() == WifiInspector::missing);
    CHECK(!wifi.poll(2250) && wifi.poll(2251));
    radio.scan.points[0] = ap(1, 6, -80);
    CHECK(wifi.activate() && wifi.paused() && !wifi.scanning() && radio.cancels == 1);
    CHECK(!wifi.poll(2252) && wifi.reading_count() == 2);
    CHECK(!wifi.poll(4900));
    CHECK(wifi.activate() && wifi.poll(4900) && wifi.poll(4901) && wifi.signal() == -80);
    auto time = 4901u;
    for (int i = 0; i < 40; ++i) {
        time += 2001;
        CHECK(wifi.poll(time - 1));
        radio.scan.points[0].rssi = -95 + i;
        CHECK(wifi.poll(time));
    }
    CHECK(wifi.reading_count() == 32 && wifi.reading(0) == -87 && wifi.reading(31) == -56);
    CHECK(wifi.secondary() && wifi.reading_count() == 0);
    CHECK(wifi.escape() && wifi.cancelled() && wifi.view() == WifiInspector::View::coverage);
    CHECK(wifi.escape() && !wifi.escape() && radio.cancels == 2);
    return true;
}

struct Settings final : SettingsStore {
    Read read(Record &record) noexcept override {
        auto prefs = SettingsValues{};
        prefs.quick_lock = true;
        record = encode(prefs);
        return Read::ready;
    }
    bool write(const Record &) noexcept override { return false; }
};

bool cancellation() {
    using K = LockKey;
    using S = LockScreen;
    Settings settings;
    Survey radio;
    WifiInspector wifi;
    LockFlow flow(verify, nullptr);
    flow.set_wifi_inspector(wifi, radio);
    flow.load_settings(settings);
    const auto unlock = [&] { return flow.type(u'o') && flow.type(u'k') && flow.press(K::enter); };
    CHECK(unlock() && flow.press(K::down) && flow.press(K::down) && flow.press(K::enter));
    CHECK(flow.press(K::down) && flow.press(K::down) && flow.press(K::enter));
    CHECK(flow.press(K::commands) && flow.screen() == S::wifi_inspector);
    CHECK(flow.press(K::escape) && wifi.cancelled() && !flow.poll_wifi() && radio.starts == 0);
    CHECK(flow.press(K::enter) && flow.poll_wifi() && wifi.scanning());
    radio.response = WifiSurvey::Result::pending;
    CHECK(!flow.poll_wifi() && radio.polls == 1);
    CHECK(flow.press(K::escape) && flow.screen() == S::wifi_inspector);
    CHECK(!wifi.scanning() && wifi.cancelled() && radio.cancels == 1);
    radio.response = WifiSurvey::Result::ready;
    radio.scan.count = 1;
    radio.scan.points[0] = ap(1, 6, -52);
    radio.draining = true;
    CHECK(flow.press(K::enter) && !flow.poll_wifi() && radio.starts == 1 && radio.polls == 1);
    CHECK(!wifi.measured() && wifi.scan().count == 0);
    radio.draining = false;
    radio.scan.points[0] = ap(2, 9, -64);
    CHECK(flow.poll_wifi() && flow.poll_wifi() && radio.starts == 2 && wifi.measured());
    CHECK(wifi.scan().count == 1 && wifi.scan().points[0].bssid.back() == 2);
    CHECK(flow.press(K::enter) && wifi.view() == WifiInspector::View::coverage && flow.poll_wifi());
    CHECK(flow.press(K::quick_lock) && flow.screen() == S::lock && radio.cancels == 2);
    CHECK(!flow.poll_wifi() && unlock() && flow.screen() == S::wifi_inspector);
    CHECK(wifi.paused() && wifi.cancelled() && !wifi.scanning() && !flow.poll_wifi());
    CHECK(wifi.signal() == -64 && wifi.reading_count() == 1);
    CHECK(flow.press(K::escape) && wifi.view() == WifiInspector::View::networks);
    CHECK(flow.press(K::escape) && flow.screen() == S::net_diag);
    return true;
}

bool beacon_metadata() {
    std::array<std::uint8_t, 24> b{};
    b[12] = 3; b[13] = 1; b[14] = 6;
    b[15] = 11; b[16] = 5;
    b[19] = 184;
    CHECK(advertised_wifi_occupancy(b.data(), b.size()) == 72);
    CHECK(advertised_wifi_occupancy(b.data(), 19) == -1);
    CHECK(advertised_wifi_occupancy(nullptr, 0) == -1);
    b[19] = 0;
    CHECK(advertised_wifi_occupancy(b.data(), b.size()) == 0);
    b[19] = 255;
    CHECK(advertised_wifi_occupancy(b.data(), b.size()) == 100);
    b[16] = 4;
    CHECK(advertised_wifi_occupancy(b.data(), b.size()) == -1);
    return true;
}


bool wifi_launch_recovery() {
    using K = LockKey;
    using S = LockScreen;
    LockFlow flow(verify, nullptr);
    WifiInspector inspector;
    Survey radio;
    flow.set_wifi_inspector(inspector, radio);
    flow.set_clocks(now, nullptr);
    CHECK(flow.type(u'o') && flow.type(u'k') && flow.press(K::enter));
    CHECK(flow.press(K::down) && flow.press(K::down) && flow.press(K::enter));
    CHECK(flow.press(K::down) && flow.press(K::down) && flow.press(K::enter));
    CHECK(flow.screen() == S::net_diag && flow.wifi_from_red());
    for (const auto error : {WifiSurvey::Result::error, WifiSurvey::Result::unavailable}) {
        radio.response = error;
        CHECK(flow.press(K::commands) && flow.screen() == S::wifi_inspector);
        CHECK(flow.poll_wifi() && flow.wifi()->scanning());
        CHECK(flow.poll_wifi() && flow.screen() == S::recovery &&
              flow.recovery_fault() == RecoveryFault::wifi && !flow.wifi()->available());
        CHECK(!flow.press(K::commands)); // No SettingsStore wired in this fixture.
        CHECK(flow.press(K::enter) && flow.screen() == S::monitor);
        CHECK(flow.press(K::escape) && flow.screen() == S::recovery);
        CHECK(flow.press(K::escape) && flow.screen() == S::net_diag && flow.wifi_from_red());
    }
    radio.response = WifiSurvey::Result::ready;
    CHECK(flow.press(K::commands) && flow.poll_wifi() && flow.poll_wifi() &&
          flow.screen() == S::wifi_inspector && flow.wifi()->measured() && !flow.wifi()->scan().count);
    // A subsequent transient error is handled in the inspector, not as a launch failure.
    radio.response = WifiSurvey::Result::error;
    CHECK(flow.press(K::enter) && flow.poll_wifi() && flow.poll_wifi() &&
          flow.screen() == S::wifi_inspector && flow.wifi()->failed());
    return true;
}

bool launcher_and_pixels() {
    preview::DemoWifi demo;
    LockFlow flow(verify, nullptr);
    WifiInspector inspector;
    flow.set_wifi_inspector(inspector, demo);
    flow.set_clocks(now, nullptr);
    CHECK(flow.type(u'o') && flow.type(u'k') && flow.press(LockKey::enter));
    CHECK(flow.press(LockKey::down) && flow.press(LockKey::down) && flow.press(LockKey::enter));
    CHECK(flow.press(LockKey::down) && flow.press(LockKey::down) && flow.press(LockKey::enter));
    CHECK(flow.screen() == LockScreen::net_diag && flow.wifi_from_red());
    device::Keyboard keyboard;
    const auto key = [&](int pos) {
        const auto applied = keyboard.apply(raw_for(pos, true), flow);
        keyboard.apply(raw_for(pos, false), flow);
        return applied;
    };
    keyboard.apply(raw_for(28, true), flow);
    CHECK(key(2) && flow.screen() == LockScreen::wifi_inspector);
    CHECK(flow.poll_wifi() && flow.wifi()->scanning());
    CHECK(!flow.poll_wifi() && !flow.poll_wifi() && flow.poll_wifi());
    CHECK(flow.wifi()->scan().count == 5);
    CHECK(key(2) && flow.wifi()->channel() == 6 && flow.wifi()->occupancy() == 72);
    UiState ui{};
    ui.screen = Screen::wifi_inspector;
    ui.physical_keyboard = true;
    ui.wifi = flow.wifi();
    std::array<std::uint16_t, screen_width> before{}, after{};
    render_row(ui, 70, before.data());
    CHECK(before[97] == accent);
    CHECK(key(54) && flow.wifi()->channel() == 7 && flow.wifi()->occupancy() == -1);
    render_row(ui, 70, after.data());
    CHECK(after[113] == accent && after[97] != accent);
    render_row(ui, 123, after.data());
    CHECK(after[11] == accent && after[92] == accent && after[180] == accent);
    CHECK(key(0) && flow.wifi()->view() == WifiInspector::View::networks);
    CHECK(key(0) && flow.screen() == LockScreen::net_diag);
    CHECK(key(0) && flow.screen() == LockScreen::apps);
    return true;
}

class LinkSurvey final : public WifiSurvey {
public:
    bool start(int, const WifiAccessPoint::Address *) noexcept override { ++scans; return true; }
    Result poll(WifiScan &out) noexcept override {
        out.count = 2;
        out.points[0] = ap(1, 6, -45);
        out.points[0].name = {'D','E','M','O'};
        out.points[0].auth = WifiAuth::wpa2;
        out.points[1] = ap(2, 6, -60);
        out.points[1].auth = WifiAuth::wpa2; // sanitized SSID must not become a target.
        return Result::ready;
    }
    void cancel() noexcept override {}
    bool connection_available() const noexcept override { return true; }
    bool connect(const WifiAccessPoint &point, std::string_view pass) noexcept override {
        ++connections;
        valid = point.bssid.back() == 1 && pass == "demo-key";
        return valid;
    }
    LinkResult poll_link(IPv4 &out) noexcept override { out = {192, 0, 2, 10}; return result; }
    bool disconnect() noexcept override { ++disconnects; return cleanup_ok; }
    int scans = 0, connections = 0, disconnects = 0;
    bool valid = false, cleanup_ok = true;
    LinkResult result = LinkResult::pending;
};

bool connection_lifecycle() {
    using K = LockKey;
    using V = WifiInspector::View;
    using L = WifiInspector::Link;
    Settings settings;
    LinkSurvey radio;
    WifiInspector wifi;
    LockFlow flow(verify, nullptr);
    flow.set_wifi_inspector(wifi, radio);
    flow.set_clocks(now, nullptr);
    flow.load_settings(settings);
    const auto unlock = [&] { return flow.type(u'o') && flow.type(u'k') && flow.press(K::enter); };
    CHECK(unlock() && flow.press(K::down) && flow.press(K::down) && flow.press(K::enter));
    CHECK(flow.press(K::down) && flow.press(K::down) && flow.press(K::enter));
    CHECK(flow.press(K::commands) && flow.poll_wifi() && flow.poll_wifi());
    CHECK(radio.scans == 1 && radio.connections == 0);
    CHECK(flow.press(K::down) && !flow.press(K::help)); // unsafe replacement characters
    CHECK(flow.press(K::up) && flow.press(K::tab) && wifi.view() == V::connection);
    CHECK(wifi.link() == L::password && !flow.press(K::enter) && radio.connections == 0);
    CHECK(!flow.type(u'\u00e9'));
    for (auto c : std::u16string_view(u"demo-key")) CHECK(flow.type(c));
    CHECK(wifi.password_size() == 8 && flow.press(K::backspace) && wifi.password_size() == 7);
    CHECK(flow.type(u'y') && flow.press(K::quick_lock) && wifi.password_size() == 0);
    const auto erased = [&] {
        const auto *first = reinterpret_cast<const char *>(&wifi);
        const std::string_view bytes(first, sizeof wifi);
        return bytes.find("demo-key") == std::string_view::npos;
    };
    CHECK(erased());
    CHECK(radio.connections == 0 && unlock() && wifi.link() == L::cancelled);
    CHECK(flow.press(K::enter) && wifi.link() == L::password);
    for (auto c : std::u16string_view(u"demo-key")) CHECK(flow.type(c));
    clock_ms = 100;
    CHECK(flow.press(K::enter) && radio.valid && wifi.link() == L::connecting && wifi.password_size() == 0 && erased());
    CHECK(radio.connections == 1 && radio.scans == 1);
    CHECK(!flow.poll_wifi());
    radio.result = WifiSurvey::LinkResult::connected;
    CHECK(flow.poll_wifi() && wifi.link() == L::connected && wifi.ip()[3] == 10);
    CHECK(flow.press(K::enter) && wifi.link() == L::disconnected && radio.disconnects == 1);
    CHECK(wifi.ip() == IPv4{});
    CHECK(flow.press(K::enter) && wifi.link() == L::password);
    for (auto c : std::u16string_view(u"demo-key")) CHECK(flow.type(c));
    radio.result = WifiSurvey::LinkResult::pending;
    CHECK(flow.press(K::enter) && wifi.link() == L::connecting);
    clock_ms += WifiInspector::link_timeout_ms;
    CHECK(flow.poll_wifi() && wifi.link() == L::timeout && radio.disconnects == 2);
    CHECK(flow.press(K::enter) && wifi.link() == L::password);
    for (auto c : std::u16string_view(u"demo-key")) CHECK(flow.type(c));
    CHECK(flow.press(K::enter) && flow.press(K::escape) && wifi.link() == L::cancelled && radio.disconnects == 3);
    CHECK(flow.press(K::enter) && wifi.link() == L::password);
    for (auto c : std::u16string_view(u"demo-key")) CHECK(flow.type(c));
    CHECK(flow.press(K::enter));
    radio.result = WifiSurvey::LinkResult::error;
    CHECK(flow.poll_wifi() && wifi.link() == L::error && radio.disconnects == 4);
    CHECK(flow.press(K::enter) && wifi.link() == L::password);
    for (auto c : std::u16string_view(u"demo-key")) CHECK(flow.type(c));
    CHECK(flow.press(K::enter));
    radio.result = WifiSurvey::LinkResult::connected;
    CHECK(flow.poll_wifi() && wifi.link() == L::connected);
    radio.result = WifiSurvey::LinkResult::lost;
    CHECK(flow.poll_wifi() && wifi.link() == L::lost && wifi.ip() == IPv4{});
    CHECK(flow.press(K::enter) && wifi.link() == L::password);
    for (auto c : std::u16string_view(u"demo-key")) CHECK(flow.type(c));
    CHECK(flow.press(K::enter));
    radio.result = WifiSurvey::LinkResult::connected;
    CHECK(flow.poll_wifi() && wifi.link() == L::connected);
    radio.cleanup_ok = false;
    CHECK(flow.press(K::quick_lock) && unlock() && wifi.link() == L::cleanup_error);
    CHECK(!flow.press(K::enter) && wifi.password_size() == 0 && wifi.ip() == IPv4{});
    CHECK(flow.press(K::escape) && wifi.view() == V::networks && radio.scans == 1);
    CHECK(flow.press(K::escape) && flow.screen() == LockScreen::net_diag && radio.connections == 6);
    std::printf("LockFlow=%zu UiState=%zu WifiInspector=%zu\n", sizeof(LockFlow), sizeof(UiState), sizeof(WifiInspector));
    return true;
}

class AuthSurvey final : public WifiSurvey {
public:
    bool start(int, const WifiAccessPoint::Address *) noexcept override { ++scans; return true; }
    Result poll(WifiScan &out) noexcept override {
        constexpr WifiAuth modes[] = {WifiAuth::wpa2, WifiAuth::wpa3, WifiAuth::mixed23, WifiAuth::open,
                                     WifiAuth::owe, WifiAuth::wep, WifiAuth::wpa, WifiAuth::enterprise};
        out.count = 8;
        for (int i = 0; i < out.count; ++i) {
            out.points[i] = ap(i + 1, 6, -40 - i);
            out.points[i].name = {'D','E','M','O'};
            out.points[i].auth = modes[i];
        }
        return Result::ready;
    }
    void cancel() noexcept override {}
    bool connection_available() const noexcept override { return true; }
    bool connect(const WifiAccessPoint &point, std::string_view key) noexcept override {
        ++connections;
        chosen = point;
        correct_key = wifi_requires_password(point.auth) ? key == "demo-key" : key.empty();
        return correct_key;
    }
    LinkResult poll_link(IPv4 &out) noexcept override { out = {192, 0, 2, 55}; return LinkResult::connected; }
    bool disconnect() noexcept override { ++disconnects; return true; }
    WifiAccessPoint chosen{};
    bool correct_key = false;
    int scans = 0, connections = 0, disconnects = 0;
};

bool phase_a_modes() {
    using L = WifiInspector::Link;
    CHECK(wifi_auth_matches(WifiAuth::mixed23, WifiAuth::wpa3));
    CHECK(!wifi_auth_matches(WifiAuth::mixed23, WifiAuth::wpa2));
    CHECK(!wifi_auth_matches(WifiAuth::owe, WifiAuth::open));
    CHECK(!wifi_auth_matches(WifiAuth::mixed12, WifiAuth::wpa));
    CHECK(!wifi_auth_matches(WifiAuth::enterprise, WifiAuth::enterprise));
    AuthSurvey radio;
    WifiInspector wifi;
    wifi.open(&radio);
    CHECK(wifi.poll(0) && wifi.poll(1) && radio.scans == 1);
    constexpr WifiAuth modes[] = {WifiAuth::wpa2, WifiAuth::wpa3, WifiAuth::mixed23, WifiAuth::open, WifiAuth::owe};
    for (int i = 0; i < 5; ++i) {
        CHECK(wifi.can_connect() && wifi.open_connection() && radio.connections == i);
        CHECK(wifi.target().auth == modes[i] && wifi.target().bssid.back() == i + 1);
        if (wifi_requires_password(modes[i])) {
            CHECK(wifi.link() == L::password && !wifi.activate(10));
            for (auto c : std::u16string_view(u"demo-key")) CHECK(wifi.type(c));
        } else {
            CHECK(wifi.link() == L::confirm && !wifi.type(u'x') && wifi.password_size() == 0);
        }
        CHECK(wifi.activate(10) && radio.chosen.auth == modes[i] && radio.correct_key && wifi.password_size() == 0);
        CHECK(wifi.poll(11) && wifi.link() == L::connected);
        CHECK(wifi.activate() && wifi.link() == L::disconnected && wifi.escape());
        CHECK(wifi.move(0, 1));
    }
    CHECK(!wifi.can_connect() && !wifi.open_connection()); // legacy WEP
    CHECK(wifi.move(0, 1) && !wifi.can_connect()); // legacy WPA
    CHECK(wifi.move(0, 1) && !wifi.can_connect()); // Enterprise deliberately postponed
    CHECK(wifi.open_manual_connection() && wifi.link() == L::ssid && radio.connections == 5);
    CHECK(!wifi.activate() && !wifi.type(u'\u00e9'));
    for (auto c : std::u16string_view(u"Hidden-demo")) CHECK(wifi.type(c));
    CHECK(wifi.activate() && wifi.link() == L::auth);
    CHECK(wifi.move(1, 0) && wifi.target().auth == WifiAuth::wpa3);
    CHECK(wifi.activate() && wifi.link() == L::password && radio.connections == 5);
    for (auto c : std::u16string_view(u"demo-key")) CHECK(wifi.type(c));
    CHECK(wifi.activate(10) && radio.connections == 6 && radio.scans == 1);
    CHECK(radio.chosen.channel == 0 && radio.chosen.bssid == WifiAccessPoint::Address{});
    CHECK(std::string_view(radio.chosen.name.data()) == "Hidden-demo" && radio.chosen.auth == WifiAuth::wpa3);
    CHECK(wifi.cancel_task() && wifi.link() == L::cancelled && wifi.escape());
    CHECK(wifi.open_manual_connection() && wifi.type(u'A') && wifi.cancel_task());
    CHECK(wifi.target().name[0] == 0 && wifi.link() == L::cancelled); // clear draft SSID
    CHECK(!wifi.activate()); // no retry an empty manual draft
    CHECK(wifi.escape() && radio.connections == 6 && radio.disconnects == 6);
    return true;
}
}
int main() { return model() && cancellation() && beacon_metadata() && wifi_launch_recovery() && launcher_and_pixels() && connection_lifecycle() && phase_a_modes() ? 0 : 1; }
