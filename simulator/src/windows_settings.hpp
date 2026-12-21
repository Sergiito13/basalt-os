#pragma once

#include "basalt/settings_store.hpp"
#include "windows_history.hpp"

namespace basalt::preview {

class WindowsSettingsStore final : public SettingsStore {
  public:
    explicit WindowsSettingsStore(const std::filesystem::path &directory)
        : raw_(directory.empty() ? std::filesystem::path{} : directory / L"preview-settings.bin") {}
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

} // namespace basalt::preview
