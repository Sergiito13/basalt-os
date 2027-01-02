#pragma once
#include "owner.hpp"
#include "analog.hpp"
#include "bootloader_random.h"
#include "esp_random.h"
#include "esp_timer.h"
extern "C" {
#include "mbedtls/constant_time.h"
}
#include "mbedtls/pkcs5.h"
#include "mbedtls/sha256.h"
#include "nvs.h"
#include "watchdog_runtime.hpp"
#include "nvs_flash.h"

namespace basalt::device {
struct LocalStore {
    static std::int64_t now_ms() { return esp_timer_get_time() / 1000; }
    static bool equal(const void *a, const void *b, std::size_t n) {
        return mbedtls_ct_memcmp(a, b, n) == 0;
    }
    static bool random(std::uint8_t (&salt)[16]) {
        return analog.entropy([&] {
            bootloader_random_enable();
            esp_fill_random(salt, sizeof salt);
            bootloader_random_disable();
        });
    }
    static bool derive(std::u16string_view value, const std::uint8_t (&salt)[16],
                       std::uint8_t (&out)[32]) {
        // UTF-16LE on ESP32-S3. No work factor is accepted from flash.
        return mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256,
            reinterpret_cast<const unsigned char *>(value.data()), value.size() * 2,
            salt, sizeof salt, 20000, sizeof out, out) == 0;
    }
    static bool digest(const Record &record, std::uint8_t *out) {
        return mbedtls_sha256(reinterpret_cast<const unsigned char *>(&record),
                              offsetof(Record, checksum), out, 0) == 0;
    }
    static Read read(Record &record) {
        NvsOperation operation(WatchdogPhase::nvs_read);
        if (!operation.allowed()) return Read::fault;
        nvs_handle_t handle{};
        const auto err = nvs_open("basalt_owner", NVS_READONLY, &handle);
        if (!operation.completed()) { if (err==ESP_OK) nvs_close(handle); return Read::fault; }
        if (err == ESP_ERR_NVS_NOT_FOUND) return Read::missing;
        if (err != ESP_OK) return Read::fault;
        std::size_t size = sizeof record;
        const auto result = nvs_get_blob(handle, "owner", &record, &size);
        nvs_close(handle);
        return operation.completed() && result == ESP_OK && size == sizeof record ? Read::valid : Read::fault;
    }
    static bool create(Record &record) {
        NvsOperation operation(WatchdogPhase::nvs_write);
        if (!operation.allowed()) return false;
        nvs_handle_t handle{};
        if (nvs_open("basalt_owner", NVS_READWRITE, &handle) != ESP_OK) { (void)operation.completed(); return false; }
        if (!operation.allowed()) { nvs_close(handle); (void)operation.completed(); return false; }
        const bool ok = nvs_set_blob(handle, "owner", &record, sizeof record) == ESP_OK &&
                        nvs_commit(handle) == ESP_OK;
        nvs_close(handle);
        return operation.completed() && ok;
    }
};
} // namespace basalt::device
