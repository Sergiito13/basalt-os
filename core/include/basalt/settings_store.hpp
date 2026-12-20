#pragma once

#include "basalt/appearance.hpp"

namespace basalt {

struct SettingsValues {
    int brightness = 100;
    int accent = 0;
    constexpr bool valid() const noexcept {
        return brightness >= 10 && brightness <= 100 && accent >= 0 && accent < system_accent_count;
    }
    constexpr bool operator==(SettingsValues other) const noexcept {
        return brightness == other.brightness && accent == other.accent;
    }
};

enum class SettingsStatus { current, dirty, saved, failed };

class SettingsStore {
  public:
    // The preview uses the existing bounded file transport with its own file.
    static constexpr int bytes = 25;
    using Record = std::array<std::uint8_t, bytes>;
    virtual bool read(Record &) noexcept = 0;
    virtual bool write(const Record &) noexcept = 0;

    static constexpr Record encode(SettingsValues values) noexcept {
        return {'B', 'S', 'E', 'T', 1, static_cast<std::uint8_t>(values.brightness),
                static_cast<std::uint8_t>(values.accent)};
    }
    static constexpr bool decode(const Record &record, SettingsValues &out) noexcept {
        const SettingsValues values{record[5], record[6]};
        if (!values.valid()) return false;
        const auto expected = encode(values);
        for (int i = 0; i < bytes; ++i) if (expected[i] != record[i]) return false;
        out = values;
        return true;
    }
  protected:
    ~SettingsStore() = default;
};

} // namespace basalt
