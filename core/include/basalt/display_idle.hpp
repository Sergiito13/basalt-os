#pragma once

#include <cstdint>

namespace basalt {

enum class DisplayTimeout : std::uint8_t { never, seconds30, minute1, minutes5, count };

inline constexpr const char *display_timeout_labels[] = {"Nunca", "30 s", "1 min", "5 min"};
inline constexpr int display_timeout_count = static_cast<int>(DisplayTimeout::count);
static_assert(sizeof(display_timeout_labels) / sizeof(*display_timeout_labels) == display_timeout_count);

constexpr std::uint64_t display_timeout_ms(DisplayTimeout value) noexcept {
    switch (value) {
    case DisplayTimeout::seconds30: return 30000;
    case DisplayTimeout::minute1: return 60000;
    case DisplayTimeout::minutes5: return 300000;
    default: return 0;
    }
}

// Screen/backlight only. No sleep, lock or changes to the saved brightness.
class DisplayIdle {
  public:
    enum class State { on, dim, off };

    bool update(std::uint64_t now, DisplayTimeout timeout, bool dim) noexcept {
        if (!started_ || now < last_) {
            started_ = true;
            last_ = now;
        }
        if (forced_) return false;
        const auto limit = display_timeout_ms(timeout);
        const auto elapsed = now - last_;
        const auto next = !limit ? State::on : elapsed >= limit ? State::off
                        : dim && elapsed >= limit - dim_lead_ms ? State::dim : State::on;
        const bool changed = next != state_;
        state_ = next;
        return changed;
    }

    // Explicit standby, independent of the configured inactivity timeout.
    // No flash write, CPU sleep or wake-pin assumption.
    void standby(std::uint64_t now) noexcept {
        started_ = true;
        last_ = now;
        forced_ = true;
        state_ = State::off;
    }

    // True means wake only; the caller must discard input and its repeat events.
    bool activity(std::uint64_t now) noexcept {
        const bool consume = off();
        started_ = true;
        last_ = now;
        state_ = State::on;
        forced_ = false;
        return consume;
    }
    State state() const noexcept { return state_; }
    bool off() const noexcept { return state_ == State::off; }
    int brightness(int preferred) const noexcept {
        return off() ? 0 : state_ == State::dim && preferred > 20 ? 20 : preferred;
    }

  private:
    static constexpr std::uint64_t dim_lead_ms = 5000;
    std::uint64_t last_ = 0;
    State state_ = State::on;
    bool started_ = false, forced_ = false;
};

} // namespace basalt
