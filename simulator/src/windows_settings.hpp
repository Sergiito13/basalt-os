#pragma once

#include "basalt/last_good_settings.hpp"
#include "windows_history.hpp"

namespace basalt::preview {

class WindowsSettingsRecordStore final : public SettingsStore {
  public:
    explicit WindowsSettingsRecordStore(const std::filesystem::path &path)
        : raw_(path) {}
    Read read(Record &record) noexcept override {
        static_assert(SettingsStore::bytes == HistoryStore::bytes);
        switch (raw_.read(record)) {
        case HistoryStore::Read::ready: return Read::ready;
        case HistoryStore::Read::missing: return Read::missing;
        case HistoryStore::Read::invalid: return Read::invalid;
        case HistoryStore::Read::io: return Read::io;
        }
        return Read::io;
    }
    bool write(const Record &record) noexcept override { return raw_.write(record); }

  private:
    WindowsHistoryStore raw_;
};

class WindowsSettingsStore final : public SettingsStore {
  public:
    explicit WindowsSettingsStore(const std::filesystem::path &directory)
        : primary_(directory.empty() ? std::filesystem::path{} : directory / L"preview-settings.bin"),
          backup_(directory.empty() ? std::filesystem::path{} : directory / L"preview-settings-last-good.bin"),
          store_(primary_, backup_) {}
    Read read(Record &record) noexcept override { return store_.read(record); }
    bool write(const Record &record) noexcept override { return store_.write(record); }

  private:
    WindowsSettingsRecordStore primary_, backup_;
    LastGoodSettingsStore store_;
};

} // namespace basalt::preview
