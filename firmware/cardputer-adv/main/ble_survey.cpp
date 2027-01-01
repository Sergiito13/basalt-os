#include "ble_survey.hpp"
#include "wifi_survey.hpp"

#include "esp_heap_caps.h"
#include "sdkconfig.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include <atomic>

namespace basalt::device {
namespace {
class BoardBle final : public BleSurvey {
public:
    static BoardBle &instance() noexcept {
        static BoardBle provider;
        return provider;
    }
    bool simulated() const noexcept override { return false; }
    bool fault() const noexcept { return state_.load() == State::fault; }
    bool busy() const noexcept {
        const auto s = state_.load();
        return s == State::running || s == State::discarded || s == State::fault;
    }
    bool start() noexcept override {
        if (fault()) return true; // poll reports restart-required instead of silently retrying
        // Never take over, interrupt or share an already-owned Wi-Fi radio.
        wifi_mode_t mode{};
        if (state_.load() != State::idle || board_wifi_busy() ||
            esp_wifi_get_mode(&mode) != ESP_ERR_WIFI_NOT_INIT) return false;
        constexpr auto caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
        if (heap_caps_get_free_size(caps) < 96 * 1024 ||
            heap_caps_get_largest_free_block(caps) < 24 * 1024) return false;
        portENTER_CRITICAL(&mutex_);
        result_.clear();
        state_.store(State::running);
        portEXIT_CRITICAL(&mutex_);
        if (xTaskCreate(worker, "ble-observer", 4096, this, tskIDLE_PRIORITY + 1, nullptr) != pdPASS)
            state_.store(State::failed);
        return true;
    }
    Result poll(BleScan &scan) noexcept override {
        portENTER_CRITICAL(&mutex_);
        const auto s = state_.load();
        if (s == State::running || s == State::discarded) {
            portEXIT_CRITICAL(&mutex_);
            return Result::pending;
        }
        if (s == State::ready) scan = result_;
        result_.clear();
        if (s != State::fault) state_.store(State::idle);
        portEXIT_CRITICAL(&mutex_);
        return s == State::ready ? Result::ready : s == State::fault ? Result::fault : Result::error;
    }
    void cancel() noexcept override {
        // The worker is the sole SDK lifecycle owner. Stop admitting data now,
        // erase its staging buffer, and let it cancel/disable the controller.
        portENTER_CRITICAL(&mutex_);
        const auto s = state_.load();
        if (s == State::running) state_.store(State::discarded);
        else if (s != State::discarded && s != State::fault) state_.store(State::idle);
        result_.clear();
        portEXIT_CRITICAL(&mutex_);
    }
private:
    enum class State { idle, running, discarded, ready, failed, fault };
    std::atomic<State> state_{State::idle};
    std::atomic<bool> synced_{false}, done_{false}, reset_{false}, host_exited_{false};
    portMUX_TYPE mutex_ = portMUX_INITIALIZER_UNLOCKED;
    BleScan result_{};
    bool collecting() const noexcept { return state_.load() == State::running; }
    static void synced() { instance().synced_.store(ble_hs_util_ensure_addr(0) == 0); }
    static void reset(int) { instance().reset_.store(true); }
    static void host(void *arg) {
        auto &self = *static_cast<BoardBle *>(arg);
        nimble_port_run();
        self.host_exited_.store(true);
        vTaskDelete(nullptr);
    }
    static int gap(ble_gap_event *event, void *arg) {
        auto &self = *static_cast<BoardBle *>(arg);
        if (event->type == BLE_GAP_EVENT_DISC_COMPLETE) {
            if (event->disc_complete.reason != 0) self.reset_.store(true);
            self.done_.store(true);
        }
        if (event->type != BLE_GAP_EVENT_DISC || !self.collecting()) return 0;
        const auto &disc = event->disc;
        // Passive observer never requests scan responses. Reject them even if
        // delivered unexpectedly, as well as non-legacy/oversized payloads.
        if (disc.event_type == BLE_HCI_ADV_RPT_EVTYPE_SCAN_RSP) return 0;
        BleAdvertisement report{};
        if (!parse_ble_advertisement(disc.data, disc.length_data, disc.rssi, report)) return 0;
        portENTER_CRITICAL(&self.mutex_);
        if (self.collecting()) self.result_.add(report);
        portEXIT_CRITICAL(&self.mutex_);
        return 0;
    }
    static void worker(void *arg) {
        auto &self = *static_cast<BoardBle *>(arg);
        self.run();
        vTaskDelete(nullptr);
    }
    void finish(bool success, bool cleanup_failed) noexcept {
        portENTER_CRITICAL(&mutex_);
        const bool keep = collecting() && success && !cleanup_failed;
        if (!keep) result_.clear();
        state_.store(cleanup_failed ? State::fault : keep ? State::ready :
                     collecting() ? State::failed : State::idle);
        portEXIT_CRITICAL(&mutex_);
    }
    void run() noexcept {
        if (!collecting()) { finish(false, false); return; }
        synced_ = done_ = reset_ = host_exited_ = false;
        if (nimble_port_init() != ESP_OK) { finish(false, true); return; }
        ble_hs_cfg.sync_cb = synced;
        ble_hs_cfg.reset_cb = reset;
        // No security store, GAP registration, GATT profiles or advertising.
        if (xTaskCreatePinnedToCore(host, "ble-host", CONFIG_BT_NIMBLE_HOST_TASK_STACK_SIZE,
                                    this, tskIDLE_PRIORITY + 2, nullptr,
                                    CONFIG_BT_NIMBLE_PINNED_TO_CORE) != pdPASS) {
            finish(false, nimble_port_deinit() != ESP_OK);
            return;
        }
        const auto start = xTaskGetTickCount();
        while (collecting() && !synced_ && !reset_ &&
               xTaskGetTickCount() - start < pdMS_TO_TICKS(2000))
            vTaskDelay(pdMS_TO_TICKS(10));
        bool started = false;
        if (collecting() && synced_ && !reset_) {
            std::uint8_t own_type{};
            ble_gap_disc_params params{};
            params.passive = 1; // no outgoing scan requests
            params.filter_duplicates = 1; // temporary controller filter, no addresses stored by BasaltOS
            if (ble_hs_id_infer_auto(0, &own_type) == 0 && collecting())
                started = ble_gap_disc(own_type, 5000, &params, gap, this) == 0;
        }
        const auto scan_start = xTaskGetTickCount();
        while (started && collecting() && !done_ && !reset_ &&
               xTaskGetTickCount() - scan_start < pdMS_TO_TICKS(6000))
            vTaskDelay(pdMS_TO_TICKS(10));
        const bool success = started && done_ && !reset_;
        if (started && !done_) (void)ble_gap_disc_cancel();
        // Always stop and deinitialize, including cancel/timeout/lock. If
        // teardown fails, block both radios until reboot rather than steal one.
        if (nimble_port_stop() != 0) { finish(false, true); return; }
        const auto stop = xTaskGetTickCount();
        while (!host_exited_ && xTaskGetTickCount() - stop < pdMS_TO_TICKS(1000))
            vTaskDelay(pdMS_TO_TICKS(10));
        if (!host_exited_) { finish(false, true); return; }
        finish(success, nimble_port_deinit() != ESP_OK);
    }
};
}
BleSurvey &board_ble_survey() noexcept { return BoardBle::instance(); }
bool board_ble_busy() noexcept { return BoardBle::instance().busy(); }
bool board_ble_fault() noexcept { return BoardBle::instance().fault(); }
}
