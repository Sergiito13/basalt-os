#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>

namespace basalt {

// Logical policy only: host simulation is not an ESP32 sleep driver.
enum class PowerState : std::uint8_t { active, idle_short, idle_long, off, count };
enum class CriticalTask : std::uint8_t { build = 1, serial = 2 };
enum class ShutdownReason : std::uint8_t { none, requested, battery };

struct PowerProfile {
    std::uint16_t idle_seconds = 30;
    std::uint16_t sleep_seconds = 120;
    std::uint8_t idle_brightness = 20;
    constexpr bool valid() const noexcept {
        return idle_seconds >= 5 && idle_seconds <= 600 &&
            sleep_seconds > idle_seconds && sleep_seconds <= 3600 &&
            idle_brightness >= 10 && idle_brightness <= 100;
    }
    constexpr bool operator==(const PowerProfile &other) const noexcept {
        return idle_seconds == other.idle_seconds && sleep_seconds == other.sleep_seconds &&
            idle_brightness == other.idle_brightness;
    }
    constexpr bool operator!=(const PowerProfile &other) const noexcept { return !(*this == other); }
};

struct PowerMeasurement {
    std::array<std::uint64_t, static_cast<unsigned>(PowerState::count)> dwell_ms{};
    std::uint32_t wakes = 0;
    std::optional<std::uint64_t> last_wake_to_paint_ms;
    std::optional<std::uint64_t> first_key_dispatch_ms;
};

class PowerManager {
public:
    static constexpr int low_battery_percent = 15, critical_battery_percent = 5, minimum_brightness = 10;
    PowerState state() const noexcept { return state_; }
    bool off() const noexcept { return state_ == PowerState::idle_long || state_ == PowerState::off; }
    bool transfers_allowed() const noexcept { return state_ == PowerState::active; }
    bool low_battery() const noexcept { return low_; }
    bool inhibited() const noexcept { return inhibitors_ != 0; }
    ShutdownReason pending_shutdown() const noexcept { return pending_; }
    bool checkpoint_failed() const noexcept { return failed_; }
    const PowerProfile &profile() const noexcept { return profile_; }

    void reset(std::uint64_t now) noexcept {
        *this = PowerManager{};
        initialized_ = true;
        last_activity_ = last_tick_ = now;
    }

    bool configure(PowerProfile profile, std::uint64_t now) noexcept {
        if (!profile.valid()) return false;
        account(now);
        profile_ = profile;
        last_activity_ = now; // Never cause an unexpected immediate sleep on applying settings.
        if (state_ != PowerState::off && pending_ == ShutdownReason::none) state_ = PowerState::active;
        return true;
    }

    // Only named critical work can hold the system active. Releasing the last
    // hold starts a fresh inactivity interval, rather than a surprise sleep.
    void set_critical(CriticalTask task, bool active, std::uint64_t now) noexcept {
        account(now);
        const auto mask = static_cast<std::uint8_t>(task);
        if (mask != 1 && mask != 2) return;
        const bool previous = inhibited();
        if (active) inhibitors_ |= mask;
        else inhibitors_ &= static_cast<std::uint8_t>(~mask);
        if (previous != inhibited()) last_activity_ = now;
        if (inhibited() && state_ != PowerState::off && pending_ == ShutdownReason::none)
            state_ = PowerState::active;
    }

    bool update(std::uint64_t now) noexcept {
        const auto old = state_;
        account(now);
        if (state_ == PowerState::off || pending_ != ShutdownReason::none) return false;
        if (inhibited()) state_ = PowerState::active;
        else {
            const auto elapsed = now - last_activity_;
            state_ = elapsed >= milliseconds(profile_.sleep_seconds) ? PowerState::idle_long
                : elapsed >= milliseconds(profile_.idle_seconds) ? PowerState::idle_short
                : PowerState::active;
        }
        return state_ != old;
    }

    // The wake keystroke is consumed only from long idle/off. Short idle
    // restores normal brightness and delivers the key. Authorization/auto-lock
    // remains the caller's responsibility.
    bool activity(std::uint64_t now) noexcept {
        account(now);
        const bool consume = off();
        if (state_ == PowerState::off && critical_) return true;
        if (consume) {
            if (measurement_.wakes != std::numeric_limits<std::uint32_t>::max()) ++measurement_.wakes;
            wake_started_ = now;
            awaiting_first_key_ = true;
        }
        last_activity_ = now;
        state_ = PowerState::active;
        return consume;
    }

