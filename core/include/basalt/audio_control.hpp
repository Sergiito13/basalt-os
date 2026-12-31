#pragma once

#include <cstdint>

namespace basalt {

// A single explicit, bounded diagnostic. The owner performs no work at boot.
enum class AudioStatus : std::uint8_t { unavailable, ready, complete, failed };
class AudioControl {
  public:
    virtual ~AudioControl() = default;
    int volume() const noexcept { return volume_; }
    AudioStatus status() const noexcept { return status_; }
    void begin_panel() noexcept { volume_ = 10; if (status_ != AudioStatus::failed) status_ = AudioStatus::ready; }
    bool adjust(int direction) noexcept {
        if (status_ == AudioStatus::failed) return false;
        const int next = volume_ + (direction > 0 ? 10 : -10);
        if (next < 0 || next > 30) return false;
        volume_ = static_cast<std::uint8_t>(next);
        return true;
    }
    bool test() noexcept {
        if (!volume_ || status_ == AudioStatus::failed) return false;
        status_ = play_test(volume_) ? AudioStatus::complete : AudioStatus::failed;
        return true;
    }
  protected:
    virtual bool play_test(int volume) noexcept = 0;
  private:
    std::uint8_t volume_ = 10;
    AudioStatus status_ = AudioStatus::ready;
};

// The simulator never opens an audio endpoint. A synthetic success means the
// command path completed, not an acoustic or hardware measurement.
class DemoAudio final : public AudioControl {
    bool play_test(int) noexcept override { return true; }
};

} // namespace basalt
