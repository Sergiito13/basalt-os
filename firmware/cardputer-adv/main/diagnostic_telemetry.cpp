#include "diagnostic_telemetry.hpp"
#include "sdkconfig.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#if !CONFIG_FREERTOS_USE_TRACE_FACILITY || !CONFIG_ESP_CONSOLE_UART_DEFAULT || !CONFIG_ESP_CONSOLE_SECONDARY_NONE || !CONFIG_USJ_ENABLE_USB_SERIAL_JTAG || !CONFIG_ESP_MAIN_TASK_AFFINITY_CPU0
#error "BSM1 requires diagnostic trace support and exclusive USB transport on the main core"
#endif
#include "driver/usb_serial_jtag.h"
#include "esp_system.h"
#include "esp_timer.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace basalt::device {
namespace {
constexpr std::size_t tx_bytes=2048, rx_bytes=128, snapshot_cap=32;
constexpr auto caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
constexpr std::size_t heap_guard=32*1024, block_guard=4*1024;
constexpr std::int64_t snapshot_budget_us=20000,temperature_budget_us=50000;
static_assert(sizeof(StackType_t)==1,"ESP32-S3 task stack units must be bytes");

bsm1::Reset reset_cause() noexcept {
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return bsm1::Reset::power_on;
    case ESP_RST_SW: return bsm1::Reset::software;
    case ESP_RST_TASK_WDT: return bsm1::Reset::task_wdt;
    case ESP_RST_INT_WDT: return bsm1::Reset::int_wdt;
    case ESP_RST_WDT: return bsm1::Reset::watchdog;
    case ESP_RST_PANIC: return bsm1::Reset::panic;
    case ESP_RST_BROWNOUT: return bsm1::Reset::brownout;
    default: return bsm1::Reset::other;
    }
}
} // namespace

bool DiagnosticTelemetry::start_usb() noexcept {
    if (usb_owned_) return !usb_failed_;
    if (usb_failed_ || !usb_serial_jtag_is_connected()) return false;
    // Do not displace a different console/driver owner or consume scarce heap.
    if (usb_serial_jtag_is_driver_installed()) { usb_failed_=true; return false; }
    if (heap_caps_get_free_size(caps)<heap_guard || heap_caps_get_largest_free_block(caps)<block_guard) return false;
    usb_serial_jtag_driver_config_t config{};
    config.tx_buffer_size=tx_bytes; config.rx_buffer_size=rx_bytes;
    if (usb_serial_jtag_driver_install(&config)!=ESP_OK) {usb_failed_=true;return false;}
    usb_owned_=true;usb_stop_attempted_=false;return true;
}

std::optional<int> DiagnosticTelemetry::sample_temperature() noexcept {
    if(temp_failed_) return {};
    const auto start=esp_timer_get_time();
    if (!temperature_) {
        if (heap_caps_get_free_size(caps)<heap_guard) return {};
        const temperature_sensor_config_t config=TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10,80);
        if (temperature_sensor_install(&config,&temperature_)!=ESP_OK) {temp_failed_=true;return {};}
        temp_stop_attempted_=false;
    }
    // One conversion, then stop the sensor before returning to application input.
    if (temperature_sensor_enable(temperature_)!=ESP_OK) {temp_failed_=true;stop_temperature();return {};}
    temp_enabled_=true;
    float celsius=0;
    const bool read=temperature_sensor_get_celsius(temperature_,&celsius)==ESP_OK;
    if (temperature_sensor_disable(temperature_)!=ESP_OK) {temp_failed_=true;stop_temperature();return {};}
    temp_enabled_=false;
    const auto elapsed=esp_timer_get_time()-start;
    if(elapsed<0||elapsed>temperature_budget_us) {temp_failed_=true;stop_temperature();return {};}
    if (!read || !std::isfinite(celsius) || celsius< -10.f || celsius>80.f) return {};
    return static_cast<int>(celsius*10.f+(celsius>=0.f ? 0.5f : -0.5f));
}

void DiagnosticTelemetry::stop_temperature() noexcept {
    if (!temperature_ || temp_stop_attempted_) return;
    temp_stop_attempted_=true;
    if (temp_enabled_) {
        if (temperature_sensor_disable(temperature_)!=ESP_OK) {temp_failed_=true;return;}
        temp_enabled_=false;
    }
    if (temperature_sensor_uninstall(temperature_)!=ESP_OK) {temp_failed_=true;return;}
    temperature_=nullptr;temp_stop_attempted_=false;
}

