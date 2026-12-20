#pragma once

#include "basalt/appearance.hpp"
#include "basalt/display_idle.hpp"
#include "basalt/key_repeat.hpp"

namespace basalt {

struct SettingsValues {
    int brightness = 100;
    int accent = 0;
    DisplayTimeout display_timeout = DisplayTimeout::never;
    bool dim_before_off = true;
    KeyRepeatMode key_repeat = KeyRepeatMode::normal;
    constexpr bool valid() const noexcept {
        return brightness >= 10 && brightness <= 100 && accent >= 0 && accent < system_accent_count &&
               static_cast<int>(display_timeout) < display_timeout_count &&
               static_cast<int>(key_repeat) < key_repeat_count;
    }
    constexpr bool operator==(SettingsValues other) const noexcept {
        return brightness == other.brightness && accent == other.accent &&
               display_timeout == other.display_timeout && dim_before_off == other.dim_before_off && key_repeat == other.key_repeat;
    }
};

enum class SettingsRow { brightness, accent, information, restore, timeout, dim, repeat, keyboard_test, count };
inline constexpr int settings_row_count = static_cast<int>(SettingsRow::count);

enum class SettingsStatus { current, dirty, saved, failed };

class SettingsStore {
  public:
    // The preview uses the existing bounded file transport with its own file.
    static constexpr int bytes = 25;
    using Record = std::array<std::uint8_t, bytes>;
    virtual bool read(Record &) noexcept = 0;
    virtual bool write(const Record &) noexcept = 0;

    static constexpr Record encode(SettingsValues values) noexcept {
        return {'B', 'S', 'E', 'T', 3, static_cast<std::uint8_t>(values.brightness),
                static_cast<std::uint8_t>(values.accent), static_cast<std::uint8_t>(values.display_timeout),
                static_cast<std::uint8_t>(values.dim_before_off), static_cast<std::uint8_t>(values.key_repeat)};
    }
    static constexpr bool decode(const Record &record, SettingsValues &out) noexcept {
        if (record[4] < 1 || record[4] > 3) return false;
        SettingsValues values{record[5], record[6]};
        if (record[4] >= 2) {
            if (record[8] > 1) return false;
            values.display_timeout = static_cast<DisplayTimeout>(record[7]);
            values.dim_before_off = record[8] != 0;
        }
        if (record[4] >= 3) values.key_repeat = static_cast<KeyRepeatMode>(record[9]);
        if (!values.valid()) return false;
        auto expected = encode(values);
        expected[4] = record[4];
        if (record[4] == 1) {
            expected[7] = expected[8] = 0;
        }
        for (int i = 0; i < bytes; ++i) if (expected[i] != record[i]) return false;
        out = values;
        return true;
    }
  protected:
    ~SettingsStore() = default;
};

} // namespace basalt
