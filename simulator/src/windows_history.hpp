#pragma once

#include "basalt/history_store.hpp"

#include <filesystem>
#include <utility>

namespace basalt::preview {

class WindowsHistoryStore final : public HistoryStore {
  public:
    explicit WindowsHistoryStore(std::filesystem::path path) : path_(std::move(path)) {}
    Read read(Record &) noexcept override;
    bool write(const Record &) noexcept override;
    bool erase() noexcept override;

  private:
    std::filesystem::path path_;
};

} // namespace basalt::preview
