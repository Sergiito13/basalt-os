#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace basalt {

using IPv4 = std::array<std::uint8_t, 4>;
enum class NetState : std::uint8_t { unavailable, absent, present, error };
struct NetSnapshot {
    std::array<NetState, 4> states{}; // Wi-Fi link, IPv4, gateway, DNS
    bool simulated = false;
};

struct NetworkInfo { IPv4 address{}, mask{}; };
struct NetworkInterface {
    std::uint32_t index;
    bool active, has_ipv4;
    NetworkInfo info;
};
enum class PingStart { started, busy, error };
enum class PingStatus { pending, reply, timeout, error };
struct PingReply { PingStatus status; std::uint32_t ms = 0; };

class NetworkDiagnostics {
  public:
    virtual ~NetworkDiagnostics() = default;
    virtual const char *label() const noexcept = 0;
    // Passive: implementations must not send packets, scan or connect.
    virtual NetSnapshot snapshot() noexcept { return {}; }
    virtual bool ipv4(NetworkInfo &) noexcept = 0;
    using Visit = bool (*)(void *, const NetworkInterface &) noexcept;
    virtual bool interfaces(Visit, void *) noexcept = 0;
    virtual PingStart start_ping(IPv4, std::uint16_t timeout_ms = 750) noexcept = 0;
    virtual PingReply poll_ping() noexcept = 0;
};

inline bool parse_ipv4(std::string_view text, IPv4 &address) noexcept {
    for (std::size_t part = 0; part < address.size(); ++part) {
        const auto end = text.find('.');
        if ((part + 1 == address.size()) != (end == text.npos)) return false;
        const auto token = text.substr(0, end);
        if (token.empty() || token.size() > 3 || (token.size() > 1 && token.front() == '0')) return false;
        unsigned value = 0;
        for (const char digit : token) {
            if (digit < '0' || digit > '9') return false;
            value = value * 10 + static_cast<unsigned>(digit - '0');
        }
        if (value > 255) return false;
        address[part] = static_cast<std::uint8_t>(value);
        if (end != text.npos) text.remove_prefix(end + 1);
    }
    return true;
}

} // namespace basalt
