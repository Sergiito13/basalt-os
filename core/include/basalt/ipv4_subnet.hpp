#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace basalt {

struct IPv4Subnet {
    std::uint32_t mask, network, broadcast, first, last;
    std::uint64_t address_count;
    unsigned prefix;

    constexpr bool has_broadcast() const noexcept { return prefix < 31; }
};

// Strict dotted decimal with a CIDR prefix. No octal forms or partial matches.
inline std::optional<IPv4Subnet> ipv4_subnet(std::string_view input) noexcept {
    const auto decimal = [&](unsigned digits, unsigned limit, unsigned &number) {
        const auto start = input;
        number = 0;
        unsigned count = 0;
        while (!input.empty() && input.front() >= '0' && input.front() <= '9') {
            if (++count > digits) return false;
            number = number * 10 + static_cast<unsigned>(input.front() - '0');
            input.remove_prefix(1);
        }
        return count && number <= limit && (count == 1 || start.front() != '0');
    };
    std::uint32_t address = 0;
    for (unsigned index = 0; index < 4; ++index) {
        unsigned octet = 0;
        if (!decimal(3, 255, octet) || input.empty() ||
            input.front() != (index == 3 ? '/' : '.')) return std::nullopt;
        input.remove_prefix(1);
        address = (address << 8) | octet;
    }
    unsigned prefix = 0;
    if (!decimal(2, 32, prefix) || !input.empty()) return std::nullopt;

    const auto mask = prefix == 0 ? std::uint32_t{0} : std::uint32_t{0xffffffff} << (32 - prefix);
    const auto network = address & mask;
    const auto last_address = network | ~mask;
    // /31 uses both endpoints on a point-to-point link; /32 describes one host.
    if (prefix >= 31) {
        return IPv4Subnet{mask, network, 0, network, last_address,
                          prefix == 31 ? std::uint64_t{2} : std::uint64_t{1}, prefix};
    }
    return IPv4Subnet{mask, network, last_address, network + 1, last_address - 1,
                      (std::uint64_t{1} << (32 - prefix)) - 2, prefix};
}

} // namespace basalt
