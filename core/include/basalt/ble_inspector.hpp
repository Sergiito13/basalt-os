#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace basalt {

// No address, raw advertising payload, manufacturer data or per-device history.
struct BleAdvertisement {
    static constexpr int uuid_limit = 3;
    using Uuid = std::array<char, 37>;
    std::array<char, 25> name{};
    std::array<Uuid, uuid_limit> uuids{};
    int rssi = 127; // 127 denotes unavailable, never a measured positive RSSI.
    int uuid_count = 0;
    bool more_uuids = false;
};
bool parse_ble_advertisement(const std::uint8_t *, std::size_t, int rssi, BleAdvertisement &) noexcept;

struct BleScan {
    static constexpr int limit = 8;
    std::array<BleAdvertisement, limit> reports{};
    int count = 0;
    bool truncated = false;
    void add(const BleAdvertisement &) noexcept;
    void clear() noexcept;
};

class BleSurvey {
public:
    enum class Result { pending, ready, error, fault };
    virtual bool start() noexcept = 0;
    // On ready, transfer bounded results and erase provider staging. Pending
    // must not expose partial observations.
    virtual Result poll(BleScan &) noexcept = 0;
    // Invalidate all staged results and cancel the finite passive scan.
    virtual void cancel() noexcept = 0;
    virtual bool simulated() const noexcept = 0;
protected:
    ~BleSurvey() = default;
};

class BleInspector {
public:
    enum class Status { idle, scanning, ready, cancelled, busy, error, fault };
    static constexpr std::uint64_t timeout_ms = 10000;
    static constexpr int visible = 3;

    explicit BleInspector(BleSurvey &survey) noexcept : survey_(survey) {}
    BleInspector(const BleInspector &) = delete;
    BleInspector &operator=(const BleInspector &) = delete;
    ~BleInspector() { close(); }
    void open() noexcept { close(); }
    void close() noexcept;
    bool start(std::uint64_t now) noexcept;
    bool poll(std::uint64_t now) noexcept;
    bool escape() noexcept; // true if cancelled or detail closed; false means exit
    bool move(int delta) noexcept;
    bool detail() noexcept;
    Status status() const noexcept { return status_; }
    const BleScan &scan() const noexcept { return scan_; }
    bool simulated() const noexcept { return survey_.simulated(); }
    int selected() const noexcept { return selected_; }
    int first() const noexcept { return first_; }
    bool detail_open() const noexcept { return detail_; }
    int uuid_index() const noexcept { return uuid_; }
private:
    BleSurvey &survey_;
    BleScan scan_{};
    Status status_ = Status::idle;
    std::uint64_t started_ = 0;
    int selected_ = 0, first_ = 0, uuid_ = 0;
    bool detail_ = false;
};
} // namespace basalt
