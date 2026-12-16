#pragma once

namespace basalt::device {
// app_main only. Once sampling starts even failed teardown cannot reopen entropy.
class AnalogPhase {
    enum class State { enrollment, entropy, sampling, ready, fault };
    State state = State::enrollment;
  public:
    template<class Fill> bool entropy(Fill fill) noexcept {
        if (state != State::enrollment) return false;
        state = State::entropy;
        fill();
        state = State::enrollment;
        return true;
    }
    template<class Sample> int battery_mv(Sample sample) noexcept {
        if (state != State::enrollment && state != State::ready) return 0;
        state = State::sampling;
        const int pin_mv = sample();
        if (pin_mv <= 0 || pin_mv > 3300) {
            state = State::fault;
            return 0;
        }
        state = State::ready;
        return pin_mv * 2;
    }
};
inline AnalogPhase analog;
} // namespace basalt::device
