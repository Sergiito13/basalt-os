#include "preview_state.hpp"
#include "demo_motion.hpp"
#include "sim_card.hpp"
#include "studio_energy.hpp"
#include "studio_storage.hpp"
#include "studio_recovery.hpp"
#include "studio_performance.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <cstdio>
#include <optional>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {
using namespace basalt;
constexpr std::size_t header = 8;
constexpr std::size_t frame_bytes = header + screen_width * screen_height * 2;
static_assert(screen_width == 240 && screen_height == 135);
constexpr std::size_t diagnostic_bytes = 8 + EventLog::capacity * 5;
constexpr std::size_t hardware_bytes = 5;
constexpr std::size_t capabilities_bytes = HardwareCapabilities::count;
struct Lab {
    preview::SimCard &card;
    EventLog &journal;
    LockFlow &flow;
    BootDiagnostics &diagnostics;
    bool keyboard = false, display = false;

    void inject(int code, std::uint64_t now) noexcept {
        switch (code) {
        case 135: media(false, now); break;
        case 136: media(true, now); break;
        case 137:
            if (!keyboard) journal.record(EventCode::keyboard_lost, now);
            keyboard = true;
            diagnostics.keyboard = CheckState::failed;
            break;
        case 138: keyboard = false; diagnostics.keyboard = CheckState::simulated; break;
        case 139:
            if (!display) journal.record(EventCode::lcd_transfer, now);
            display = true;
            diagnostics.display = CheckState::failed;
            break;
        case 140: display = false; diagnostics.display = CheckState::simulated; break;
        }
    }

    void media(bool present, std::uint64_t now) noexcept {
        card.set_present(present);
        flow.storage_changed(card.mounted());
        observe_storage(now);
    }

    void observe_storage(std::uint64_t now) noexcept {
        const auto before = diagnostics.storage;
        diagnostics.storage = card.storage_state() == Card::StorageState::ejected ? MediaDiagnostic::ejected :
            !card.mounted() ? MediaDiagnostic::mount_unavailable :
            card.metadata_fault() ? MediaDiagnostic::metadata_fault : MediaDiagnostic::ready;
        journal.observe_media(before, diagnostics.storage, now);
        flow.observe_media_health(diagnostics.storage);
    }

    static void u32(unsigned char *out, std::uint32_t value) noexcept {
        for (unsigned i = 0; i < 4; ++i) out[i] = static_cast<unsigned char>(value >> (i * 8));
    }

    void encode(unsigned char *out, const BootTrace *boot, bool extended) const noexcept {
        out[0] = boot ? static_cast<unsigned char>(boot->visible) : 0;
        out[1] = static_cast<unsigned char>((card.mounted() ? 0 : 1) | (keyboard ? 2 : 0) | (display ? 4 : 0));
        out[2] = flow.degraded_mode().mask();
        // BSF2 clients reject event IDs beyond the original vocabulary. Preserve the
        // old wire contract; BSF3 adds the extended authentic supervisor vocabulary.
        std::fill_n(out + 8, EventLog::capacity * 5, 0);
        u32(out + 4, journal.overwritten());
        unsigned exported = 0;
        for (std::size_t i = 0; i < journal.size(); ++i) {
            const auto event = journal.newest(i);
            if (!event || (!extended && event->code > EventCode::safe_boot_restored)) continue;
            auto *record = out + 8 + exported++ * 5;
            record[0] = static_cast<unsigned char>(event->code);
            u32(record + 1, event->seconds);
        }
        out[3] = static_cast<unsigned char>(exported);
    }
};

std::uint64_t monotonic() noexcept {
    return preview::StudioEnergy::host_clock();
}

// Public, synthetic demo identity only. No credentials or host stores are loaded.
bool demo_key(const void *, std::u16string_view key) noexcept { return key == u"studio"; }

