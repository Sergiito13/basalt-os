#pragma once
#include "basalt/power_manager.hpp"
#include <array>
#include <cstdint>

namespace basalt {

// Stable, coarse resume metadata only. Never save PINs, commands, document
// buffers, untrusted paths or a flag permitting bypass of authentication.
enum class ResumeHint : std::uint8_t { lock, menu, terminal, files, apps, other, count };
struct PowerSaved {
    PowerProfile profile{};
    ResumeHint resume = ResumeHint::lock;
    bool checkpoint = false;
    bool operator==(const PowerSaved &other) const noexcept {
        return profile == other.profile && resume == other.resume && checkpoint == other.checkpoint;
    }
};

class PowerStore {
public:
    static constexpr unsigned bytes = 25;
    using Record = std::array<std::uint8_t, bytes>;
    enum class Read { missing, ready, invalid, io };
    virtual Read read(Record &) noexcept = 0;
    virtual bool write(const Record &) noexcept = 0;

    static constexpr Record encode(PowerSaved value) noexcept {
        Record out{'B', 'P', 'W', 'R', 1,
            static_cast<std::uint8_t>(value.profile.idle_seconds),
            static_cast<std::uint8_t>(value.profile.idle_seconds >> 8),
            static_cast<std::uint8_t>(value.profile.sleep_seconds),
            static_cast<std::uint8_t>(value.profile.sleep_seconds >> 8),
            value.profile.idle_brightness, static_cast<std::uint8_t>(value.resume),
            static_cast<std::uint8_t>(value.checkpoint)};
        const auto crc = checksum(out);
        for (unsigned i = 0; i < 4; ++i) out[bytes - 4 + i] = static_cast<std::uint8_t>(crc >> (8 * i));
        return out;
    }
    static constexpr bool decode(const Record &record, PowerSaved &out) noexcept {
        PowerSaved v{{static_cast<std::uint16_t>(record[5] | (static_cast<unsigned>(record[6]) << 8)),
                      static_cast<std::uint16_t>(record[7] | (static_cast<unsigned>(record[8]) << 8)),
                      record[9]},
                     static_cast<ResumeHint>(record[10]), record[11] != 0};
        if (!v.profile.valid() || v.resume >= ResumeHint::count || record[11] > 1 ||
            (!v.checkpoint && v.resume != ResumeHint::lock)) return false;
        const auto canonical = encode(v);
        for (unsigned i = 0; i < bytes; ++i) if (canonical[i] != record[i]) return false;
        out = v;
        return true;
    }

protected:
    ~PowerStore() = default;
private:
    static constexpr std::uint32_t checksum(const Record &record) noexcept {
        std::uint32_t crc = 0xffffffffu;
        for (unsigned i = 0; i < bytes - 4; ++i) {
            crc ^= record[i];
            for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
        }
        return crc ^ 0xffffffffu;
    }
};

} // namespace basalt
