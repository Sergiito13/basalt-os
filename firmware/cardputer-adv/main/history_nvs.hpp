#pragma once

#include "basalt/history_store.hpp"
#include "nvs.h"

namespace basalt::device {

// Only the shell's fixed-size list of allowlisted command IDs, never raw input.
class NvsHistoryStore final : public HistoryStore {
  public:
    Read read(Record &record) noexcept override {
        nvs_handle_t handle{};
        const auto opened = nvs_open("basalt_history", NVS_READONLY, &handle);
        if (opened == ESP_ERR_NVS_NOT_FOUND) return Read::missing;
        if (opened != ESP_OK) return Read::io;
        std::size_t size = record.size();
        const auto result = nvs_get_blob(handle, "commands", record.data(), &size);
        nvs_close(handle);
        if (result == ESP_ERR_NVS_NOT_FOUND) return Read::missing;
        if (result == ESP_ERR_NVS_INVALID_LENGTH || (result == ESP_OK && size != record.size())) return Read::invalid;
        return result == ESP_OK ? Read::ready : Read::io;
    }

    bool write(const Record &record) noexcept override {
        nvs_handle_t handle{};
        if (nvs_open("basalt_history", NVS_READWRITE, &handle) != ESP_OK) return false;
        const bool ok = nvs_set_blob(handle, "commands", record.data(), record.size()) == ESP_OK &&
                        nvs_commit(handle) == ESP_OK;
        nvs_close(handle);
        return ok;
    }

    bool erase() noexcept override {
        nvs_handle_t handle{};
        if (nvs_open("basalt_history", NVS_READWRITE, &handle) != ESP_OK) return false;
        const auto result = nvs_erase_key(handle, "commands");
        const bool ok = result == ESP_ERR_NVS_NOT_FOUND || (result == ESP_OK && nvs_commit(handle) == ESP_OK);
        nvs_close(handle);
        return ok;
    }
};

} // namespace basalt::device
