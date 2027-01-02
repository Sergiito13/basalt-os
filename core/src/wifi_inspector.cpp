#include "basalt/wifi_inspector.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace basalt {
namespace {
constexpr int min_channel = 1, max_channel = 13;
bool valid(int channel) noexcept { return channel >= min_channel && channel <= max_channel; }
bool stronger(const WifiAccessPoint &a, const WifiAccessPoint &b) noexcept {
    return a.rssi != b.rssi ? a.rssi > b.rssi : a.bssid < b.bssid;
}
void clean(WifiAccessPoint &ap) noexcept {
    ap.name.back() = '\0';
    for (auto &ch : ap.name) {
        if (!ch) break;
        // The small bitmap font is ASCII. Untrusted SSIDs cannot change layout.
        if (static_cast<unsigned char>(ch) < 32 || static_cast<unsigned char>(ch) > 126) {
            ch = '?';
            ap.connectable_name = false;
        }
    }
    ap.rssi = std::clamp(ap.rssi, -100, 0);
    if (ap.busy < 0 || ap.busy > 100) ap.busy = -1;
}
}
const char *wifi_auth_label(WifiAuth auth) noexcept {
    switch (auth) {
    case WifiAuth::open: return "Abierta";
    case WifiAuth::owe: return "OWE";
    case WifiAuth::wep: return "WEP";
    case WifiAuth::wpa: return "WPA";
    case WifiAuth::wpa2: return "WPA2";
    case WifiAuth::mixed12: return "WPA/WPA2";
    case WifiAuth::wpa3: return "WPA3";
    case WifiAuth::mixed23: return "WPA2/3";
    case WifiAuth::enterprise: return "Enterprise";
    case WifiAuth::unknown: return "Otro";
    }
    return "Otro";
}

void WifiInspector::open(WifiSurvey *survey) noexcept {
    this->close();
    survey_ = survey;
    full_ = true;
}

void WifiInspector::close() noexcept {
    stop_link(Link::disconnected);
    if (survey_) survey_->cancel();
    survey_ = nullptr;
    scan_.count = incoming_.count = 0;
    target_ = {};
    scores_.fill(0);
    view_ = View::networks;
    selected_ = first_ = size_ = head_ = 0;
    channel_ = 1;
    signal_ = missing;
    scanning_ = full_ = paused_ = failed_ = cancelled_ = measured_ = false;
    due_ = 0;
}

void WifiInspector::add_reading(int strength) noexcept {
    signal_ = strength;
    if (size_ == samples) {
        history_[head_] = strength;
        head_ = (head_ + 1) % samples;
    } else {
        history_[(head_ + size_) % samples] = strength;
        ++size_;
    }
}

void WifiInspector::install_scan() noexcept {
    const bool preserve = selected_ < scan_.count;
    const auto previous = preserve ? scan_.points[selected_].bssid : WifiAccessPoint::Address{};
    const auto count = std::clamp(incoming_.count, 0, WifiScan::limit);
    scan_.count = 0;
    for (int i = 0; i < count; ++i) {
        auto &point = incoming_.points[i];
        if (!valid(point.channel)) continue;
        clean(point);
        auto end = scan_.points.begin() + scan_.count;
        const auto same = std::find_if(scan_.points.begin(), end, [&](const auto &p) { return p.bssid == point.bssid; });
        if (same == end) scan_.points[scan_.count++] = point;
        else if (stronger(point, *same)) *same = point;
    }
    std::sort(scan_.points.begin(), scan_.points.begin() + scan_.count, stronger);
    selected_ = first_ = 0;
    if (preserve) for (int i = 0; i < scan_.count; ++i)
        if (scan_.points[i].bssid == previous) { selected_ = i; break; }
    first_ = std::max(0, selected_ - visible + 1);
    scores_.fill(0);
    for (int i = 0; i < scan_.count; ++i) {
        const auto &point = scan_.points[i];
        const int weight = 1 + std::clamp((point.rssi + 95) / 8, 0, 7);
        // Relative score from visible APs, not an airtime measurement.
        for (int ch = 1; ch <= max_channel; ++ch) {
            const int near = std::max(0, 5 - std::abs(ch - point.channel));
            scores_[ch - 1] += weight * near;
        }
    }
}

