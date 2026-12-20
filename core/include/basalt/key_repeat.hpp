#pragma once

#include <cstdint>

namespace basalt {

enum class KeyRepeatMode : std::uint8_t { normal, fast, disabled, count };
inline constexpr int key_repeat_count = static_cast<int>(KeyRepeatMode::count);
inline constexpr const char *key_repeat_labels[] = {"Normal", "Rapida", "Desactivada"};

class KeyRepeat {
  public:
    void start(std::uint32_t now, KeyRepeatMode mode) noexcept {
        last_ = now;
        mode_ = mode;
        interval_ = mode == KeyRepeatMode::normal ? 400 : mode == KeyRepeatMode::fast ? 260 : 0;
    }
    void stop() noexcept { interval_ = 0; }
    bool tick(std::uint32_t now, KeyRepeatMode mode) noexcept {
        if (mode_ != mode) stop();
        if (!interval_ || now - last_ < interval_) return false;
        last_ = now; // Never catch up in bursts.
        interval_ = mode == KeyRepeatMode::fast ? 55 : 100;
        return true;
    }

  private:
    std::uint32_t last_ = 0, interval_ = 0;
    KeyRepeatMode mode_ = KeyRepeatMode::normal;
};

} // namespace basalt
