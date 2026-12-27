#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif

namespace basalt::preview {

// Host-only observations. Never inspect another process or the physical device.
class StudioPerformance {
public:
    static constexpr std::size_t trailer_bytes = 12;
    static constexpr auto unavailable = std::numeric_limits<std::uint32_t>::max();
    using Clock = std::chrono::steady_clock;
    static std::uint32_t elapsed(Clock::time_point start) noexcept {
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
        return us >= unavailable ? unavailable - 1 : static_cast<std::uint32_t>(us);
    }
    void request_started() noexcept { request_ = Clock::now(); }
    void dispatch_finished() noexcept { dispatch_us_ = elapsed(request_); render_ = Clock::now(); }
    void encode(unsigned char *out) const noexcept {
        u32(out, elapsed(render_));
        u32(out + 4, dispatch_us_);
        u32(out + 8, peak_kib());
    }
private:
    static std::uint32_t peak_kib() noexcept {
#ifdef _WIN32
        PROCESS_MEMORY_COUNTERS counters{};
        counters.cb = sizeof(counters);
        if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) return unavailable;
        const auto kib = counters.PeakWorkingSetSize / 1024;
#else
        rusage usage{};
        if (getrusage(RUSAGE_SELF, &usage) != 0 || usage.ru_maxrss < 0) return unavailable;
#ifdef __APPLE__
        const auto kib = static_cast<std::uint64_t>(usage.ru_maxrss) / 1024;
#else
        const auto kib = static_cast<std::uint64_t>(usage.ru_maxrss);
#endif
#endif
        return kib >= unavailable ? unavailable : static_cast<std::uint32_t>(kib);
    }
    static void u32(unsigned char *out, std::uint32_t value) noexcept {
        for (unsigned i = 0; i < 4; ++i) out[i] = static_cast<unsigned char>(value >> (i * 8));
    }
    Clock::time_point request_ = Clock::now(), render_ = request_;
    std::uint32_t dispatch_us_ = 0;
};

} // namespace basalt::preview
