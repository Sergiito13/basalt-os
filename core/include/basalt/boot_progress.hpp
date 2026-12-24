#pragma once

#include <cstdint>
#include <type_traits>

namespace basalt {

// Best-effort warm-reset marker; the platform must qualify the reset reason.
// Unknown or interrupted marker writes are not evidence.
struct BootProgress {
    static constexpr std::uint32_t pending = 0x42535431u;
    static constexpr std::uint64_t stable_ms = 30000;
    static constexpr bool session_stable(std::uint64_t painted_ms, bool access_available) noexcept {
        return access_available && painted_ms >= stable_ms;
    }
    std::uint32_t value;
    std::uint32_t inverse;

    bool begin(bool unexpected_reset) volatile noexcept {
        const bool interrupted = unexpected_reset && value == pending && inverse == ~pending;
        value = 0;
        inverse = ~pending;
        value = pending;
        return interrupted;
    }
    void ready() volatile noexcept {
        value = 0;
        inverse = 0;
    }
};
static_assert(std::is_trivial_v<BootProgress>);
static_assert(sizeof(BootProgress) == 8);

} // namespace basalt