void DiagnosticTelemetry::stop() noexcept {
    stop_temperature();
    if (usb_owned_ && !usb_stop_attempted_) {
        usb_stop_attempted_=true;
        // Do not wait for a disconnected or stalled USB host. Discard queued bytes.
        if (usb_serial_jtag_driver_uninstall()==ESP_OK) {usb_owned_=false;usb_stop_attempted_=false;}
        else usb_failed_=true;
    }
}

void DiagnosticTelemetry::sample_tasks(bsm1::Sample &sample) noexcept {
    if(slow_snapshot_ || uxTaskGetNumberOfTasks()>snapshot_cap) return;
    static std::array<TaskStatus_t,snapshot_cap> snapshot{};
    // The SDK copies a snapshot while holding scheduler internals; no names,
    // pointers or TCBs are dereferenced by us after this call returns.
    const auto start=esp_timer_get_time();
    const auto count=uxTaskGetSystemState(snapshot.data(),snapshot.size(),nullptr);
    const auto elapsed=esp_timer_get_time()-start;
    if(elapsed<0||elapsed>snapshot_budget_us) slow_snapshot_=true;
    if(count && count<=snapshot_cap && !slow_snapshot_) {
        const auto current=xTaskGetCurrentTaskHandle();
        bool omitted=false, main_seen=false;
        // Prefer app_main even if the bounded export cannot include all tasks.
        for (unsigned pass=0;pass<2;++pass) {
            for (std::size_t i=0;i<count;++i) {
                const auto &item=snapshot[i]; const bool main=item.xHandle==current;
                if(main!=(pass==0)) continue;
                const auto id=static_cast<std::uint32_t>(item.xTaskNumber);
                bool duplicate=false;
                for(std::size_t j=0;j<sample.count;++j) if(sample.tasks[j].id==id) duplicate=true;
                if(!id||duplicate||sample.count==bsm1::max_tasks||(main&&main_seen)) {omitted=true;continue;}
                sample.tasks[sample.count++]={id,main?bsm1::TaskName::app_main:bsm1::TaskName::generic,
                    static_cast<std::uint32_t>(item.usStackHighWaterMark)};
                if(main) main_seen=true;
            }
        }
        sample.complete=!omitted && main_seen && sample.count==count;
    }
    // Do not retain SDK pointers beyond the snapshot projection.
    snapshot.fill(TaskStatus_t{});
}

void DiagnosticTelemetry::poll(bool eligible,std::uint64_t now,bsm1::Radio wifi,bsm1::Radio ble,
                               std::optional<std::uint32_t> battery) noexcept {
    if(!eligible) {stop();return;}
    if (!cadence_.due(true,now)) return;
    if (!usb_serial_jtag_is_connected()) {stop();return;}
    if (!start_usb() || usb_serial_jtag_wait_tx_done(0)!=ESP_OK) return;
    bsm1::Sample sample{};
    sample.ms=now; sample.wifi=wifi; sample.ble=ble; sample.battery=battery;
    sample.reset=reset_cause();
    sample.temperature=sample_temperature();
    sample_tasks(sample);
    // Heap observations include the bounded diagnostic driver's allocations.
    multi_heap_info_t memory{};
    if (!heap_caps_get_total_size(caps)) return;
    heap_caps_get_info(&memory,caps);
    constexpr auto maximum=std::numeric_limits<std::uint32_t>::max();
    if(memory.total_free_bytes>maximum||memory.minimum_free_bytes>maximum) return;
    sample.heap=static_cast<std::uint32_t>(memory.total_free_bytes); sample.heap_min=static_cast<std::uint32_t>(memory.minimum_free_bytes);
    const auto bytes=bsm1::format(sample,line_); if(!bytes) return;
    // SDK v5.5.7 write is all-or-zero with ticks_to_wait=0. No flush, retries
    // or catch-up burst, and no application input from USB RX.
    (void)usb_serial_jtag_write_bytes(line_.data(),bytes,0);
}
} // namespace basalt::device
