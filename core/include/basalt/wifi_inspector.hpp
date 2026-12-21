#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace basalt {

struct WifiAccessPoint {
    using Address = std::array<std::uint8_t, 6>;
    Address bssid{};
    std::array<char, 33> name{};
    const char *security = "Otro";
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
protected:
    ~WifiSurvey() = default;
};

class WifiInspector {
public:
    enum class View { networks, coverage, channels };
    static constexpr int samples = 32, visible = 3, missing = 1;
    void open(WifiSurvey *) noexcept;
    void close() noexcept;
    bool poll(std::uint64_t now) noexcept;
    bool cancel_task() noexcept;
    bool escape() noexcept; // false means leave the inspector
    bool activate() noexcept;
    bool secondary() noexcept;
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
        return survey_ && (scanning_ || full_ || (view_ == View::coverage && !paused_));
    }
    bool cancelled() const noexcept { return cancelled_; }
    bool paused() const noexcept { return paused_; }
    bool failed() const noexcept { return failed_; }
    bool available() const noexcept { return survey_ != nullptr; }
    bool measured() const noexcept { return measured_; }

private:
    WifiSurvey *survey_ = nullptr;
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
    void add_reading(int) noexcept;
    void install_scan() noexcept;
};

// Reads only the BSS Load information element from a beacon body (no FCS).
// The caller discards the frame and only keeps a bounded aggregate.
int advertised_wifi_occupancy(const std::uint8_t *, std::size_t) noexcept;

} // namespace basalt
