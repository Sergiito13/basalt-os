#include "preview_state.hpp"
#include "display.hpp"
#include "media_poll.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <limits>
#include <string_view>

using namespace basalt;
using namespace basalt::device;
using State = ResourceSample::State;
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
static std::uint64_t uptime_ms = 0;
static unsigned time_reads = 0, battery_reads = 0, version_reads = 0;
static std::uint64_t clock_ms() noexcept { ++time_reads; return uptime_ms; }
static int battery_mv() noexcept { ++battery_reads; return 0; }
static const char *version() noexcept { ++version_reads; return "test-firmware"; }

struct Media {
    bool mounted_now = false, fault = false;
    unsigned reads = 0, mounts = 0, unmounts = 0;
    bool mounted() const { return mounted_now; }
    void mount() { mounted_now = true; ++mounts; }
    void unmount() { mounted_now = false; ++unmounts; }
    Card::Error space(Card::Space &out) {
        ++reads;
        out = {8192, 4096};
        return fault ? Card::Error::io : Card::Error::none;
    }
};

int main() {
    static_assert(sizeof(ResourceMonitor) < 400);
    static_assert(sizeof(LockFlow) < 12288);
    Probe probe;
    probe.sample.memory_total = 384 * 1024;
    probe.sample.memory_free = 128 * 1024;
    probe.sample.heap_min_free = 96 * 1024;
    probe.sample.stack_min_free = 0; // zero is a reading, not unknown
    probe.sample.sd_mounted = State::yes;
    probe.sample.sd_free = 8ULL << 30;
    probe.sample.display = State::yes;
    LockFlow flow([](const void*, std::u16string_view pin) noexcept {return pin == u"qa";}, nullptr);
    flow.set_monitor_probe(ResourceMonitor::Source::cardputer, Probe::read, &probe);
    flow.set_clocks(clock_ms, nullptr);
    flow.set_battery_reader(battery_mv);
    flow.set_firmware_version(version);
    auto key = [&](LockKey k) {return flow.press(k);};
    auto run = [&](std::u16string_view s) {
        for(auto c:s) if(!flow.type(c)) return false;
        return key(LockKey::enter);
    };
    const ResourceMonitor &m = flow.monitor();
    auto val = [&](int row){return std::string_view(m.value(row));};
    CHECK(!flow.poll_monitor(1234) && !probe.reads && !time_reads && !battery_reads && !version_reads);
    CHECK(run(u"qa") && !flow.poll_monitor(1234) && key(LockKey::enter));
    CHECK(!flow.poll_monitor(1234) && !probe.reads);
    CHECK(run(u"monitor x") && flow.shell().output() == ShellOutput::error && !flow.poll_monitor(1234));
    CHECK(run(u"recursos") && flow.screen() == LockScreen::monitor && m.active());
    CHECK(!probe.reads && val(0) == "No disponible" && !flow.type(u'x'));
    constexpr std::uint32_t t0 = 0xffffff00u;
    CHECK(flow.poll_monitor(t0) == 127 && probe.reads == 1 && time_reads == 1 && battery_reads == 1 && version_reads == 1);
    CHECK(val(0) == "384.0 KiB" && val(1) == "128.0 KiB" && val(2) == "96.0 KiB" && val(3) == "0 B");
    CHECK(val(4) == "00:00:00" && val(5) == "test-firmware" && val(6) == "Montada");
    CHECK(std::string_view(m.title()) == "Monitor del sistema  ADV" &&
          std::string_view(m.label(3)) == "Pila min libre");
    CHECK(!flow.poll_monitor(t0 + 1999) && probe.reads == 1);
    CHECK(!flow.poll_monitor(t0 + 2000) && probe.reads == 2); // sample equal => no redraw
    CHECK(key(LockKey::down) && m.page() == 1 && !key(LockKey::down));
    CHECK(val(0) == "8.0 GiB" && val(1) == "No disponible" && val(2) == "No disponible");
    CHECK(val(3) == "No disponible" && val(4) == "No disponible" && val(5) == "Activa");
    uptime_ms = 86401234;
    probe.sample.temperature_tenths = -25;
    probe.sample.battery_percent = 101;
    probe.sample.battery_mv = 3920;
    probe.sample.sd_mounted = State::no;
    CHECK(flow.poll_monitor(t0 + 4000) == ((1 << 0) | (1 << 1) | (1 << 4)));
    CHECK(val(0) == "No disponible" && val(1) == "3920 mV" && val(3) == "No disponible" && val(4) == "-2.5 C");
    CHECK(key(LockKey::up) && val(4) == "1 d 00:00:01" && val(6) == "No montada");
    probe.sample.memory_total = std::numeric_limits<std::uint64_t>::max();
    probe.sample.memory_free.reset();
    uptime_ms = std::numeric_limits<std::uint64_t>::max();
    const auto changed = flow.poll_monitor(t0 + 6000);
    CHECK(changed == ((1 << 0) | (1 << 1) | (1 << 4)));
    CHECK(val(0) == "15.9 EiB" && val(1) == "No disponible" && val(4) == "213503982334 d 14:25:51");
    auto pixels = preview::ui_state(flow);
    CHECK(pixels.screen == Screen::monitor && pixels.monitor == &m);
    int white = 0;
    std::array<std::uint16_t, screen_width> out{};
    render_row(pixels, 11, out.data());
    for (auto color : out) white += color != 0;
    CHECK(white > 5);
    Refresh state;
    CHECK(state.update(0, true, pixels) == Redraw::full);
    CHECK(state.update(2500, false, pixels) == Redraw::none);
    pixels.monitor_changed = changed;
    CHECK(state.update(2600, false, pixels) == Redraw::monitor_rows);
    unsigned rendered = 0, submitted = 0, waited = 0;
    CHECK(send_frame(Redraw::monitor_rows, pixels,
        [&](int y, int) {
            for (int i : {0, 1, 4}) if (y >= monitor_layout::row_top(i) &&
                y < monitor_layout::row_top(i) + monitor_layout::height) { ++rendered; return; }
            rendered += 1000;
        }, [&](int first, int end) { ++submitted; return first >= monitor_layout::top && end > first; },
        [&] {++waited; return true;}));
    CHECK(rendered == 3 * monitor_layout::height && submitted == 6 && waited == submitted);
    CHECK(key(LockKey::escape) && flow.screen() == LockScreen::terminal && !m.active());
    const auto before = probe.reads;
    for (unsigned i = 0; i < 10; ++i) CHECK(!flow.poll_monitor(t0 + 10000 + i * 10000));
    CHECK(probe.reads == before && time_reads == before && battery_reads == before && version_reads == before);
    CHECK(key(LockKey::up) && std::string_view(flow.shell().input()) == "recursos");
    CHECK(key(LockKey::enter) && m.page() == 0 && m.active());
    CHECK(flow.poll_monitor(6037) && probe.reads == before + 1);
    flow.power_off();
    CHECK(!m.active() && !flow.poll_monitor(50000) && probe.reads == before + 1);

    ResourceMonitor sim;
    sim.open(ResourceMonitor::Source::windows);
    CHECK(std::string_view(sim.title()) == "Monitor del sistema  SIM" &&
          std::string_view(sim.label(0)) == "RAM host total" &&
          std::string_view(sim.label(6)) == "microSD demo");
    CHECK(sim.select(true) && std::string_view(sim.label(0)) == "SD demo libre");
    Media media;
    MediaPoll cache;
    Card::Space info{};
    CHECK(!cache.update(media, false, 1) && !cache.snapshot(info) && !media.reads);
    CHECK(cache.update(media, true, 11) && media.mounts == 1 && !cache.snapshot(info) && !media.reads);
    CHECK(!cache.update(media, true, 5011) && cache.snapshot(info) && info.free == 4096 && media.reads == 1);
    CHECK(cache.snapshot(info) && cache.snapshot(info) && media.reads == 1);
    media.fault = true;
    CHECK(cache.update(media, true, 10011) && !cache.snapshot(info) && media.unmounts == 1 && media.reads == 2);
    CHECK(!cache.update(media, false, 20011) && media.reads == 2);
    std::printf("Monitor=%zu LockFlow=%zu\n", sizeof(ResourceMonitor), sizeof(LockFlow));
}
