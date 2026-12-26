#include "basalt/lock_flow.hpp"
#include "basalt/session_ui.hpp"

#include <array>
#include <cstdio>
#include <string_view>

using namespace basalt;
using C = HardwareCapability;
using S = CapabilityState;
using K = LockKey;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); return 1; } } while (false)

struct Probe {
    unsigned reads = 0;
    ResourceSample sample{};
    static void read(void *ctx, ResourceSample &out) noexcept {
        auto &p = *static_cast<Probe *>(ctx);
        ++p.reads;
        out = p.sample;
    }
};
static std::uint64_t now = 100;
static std::uint64_t clock_ms() noexcept { return now; }
struct Settings final : SettingsStore {
    unsigned writes = 0;
    Read read(Record &out) noexcept override {
        SettingsValues value{};
        value.quick_lock = true;
        value.auto_lock = AutoLock::minute1;
        out = encode(value);
        return Read::ready;
    }
    bool write(const Record &) noexcept override { ++writes; return true; }
};

std::uint64_t frame_hash(const LockFlow &flow) {
    auto state = session_ui_state(flow);
    state.monitor = &flow.monitor();
    std::array<std::uint16_t, screen_width> row{};
    std::uint64_t hash = 14695981039346656037ull;
    for (int y=0;y<screen_height;++y) {
        render_row(state,y,row.data());
        for (auto pixel : row) { hash ^= pixel; hash *= 1099511628211ull; }
    }
    return hash;
}

int main() {
    HardwareCapabilities raw;
    CHECK(raw.state(C::display)==S::unknown && raw.state(C::bluetooth)==S::unsupported);
    CHECK(raw.state(C::audio)==S::unsupported && raw.state(C::wifi)==S::unsupported);
    CHECK(!raw.storage_blocked());
    raw.check(C::display,CheckState::ok,false);
    CHECK(raw.state(C::display)==S::observed);
    raw.check(C::display,CheckState::unknown,false);
    CHECK(raw.state(C::display)==S::observed);
    raw.check(C::display,CheckState::failed,false);
    CHECK(raw.state(C::display)==S::failed);
    raw.check(C::display,CheckState::ok,true);
    CHECK(raw.state(C::display)==S::simulated);
    raw.media(MediaDiagnostic::metadata_fault,false);
    CHECK(raw.storage_blocked());
    raw.media(MediaDiagnostic::deferred,false);
    CHECK(raw.storage_blocked());
    raw.media(MediaDiagnostic::ready,false);
    CHECK(!raw.storage_blocked() && raw.state(C::storage)==S::observed);
    raw.storage_mounted(false);
    CHECK(raw.storage_blocked());
    raw.storage_mounted(true);
    CHECK(raw.state(C::storage)==S::pending);
    raw.wifi_registered();
    CHECK(raw.state(C::wifi)==S::pending);
    raw.wifi_result(true,false);
    CHECK(raw.state(C::wifi)==S::failed);
    raw.wifi_result(false,false);
    CHECK(raw.state(C::wifi)==S::observed);

    Probe probe;
    Settings settings;
    BootDiagnostics boot;
    boot.display=boot.keyboard=CheckState::ok;
    boot.storage=MediaDiagnostic::simulated;
    probe.sample.diagnostics=boot.summary();
    probe.sample.battery_mv=3900;
    LockFlow flow([](const void*,std::u16string_view pin) noexcept { return pin==u"qa"; },nullptr,Card{},true);
    flow.set_clocks(clock_ms,nullptr);
    flow.load_settings(settings);
    flow.set_monitor_probe(ResourceMonitor::Source::windows,Probe::read,&probe);
    auto press=[&](K key){return flow.press(key);};
    auto run=[&](std::u16string_view text){for(auto c:text)if(!flow.type(c))return false;return press(K::enter);};
    CHECK(!press(K::commands));
    CHECK(run(u"qa") && press(K::enter) && flow.screen()==LockScreen::terminal);
    CHECK(run(u"monitor") && flow.screen()==LockScreen::monitor);
    CHECK(flow.poll_monitor(0) && probe.reads==1);
    for(int i=0;i<3;++i)CHECK(press(K::down));
    CHECK(flow.monitor().page()==3);
    const auto normal=frame_hash(flow);
    CHECK(press(K::commands) && flow.monitor().capabilities_open());
    CHECK(frame_hash(flow)!=normal);
    CHECK(flow.hardware_capabilities().state(C::display)==S::simulated);
    CHECK(flow.hardware_capabilities().state(C::battery)==S::simulated);
    CHECK(flow.hardware_capabilities().state(C::wifi)==S::unsupported);
    CHECK(!press(K::down) && !press(K::help));
    CHECK(probe.reads==1 && flow.poll_monitor(1999)==0);
    boot.display=CheckState::failed; boot.storage=MediaDiagnostic::metadata_fault;
    probe.sample.diagnostics=boot.summary();
    const auto before=frame_hash(flow);
    CHECK(flow.poll_monitor(2000)==127 && probe.reads==2 && before!=frame_hash(flow));
    CHECK(flow.hardware_capabilities().state(C::display)==S::failed);
    CHECK(flow.hardware_capabilities().storage_blocked());
    CHECK(press(K::quick_lock) && flow.screen()==LockScreen::lock && !flow.monitor().capabilities_open());
    CHECK(run(u"bad") && flow.screen()==LockScreen::lock);
    CHECK(run(u"qa") && flow.screen()==LockScreen::monitor);
    CHECK(press(K::escape) && flow.screen()==LockScreen::terminal);
    CHECK(run(u"open archivos") && flow.screen()==LockScreen::terminal && flow.shell().output()==ShellOutput::error);
    CHECK(run(u"calc 6*7") && flow.shell().output()==ShellOutput::text);
    flow.storage_changed(false);
    CHECK(run(u"open archivos") && flow.screen()==LockScreen::terminal);
    flow.storage_changed(true);
    flow.observe_media_health(MediaDiagnostic::ready);
    CHECK(!flow.hardware_capabilities().storage_blocked());
    CHECK(run(u"open archivos") && flow.screen()==LockScreen::files);
    CHECK(settings.writes==0);
    static_assert(sizeof(ResourceMonitor)<=480);
    static_assert(sizeof(LockFlow)<=12288);
    std::printf("Capabilities=%zu Monitor=%zu LockFlow=%zu UiState=%zu; no extra probes or settings writes\n",
        sizeof(HardwareCapabilities),sizeof(ResourceMonitor),sizeof(LockFlow),sizeof(UiState));
    return 0;
}
