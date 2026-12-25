#pragma once
#include "basalt/power_store.hpp"
#include "windows_history.hpp"

namespace basalt::preview {

// Independent simulated NVS record; never modifies owner or existing settings.
class WindowsPowerStore final : public PowerStore {
public:
    explicit WindowsPowerStore(const std::filesystem::path &directory)
        : raw_(directory.empty() ? std::filesystem::path{} : directory / L"preview-power.bin") {}
    Read read(Record &record) noexcept override {
        static_assert(PowerStore::bytes == HistoryStore::bytes);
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
