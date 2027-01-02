#pragma once
#include "bsm1.hpp"
#include "driver/temperature_sensor.h"

namespace basalt::device {
// Diagnostics profile only; owned by the app task, no extra task, no RX parser.
class DiagnosticTelemetry {
    bsm1::Cadence cadence_;
    bsm1::Line line_{};
    temperature_sensor_handle_t temperature_{};
    bool usb_owned_=false, usb_failed_=false, usb_stop_attempted_=false;
    bool temp_enabled_=false, temp_failed_=false, temp_stop_attempted_=false;
    bool slow_snapshot_=false;
    std::optional<int> sample_temperature() noexcept;
    void stop_temperature() noexcept;
    bool start_usb() noexcept;
    void sample_tasks(bsm1::Sample &) noexcept;
  public:
    DiagnosticTelemetry()=default;
    DiagnosticTelemetry(const DiagnosticTelemetry&)=delete;
    DiagnosticTelemetry& operator=(const DiagnosticTelemetry&)=delete;
    void stop() noexcept;
    void poll(bool eligible,std::uint64_t now,bsm1::Radio wifi,bsm1::Radio ble,
              std::optional<std::uint32_t> battery) noexcept;
    bool quiescent() const noexcept { return !usb_owned_ && !temperature_; }
};
} // namespace basalt::device
