#pragma once

#include "basalt/audio_control.hpp"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"

namespace basalt::device {

// The runtime owns the keyboard bus. This adapter borrows it only for a
// single user request; it must release its child before bus teardown.
class BoardAudio final : public AudioControl {
  public:
    explicit BoardAudio(i2c_master_bus_handle_t &bus) noexcept : bus_(bus) {}
    bool finish() noexcept;
    bool quiescent() const noexcept { return !codec_ && !tx_ && !running_ && !codec_configured_; }
    bool begin() noexcept;
    bool send(const std::int16_t *samples, unsigned frames) noexcept;
  private:
    bool play_test(int volume) noexcept override;
    bool write(std::uint8_t reg,std::uint8_t value) noexcept;
    i2c_master_bus_handle_t &bus_;
    i2c_master_dev_handle_t codec_ = nullptr;
    i2s_chan_handle_t tx_ = nullptr;
    bool running_ = false, codec_configured_ = false;
    std::int64_t deadline_us_ = 0;
};

} // namespace basalt::device
