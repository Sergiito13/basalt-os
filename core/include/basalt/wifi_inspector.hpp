#pragma once

#include "basalt/network_diagnostics.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace basalt {

// Preserve the SDK authentication class, not a lossy display label.
enum class WifiAuth : std::uint8_t { unknown, open, wep, wpa, wpa2, mixed12, wpa3, mixed23, owe, enterprise };
const char *wifi_auth_label(WifiAuth) noexcept;
constexpr bool wifi_requires_password(WifiAuth auth) noexcept {
    return auth == WifiAuth::wpa2 || auth == WifiAuth::mixed12 || auth == WifiAuth::wpa3 || auth == WifiAuth::mixed23;
}
constexpr bool wifi_phase_a_auth(WifiAuth auth) noexcept {
    return wifi_requires_password(auth) || auth == WifiAuth::open || auth == WifiAuth::owe;
}

// Mixed advertisements may resolve to the stronger negotiated class only.
constexpr bool wifi_auth_matches(WifiAuth wanted, WifiAuth observed) noexcept {
    return wifi_phase_a_auth(wanted) && (wanted == observed ||
           (wanted == WifiAuth::mixed12 && observed == WifiAuth::wpa2) ||
           (wanted == WifiAuth::mixed23 && observed == WifiAuth::wpa3));
}
struct WifiAccessPoint {
    using Address = std::array<std::uint8_t, 6>;
    Address bssid{};
    std::array<char, 33> name{};
    bool connectable_name = true; // false when SSID had to be sanitized for display.
    WifiAuth auth = WifiAuth::unknown;
    int channel = 0;
    int rssi = -100;
    int busy = -1; // 0..100 only when advertised by this AP.

};

struct WifiScan {
    static constexpr int limit = 24;
    std::array<WifiAccessPoint, limit> points{};
    int count = 0;
};

class WifiSurvey {
public:
    enum class Result { pending, ready, error, unavailable };
    // Channel 0 surveys all permitted channels. A non-null BSSID filters coverage.
    virtual bool start(int channel, const WifiAccessPoint::Address *bssid) noexcept = 0;
    virtual Result poll(WifiScan &) noexcept = 0;
    // Discard the result; a bounded in-flight scan may finish in the background.
    virtual void cancel() noexcept = 0;
    enum class LinkResult { pending, connected, error, lost };
    // Explicit, Phase A connection only. A zero BSSID/channel denotes a manual SSID.
    // The provider may retain the key
    // in the driver RAM during this session, never in persistent storage.
    virtual bool cleanup_fault() const noexcept { return false; }
    virtual bool connection_available() const noexcept { return false; }
    virtual bool connect(const WifiAccessPoint &, std::string_view) noexcept { return false; }
    virtual LinkResult poll_link(IPv4 &) noexcept { return LinkResult::error; }
    virtual bool disconnect() noexcept { return true; }
protected:
    ~WifiSurvey() = default;
};

class WifiInspector {
public:
    enum class View { networks, coverage, channels, connection };
    enum class Link { ssid, auth, confirm, password, connecting, connected, error, lost, timeout, cancelled, disconnected, cleanup_error };
    static constexpr std::uint64_t link_timeout_ms = 20000;
    static constexpr std::size_t password_limit = 63;
    WifiInspector() = default;
    WifiInspector(const WifiInspector &) = delete;
    WifiInspector &operator=(const WifiInspector &) = delete;
    ~WifiInspector() { wipe_password(); }
    static constexpr int samples = 32, visible = 3, missing = 1;
    void configure(WifiSurvey &survey) noexcept { configured_ = &survey; }
    void open_configured() noexcept { open(configured_); }
    void open(WifiSurvey *) noexcept;
    void close() noexcept;
    bool poll(std::uint64_t now) noexcept;
    bool cancel_task() noexcept;
    bool escape() noexcept; // false means leave the inspector
    bool activate(std::uint64_t now = 0) noexcept;
    bool secondary() noexcept;
    bool can_connect() const noexcept;
    bool open_connection() noexcept;
    bool open_manual_connection() noexcept;
    bool can_manual_connect() const noexcept;
    bool type(char16_t) noexcept;
    bool erase_password() noexcept;

    Link link() const noexcept { return link_; }
    std::size_t password_size() const noexcept { return password_size_; }
    const IPv4 &ip() const noexcept { return ip_; }
    bool manual_target() const noexcept { return target_.channel == 0; }
    bool move(int dx, int dy) noexcept;

    View view() const noexcept { return view_; }
    const WifiScan &scan() const noexcept { return scan_; }
    int selected() const noexcept { return selected_; }
    int first() const noexcept { return first_; }
    int channel() const noexcept { return channel_; }
    const WifiAccessPoint &target() const noexcept { return target_; }
    int signal() const noexcept { return signal_; }
    int reading_count() const noexcept { return size_; }
    int reading(int index) const noexcept { return index >= 0 && index < size_ ? history_[(head_ + index) % samples] : missing; }
    int overlap(int channel) const noexcept;
    int occupancy() const noexcept;
    bool scanning() const noexcept { return scanning_; }
    bool cancelable() const noexcept {
        return survey_ && (link_active() || (view_ == View::connection && (link_ == Link::password || link_ == Link::confirm || link_ == Link::ssid || link_ == Link::auth)) || scanning_ || full_ || (view_ == View::coverage && !paused_));
    }
    bool cancelled() const noexcept { return cancelled_; }
    bool paused() const noexcept { return paused_; }
    bool failed() const noexcept { return failed_; }
    bool cleanup_fault() const noexcept {
        const auto *provider = survey_ ? survey_ : configured_;
        return provider && provider->cleanup_fault();
    }
    bool available() const noexcept { return survey_ != nullptr; }
    bool measured() const noexcept { return measured_; }

private:
    WifiSurvey *survey_ = nullptr;
    WifiSurvey *configured_ = nullptr;
    WifiScan scan_{};
    WifiScan incoming_{};
    WifiAccessPoint target_{};
    std::array<int, 13> scores_{};
    std::array<int, samples> history_{};
    View view_ = View::networks;
    int selected_ = 0, first_ = 0, channel_ = 1, signal_ = missing, size_ = 0, head_ = 0;
    int job_channel_ = 0;
    bool scanning_ = false, full_ = false, paused_ = false, failed_ = false, measured_ = false;
    bool cancelled_ = false;
    std::uint64_t due_ = 0;
    void stop_scan() noexcept;
    void wipe_password() noexcept;
    bool link_active() const noexcept { return link_ == Link::connecting || link_ == Link::connected; }
    void stop_link(Link next) noexcept;
    bool poll_link(std::uint64_t now) noexcept;
    Link input_stage() const noexcept { return wifi_requires_password(target_.auth) ? Link::password : Link::confirm; }
    std::array<char, password_limit> password_{};
    std::size_t password_size_ = 0;
    std::uint64_t started_link_ = 0;
    IPv4 ip_{};
    Link link_ = Link::disconnected;
    void add_reading(int) noexcept;
    void install_scan() noexcept;
};

// Reads only the BSS Load information element from a beacon body (no FCS).
// The caller discards the frame and only keeps a bounded aggregate.
int advertised_wifi_occupancy(const std::uint8_t *, std::size_t) noexcept;

} // namespace basalt
