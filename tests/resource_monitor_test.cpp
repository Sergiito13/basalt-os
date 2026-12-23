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
    bool mounted_now = false, fault = false, mount_fails = false, invalid_space = false;
    unsigned reads = 0, mounts = 0, unmounts = 0;
    bool mounted() const { return mounted_now; }
    void mount() { mounted_now = !mount_fails; ++mounts; }
    void unmount() { mounted_now = false; ++unmounts; }
    Card::Error space(Card::Space &out) {
        ++reads;
        out = {8192, invalid_space ? 8193u : 4096u};
        return fault ? Card::Error::io : Card::Error::none;
    }
};

int main() {
    static_assert(sizeof(ResourceMonitor) <= 480);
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
    CHECK(key(LockKey::down) && m.page() == 1);
    CHECK(val(0) == "8.0 GiB" && val(1) == "No disponible" && val(2) == "No disponible");
    CHECK(val(3) == "No disponible" && val(4) == "No disponible" && val(5) == "Activa");
    uptime_ms = 86401234;
    probe.sample.temperature_tenths = -25;
    probe.sample.battery_percent = 101;
    probe.sample.battery_mv = 3920;
    probe.sample.sd_mounted = State::no;
    CHECK(flow.poll_monitor(t0 + 4000) == ((1 << 0) | (1 << 1) | (1 << 4)));
    CHECK(val(0) == "No disponible" && val(1) == "3920 mV" && val(3) == "No disponible" && val(4) == "-2.5 C");
    CHECK(key(LockKey::down) && m.page() == 2 && m.row_count() == 4);
    CHECK(val(0) == "No disponible" && val(1) == "No disponible" && val(2) == "Sin aviso" && val(3) == "Critico");
    CHECK(key(LockKey::down) && m.page() == 3 && m.row_count() == 7 && !key(LockKey::down));
    CHECK(val(0) == "No disponible" && val(1) == "No disponible");
    CHECK(key(LockKey::up) && key(LockKey::up) && key(LockKey::up) && val(4) == "1 d 00:00:01" && val(6) == "No montada");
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
    CHECK(sim.select(true) && sim.row_count() == 4);
    ResourceSample sample;
    sample.memory_total = 384 * 1024;
    sample.memory_free = 64 * 1024;
    sample.largest_free_block = ResourceMonitor::heap_warn;
    sample.heap_min_free = ResourceMonitor::heap_critical;
    sample.stack_min_free = ResourceMonitor::stack_warn;
    sim.update(0, sample);
    for (int row = 0; row < sim.row_count(); ++row)
        CHECK(std::string_view(sim.value(row)) == "No disponible");
    ResourceMonitor health;
    health.open(ResourceMonitor::Source::cardputer);
    CHECK(health.select(true) && health.select(true));
    CHECK(health.update(0, sample) == 15);
    auto h = [&](int row) { return std::string_view(health.value(row)); };
    CHECK(h(0) == "32.0 KiB" && h(1) == "Bajo" && h(2) == "Critico" && h(3) == "Bajo");
    CHECK(!health.update(1999, sample));
    sample.largest_free_block = ResourceMonitor::heap_warn + 1;
    sample.heap_min_free = ResourceMonitor::heap_critical + 1;
    sample.stack_min_free = ResourceMonitor::stack_critical;
    CHECK(health.update(2000, sample) == 14 && h(1) == "Sin aviso" && h(2) == "Bajo" && h(3) == "Critico");
    sample.largest_free_block = 0;
    sample.heap_min_free = 0;
    sample.stack_min_free = 0;
    CHECK(health.update(4000, sample) == 7 && h(0) == "0 B" && h(1) == "Critico" && h(2) == "Critico" && h(3) == "Critico");
    // The compact third page renders within the existing RGB565 row bounds.
    UiState health_pixels{};
    health_pixels.screen = Screen::monitor;
    health_pixels.monitor = &health;
    std::array<std::uint16_t, screen_width + 2> guarded{};
    for (int y = 0; y < screen_height; ++y) {
        guarded.fill(0x5a5a);
        render_row(health_pixels, y, guarded.data() + 1);
        CHECK(guarded.front() == 0x5a5a && guarded.back() == 0x5a5a);
    }
    sample.largest_free_block = *sample.memory_free + 1;
    sample.heap_min_free = *sample.memory_total + 1;
    sample.stack_min_free.reset();
    CHECK(health.update(6000, sample) == 15);
    for (int row = 0; row < health.row_count(); ++row) CHECK(h(row) == "No disponible");
    CHECK(health.select(true) && health.page() == 3 && !health.select(true));
    BootDiagnostics boot;
    boot.memory = CheckState::warning;
    boot.record_flash({1048576u, 991232u});
    boot.configuration = ConfigurationIntegrity::crc_valid;
    boot.display = boot.keyboard = boot.nvs = CheckState::ok;
    boot.storage = MediaDiagnostic::ready;
    sample.diagnostics = boot.summary();
    CHECK(health.update(8000, sample) == 127 && health.diagnostic_state(0) == CheckState::warning);
    CHECK(h(1) == "OK" && health.diagnostics()->flash_kib == 56 && health.diagnostics()->flash_known);
    CHECK(h(2) == "CRC32 valido" && h(5) == "Metadatos OK");
    CHECK(!health.update(10000, sample));
    boot.storage = MediaDiagnostic::metadata_fault;
    sample.diagnostics = boot.summary();
    CHECK(health.update(12000, sample) == 127 && h(5) == "Lectura fallida");
    for (int y = 0; y < screen_height; ++y) {
        guarded.fill(0x5a5a);
        render_row(health_pixels, y, guarded.data() + 1);
        CHECK(guarded.front() == 0x5a5a && guarded.back() == 0x5a5a);
    }
    sample.diagnostics.reset();
    CHECK(health.update(14000, sample) == 127 && h(1) == "No disponible");
    health.close();
    CHECK(!health.update(16000, sample));
    health.open(ResourceMonitor::Source::cardputer);
    CHECK(health.select(true) && health.select(true));
    for (int row = 0; row < health.row_count(); ++row) CHECK(h(row) == "No disponible");
    Media media;
    MediaPoll cache;
    Card::Space info{};
    CHECK(!cache.update(media, false, 1) && !cache.snapshot(info) && !media.reads);
    CHECK(cache.diagnostic() == MediaDiagnostic::deferred);
    CHECK(cache.update(media, true, 11) && media.mounts == 1 && !cache.snapshot(info) && !media.reads);
    CHECK(cache.diagnostic() == MediaDiagnostic::metadata_pending);
    CHECK(!cache.update(media, true, 5011) && cache.snapshot(info) && info.free == 4096 && media.reads == 1);
    CHECK(cache.diagnostic() == MediaDiagnostic::ready);
    CHECK(cache.snapshot(info) && cache.snapshot(info) && media.reads == 1);
    media.fault = true;
    CHECK(cache.update(media, true, 10011) && !cache.snapshot(info) && media.unmounts == 1 && media.reads == 2);
    CHECK(cache.diagnostic() == MediaDiagnostic::metadata_fault);
    CHECK(!cache.update(media, false, 20011) && media.reads == 2 && cache.diagnostic() == MediaDiagnostic::deferred);
    media.mount_fails = true;
    CHECK(!cache.update(media, true, 20012) && cache.diagnostic() == MediaDiagnostic::mount_unavailable);
    media.mount_fails = false; media.invalid_space = true; media.fault = false;
    CHECK(cache.update(media, true, 25012) && cache.diagnostic() == MediaDiagnostic::metadata_pending);
    CHECK(cache.update(media, true, 30012) && cache.diagnostic() == MediaDiagnostic::metadata_fault && !cache.snapshot(info));
    // The real LockFlow terminal and monitor share the same borrowed journal.
    EventLog journal;
    LockFlow logged([](const void*, std::u16string_view pin) noexcept { return pin == u"qa"; }, nullptr);
    logged.set_event_log(&journal);
    for (auto c : std::u16string_view{u"qa"}) CHECK(logged.type(c));
    CHECK(logged.press(LockKey::enter) && logged.press(LockKey::enter));
    for (auto c : std::u16string_view{u"monitor"}) CHECK(logged.type(c));
    CHECK(logged.press(LockKey::enter) && logged.monitor().page_count() == 5);
    for (int i = 0; i < 4; ++i) CHECK(logged.press(LockKey::down));
    CHECK(logged.monitor().page() == 4 && !logged.press(LockKey::down));
    logged.poll_monitor(0);
    UiState event_pixels{};
    event_pixels.screen = Screen::monitor;
    event_pixels.monitor = &logged.monitor();
    std::array<std::uint16_t, screen_width * screen_height> empty_frame{};
    for (int y = 0; y < screen_height; ++y)
        render_row(event_pixels, y, empty_frame.data() + y * screen_width);
    journal.record(EventCode::sd_failed, 2000);
    CHECK(!logged.poll_monitor(1999) && logged.poll_monitor(2000) == 127);
    CHECK(!logged.poll_monitor(4000));
    bool different = false;
    for (int y = 0; y < screen_height; ++y) {
        guarded.fill(0x5a5a);
        render_row(event_pixels, y, guarded.data() + 1);
        CHECK(guarded.front() == 0x5a5a && guarded.back() == 0x5a5a);
        different |= !std::equal(guarded.begin() + 1, guarded.end() - 1,
                                 empty_frame.begin() + y * screen_width);
    }
    CHECK(different && logged.press(LockKey::escape));
    CHECK(logged.screen() == LockScreen::terminal && journal.size() == 1);
    // Compare the actual projected status band, not a mock label.
    auto normal = preview::ui_state(logged);
    std::array<std::uint16_t, screen_width> normal_pixels{}, degraded_pixels{};
    render_row(normal, 5, normal_pixels.data());
    CHECK(logged.observe_memory_margin(0));
    auto degraded = preview::ui_state(logged);
    CHECK(degraded.header_notice == HeaderNotice::degraded_ram);
    render_row(degraded, 5, degraded_pixels.data());
    CHECK(normal_pixels != degraded_pixels);
    for (auto c : std::u16string_view{u"monitor"}) CHECK(logged.type(c));
    CHECK(logged.press(LockKey::enter) && logged.monitor().page() == 0);
    degraded = preview::ui_state(logged);
    CHECK(degraded.degraded.has(DegradedCause::ram));
    render_row(degraded, 12, normal_pixels.data());
    CHECK(logged.observe_memory_margin(diagnostic_heap_warn));
    render_row(preview::ui_state(logged), 12, degraded_pixels.data());
    CHECK(normal_pixels != degraded_pixels);
    std::printf("Monitor=%zu LockFlow=%zu EventLog=%zu\n",
                sizeof(ResourceMonitor), sizeof(LockFlow), sizeof(EventLog));
}
