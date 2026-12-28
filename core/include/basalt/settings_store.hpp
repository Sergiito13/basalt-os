#pragma once

#include "basalt/appearance.hpp"
#include "basalt/apps.hpp"
#include "basalt/display_idle.hpp"
#include "basalt/key_repeat.hpp"
#include "basalt/reading_font.hpp"

namespace basalt {

enum class AutoLock : std::uint8_t { never, minute1, minutes5, minutes15, count };
enum class CredentialChange : std::uint8_t { saved, denied, io };
enum class KeyChangeStage : std::uint8_t { current, replacement, confirmation };
enum class SecurityNotice : std::uint8_t { none, weak, mismatch, denied, io, saved, too_long };
constexpr std::uint64_t auto_lock_ms(AutoLock timeout) noexcept {
    switch (timeout) {
    case AutoLock::minute1: return 60000;
    case AutoLock::minutes5: return 300000;
    case AutoLock::minutes15: return 900000;
    default: return 0;
    }
}

enum class UnlockDestination : std::uint8_t { menu, terminal, apps, count };
enum class TerminalStart : std::uint8_t { home, sd, last, count };
enum class HistoryNotice : std::uint8_t { none, confirm, erased, error, load_error };

enum class BatterySaver : std::uint8_t { auto20, auto40, auto60, manual, off, count };
constexpr int battery_threshold(BatterySaver mode) noexcept {
    switch (mode) {
    case BatterySaver::auto20: return 20;
    case BatterySaver::auto40: return 40;
    case BatterySaver::auto60: return 60;
    default: return 0;
    }
}

struct SettingsValues {
    int brightness = 100;
    int accent = 0;
    DisplayTimeout display_timeout = DisplayTimeout::never;
    bool dim_before_off = true;
    KeyRepeatMode key_repeat = KeyRepeatMode::normal;
    TerminalStart terminal_start = TerminalStart::home;
    bool keep_history = false;
    AutoLock auto_lock = AutoLock::never;
    ReadingFont reading_font = ReadingFont::compact;
    UnlockDestination unlock_destination = UnlockDestination::menu;
    bool quick_lock = false;
    AppOrder app_order = AppOrder::original;
    AppFavorites app_favorites = 0;
    BatterySaver battery_saver = BatterySaver::auto20;
    constexpr bool valid() const noexcept {
        return brightness >= 10 && brightness <= 100 && accent >= 0 && accent < system_accent_count &&
               static_cast<int>(display_timeout) < display_timeout_count &&
               static_cast<int>(key_repeat) < key_repeat_count && terminal_start < TerminalStart::count && auto_lock < AutoLock::count &&
               reading_font < ReadingFont::count && unlock_destination < UnlockDestination::count &&
               app_order < AppOrder::count && (app_favorites & ~app_favorites_mask) == 0 && battery_saver < BatterySaver::count;
    }
    constexpr bool operator==(SettingsValues other) const noexcept {
        return brightness == other.brightness && accent == other.accent &&
               display_timeout == other.display_timeout && dim_before_off == other.dim_before_off && key_repeat == other.key_repeat && terminal_start == other.terminal_start &&
               keep_history == other.keep_history && auto_lock == other.auto_lock && reading_font == other.reading_font &&
               unlock_destination == other.unlock_destination && quick_lock == other.quick_lock &&
               app_order == other.app_order && app_favorites == other.app_favorites &&
               battery_saver == other.battery_saver;
    }
};

enum class SettingsRow { brightness, accent, information, restore, timeout, dim, repeat, keyboard_test, app_order, unlock_destination, battery, terminal, security, count };
inline constexpr int settings_row_count = static_cast<int>(SettingsRow::count);

enum class SettingsStatus { current, dirty, saved, failed };
enum class RecoveryFault : std::uint8_t { none, settings_invalid, settings_io, stopwatch, wifi, boot_interrupted, settings_recovered };
enum class ResetSettingsNotice : std::uint8_t { none, confirm, restored, failed };

class SettingsStore {
  public:
    // The preview uses the existing bounded file transport with its own file.
    static constexpr int bytes = 25;
    static constexpr std::uint8_t version = 12;
    using Record = std::array<std::uint8_t, bytes>;
    enum class Read { ready, missing, invalid, io, recovered_missing, recovered_invalid, recovered_io };
    static constexpr bool recovered(Read value) noexcept {
        return value == Read::recovered_missing || value == Read::recovered_invalid || value == Read::recovered_io;
    }
    virtual Read read(Record &) noexcept = 0;
    virtual bool write(const Record &) noexcept = 0;