bool frame(const LockFlow &flow, const BootTrace *boot, const Lab *lab, bool hardware,
           preview::StudioEnergy *energy = nullptr, bool draw = true,
           const preview::StudioStorage *storage = nullptr, bool capabilities = false,
           preview::StudioPerformance *performance = nullptr, bool standby_dark = false) noexcept {
    if (performance) performance->dispatch_finished();
    static std::array<unsigned char, frame_bytes + diagnostic_bytes +
        std::max({hardware_bytes, capabilities_bytes, preview::StudioEnergy::trailer_bytes, preview::StudioStorage::trailer_bytes, preview::StudioPerformance::trailer_bytes})> data{};
    data[0] = 'B'; data[1] = 'S'; data[2] = 'F'; data[3] = performance ? '7' : capabilities ? '6' : storage ? '5' : energy ? '4' : hardware ? '3' : lab ? '2' : '1';
    data[4] = screen_width & 255; data[5] = screen_width >> 8;
    data[6] = screen_height & 255; data[7] = screen_height >> 8;
    if (draw) {
        std::array<std::uint16_t, screen_width> row{};
        auto state = preview::ui_state(flow);
        const auto *clock = flow.clock_display();
        state.clock = clock ? clock->time.data() : nullptr;
        state.date = clock ? clock->label.data() : "";
        state.physical_keyboard = true;
        state.boot = boot;
        if (energy && !boot) energy->decorate(state);
        state.cursor = (monotonic() / 500) % 2 == 0;
        for (int y = 0; y < screen_height; ++y) {
            render_row(state, y, row.data());
            for (int x = 0; x < screen_width; ++x) {
                const auto offset = header + (y * screen_width + x) * 2;
                data[offset] = static_cast<unsigned char>(row[x] & 255);
                data[offset + 1] = static_cast<unsigned char>(row[x] >> 8);
            }
        }
        if (energy && !boot) energy->presented();
    }
    if (standby_dark) std::fill(data.begin() + header, data.begin() + frame_bytes, 0);
    if (lab) {
        if (lab->display) {
            std::fill(data.begin() + header, data.begin() + frame_bytes, 0);
        }
        lab->encode(data.data() + frame_bytes, boot, hardware || energy != nullptr || storage != nullptr || capabilities || performance != nullptr);
    }
    if (hardware) {
        const auto &monitor = flow.monitor();
        auto *out = data.data() + frame_bytes + diagnostic_bytes;
        out[0] = static_cast<unsigned char>(monitor.hardware_step());
        out[1] = static_cast<unsigned char>(monitor.pixel_result());
        out[2] = static_cast<unsigned char>(monitor.key_result());
        out[3] = monitor.hardware_keys();
        out[4] = flow.screen() == LockScreen::monitor && monitor.page() == 3 ? 1 : 0;
    }
    if (energy) energy->encode(data.data() + frame_bytes + diagnostic_bytes, flow);
    if (storage && lab) storage->encode(data.data() + frame_bytes + diagnostic_bytes, lab->card, flow);
    if (capabilities) {
        auto *out = data.data() + frame_bytes + diagnostic_bytes;
        for (int i = 0; i < HardwareCapabilities::count; ++i)
            out[i] = static_cast<unsigned char>(flow.hardware_capabilities().state(static_cast<HardwareCapability>(i)));
    }
    if (performance) performance->encode(data.data() + frame_bytes + diagnostic_bytes);
    const auto length = frame_bytes + (lab ? diagnostic_bytes : 0) +
        (hardware ? hardware_bytes : 0) + (energy ? preview::StudioEnergy::trailer_bytes : 0) +
        (storage ? preview::StudioStorage::trailer_bytes : 0) + (capabilities ? capabilities_bytes : 0) +
        (performance ? preview::StudioPerformance::trailer_bytes : 0);
    return std::fwrite(data.data(), 1, length, stdout) == length &&
           std::fflush(stdout) == 0;
}

std::optional<LockKey> studio_key(int code) noexcept {
    switch (code) {
    case 8: return LockKey::backspace;
    case 9: return LockKey::tab;
    case 13: return LockKey::enter;
    case 27: return LockKey::escape;
    case 128: return LockKey::left;
    case 129: return LockKey::right;
    case 130: return LockKey::up;
    case 131: return LockKey::down;
    case 132: return LockKey::help;
    case 133: return LockKey::commands;
    case 134: return LockKey::quick_lock;
    default: return std::nullopt;
    }
}

