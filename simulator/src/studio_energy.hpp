#pragma once

#include "preview_power.hpp"
#include "preview_state.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace basalt::preview {

// A bounded, host-only checkpoint adapter. No files or other providers.
class StudioPowerStore final : public PowerStore {
public:
    Read read(Record &out) noexcept override {
        if (!record_) return Read::missing;
        out = *record_;
        return Read::ready;
    }
    bool write(const Record &record) noexcept override {
        PowerSaved saved{};
        if (!decode(record, saved)) return false;
        record_ = record;
        return true;
    }
private:
    std::optional<Record> record_;
};

class StudioEnergy {
public:
    static constexpr std::size_t trailer_bytes = 40;
    static constexpr int advance = 141, shutdown = 142, wake = 143;
    static constexpr int battery_low = 144, battery_critical = 145, battery_recovered = 146;
    static constexpr int battery_missing = 147;
    static bool is_command(int code) noexcept { return code >= advance && code <= battery_missing; }
    static std::uint64_t host_clock() noexcept {
        using namespace std::chrono;
        return static_cast<std::uint64_t>(duration_cast<milliseconds>(
            steady_clock::now().time_since_epoch()).count());
    }
    static std::uint64_t clock() noexcept { return host_clock() + offset_; }

    void start() noexcept {
        start_ = clock();
        power_.load(start_);
    }
    bool active() const noexcept { return power_.manager().transfers_allowed(); }
    bool tick() noexcept { return power_.manager().update(clock()); }

    // Only explicit lab events advance the offset; ticks follow host time.
    void command(int code, LockFlow &flow) noexcept {
        auto &manager = power_.manager();
        auto now = clock();
        switch (code) {
        case advance:
            if (const auto deadline = manager.deadline(); deadline && *deadline > now)
                offset_ += *deadline - now;
            break;
        case shutdown:
            manager.request_shutdown(ShutdownReason::requested, now);
            break;
        case wake:
            flow.poll_auto_lock();
            manager.activity(now);
            break;
        case battery_low: sample(flow, 15, now); break;
        case battery_critical: sample(flow, 5, now); break;
        case battery_recovered: sample(flow, 30, now); break;
        case battery_missing: sample(flow, -1, now); break;
        }
        now = clock();
        manager.update(now);
        if (manager.pending_shutdown() != ShutdownReason::none)
            power_.checkpoint(ResumeHint::lock, now); // coarse safe hint, never a credential
    }
    bool consume_key(LockFlow &flow) noexcept {
        flow.poll_auto_lock();
        tick();
        return power_.manager().activity(clock());
    }
    void dispatched(std::uint64_t received) noexcept {
        power_.manager().first_key_dispatched(host_clock() - received);
    }
    void decorate(UiState &state) const noexcept {
        const auto &manager = power_.manager();
        if (manager.checkpoint_failed()) state.header_notice = HeaderNotice::power_save_failed;
        else if (manager.low_battery()) state.header_notice = HeaderNotice::power_low;
        if (manager.off()) state.screen = Screen::powered_off;
        state.brightness = manager.brightness(state.brightness);
    }
    void presented() noexcept { power_.manager().presented(clock()); }

    void encode(unsigned char *out, const LockFlow &flow) noexcept {
        const auto now = clock();
        auto &manager = power_.manager();
        const auto measurement = manager.measurement(now);
        out[0] = static_cast<unsigned char>(manager.state());
        out[1] = static_cast<unsigned char>(manager.brightness(flow.effective_brightness()));
        out[2] = battery_ < 0 ? 255 : static_cast<unsigned char>(battery_);
        out[3] = static_cast<unsigned char>((manager.low_battery() ? 1 : 0) |
            (manager.transfers_allowed() ? 2 : 0) | (manager.checkpoint_failed() ? 4 : 0));
        for (unsigned i = 0; i < measurement.dwell_ms.size(); ++i)
            u32(out + 4 + i * 4, duration(measurement.dwell_ms[i]));
        u32(out + 20, measurement.wakes);
        u32(out + 24, optional_duration(measurement.last_wake_to_paint_ms));
        u32(out + 28, optional_duration(measurement.first_key_dispatch_ms));
        u32(out + 32, duration(now - start_));
        const auto deadline = manager.deadline();
        u32(out + 36, deadline ? duration(*deadline > now ? *deadline - now : 0) : unavailable);
    }

private:
    static constexpr std::uint32_t unavailable = std::numeric_limits<std::uint32_t>::max();
    static std::uint32_t duration(std::uint64_t value) noexcept {
        return static_cast<std::uint32_t>(std::min<std::uint64_t>(value, unavailable - 1));
    }
    static std::uint32_t optional_duration(std::optional<std::uint64_t> value) noexcept {
        return value ? duration(*value) : unavailable;
    }
    static void u32(unsigned char *out, std::uint32_t value) noexcept {
        for (unsigned i = 0; i < 4; ++i)
            out[i] = static_cast<unsigned char>(value >> (i * 8));
    }
    void sample(LockFlow &flow, int percent, std::uint64_t now) noexcept {
        battery_ = percent;
        flow.update_battery_percent(percent);
        power_.manager().sample_battery(percent, now);
    }
    static inline std::uint64_t offset_ = 0;
    StudioPowerStore store_;
    PreviewPower power_{store_};
    std::uint64_t start_ = 0;
    int battery_ = -1;
};

} // namespace basalt::preview
