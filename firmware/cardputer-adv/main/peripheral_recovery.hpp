#pragma once
#include <cstdint>
#include "basalt/event_log.hpp"

namespace basalt::device {

// Own a bus and its child independently of whether that child is usable.
// Failed teardown retains ownership for a later retry; never acquire a second bus.
class PeripheralLease {
    bool bus_ = false, child_ = false, ready_ = false;
  public:
    PeripheralLease() = default;
    PeripheralLease(const PeripheralLease &) = delete;
    PeripheralLease &operator=(const PeripheralLease &) = delete;
    bool pending() const noexcept { return bus_ || child_; }
    bool ready() const noexcept { return ready_; }
    void acquired_bus() noexcept { bus_ = true; }
    void acquired_child() noexcept { child_ = true; }
    void enable() noexcept { ready_ = bus_ && child_; }
    template<class ReleaseChild, class ReleaseBus>
    bool release(ReleaseChild release_child, ReleaseBus release_bus) noexcept {
        ready_ = false; // Immediately deny access, including on teardown failure.
        if (child_) {
            if (!release_child()) return false;
            child_ = false;
        }
        if (bus_) {
            if (!release_bus()) return false;
            bus_ = false;
        }
        return true;
    }
};

// Retry only after releasing the session; a short successful initialization does
// not reset the streak. No board reboot, busy loop or persistent fault counter.
class PeripheralRetry {
    unsigned failures_ = 0;
  public:
    static constexpr std::uint32_t stable_ms = 30000;
    static constexpr std::uint32_t maximum_ms = 60000;

    constexpr std::uint32_t next(std::uint64_t healthy_ms) noexcept {
        if (healthy_ms >= stable_ms) failures_ = 0;
        const auto delay = std::uint32_t{3000} << failures_;
        if (failures_ < 5) ++failures_;
        return delay > maximum_ms ? maximum_ms : delay;
    }
};

enum class PeripheralFault : std::uint8_t { lcd_init, keyboard_init, keyboard_lost, keyboard_io, lcd_transfer, watchdog, storage_timeout };
struct PeripheralOutcome {
    PeripheralFault fault;
    std::uint64_t healthy_ms = 0;
};

constexpr EventCode peripheral_event(PeripheralFault fault) noexcept {
    switch (fault) {
    case PeripheralFault::lcd_init: return EventCode::lcd_init;
    case PeripheralFault::keyboard_init: return EventCode::keyboard_init;
    case PeripheralFault::keyboard_lost: return EventCode::keyboard_lost;
    case PeripheralFault::keyboard_io: return EventCode::keyboard_io;
    case PeripheralFault::lcd_transfer: return EventCode::lcd_transfer;
    case PeripheralFault::watchdog: return EventCode::cleanup_pending;
    case PeripheralFault::storage_timeout: return EventCode::nvs_failed;
    }
    return EventCode::cleanup_pending;
}

constexpr const char *peripheral_fault_name(PeripheralFault fault) noexcept {
    switch (fault) {
    case PeripheralFault::lcd_init: return "LCD unavailable";
    case PeripheralFault::keyboard_init: return "Keyboard unavailable";
    case PeripheralFault::keyboard_lost: return "Keyboard FIFO desynchronized";
    case PeripheralFault::keyboard_io: return "Keyboard I/O failed";
    case PeripheralFault::lcd_transfer: return "LCD transfer failed";
    case PeripheralFault::watchdog: return "Watchdog checkpoint failed";
    case PeripheralFault::storage_timeout: return "NVS deadline exceeded; locked until restart";
    }
    return "Peripheral unavailable";
}
} // namespace basalt::device
