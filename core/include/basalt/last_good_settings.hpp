#pragma once

#include "basalt/settings_store.hpp"

namespace basalt {

// Two independent slots; each backend must replace a record atomically or
// report failure. The primary is authoritative while valid. Reads never heal.
class LastGoodSettingsStore final : public SettingsStore {
  public:
    LastGoodSettingsStore(SettingsStore &primary, SettingsStore &backup) noexcept
        : primary_(primary), backup_(backup) {}

    Read read(Record &out) noexcept override {
        const auto status = checked_read(primary_, out);
        if (status == Read::ready) return status;
        Record previous{};
        const auto backup_status = checked_read(backup_, previous);
        if (backup_status != Read::ready)
            return status == Read::missing ? backup_status : status;
        out = previous;
        switch (status) {
        case Read::missing: return Read::recovered_missing;
        case Read::io: return Read::recovered_io;
        default: return Read::recovered_invalid;
        }
    }

    bool write(const Record &next) noexcept override {
        SettingsValues values{};
        if (!decode(next, values)) return false;
        Record previous{};
        const auto status = checked_read(primary_, previous);
        if (status == Read::ready) {
            if (previous == next) return true;
            if (!verified_write(backup_, previous)) return false;
        }
        // Never rotate a missing, unreadable or corrupt primary into backup.
        return verified_write(primary_, next);
    }

  private:
    static Read checked_read(SettingsStore &store, Record &out) noexcept {
        const auto status = store.read(out);
        SettingsValues values{};
        return status == Read::ready && !decode(out, values) ? Read::invalid : status;
    }

    static bool verified_write(SettingsStore &store, const Record &next) noexcept {
        Record actual{};
        return store.write(next) && checked_read(store, actual) == Read::ready && actual == next;
    }

    SettingsStore &primary_;
    SettingsStore &backup_;
};

} // namespace basalt