void poll_session(LockFlow &flow, std::uint64_t now) noexcept {
    flow.poll_auto_lock();
    // There are no network or remote-session providers. This polls local shell utilities.
    flow.poll_network();
    flow.poll_viewer();
    flow.poll_app();
    flow.poll_sensors();
    flow.expire_header_notice();
    flow.poll_notifications();
    flow.poll_monitor(static_cast<std::uint32_t>(now));
}
} // namespace

int main(int argc, char **argv) {
    const bool hardware = argc == 2 && std::strcmp(argv[1], "--hardware-check") == 0;
    using Recovery = preview::StudioRecovery;
    auto scenario = Recovery::Scenario::none;
    if (argc == 2) {
        if (std::strcmp(argv[1], "--recovery-interrupted") == 0) scenario = Recovery::Scenario::interrupted;
        if (std::strcmp(argv[1], "--recovery-corrupt") == 0) scenario = Recovery::Scenario::corrupt;
        if (std::strcmp(argv[1], "--recovery-stable") == 0) scenario = Recovery::Scenario::stable;
    }
    const bool recovery_mode = scenario != Recovery::Scenario::none;
    const bool capabilities = argc == 2 && std::strcmp(argv[1], "--capabilities-lab") == 0;
    const bool performance_mode = argc == 2 && std::strcmp(argv[1], "--performance-lab") == 0;
    const bool diagnostic_mode = recovery_mode || hardware || capabilities ||
        (argc == 2 && std::strcmp(argv[1], "--diagnostics") == 0);
    const bool energy_mode = argc == 2 && std::strcmp(argv[1], "--energy-lab") == 0;
    const bool storage_mode = argc == 2 && std::strcmp(argv[1], "--storage-lab") == 0;
    if (argc != 1 && !diagnostic_mode && !energy_mode && !storage_mode && !performance_mode) return 2;
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) < 0 ||
        _setmode(_fileno(stdout), _O_BINARY) < 0) return 1;
