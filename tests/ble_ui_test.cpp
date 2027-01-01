#include "basalt/session_ui.hpp"
#include "demo_ble.hpp"
#include "demo_wifi.hpp"
#include <array>
#include <cstdio>
#include <fstream>
#include <iostream>

using namespace basalt;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; return 1; } } while (false)
using K = LockKey;
using S = LockScreen;
std::uint64_t time_ms = 0;
std::uint64_t now() noexcept { return time_ms; }
bool verify(const void *, std::u16string_view pin) noexcept { return pin == u"ok"; }
struct Settings final : SettingsStore {
    Read read(Record &record) noexcept override {
        auto prefs = SettingsValues{};
        prefs.quick_lock = true;
        record = encode(prefs);
        return Read::ready;
    }
    bool write(const Record &) noexcept override { return false; }
};

bool frame(const LockFlow &flow, const char *path = nullptr) {
    auto state = session_ui_state(flow);
    if (flow.screen() != S::ble_inspector || state.screen != Screen::ble_inspector || state.ble != flow.ble())
        return false;
    state.menu_demo_status = true;
    std::array<std::uint16_t, screen_width + 2> row{};
    std::ofstream out;
    if(path) out.open(path, std::ios::binary);
    for(int y=0;y<screen_height;++y) {
        row.fill(0x5a5a);
        render_row(state,y,row.data()+1);
        if(row.front()!=0x5a5a || row.back()!=0x5a5a) return false;
        if(path) out.write(reinterpret_cast<const char*>(row.data()+1),screen_width*sizeof(std::uint16_t));
    }
    return !path || static_cast<bool>(out);
}

int main(int argc, char **argv) {
    static_assert(sizeof(LockFlow)<12288);
    static_assert(sizeof(UiState)<=360);
    static_assert(sizeof(BleInspector)<1400);
    Settings settings;
    preview::DemoBle demo;
    preview::DemoWifi wifi;
    BleInspector ble(demo);
    WifiInspector inspector;
    AuxiliaryControls controls{&ble};
    LockFlow flow(verify,nullptr); flow.set_auxiliary(controls);
    flow.set_wifi_inspector(inspector,wifi);
    flow.set_clocks(now,nullptr);
    flow.load_settings(settings);
    const auto unlock=[&]{return flow.type(u'o') && flow.type(u'k') && flow.press(K::enter);};
    CHECK(unlock());
    CHECK(flow.press(K::down)&&flow.press(K::down)&&flow.press(K::enter));
    CHECK(flow.press(K::down)&&flow.press(K::down)&&flow.press(K::enter)&&flow.screen()==S::net_diag);
    CHECK(session_ui_state(flow).ble_from_red && session_ui_state(flow).wifi_from_red);
    CHECK(flow.press(K::clear)&&flow.screen()==S::ble_inspector && !flow.poll_ble() &&
          ble.status()==BleInspector::Status::idle && frame(flow,argc>1 ? argv[1] : nullptr));
    CHECK(flow.press(K::enter)&&ble.status()==BleInspector::Status::scanning && frame(flow,argc>2 ? argv[2] : nullptr));
    for(int i=0;i<20;++i) { time_ms+=16; flow.poll_ble(); }
    CHECK(ble.status()==BleInspector::Status::ready && ble.scan().count==3 && frame(flow,argc>3 ? argv[3] : nullptr));
    CHECK(flow.press(K::down)&&flow.press(K::down)&&flow.press(K::help)&&ble.detail_open());
    CHECK(frame(flow,argc>4 ? argv[4] : nullptr));
    CHECK(flow.press(K::escape)&&!ble.detail_open() && flow.press(K::escape)&&flow.screen()==S::net_diag &&
          !ble.scan().count && !flow.poll_ble());
    CHECK(flow.press(K::clear)&&flow.press(K::enter)&&flow.press(K::quick_lock)&&flow.screen()==S::lock &&
          ble.status()==BleInspector::Status::idle && !ble.scan().count && !flow.poll_ble());
    CHECK(unlock() && flow.screen()==S::net_diag && !flow.poll_ble());
    CHECK(flow.press(K::clear)&&flow.press(K::enter)&&flow.press(K::escape)&&
          ble.status()==BleInspector::Status::cancelled && !flow.poll_ble()&&!ble.scan().count);
    CHECK(flow.press(K::escape)&&flow.screen()==S::net_diag);
    // Existing Wi-Fi screen remains reachable through the original shortcut.
    CHECK(flow.press(K::commands)&&flow.screen()==S::wifi_inspector && flow.wifi()==&inspector);
    std::printf("LockFlow=%zu UiState=%zu WifiInspector=%zu BleInspector=%zu\n",
                sizeof(LockFlow),sizeof(UiState),sizeof(WifiInspector),sizeof(BleInspector));
}
