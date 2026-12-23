#include "preview_state.hpp"
#include "sim_card.hpp"

#include <array>
#include <chrono>
#include <cstdio>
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

bool input(LockFlow &flow, int code) noexcept {
    // One byte per request; only explicitly enumerated local UI keys and ASCII text.
    switch (code) {
        case 1: break; // clock/render tick
        case 8: flow.press(LockKey::backspace); break;
        case 9: flow.press(LockKey::tab); break;
        case 13: flow.press(LockKey::enter); break;
        case 27: flow.press(LockKey::escape); break;
        case 128: flow.press(LockKey::left); break;
        case 129: flow.press(LockKey::right); break;
        case 130: flow.press(LockKey::up); break;
        case 131: flow.press(LockKey::down); break;
        case 132: flow.press(LockKey::help); break;
        case 133: flow.press(LockKey::commands); break;
        case 134: flow.press(LockKey::quick_lock); break;
        default:
            if (code < 32 || code > 126) return false;
            flow.type(static_cast<char16_t>(code));
    }
    flow.poll_auto_lock();
    // There are no network or remote-session providers. This polls local shell utilities.
    flow.poll_network();
    flow.poll_viewer();
    flow.poll_app();
    flow.expire_header_notice();
    flow.poll_monitor(static_cast<std::uint32_t>(monotonic()));
    return true;
}
} // namespace

int main() {
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) < 0 ||
        _setmode(_fileno(stdout), _O_BINARY) < 0) return 1;
#endif
    // Isolated RAM-only demo. Never load a native preview's saved data or capabilities.
    preview::SimCard card;
    LockFlow flow(demo_key, nullptr, Card{card}, true);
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
        if (boot.visible <= BootTrace::lines) {
            // The existing 250 ms Studio tick advances one displayed line.
            // Valid keys during boot are discarded, not queued into the menu.
            const bool valid_key = code == 1 || code == 8 || code == 9 ||
                code == 13 || code == 27 || (code >= 32 && code <= 126) ||
                (code >= 128 && code <= 134);
            if (!valid_key) return 2;
            if (code == 1) ++boot.visible;
            if (!frame(flow, boot.visible <= BootTrace::lines ? &boot : nullptr)) return 1;
        } else {
            if (!input(flow, code)) return 2;
            if (!frame(flow)) return 1;
        }
    }
    return std::ferror(stdin) ? 1 : 0;
}
