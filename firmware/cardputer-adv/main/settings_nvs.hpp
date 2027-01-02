#pragma once

#include "basalt/settings_store.hpp"
#include "nvs.h"
#include "watchdog_runtime.hpp"

namespace basalt::device {

// A separate namespace and a single blob: never open, erase or modify owner data.
class NvsSettingsStore final : public SettingsStore {
  public:
    Read read(Record &record) noexcept override {
        NvsOperation operation(WatchdogPhase::nvs_read);
        if (!operation.allowed()) return Read::io;
        nvs_handle_t handle{};
        const auto opened = nvs_open("basalt_settings", NVS_READONLY, &handle);
        if (!operation.completed()) { if (opened==ESP_OK) nvs_close(handle); return Read::io; }
        if (opened == ESP_ERR_NVS_NOT_FOUND) return Read::missing;
        if (opened != ESP_OK) return Read::io;
        std::size_t size = record.size();
        const auto result = nvs_get_blob(handle, "display", record.data(), &size);
        nvs_close(handle);
        if (!operation.completed()) return Read::io;
        if (result == ESP_OK) return size == record.size() ? Read::ready : Read::invalid;
        if (result == ESP_ERR_NVS_NOT_FOUND) return Read::missing;
        if (result == ESP_ERR_NVS_INVALID_LENGTH || result == ESP_ERR_NVS_TYPE_MISMATCH)
            return Read::invalid;
        return Read::io;
    }

    bool write(const Record &record) noexcept override {
        NvsOperation operation(WatchdogPhase::nvs_write);
        if (!operation.allowed()) return false;
        nvs_handle_t handle{};
        if (nvs_open("basalt_settings", NVS_READWRITE, &handle) != ESP_OK) { (void)operation.completed(); return false; }
        if (!operation.allowed()) { nvs_close(handle); (void)operation.completed(); return false; }
        const bool ok = nvs_set_blob(handle, "display", record.data(), record.size()) == ESP_OK &&
                        nvs_commit(handle) == ESP_OK;
        nvs_close(handle);
        return operation.completed() && ok;
    }
};

} // namespace basalt::device
