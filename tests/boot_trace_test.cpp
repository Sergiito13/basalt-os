#include "basalt/pixel_ui.hpp"

#include <array>
#include <cstdint>

int main() {
    using namespace basalt;
    BootTrace boot{};
    UiState state{};
    state.boot = &boot;
    std::array<std::uint16_t, screen_width + 2> pixels{};
    const auto hash = [&]() {
        std::uint64_t value = 14695981039346656037ull;
        for (int y = 0; y < screen_height; ++y) {
            pixels.fill(0x5a5a);
            render_row(state, y, pixels.data() + 1);
            if (pixels.front() != 0x5a5a || pixels.back() != 0x5a5a) return std::uint64_t{};
            for (int x = 1; x <= screen_width; ++x)
                value = (value ^ pixels[x]) * 1099511628211ull;
        }
        return value;
    };
    auto previous = hash();
    if (!previous) return 1;
    for (boot.visible = 2; boot.visible <= BootTrace::lines; ++boot.visible) {
        const auto next = hash();
        if (!next || next == previous) return 2;
        previous = next;
    }
    boot.visible = BootTrace::lines;
    const auto unavailable = hash();
    boot.access_store = boot.keyboard = true;
    const auto available = hash();
    if (!available || available == unavailable) return 3;
    boot.simulated = true;
    const auto demo = hash();
    if (!demo || demo == available) return 4;
    boot.access_blocked = true;
    if (hash() == demo) return 5;
    state.boot = nullptr;
    if (hash() == demo) return 6;
}
