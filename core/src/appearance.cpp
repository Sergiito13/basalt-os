#include "basalt/appearance.hpp"

namespace basalt {
namespace {
std::uint32_t checksum(const ThemeStore::Record &record) noexcept {
    std::uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < ThemeStore::bytes - 4; ++i) hash = (hash ^ record[i]) * 16777619u;
    return hash;
}
} // namespace

ThemeStore::Record ThemeStore::encode(const Appearance &appearance) noexcept {
    Record out{'B','A','P',1, static_cast<std::uint8_t>(appearance.theme),
               static_cast<std::uint8_t>(appearance.welcome)};
    for (unsigned i = 0; i < appearance.roles.size(); ++i) out[6+i] = appearance.roles[i];
    const auto sum = checksum(out);
    for (unsigned i = 0; i < 4; ++i) out[bytes - 4 + i] = static_cast<std::uint8_t>(sum >> (i * 8));
    return out;
}

bool ThemeStore::decode(const Record &record, Appearance &out) noexcept {
    if (record[0]!='B' || record[1]!='A' || record[2]!='P' || record[3]!=1 ||
        record[4]>static_cast<unsigned>(Theme::ceniza) || record[5]>static_cast<unsigned>(WelcomeChoice::peren))
        return false;
    Appearance next{static_cast<Theme>(record[4]), static_cast<WelcomeChoice>(record[5])};
    for (unsigned i = 0; i < next.roles.size(); ++i) {
        const auto role = record[6+i];
        if (role != Appearance::inherit && role > static_cast<unsigned>(Theme::ceniza)) return false;
        next.roles[i] = role;
    }
    for (unsigned i = 11; i < bytes - 4; ++i) if (record[i]) return false;
    const auto sum = checksum(record);
    for (unsigned i = 0; i < 4; ++i)
        if (record[bytes - 4 + i] != static_cast<std::uint8_t>(sum >> (i * 8))) return false;
    out = next;
    return true;
}
} // namespace basalt
