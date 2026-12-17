#pragma once

#include "basalt/appearance.hpp"
#include "windows_history.hpp"

namespace basalt::preview {

// Reuse the bounded atomic transport, never its path, schema, or policy.
// The only caller supplies preview-appearance.bin, not a credential/history path.
class WindowsThemeStore final : public ThemeStore {
  public:
    explicit WindowsThemeStore(const std::filesystem::path &directory)
        : raw_(directory.empty() ? std::filesystem::path{} : directory / L"preview-appearance.bin") {}
    Read read(Record &out) noexcept override {
        static_assert(ThemeStore::bytes == HistoryStore::bytes);
        switch (raw_.read(out)) {
        case HistoryStore::Read::missing: return Read::missing;
        case HistoryStore::Read::ready: return Read::ready;
        case HistoryStore::Read::invalid: return Read::invalid;
        case HistoryStore::Read::io: return Read::io;
        }
        return Read::io;
    }
    bool write(const Record &record) noexcept override { return raw_.write(record); }
    bool erase() noexcept override { return raw_.erase(); }
  private:
    WindowsHistoryStore raw_;
};

} // namespace basalt::preview
