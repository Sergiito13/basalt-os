#pragma once

#include <algorithm>
#include <string_view>

namespace basalt {

// WPA2/3 personal with a passphrase; do not silently fall back to open or WEP.
inline bool valid_wifi_profile(std::string_view ssid, std::string_view passphrase) noexcept {
    if (ssid.empty() || ssid.size() > 32 || ssid.find('\0') != ssid.npos ||
        passphrase.size() < 8 || passphrase.size() > 63) return false;
    return std::all_of(passphrase.begin(), passphrase.end(), [](unsigned char ch) {
        return ch >= 32 && ch <= 126;
    });
}
} // namespace basalt
