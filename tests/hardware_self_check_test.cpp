#include "basalt/lock_flow.hpp"
#include "basalt/session_ui.hpp"
#include <array>
#include <cstdio>
#include <string_view>

using namespace basalt;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); return 1; } } while (false)

struct Probe {
    unsigned reads = 0;
    ResourceSample sample{};
    static void read(void *context, ResourceSample &out) noexcept {
        auto &probe = *static_cast<Probe *>(context);
        ++probe.reads;
        out = probe.sample;
    }
};
static std::uint64_t now = 100;
static std::uint64_t clock_ms() noexcept { return now; }
struct Settings final : SettingsStore {
    unsigned writes = 0;
    Read read(Record &out) noexcept override {
        SettingsValues values{};
        values.quick_lock = true;
        values.auto_lock = AutoLock::minute1;
        out = encode(values);
        return Read::ready;
    }
    bool write(const Record &) noexcept override { ++writes; return true; }
};

int main() {
    Probe probe;
    BootDiagnostics boot;
    boot.display = boot.keyboard = CheckState::ok;
    boot.storage = MediaDiagnostic::ready;
    probe.sample.diagnostics = boot.summary();
    probe.sample.battery_mv = 3900;
    LockFlow flow([](const void*, std::u16string_view pin) noexcept { return pin == u"qa"; }, nullptr);
    flow.set_monitor_probe(ResourceMonitor::Source::cardputer, Probe::read, &probe);
    flow.set_clocks(clock_ms, nullptr);
    Settings settings;
    flow.load_settings(settings);
    auto press = [&](LockKey key) { return flow.press(key); };
    auto run = [&](std::u16string_view text) {
        for (auto c : text) if (!flow.type(c)) return false;
        return press(LockKey::enter);
    };
    CHECK(!press(LockKey::help));
    CHECK(run(u"qa") && press(LockKey::enter) && run(u"monitor"));
    for (int i = 0; i < 3; ++i) CHECK(press(LockKey::down));
    CHECK(press(LockKey::help));
    const auto &m = flow.monitor();
    CHECK(m.hardware_step() == HardwareStep::overview);
    CHECK(std::string_view(m.hardware_value(0)) == "Pendiente");
    CHECK(flow.poll_monitor(0) && probe.reads == 1);
    CHECK(std::string_view(m.hardware_value(0)) == "OK observado");
    CHECK(std::string_view(m.hardware_value(2)) == "Metadatos OK");
    CHECK(std::string_view(m.hardware_value(3)) == "3900 mV");
    CHECK(press(LockKey::enter));
    std::array<std::uint16_t, screen_width + 2> row{};
    constexpr std::array<std::uint16_t, 5> colors{0xf800, 0x07e0, 0x001f, 0xffff, 0};
    for (unsigned i = 0; i < colors.size(); ++i) {
        UiState pixels{};
        pixels.screen = Screen::monitor;
        pixels.monitor = &m;
        for (int y = 0; y < screen_height; ++y) {
            row.fill(0x5a5a);
            render_row(pixels, y, row.data() + 1);
            CHECK(row.front() == 0x5a5a && row.back() == 0x5a5a);
            if (y == 60) CHECK(row[120] == colors[i]);
        }
        // An omitted color and a failed color must not be hidden by later passes.
        CHECK(press(i == 1 ? LockKey::help : i == 2 ? LockKey::commands : LockKey::enter));
    }
    CHECK(m.hardware_step() == HardwareStep::keys && m.pixel_result() == ManualResult::failed);
    CHECK(!press(LockKey::enter));
    CHECK(press(LockKey::up) && !press(LockKey::up));
    CHECK(press(LockKey::down) && press(LockKey::left) && !press(LockKey::enter));
    CHECK(press(LockKey::right) && press(LockKey::enter));
    CHECK(m.hardware_step() == HardwareStep::results && m.key_result() == ManualResult::passed);
    CHECK(std::string_view(m.hardware_result(m.pixel_result())) == "Fallo observado");
    boot.storage = MediaDiagnostic::metadata_fault;
    probe.sample.diagnostics = boot.summary();
    probe.sample.battery_mv.reset();
    CHECK(!flow.poll_monitor(1999) && probe.reads == 1);
    CHECK(flow.poll_monitor(2000) && probe.reads == 2);
    CHECK(std::string_view(m.hardware_value(2)) == "Fallo de lectura");
    CHECK(std::string_view(m.hardware_value(3)) == "No disponible");
    CHECK(press(LockKey::escape) && m.hardware_step() == HardwareStep::off);
    CHECK(m.pixel_result() == ManualResult::pending && m.key_result() == ManualResult::pending);
    CHECK(press(LockKey::help) && press(LockKey::enter));
    CHECK(press(LockKey::quick_lock) && flow.screen() == LockScreen::lock);
    CHECK(m.hardware_step() == HardwareStep::off && !flow.poll_monitor(4000));
    CHECK(run(u"qa") && flow.screen() == LockScreen::monitor);
    CHECK(press(LockKey::help) && press(LockKey::enter));
    CHECK(press(LockKey::help));
    for (int i = 0; i < 4; ++i) CHECK(press(LockKey::enter));
    CHECK(m.pixel_result() == ManualResult::unavailable);
    CHECK(press(LockKey::help) && m.key_result() == ManualResult::unavailable);
    CHECK(press(LockKey::escape) && press(LockKey::help));
    now += 60000;
    CHECK(flow.poll_auto_lock() && flow.screen() == LockScreen::lock);
    CHECK(m.hardware_step() == HardwareStep::off && run(u"qa"));
    CHECK(press(LockKey::help));
    flow.power_off();
    CHECK(!m.active() && m.hardware_step() == HardwareStep::off && settings.writes == 0);
    LockFlow safe([](const void*, std::u16string_view pin) noexcept { return pin == u"qa"; }, nullptr);
    safe.load_settings(settings, true);
    for (auto c : std::u16string_view{u"qa"}) CHECK(safe.type(c));
    CHECK(safe.press(LockKey::enter) && safe.screen() == LockScreen::recovery);
    CHECK(safe.press(LockKey::enter) && safe.screen() == LockScreen::monitor);
    for (int i = 0; i < 3; ++i) CHECK(safe.press(LockKey::down));
    CHECK(!safe.press(LockKey::help) && safe.monitor().hardware_step() == HardwareStep::off);
    CHECK(settings.writes == 0);
    ResourceMonitor sim;
    sim.open(ResourceMonitor::Source::windows);
    CHECK(sim.select(true) && sim.select(true) && sim.select(true) && sim.start_hardware());
    sim.update(0, probe.sample);
    for (int i = 0; i < 4; ++i) CHECK(std::string_view(sim.hardware_value(i)) == "Simulado");
    CHECK(sim.confirm_hardware(ManualResult::passed));
    for (int i = 0; i < 5; ++i) CHECK(sim.confirm_hardware(ManualResult::passed));
    CHECK(std::string_view(sim.hardware_result(sim.pixel_result())) == "Sim: OK");
    CHECK(!sim.hardware_key(3));
    CHECK(sim.confirm_hardware(ManualResult::failed));
    CHECK(std::string_view(sim.hardware_result(sim.key_result())) == "Sim: fallo");
    std::printf("ResourceMonitor=%zu LockFlow=%zu\n", sizeof(ResourceMonitor), sizeof(LockFlow));
}
