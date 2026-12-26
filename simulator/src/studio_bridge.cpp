#include "preview_state.hpp"
#include "sim_card.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <chrono>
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
        const auto before = diagnostics.storage;
        card.set_present(present);
        flow.storage_changed(card.mounted());
        diagnostics.storage = card.storage_state() == Card::StorageState::ejected ? MediaDiagnostic::ejected :
            present ? MediaDiagnostic::ready : MediaDiagnostic::mount_unavailable;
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
    using namespace std::chrono;
    return static_cast<std::uint64_t>(duration_cast<milliseconds>(
        steady_clock::now().time_since_epoch()).count());
}

// Public, synthetic demo identity only. No credentials or host stores are loaded.
bool demo_key(const void *, std::u16string_view key) noexcept { return key == u"studio"; }

bool frame(const LockFlow &flow, const BootTrace *boot, const Lab *lab, bool hardware) noexcept {
    static std::array<unsigned char, frame_bytes + diagnostic_bytes + hardware_bytes> data{};
    data[0] = 'B'; data[1] = 'S'; data[2] = 'F'; data[3] = hardware ? '3' : lab ? '2' : '1';
    data[4] = screen_width & 255; data[5] = screen_width >> 8;
    data[6] = screen_height & 255; data[7] = screen_height >> 8;
    std::array<std::uint16_t, screen_width> row{};
    auto state = preview::ui_state(flow);
    state.physical_keyboard = true;
    state.boot = boot;
    state.cursor = (monotonic() / 500) % 2 == 0;
    for (int y = 0; y < screen_height; ++y) {
        render_row(state, y, row.data());
        for (int x = 0; x < screen_width; ++x) {
            const auto offset = header + (y * screen_width + x) * 2;
            data[offset] = static_cast<unsigned char>(row[x] & 255);
            data[offset + 1] = static_cast<unsigned char>(row[x] >> 8);
        }
    }
    if (lab) {
        if (lab->display) {
            std::fill(data.begin() + header, data.begin() + frame_bytes, 0);
        }
        lab->encode(data.data() + frame_bytes, boot, hardware);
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
    const auto length = frame_bytes + (lab ? diagnostic_bytes : 0) + (hardware ? hardware_bytes : 0);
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

void poll_session(LockFlow &flow) noexcept {
    flow.poll_auto_lock();
    // There are no network or remote-session providers. This polls local shell utilities.
    flow.poll_network();
    flow.poll_viewer();
    flow.poll_app();
    flow.expire_header_notice();
    flow.poll_monitor(static_cast<std::uint32_t>(monotonic()));
}
} // namespace

int main(int argc, char **argv) {
    const bool hardware = argc == 2 && std::strcmp(argv[1], "--hardware-check") == 0;
    const bool diagnostic_mode = hardware || (argc == 2 && std::strcmp(argv[1], "--diagnostics") == 0);
    if (argc != 1 && !diagnostic_mode) return 2;
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) < 0 ||
        _setmode(_fileno(stdout), _O_BINARY) < 0) return 1;
#endif
    // Isolated RAM-only demo. Never load a native preview's saved data or capabilities.
    preview::SimCard card;
    EventLog journal(monotonic());
    journal.record(EventCode::simulated_boot, monotonic());
    LockFlow flow(demo_key, nullptr, Card{card}, true);
    flow.set_event_log(&journal);
    flow.set_clocks(monotonic, nullptr);
    flow.disable_power_control();
    // Start in the simulated menu. If locked by the user, the public demo key is studio.
    for (auto c : std::u16string_view{u"studio"}) flow.type(c);
    flow.press(LockKey::enter);
    BootDiagnostics diagnostics{};
    diagnostics.display = diagnostics.keyboard = diagnostics.nvs = CheckState::simulated;
    diagnostics.configuration = ConfigurationIntegrity::defaults;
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
    const auto *output_lab = diagnostic_mode ? &lab : nullptr;
    BootTrace boot{1, true, &diagnostics};
    if (flow.screen() != LockScreen::menu || !frame(flow, &boot, output_lab, hardware)) return 1;
    for (int code; (code = std::fgetc(stdin)) != EOF;) {
        // Validate the same request alphabet during the trace and the live session.
        const auto key = studio_key(code);
        const bool tick = code == 1;
        const bool injection = diagnostic_mode && code >= 135 && code <= 140;
        if (!key && !tick && !injection && (code < 32 || code > 126)) return 2;
        if (boot.visible <= BootTrace::lines) {
            // Only ticks advance boot. Discard other input before polling the session.
            if (tick) ++boot.visible;
            if (!frame(flow, boot.visible <= BootTrace::lines ? &boot : nullptr, output_lab, hardware)) return 1;
        } else {
            if (injection) lab.inject(code, monotonic());
            else if (!lab.keyboard && key) flow.press(*key);
            else if (!lab.keyboard && !tick) flow.type(static_cast<char16_t>(code));
            poll_session(flow);
            if (!frame(flow, nullptr, output_lab, hardware)) return 1;
        }
    }
    return std::ferror(stdin) ? 1 : 0;
}
