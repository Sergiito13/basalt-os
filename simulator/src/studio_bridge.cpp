#include "preview_state.hpp"
#include "sim_card.hpp"

#include <array>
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

std::uint64_t monotonic() noexcept {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(duration_cast<milliseconds>(
        steady_clock::now().time_since_epoch()).count());
}

// Public, synthetic demo identity only. No credentials or host stores are loaded.
bool demo_key(const void *, std::u16string_view key) noexcept { return key == u"studio"; }

bool frame(const LockFlow &flow, const BootTrace *boot = nullptr) noexcept {
    static std::array<unsigned char, frame_bytes> data{};
    data[0] = 'B'; data[1] = 'S'; data[2] = 'F'; data[3] = '1';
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
    return std::fwrite(data.data(), 1, data.size(), stdout) == data.size() &&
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

int main() {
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
    flow.set_monitor_probe(ResourceMonitor::Source::unknown,
        [](void *context, ResourceSample &out) noexcept {
            out.diagnostics = static_cast<const BootDiagnostics *>(context)->summary();
        }, &diagnostics);
    BootTrace boot{1, true, &diagnostics};
    if (flow.screen() != LockScreen::menu || !frame(flow, &boot)) return 1;
    for (int code; (code = std::fgetc(stdin)) != EOF;) {
        // Validate the same request alphabet during the trace and the live session.
        const auto key = studio_key(code);
        const bool tick = code == 1;
        if (!key && !tick && (code < 32 || code > 126)) return 2;
        if (boot.visible <= BootTrace::lines) {
            // Only ticks advance boot. Discard other input before polling the session.
            if (tick) ++boot.visible;
            if (!frame(flow, boot.visible <= BootTrace::lines ? &boot : nullptr)) return 1;
        } else {
            if (key) flow.press(*key);
            else if (!tick) flow.type(static_cast<char16_t>(code));
            poll_session(flow);
            if (!frame(flow)) return 1;
        }
    }
    return std::ferror(stdin) ? 1 : 0;
}