    static constexpr Record encode(SettingsValues values) noexcept {
        Record record{'B', 'S', 'E', 'T', version, static_cast<std::uint8_t>(values.brightness),
                static_cast<std::uint8_t>(values.accent), static_cast<std::uint8_t>(values.display_timeout),
                static_cast<std::uint8_t>(values.dim_before_off), static_cast<std::uint8_t>(values.key_repeat),
                static_cast<std::uint8_t>(values.terminal_start), static_cast<std::uint8_t>(values.keep_history),
                static_cast<std::uint8_t>(values.auto_lock), static_cast<std::uint8_t>(values.reading_font),
                static_cast<std::uint8_t>(values.unlock_destination), static_cast<std::uint8_t>(values.quick_lock),
                0,
                static_cast<std::uint8_t>(values.app_order), static_cast<std::uint8_t>(values.app_favorites),
                static_cast<std::uint8_t>(values.app_favorites >> 8), static_cast<std::uint8_t>(values.battery_saver)};
        const auto crc = checksum(record);
        for (unsigned i = 0; i < 4; ++i) record[bytes - 4 + i] = static_cast<std::uint8_t>(crc >> (8 * i));
        return record;
    }
    static constexpr bool decode(const Record &record, SettingsValues &out) noexcept {
        if (record[4] < 1 || record[4] > version) return false;
        SettingsValues values{record[5], record[6]};
        if (record[4] >= 2) {
            if (record[8] > 1) return false;
            values.display_timeout = static_cast<DisplayTimeout>(record[7]);
            values.dim_before_off = record[8] != 0;
        }
        if (record[4] >= 3) values.key_repeat = static_cast<KeyRepeatMode>(record[9]);
        if (record[4] >= 4) {
            if (record[11] > 1) return false;
            values.terminal_start = static_cast<TerminalStart>(record[10]);
            values.keep_history = record[11] != 0;
        }
        if (record[4] >= 5) values.auto_lock = static_cast<AutoLock>(record[12]);
        if (record[4] >= 6) values.reading_font = static_cast<ReadingFont>(record[13]);
        if (record[4] >= 7) values.unlock_destination = static_cast<UnlockDestination>(record[14]);
        if (record[4] >= 8) {
            if (record[15] > 1) return false;
            values.quick_lock = record[15] != 0;
        }
        if (record[4] >= 9) {
            values.app_order = static_cast<AppOrder>(record[17]);
            values.app_favorites = static_cast<AppFavorites>(record[18] | (static_cast<unsigned>(record[19]) << 8));
        }
        if (record[4] == 10) {
            if (record[16] > 1) return false;
            if (record[16]) values.battery_saver = BatterySaver::manual;
        }
        if (record[4] >= 11) values.battery_saver = static_cast<BatterySaver>(record[20]);
        if (!values.valid()) return false;
        auto expected = encode(values);
        expected[4] = record[4];
        // Legacy v1-v11 records used the last four bytes as zero padding.
        if (record[4] < 12) for (int i = bytes - 4; i < bytes; ++i) expected[i] = 0;
        if (record[4] < 11) {
            expected[20] = 0;
            expected[16] = values.battery_saver == BatterySaver::manual ? 1 : 0;
        }
        if (record[4] == 1) {
            expected[7] = expected[8] = 0;
        }
        for (int i = 0; i < bytes; ++i) if (expected[i] != record[i]) return false;
        out = values;
        return true;
    }
  protected:
    ~SettingsStore() = default;

  private:
    // CRC32 detects accidental/torn data, not malicious tampering. No table or extra storage.
    static constexpr std::uint32_t checksum(const Record &record) noexcept {
        std::uint32_t crc = 0xffffffffu;
        for (int i = 0; i < bytes - 4; ++i) {
            crc ^= record[i];
            for (int bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
        }
        return crc ^ 0xffffffffu;
    }
};

} // namespace basalt
