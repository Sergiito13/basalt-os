#pragma once
#include "basalt/wifi_inspector.hpp"

#include <algorithm>
#include <cstring>

namespace basalt::preview {

// Explicitly simulated; never reads the host's radio, profiles or passwords.
class DemoWifi final : public WifiSurvey {
public:
    bool start(int channel, const WifiAccessPoint::Address *bssid) noexcept override {
        channel_ = channel;
        target_ = bssid ? bssid->back() : 0;
        waiting_ = 3;
        return true;
    }

    Result poll(WifiScan &scan) noexcept override {
        if (waiting_ && --waiting_) return Result::pending;
        scan.count = 0;
        add(scan, 1, "Casa_2G", 6, channel_ ? std::max(-85, -55 - (sequence_ = std::min(sequence_ + 1, 30))) : -52, 72, "WPA2");
        add(scan, 2, "Estudio", 6, -67, -1, "WPA3");
        add(scan, 3, "Invitados", 11, -73, -1, "WPA2");
        return Result::ready;
    }
    void cancel() noexcept override { waiting_ = sequence_ = 0; }

private:
    int waiting_ = 0, channel_ = 0, sequence_ = 0, target_ = 0;

    void add(WifiScan &scan, int id, const char *name, int channel, int rssi, int busy, const char *security) noexcept {
        if ((channel_ && channel != channel_) || (target_ && id != target_)) return;
        auto &point = scan.points[scan.count++];
        point = {};
        point.bssid[5] = static_cast<std::uint8_t>(id);
        std::copy_n(name, std::strlen(name) + 1, point.name.begin());
        point.channel = channel;
        point.rssi = rssi;
        point.busy = busy;
        point.security = security;
    }
};
} // namespace basalt::preview