bool WifiInspector::poll(std::uint64_t now) noexcept {
    if (!survey_) return false;
    if (view_ == View::connection) return poll_link(now);
    if (cleanup_fault()) {
        const bool changed = scanning_ || full_ || !failed_ || !paused_;
        if (!changed) return false;
        scanning_ = full_ = false;
        failed_ = paused_ = true;
        cancelled_ = measured_ = false;
        scan_.count = incoming_.count = size_ = 0;
        signal_ = missing;
        scores_.fill(0);
        return changed;
    }
    if (scanning_) {
        switch (survey_->poll(incoming_)) {
        case WifiSurvey::Result::pending: return false;
        case WifiSurvey::Result::unavailable:
            close(); return true;
        case WifiSurvey::Result::error:
            failed_ = true; break;
        case WifiSurvey::Result::ready:
            failed_ = false;
            if (job_channel_ == 0) {
                install_scan();
                measured_ = true;
            } else if (view_ == View::coverage && !paused_) {
                int found = missing;
                const auto n = std::clamp(incoming_.count, 0, WifiScan::limit);
                for (int i = 0; i < n; ++i) {
                    const auto &ap = incoming_.points[i];
                    if (ap.bssid == target_.bssid && ap.channel == target_.channel)
                        found = std::clamp(ap.rssi, -100, 0);
                }
                add_reading(found);
            }
            break;
        }
        scanning_ = false;
        due_ = now + 2000;
        return true;
    }
    const bool measure = view_ == View::coverage && !paused_ && now >= due_;
    if (!full_ && !measure) return false;
    const auto channel = full_ ? 0 : target_.channel;
    if (!survey_->start(channel, channel ? &target_.bssid : nullptr)) return false; // an older, discarded request may still be draining
    full_ = false;
    failed_ = cancelled_ = false;
    job_channel_ = channel;
    scanning_ = true;
    return true;
}

void WifiInspector::stop_scan() noexcept {
    if (survey_ && scanning_) survey_->cancel();
    scanning_ = full_ = false;
    incoming_.count = 0;
}

bool WifiInspector::cancel_task() noexcept {
    if (!survey_ || !cancelable()) return false;
    if (view_ == View::connection) {
        if (link_ == Link::ssid || link_ == Link::auth) target_ = {};
        stop_link(Link::cancelled); return true;
    }
    stop_scan();
    if (view_ == View::coverage) paused_ = true;
    failed_ = false;
    cancelled_ = true;
    return true;
}

bool WifiInspector::escape() noexcept {
    if (cleanup_fault()) { close(); return false; }
    if (cancel_task()) return true;
    if (view_ == View::connection) stop_link(Link::disconnected);
    if (view_ == View::networks) { close(); return false; }
    view_ = View::networks;
    paused_ = cancelled_ = false;
    return true;
}

bool WifiInspector::activate(std::uint64_t now) noexcept {
    if (!survey_ || cleanup_fault()) return false;
    if (view_ == View::connection) {
        if (link_ == Link::connected) { stop_link(Link::disconnected); return true; }
        if (link_ == Link::connecting) return false;
        if (link_ == Link::cleanup_error || !survey_->connection_available()) return false;
        if (link_ == Link::ssid) {
            if (!target_.name[0]) return false;
            target_.auth = WifiAuth::wpa2;
            link_ = Link::auth;
            return true;
        }
        if (link_ == Link::auth) { link_ = input_stage(); return true; }
        if (!target_.name[0] || !wifi_phase_a_auth(target_.auth)) return false;
        if (link_ != Link::password && link_ != Link::confirm) { link_ = input_stage(); return true; }
        if (link_ == Link::password && password_size_ < 8) return false;
        const bool ok = survey_->connect(target_, {password_.data(), password_size_});
        wipe_password();
        if (!ok) { link_ = survey_->connection_available() ? Link::error : Link::cleanup_error; return true; }
        started_link_ = now;
        link_ = Link::connecting;
        return true;
    }
    if (view_ == View::coverage) {
        paused_ = !paused_;
        cancelled_ = false;
        if (paused_) stop_scan();
        else due_ = 0;
        return true;
    }
    if (scanning_ || full_) return false;
    if (view_ == View::channels || scan_.count == 0) {
        full_ = true;
        cancelled_ = false;
        return true;
    }
    target_ = scan_.points[selected_];
    view_ = View::coverage;
    size_ = head_ = 0;
    paused_ = failed_ = cancelled_ = false;
    due_ = 0;
    add_reading(target_.rssi);
    return true;
}

bool WifiInspector::secondary() noexcept {
    if (!survey_ || cleanup_fault()) return false;
    if (view_ == View::channels || view_ == View::connection) return false;
    if (view_ == View::coverage) {
        size_ = head_ = 0;
        signal_ = missing;
        failed_ = cancelled_ = false;
        due_ = 0;
        stop_scan();
    } else {
        view_ = View::channels;
        channel_ = scan_.count ? scan_.points[selected_].channel : 1;
    }
    return true;
}

