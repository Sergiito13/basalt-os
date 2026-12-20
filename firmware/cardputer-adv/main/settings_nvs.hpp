#pragma once

#include "basalt/settings_store.hpp"
#include "nvs.h"

namespace basalt::device {

// A separate namespace and a single blob: never open, erase or modify owner data.
class NvsSettingsStore final : public SettingsStore {
  public:
    bool read(Record &record) noexcept override {
        nvs_handle_t handle{};
        if (nvs_open("basalt_settings", NVS_READONLY, &handle) != ESP_OK) return false;
        std::size_t size = record.size();
        const auto result = nvs_get_blob(handle, "display", record.data(), &size);
        nvs_close(handle);
        return result == ESP_OK && size == record.size();
    }

    bool write(const Record &record) noexcept override {
        nvs_handle_t handle{};
        if (nvs_open("basalt_settings", NVS_READWRITE, &handle) != ESP_OK) return false;
        const bool ok = nvs_set_blob(handle, "display", record.data(), record.size()) == ESP_OK &&
                        nvs_commit(handle) == ESP_OK;
        nvs_close(handle);
        return ok;
    }
};

} // namespace basalt::device