    void presented(std::uint64_t now) noexcept {
        if (wake_started_ && now >= *wake_started_) {
            measurement_.last_wake_to_paint_ms = now - *wake_started_;
            wake_started_.reset();
        }
    }

    bool first_key_dispatched(std::uint64_t latency_ms) noexcept {
        if (!awaiting_first_key_ || off()) return false;
        awaiting_first_key_ = false;
        measurement_.first_key_dispatch_ms = latency_ms;
        return true;
    }

    // Missing or untrusted readings cannot themselves assert low/critical.
    bool sample_battery(int percent, std::uint64_t now) noexcept {
        account(now);
        if (percent < 0 || percent > 100) return false;
        const bool was_low = low_;
        low_ = percent <= low_battery_percent || (low_ && percent < low_battery_percent + 5);
        if (percent > critical_battery_percent) {
            critical_ = false;
            if (pending_ == ShutdownReason::battery) pending_ = ShutdownReason::none;
            if (failed_) failed_ = false;
        } else if (!critical_) {
            critical_ = true;
            if (state_ != PowerState::off) request_shutdown(ShutdownReason::battery, now);
        }
        return low_ != was_low;
    }

    bool request_shutdown(ShutdownReason reason, std::uint64_t now) noexcept {
        account(now);
        if (reason == ShutdownReason::none || state_ == PowerState::off ||
            pending_ != ShutdownReason::none || (inhibited() && reason == ShutdownReason::requested)) return false;
        pending_ = reason;
        failed_ = false;
        // Remain in the current live session until durable checkpoint success.
        return true;
    }

    bool complete_checkpoint(bool saved, std::uint64_t now) noexcept {
        account(now);
        if (pending_ == ShutdownReason::none) return false;
        pending_ = ShutdownReason::none;
        failed_ = !saved;
        state_ = saved ? PowerState::off : PowerState::active;
        last_activity_ = now;
        return saved;
    }

    int brightness(int preferred) const noexcept {
        if (off()) return 0;
        if (low_) return std::min(preferred, minimum_brightness);
        return state_ == PowerState::idle_short ? std::min(preferred, static_cast<int>(profile_.idle_brightness)) : preferred;
    }

    // A platform may block indefinitely while asleep, or until this absolute
    // monotonic deadline. External keyboard and power events are separate.
    std::optional<std::uint64_t> deadline() const noexcept {
        if (!initialized_ || inhibited() || off() || pending_ != ShutdownReason::none) return std::nullopt;
        const auto interval = milliseconds(state_ == PowerState::active ? profile_.idle_seconds : profile_.sleep_seconds);
        return last_activity_ > std::numeric_limits<std::uint64_t>::max() - interval ?
            std::numeric_limits<std::uint64_t>::max() : last_activity_ + interval;
    }

    PowerMeasurement measurement(std::uint64_t now) noexcept {
        account(now);
        return measurement_;
    }

private:
    static constexpr std::uint64_t milliseconds(std::uint16_t seconds) noexcept { return 1000ull * seconds; }
    void account(std::uint64_t now) noexcept {
        if (!initialized_ || now < last_tick_) {
            initialized_ = true;
            last_tick_ = last_activity_ = now;
            wake_started_.reset();
            return;
        }
        auto &dwell = measurement_.dwell_ms[static_cast<unsigned>(state_)];
        const auto delta = now - last_tick_;
        dwell += std::min(delta, std::numeric_limits<std::uint64_t>::max() - dwell);
        last_tick_ = now;
    }

    PowerProfile profile_{};
    PowerState state_ = PowerState::active;
    ShutdownReason pending_ = ShutdownReason::none;
    std::uint8_t inhibitors_ = 0;
    bool initialized_ = false, low_ = false, critical_ = false, failed_ = false, awaiting_first_key_ = false;
    std::uint64_t last_activity_ = 0, last_tick_ = 0;
    std::optional<std::uint64_t> wake_started_;
    PowerMeasurement measurement_{};
};

} // namespace basalt
