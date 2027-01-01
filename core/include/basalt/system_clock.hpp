#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace basalt {
enum class ClockZone : std::uint8_t { utc, canarias, madrid };
enum class ClockSource : std::uint8_t { unavailable, manual, host };

struct ClockReading {
    std::int64_t utc = 0;
    ClockSource source = ClockSource::unavailable;
    constexpr bool available() const noexcept { return source != ClockSource::unavailable; }
    // Calendar provenance is not authenticated time. Never use as TLS trust evidence.
    constexpr bool security_verified() const noexcept { return false; }
};

struct ClockDisplay {
    std::array<char, 6> time{};
    std::array<char, 11> date{};
    std::array<char, 24> label{};
};

class SystemClock {
public:
    using HostUtc = std::int64_t (*)() noexcept;
    constexpr explicit SystemClock(HostUtc host = nullptr) noexcept : host_(host) {}
    bool set_utc(std::string_view iso, std::uint64_t monotonic) noexcept;
    void clear() noexcept { manual_ = false; }
    bool set_zone(std::string_view zone) noexcept;
    ClockZone zone() const noexcept { return zone_; }
    const char *zone_name() const noexcept;
    ClockReading reading(std::uint64_t monotonic) const noexcept;
    const ClockDisplay *display(std::uint64_t monotonic) const noexcept;
    static bool format_utc(std::int64_t seconds, std::array<char, 20> &out) noexcept;
    static int offset_minutes(std::int64_t utc, ClockZone zone) noexcept;
private:
    HostUtc host_;
    std::int64_t epoch_ = 0;
    std::uint64_t anchored_ms_ = 0;
    bool manual_ = false;
    mutable bool invalidated_ = false;
    mutable std::uint64_t last_ms_ = 0;
    ClockZone zone_ = ClockZone::canarias;
    mutable ClockDisplay display_{};
    mutable std::int64_t cached_minute_ = -1;
    mutable ClockZone cached_zone_ = ClockZone::utc;
};
} // namespace basalt
