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
        add(scan, 1, "Casa_2G", 6, channel_ ? std::max(-85, -55 - (sequence_ = std::min(sequence_ + 1, 30))) : -52, 72, WifiAuth::wpa2);
        add(scan, 2, "Estudio", 6, -67, -1, WifiAuth::wpa3);
        add(scan, 3, "Invitados", 11, -73, -1, WifiAuth::mixed23);
        add(scan, 4, "Portal_DEMO", 1, -78, -1, WifiAuth::open);
        add(scan, 5, "OWE_DEMO", 11, -83, -1, WifiAuth::owe);
        return Result::ready;
    }
    void cancel() noexcept override { waiting_ = sequence_ = 0; }

    bool connection_available() const noexcept override { return true; }
    bool connect(const WifiAccessPoint &point, std::string_view key) noexcept override {
        // Never consult Windows radio, stores or network. No key is retained.
        if (!wifi_phase_a_auth(point.auth)) return false;
        link_wait_ = 3;
        link_ok_ = wifi_requires_password(point.auth) ? key == "demo-key" : key.empty();
        return true;
    }
    LinkResult poll_link(IPv4 &out) noexcept override {
        if (link_wait_ && --link_wait_) return LinkResult::pending;
        if (!link_ok_) return LinkResult::error;
        out = {192, 0, 2, 42}; // TEST-NET-1, demonstration only.
        return LinkResult::connected;
    }
    bool disconnect() noexcept override { link_wait_ = 0; link_ok_ = false; return true; }

private:
    int link_wait_ = 0;
    bool link_ok_ = false;
    int waiting_ = 0, channel_ = 0, sequence_ = 0, target_ = 0;

    void add(WifiScan &scan, int id, const char *name, int channel, int rssi, int busy, WifiAuth auth) noexcept {
        if ((channel_ && channel != channel_) || (target_ && id != target_)) return;
        auto &point = scan.points[scan.count++];
        point = {};
        point.bssid[5] = static_cast<std::uint8_t>(id);
        std::copy_n(name, std::strlen(name) + 1, point.name.begin());
        point.channel = channel;
        point.rssi = rssi;
        point.busy = busy;
        point.auth = auth;
    }
};
} // namespace basalt::preview
