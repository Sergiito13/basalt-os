#pragma once
#include "basalt/sensor_manager.hpp"
#include "driver/i2c_master.h"
namespace basalt::device {
// Only borrows keyboard bus; never configures the GPIOs or releases the bus.
class BoardMotion final : public MotionProvider {
public:
    explicit BoardMotion(i2c_master_bus_handle_t &bus) noexcept : bus_(bus) {}
    bool begin() noexcept override;
    MotionRead read(MotionSample &) noexcept override;
    bool stop() noexcept override;
    bool simulated() const noexcept override { return false; }
    bool detached() const noexcept { return chip_==nullptr; }
    bool quiescent() const noexcept { return phase_==Phase::idle && !chip_ && !dirty_; }
private:
    bool write(std::uint8_t reg,std::uint8_t val) noexcept;
    bool write_bytes(std::uint8_t reg,const std::uint8_t *bytes,unsigned size) noexcept;
    bool read_bytes(std::uint8_t reg,std::uint8_t *bytes,unsigned size) noexcept;
    i2c_master_bus_handle_t &bus_;
    i2c_master_dev_handle_t chip_=nullptr;
    enum class Phase { idle, identify, reset, awake, init, upload, commit, verify, acc, gyro, enable, sample };
    Phase phase_=Phase::idle;
    unsigned offset_=0;
    std::uint8_t last_address_=0;
    bool identified_=false, dirty_=false;
    std::int64_t ready_at_=0;
};
}