bool WifiInspector::move(int dx, int dy) noexcept {
    if (view_ == View::connection && link_ == Link::auth) {
        constexpr WifiAuth modes[] = {WifiAuth::wpa2, WifiAuth::wpa3, WifiAuth::mixed23, WifiAuth::owe, WifiAuth::open};
        int current = 0;
        for (int i = 0; i < 5; ++i) if (target_.auth == modes[i]) current = i;
        const int next = std::clamp(current + (dx ? dx : dy), 0, 4);
        if (next == current) return false;
        target_.auth = modes[next];
        return true;
    }
    if (view_ == View::channels) {
        const int next = std::clamp(channel_ + dx, min_channel, max_channel);
        if (next == channel_) return false;
        channel_ = next;
        return true;
    }
    if (view_ != View::networks || scan_.count == 0) return false;
    const int next = std::clamp(selected_ + dy, 0, scan_.count - 1);
    if (next == selected_) return false;
    selected_ = next;
    first_ = std::clamp(first_, std::max(0, next - visible + 1), next);
    return true;
}

bool WifiInspector::can_connect() const noexcept {
    if (!survey_ || !survey_->connection_available() || view_ != View::networks ||
        scanning_ || full_ || failed_ || selected_ >= scan_.count) return false;
    const auto &ap = scan_.points[selected_];
    // Refuse lossy names, legacy-only or Enterprise modes; exact BSSID and channel bind the selection.
    return ap.connectable_name && ap.name[0] && ap.bssid != WifiAccessPoint::Address{} && wifi_phase_a_auth(ap.auth);
}

bool WifiInspector::open_connection() noexcept {
    if (!can_connect()) return false;
    wipe_password();
    target_ = scan_.points[selected_];
    view_ = View::connection;
    link_ = input_stage();
    return true;
}

bool WifiInspector::can_manual_connect() const noexcept {
    return survey_ && survey_->connection_available() && view_ == View::networks && !scanning_ && !full_;
}

bool WifiInspector::open_manual_connection() noexcept {
    if (!can_manual_connect()) return false;
    wipe_password();
    target_ = {};
    view_ = View::connection;
    link_ = Link::ssid;
    return true;
}

bool WifiInspector::type(char16_t ch) noexcept {
    if (view_ == View::connection && link_ == Link::ssid && ch >= 32 && ch <= 126) {
        const auto n = std::strlen(target_.name.data());
        if (n >= target_.name.size() - 1) return false;
        target_.name[n] = static_cast<char>(ch);
        target_.name[n + 1] = 0;
        return true;
    }
    if (view_ != View::connection || link_ != Link::password || ch < 32 || ch > 126 ||
        password_size_ >= password_limit) return false;
    password_[password_size_++] = static_cast<char>(ch);
    return true;
}

bool WifiInspector::erase_password() noexcept {
    if (view_ == View::connection && link_ == Link::ssid) {
        const auto n = std::strlen(target_.name.data());
        if (!n) return false;
        target_.name[n - 1] = 0;
        return true;
    }
    if (view_ != View::connection || link_ != Link::password || !password_size_) return false;
    volatile char *bytes = password_.data();
    bytes[--password_size_] = 0;
    return true;
}

void WifiInspector::wipe_password() noexcept {
    volatile char *bytes = password_.data();
    for (std::size_t i = 0; i < password_.size(); ++i) bytes[i] = 0;
    password_size_ = 0;
}

void WifiInspector::stop_link(Link next) noexcept {
    if (survey_ && link_active() && !survey_->disconnect()) next = Link::cleanup_error;
    wipe_password();
    ip_ = {};
    link_ = next;
}

bool WifiInspector::poll_link(std::uint64_t now) noexcept {
    if (!link_active()) return false;
    if (link_ == Link::connecting && now - started_link_ >= link_timeout_ms) {
        stop_link(Link::timeout);
        return true;
    }
    IPv4 address{};
    switch (survey_->poll_link(address)) {
    case WifiSurvey::LinkResult::pending: return false;
    case WifiSurvey::LinkResult::connected:
        if (address == IPv4{}) return false; // association without DHCP is not ready.
        if (link_ == Link::connected && ip_ == address) return false;
        ip_ = address;
        link_ = Link::connected;
        return true;
    case WifiSurvey::LinkResult::error: stop_link(Link::error); return true;
    case WifiSurvey::LinkResult::lost: stop_link(Link::lost); return true;
    }
    return false;
}
int WifiInspector::overlap(int channel) const noexcept { return valid(channel) ? scores_[channel - 1] : 0; }

int WifiInspector::occupancy() const noexcept {
    if (failed_ || !measured_ || (scanning_ && job_channel_ == 0)) return -1;
    if (scan_.count && scan_.points[selected_].channel == channel_)
        return scan_.points[selected_].busy;
    return -1; // Never reuse one router's statistic for another channel.
}

int advertised_wifi_occupancy(const std::uint8_t *body, std::size_t size) noexcept {
    constexpr std::size_t fixed = 12;
    if (!body || size < fixed) return -1;
    for (auto i = fixed; size - i >= 2;) {
        const auto id = body[i++];
        const std::size_t length = body[i++];
        if (length > size - i) return -1;
        if (id == 11) return length == 5 ? (body[i + 2] * 100 + 127) / 255 : -1;
        i += length;
    }
    return -1;
}
} // namespace basalt