#endif
    // Isolated RAM-only demo. Never load a native preview's saved data or capabilities.
    preview::SimCard card(storage_mode ? 8ull * 1024 * 1024 * 1024 : 8 * 1024);
    EventLog journal(monotonic());
    journal.record(EventCode::simulated_boot, monotonic());
    DemoAudio audio;
    preview::DemoMotion demo_motion;
    SensorManager sensors(demo_motion);
    DisplayIdle standby;
    const bool plain_mode = !diagnostic_mode && !energy_mode && !storage_mode && !performance_mode;
    AuxiliaryControls auxiliary{nullptr,&audio,&sensors,plain_mode ? &standby : nullptr};
    LockFlow flow(demo_key, nullptr, Card{card}, true);
    flow.set_auxiliary(auxiliary);
    flow.set_event_log(&journal);
    flow.set_clocks(energy_mode ? preview::StudioEnergy::clock : monotonic, nullptr);
    SystemClock system_clock;
    flow.set_system_clock(system_clock);
    flow.disable_power_control();
    // Start in the simulated menu. If locked by the user, the public demo key is studio.
    Recovery recovery(scenario);
    if (recovery_mode) recovery.start(flow, journal, monotonic());
    else {
        for (auto c : std::u16string_view{u"studio"}) flow.type(c);
        flow.press(LockKey::enter);
    }
    BootDiagnostics diagnostics{};
    diagnostics.display = diagnostics.keyboard = diagnostics.nvs = CheckState::simulated;
    diagnostics.configuration = recovery_mode ? flow.settings_integrity() : ConfigurationIntegrity::defaults;
    diagnostics.storage = MediaDiagnostic::simulated;
    Lab lab{card, journal, flow, diagnostics};
    flow.set_monitor_probe(hardware ? ResourceMonitor::Source::windows : ResourceMonitor::Source::unknown,
        [](void *context, ResourceSample &out) noexcept {
            const auto &l = *static_cast<const Lab *>(context);
            out.diagnostics = l.diagnostics.summary();
            // The existing bridge never exposes host storage; report the RAM demo only.
            if (l.flow.storage().active()) {
                out.sd_mounted = l.card.mounted() ? ResourceSample::State::yes : ResourceSample::State::no;
                Card::Space info{};
                if (l.card.space(info) == Card::Error::none) {
                    out.sd_free = info.free;
                    out.sd_total = info.total;
                }
            }
        }, &lab);
    const auto *output_lab = diagnostic_mode || energy_mode || storage_mode || performance_mode ? &lab : nullptr;
    preview::StudioStorage storage;
    const auto *output_storage = storage_mode ? &storage : nullptr;
    std::uint32_t storage_poll_ms = 0;
    std::uint32_t capabilities_poll_ms = 0;
    preview::StudioEnergy energy;
    auto *output_energy = energy_mode ? &energy : nullptr;
    if (energy_mode) energy.start();
    preview::StudioPerformance performance;
    auto *output_performance = performance_mode ? &performance : nullptr;
    BootTrace boot{1, true, &diagnostics};
    if (flow.screen() != (recovery_mode ? LockScreen::lock : LockScreen::menu) || !frame(flow, &boot, output_lab, hardware, output_energy, true, output_storage, capabilities, output_performance)) return 1;
    for (int code; (code = std::fgetc(stdin)) != EOF;) {
        if (output_performance) output_performance->request_started();
        // Validate the same request alphabet during the trace and the live session.
        const auto key = studio_key(code);
        const bool tick = code == 1;
        const bool injection = diagnostic_mode && code >= 135 && code <= 140;
        const bool energy_command = energy_mode && preview::StudioEnergy::is_command(code);
        const bool storage_command = storage_mode && preview::StudioStorage::is_command(code);
        if (!key && !tick && !injection && !energy_command && !storage_command && (code < 32 || code > 126)) return 2;
        if (boot.visible <= BootTrace::lines) {
            // Only ticks advance boot. Discard other input before polling the session.
            if (tick) ++boot.visible;
            if (energy_mode && boot.visible > BootTrace::lines) energy.start();
            if (capabilities && boot.visible > BootTrace::lines) {
                flow.press(LockKey::enter);
                for (auto c : std::u16string_view{u"monitor"}) flow.type(c);
                flow.press(LockKey::enter);
                for (int i = 0; i < 3; ++i) flow.press(LockKey::down);
                flow.press(LockKey::commands);
                poll_session(flow, capabilities_poll_ms);
            }
            if (!frame(flow, boot.visible <= BootTrace::lines ? &boot : nullptr,
                       output_lab, hardware, output_energy, true, output_storage, capabilities, output_performance)) return 1;
        } else if (energy_mode) {
            // Wake/lock ordering is shared with the native preview policy. A
            // sleeping tick only returns the unchanged framebuffer and metrics.
            const auto received = monotonic();
            const bool transitioned = energy.tick();
            if (energy_command) energy.command(code, flow);
            else if (!tick && !energy.consume_key(flow)) {
                if (key) flow.press(*key);
                else flow.type(static_cast<char16_t>(code));
                energy.dispatched(received);
            }
            if (energy.active()) poll_session(flow, preview::StudioEnergy::clock());
            if (!frame(flow, nullptr, output_lab, hardware, output_energy,
                       transitioned || !tick || energy.active())) return 1;
        } else if (storage_mode) {
            if (storage_command) storage.command(code, card, flow);
            else if (key) flow.press(*key);
            else if (!tick) flow.type(static_cast<char16_t>(code));
            lab.observe_storage(monotonic());
            // Only the monitor sample clock advances: no fake session/lock time.
            storage_poll_ms += ResourceMonitor::interval_ms;
            poll_session(flow, storage_poll_ms);
            if (!frame(flow, nullptr, output_lab, false, nullptr, true, output_storage)) return 1;
        } else {
            if (injection) lab.inject(code, monotonic());
            else if (!lab.keyboard && !tick && (!plain_mode || !standby.activity(monotonic()))) {
                if (key) flow.press(*key);
                else flow.type(static_cast<char16_t>(code));
            }
            if (recovery_mode) diagnostics.configuration = flow.settings_integrity();
            if (capabilities) {
                // Advance only the monitor sampling clock for deterministic fault observation.
                capabilities_poll_ms += ResourceMonitor::interval_ms;
                poll_session(flow, capabilities_poll_ms);
            } else poll_session(flow, monotonic());
            if (!frame(flow, nullptr, output_lab, hardware, nullptr, true, nullptr, capabilities, output_performance, plain_mode && standby.off())) return 1;
        }
    }
    return std::ferror(stdin) ? 1 : 0;
}
