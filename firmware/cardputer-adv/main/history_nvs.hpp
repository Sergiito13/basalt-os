#pragma once

#include "basalt/history_store.hpp"
#include "nvs.h"
#include "watchdog_runtime.hpp"

namespace basalt::device {

// Only the shell's fixed-size list of allowlisted command IDs, never raw input.
class NvsHistoryStore final : public HistoryStore {
  public:
    Read read(Record &record) noexcept override {
        NvsOperation operation(WatchdogPhase::nvs_read);
        if (!operation.allowed()) return Read::io;
        nvs_handle_t handle{};
        const auto opened = nvs_open("basalt_history", NVS_READONLY, &handle);
        if (!operation.completed()) { if (opened==ESP_OK) nvs_close(handle); return Read::io; }
        if (opened == ESP_ERR_NVS_NOT_FOUND) return Read::missing;
        if (opened != ESP_OK) return Read::io;
        std::size_t size = record.size();
        const auto result = nvs_get_blob(handle, "commands", record.data(), &size);
        nvs_close(handle);
        if (!operation.completed()) return Read::io;
        if (result == ESP_ERR_NVS_NOT_FOUND) return Read::missing;
        if (result == ESP_ERR_NVS_INVALID_LENGTH || (result == ESP_OK && size != record.size())) return Read::invalid;
        return result == ESP_OK ? Read::ready : Read::io;
    }

    bool write(const Record &record) noexcept override {
        NvsOperation operation(WatchdogPhase::nvs_write);
        if (!operation.allowed()) return false;
        nvs_handle_t handle{};
        if (nvs_open("basalt_history", NVS_READWRITE, &handle) != ESP_OK) { (void)operation.completed(); return false; }
        if (!operation.allowed()) { nvs_close(handle); (void)operation.completed(); return false; }
        const bool ok = nvs_set_blob(handle, "commands", record.data(), record.size()) == ESP_OK &&
                        nvs_commit(handle) == ESP_OK;
        nvs_close(handle);
        return operation.completed() && ok;
    }

    bool erase() noexcept override {
        NvsOperation operation(WatchdogPhase::nvs_write);
        if (!operation.allowed()) return false;
        nvs_handle_t handle{};
        if (nvs_open("basalt_history", NVS_READWRITE, &handle) != ESP_OK) { (void)operation.completed(); return false; }
        if (!operation.allowed()) { nvs_close(handle); (void)operation.completed(); return false; }
        const auto result = nvs_erase_key(handle, "commands");
        const bool ok = result == ESP_ERR_NVS_NOT_FOUND || (result == ESP_OK && nvs_commit(handle) == ESP_OK);
        nvs_close(handle);
        return operation.completed() && ok;
    }
};

} // namespace basalt::device
