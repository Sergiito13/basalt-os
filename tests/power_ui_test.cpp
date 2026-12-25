#include "basalt/pixel_ui.hpp"
#include <array>
#include <cstdint>
#include <cstdio>

using namespace basalt;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return 1; } } while(false)

static std::uint64_t frame_hash(const UiState &state) noexcept {
    std::array<std::uint16_t, screen_width> row{};
    std::uint64_t hash = 1469598103934665603ull;
    for (int y = 0; y < screen_height; ++y) {
        render_row(state, y, row.data());
        for (auto pixel : row) { hash ^= pixel; hash *= 1099511628211ull; }
    }
    return hash;
}

int main() {
    UiState physical{};
    physical.screen = Screen::battery_settings;
    const auto old = frame_hash(physical);
    physical.power_profile = {15, 300, 30};
    physical.power_selection = 3;
    physical.power_status = SettingsStatus::failed;
    CHECK(old == frame_hash(physical)); // Simulator fields cannot alter physical default UI.
    UiState sim{};
    sim.screen = Screen::battery_settings;
    sim.power_settings_available = true;
    const auto initial = frame_hash(sim);
    CHECK(initial != old);
    for (int i = 0; i < 4; ++i) {
        sim.power_selection = i;
        for (const auto status : {SettingsStatus::current, SettingsStatus::dirty, SettingsStatus::saved, SettingsStatus::failed}) {
            sim.power_status = status;
            sim.settings_status = status;
            CHECK(frame_hash(sim) != old);
        }
    }
    sim.power_status = SettingsStatus::dirty;
    const auto before = frame_hash(sim);
    sim.power_profile = {15, 300, 30};
    CHECK(frame_hash(sim) != before);
    for (const auto mode : {BatterySaver::auto20, BatterySaver::auto40, BatterySaver::auto60, BatterySaver::manual, BatterySaver::off}) {
        sim.battery_saver_pending = mode;
        CHECK(frame_hash(sim) != old);
    }
    sim.screen = Screen::menu;
    sim.header_notice = HeaderNotice::none;
    const auto normal = frame_hash(sim);
    sim.header_notice = HeaderNotice::power_low;
    CHECK(frame_hash(sim) != normal);
    sim.header_notice = HeaderNotice::power_save_failed;
    CHECK(frame_hash(sim) != normal);
    return 0;
}
