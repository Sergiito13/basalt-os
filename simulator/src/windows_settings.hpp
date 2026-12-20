#pragma once

#include "basalt/settings_store.hpp"
#include "windows_history.hpp"

namespace basalt::preview {

class WindowsSettingsStore final : public SettingsStore {
  public:
    explicit WindowsSettingsStore(const std::filesystem::path &directory)
        : raw_(directory.empty() ? std::filesystem::path{} : directory / L"preview-settings.bin") {}
    bool read(Record &record) noexcept override {
        static_assert(SettingsStore::bytes == HistoryStore::bytes);
        return raw_.read(record) == HistoryStore::Read::ready;
    }
    bool write(const Record &record) noexcept override { return raw_.write(record); }

  private:
    WindowsHistoryStore raw_;
};

} // namespace basalt::preview
