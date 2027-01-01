#pragma once
#include "basalt/ble_inspector.hpp"

namespace basalt::preview {
// Fixed synthetic advertisements; no PC Bluetooth API or adapter use.
class DemoBle final : public BleSurvey {
public:
    bool start() noexcept override { remaining_ = 15; return true; }
    Result poll(BleScan &scan) noexcept override {
        if (remaining_ > 1) { --remaining_; return Result::pending; }
        if (!remaining_) return Result::error;
        remaining_ = 0;
        scan.clear();
        BleAdvertisement a{};
        constexpr std::uint8_t demo1[] = {7,9,'D','E','M','O','-','1',3,3,15,24};
        constexpr std::uint8_t demo2[] = {7,9,'D','E','M','O','-','2',5,5,0x78,0x56,0x34,0x12};
        constexpr std::uint8_t demo3[] = {17,7,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
        if (parse_ble_advertisement(demo1,sizeof demo1,-49,a)) scan.add(a);
        if (parse_ble_advertisement(demo2,sizeof demo2,-72,a)) scan.add(a);
        if (parse_ble_advertisement(demo3,sizeof demo3,-86,a)) scan.add(a);
        return Result::ready;
    }
    void cancel() noexcept override { remaining_ = 0; }
    bool simulated() const noexcept override { return true; }
private:
    int remaining_ = 0;
};
} // namespace basalt::preview
