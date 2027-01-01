#include "basalt/ble_inspector.hpp"

#include <algorithm>

namespace basalt {
namespace {
BleAdvertisement::Uuid uuid_text(const std::uint8_t *bytes, std::size_t size) noexcept {
    BleAdvertisement::Uuid result{};
    constexpr char hex[] = "0123456789ABCDEF";
    std::size_t pos = 0;
    for (std::size_t i = size; i > 0; --i) {
        if (size == 16 && (i == 12 || i == 10 || i == 8 || i == 6)) result[pos++] = '-';
        result[pos++] = hex[bytes[i - 1] >> 4];
        result[pos++] = hex[bytes[i - 1] & 15];
    }
    return result;
}
}

bool parse_ble_advertisement(const std::uint8_t *bytes, std::size_t length, int rssi, BleAdvertisement &out) noexcept {
    out = {};
    if ((!bytes && length) || length > 31) return false; // Legacy advertisements only.
    BleAdvertisement parsed{};
    parsed.rssi = rssi >= -127 && rssi <= 20 ? rssi : 127;
    bool complete_name = false;
    for (std::size_t offset = 0; offset < length;) {
        const auto n = bytes[offset++];
        if (!n) break;
        if (n > length - offset) return false;
        const auto type = bytes[offset++];
        const std::size_t count = n - 1;
        const auto *data = bytes + offset;
        if ((type == 8 && !complete_name) || type == 9) {
            parsed.name.fill(0);
            for (std::size_t i = 0; i < std::min(count, parsed.name.size() - 1); ++i)
                parsed.name[i] = data[i] >= 32 && data[i] <= 126 ? static_cast<char>(data[i]) : '?';
            complete_name = type == 9;
        }
        const bool service_data = type == 0x16 || type == 0x20 || type == 0x21;
        const std::size_t width = type == 2 || type == 3 || type == 0x16 ? 2 :
            type == 4 || type == 5 || type == 0x20 ? 4 :
            type == 6 || type == 7 || type == 0x21 ? 16 : 0;
        if (width) {
            if (service_data ? count < width : count % width != 0) return false;
            // Keep only the UUID prefix of Service Data; never its payload.
            const auto uuid_bytes = service_data ? width : count;
            for (std::size_t i = 0; i < uuid_bytes; i += width) {
                const auto uuid = uuid_text(data + i, width);
                const auto end = parsed.uuids.begin() + parsed.uuid_count;
                if (std::find(parsed.uuids.begin(), end, uuid) != end) continue;
                if (parsed.uuid_count == BleAdvertisement::uuid_limit) parsed.more_uuids = true;
                else parsed.uuids[parsed.uuid_count++] = uuid;
            }
        }
        offset += count;
    }
    out = parsed;
    return true;
}

void BleScan::add(const BleAdvertisement &report) noexcept {
    if (count >= limit) { truncated = true; return; }
    reports[count++] = report;
}

void BleScan::clear() noexcept {
    // Explicitly erase report contents, including on lock/cancel before reusing storage.
    volatile unsigned char *ptr = reinterpret_cast<volatile unsigned char *>(reports.data());
    for (std::size_t i = 0; i < sizeof reports; ++i) ptr[i] = 0;
    count = 0;
    truncated = false;
}
void BleInspector::close() noexcept {
    if (status_ == Status::scanning) survey_.cancel();
    scan_.clear(); status_ = Status::idle;
    selected_ = first_ = uuid_ = 0;
    detail_ = false;
    started_ = 0;
}
bool BleInspector::start(std::uint64_t now) noexcept {
    if (status_ == Status::scanning || status_ == Status::fault || detail_) return false;
    close();
    if (!survey_.start()) { status_ = Status::busy; return true; }
    started_ = now;
    status_ = Status::scanning;
    return true;
}
bool BleInspector::poll(std::uint64_t now) noexcept {
    if (status_ != Status::scanning) return false;
    if (now < started_ || now - started_ >= timeout_ms) {
        survey_.cancel(); scan_.clear(); status_ = Status::error; return true;
    }
    switch (survey_.poll(scan_)) {
    case BleSurvey::Result::pending: return false;
    case BleSurvey::Result::ready: status_ = Status::ready; return true;
    case BleSurvey::Result::error: scan_.clear(); status_ = Status::error; return true;
    case BleSurvey::Result::fault: scan_.clear(); status_ = Status::fault; return true;
    }
    return false;
}
bool BleInspector::escape() noexcept {
    if (detail_) { detail_ = false; uuid_ = 0; return true; }
    if (status_ != Status::scanning) { close(); return false; }
    close(); status_ = Status::cancelled; return true;
}
bool BleInspector::detail() noexcept {
    if (status_ != Status::ready || !scan_.count || detail_) return false;
    detail_ = true; uuid_ = 0; return true;
}
bool BleInspector::move(int delta) noexcept {
    if (!scan_.count || status_ != Status::ready) return false;
    if (detail_) {
        const auto next = std::clamp(uuid_ + delta, 0, std::max(0, scan_.reports[selected_].uuid_count - 1));
        if (next == uuid_) return false;
        uuid_ = next; return true;
    }
    const auto next = std::clamp(selected_ + delta, 0, scan_.count - 1);
    if (next == selected_) return false;
    selected_ = next;
    first_ = std::clamp(first_, std::max(0, selected_ - visible + 1), selected_);
    return true;
}
} // namespace basalt
