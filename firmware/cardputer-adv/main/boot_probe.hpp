#pragma once
#include "basalt/resource_monitor.hpp"
#include "basalt/boot_diagnostics.hpp"
#include "esp_heap_caps.h"
#include "esp_ota_ops.h"
#include "esp_image_format.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace basalt::device {
inline MemoryObservation read_memory() noexcept {
    MemoryObservation result{};
    constexpr auto caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    const auto total = heap_caps_get_total_size(caps);
    if (total) {
        multi_heap_info_t info{};
        heap_caps_get_info(&info, caps);
        result.total = total;
        result.free = info.total_free_bytes;
        result.largest = info.largest_free_block;
        result.minimum = info.minimum_free_bytes;
    }
#if INCLUDE_uxTaskGetStackHighWaterMark
    result.stack = uxTaskGetStackHighWaterMark(nullptr);
#endif
    return result;
}
// Only the running app's read-only image metadata. No flash write or OTA operation.
inline FlashObservation read_flash() noexcept {
    const auto *partition = esp_ota_get_running_partition();
    if (!partition) return {{}, {}, true};
    esp_partition_pos_t position{};
    position.offset = partition->address;
    position.size = partition->size;
    esp_image_metadata_t metadata{};
    if (esp_image_get_metadata(&position, &metadata) != ESP_OK)
        return {partition->size, {}, true};
    return {partition->size, metadata.image_len, false};
}

inline void sample_memory(ResourceSample &out) noexcept {
    const auto data = read_memory();
    out.memory_total = data.total;
    out.memory_free = data.free;
    out.largest_free_block = data.largest;
    out.heap_min_free = data.minimum;
    out.stack_min_free = data.stack;
}
} // namespace basalt::device
