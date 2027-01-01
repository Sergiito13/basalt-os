#include "wifi_survey.hpp"
#include "ble_survey.hpp"

#include "esp_event.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "esp_netif.h"
#include "esp_netif_defaults.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>

namespace basalt::device {
namespace {
constexpr std::size_t header = 24, fcs = 4;
constexpr std::size_t limit = WifiScan::limit;

WifiAuth security(wifi_auth_mode_t mode) noexcept {
    switch (mode) {
    case WIFI_AUTH_OPEN: return WifiAuth::open;
    case WIFI_AUTH_WEP: return WifiAuth::wep;
    case WIFI_AUTH_WPA_PSK: return WifiAuth::wpa;
    case WIFI_AUTH_WPA2_PSK: return WifiAuth::wpa2;
    case WIFI_AUTH_WPA_WPA2_PSK: return WifiAuth::mixed12;
    case WIFI_AUTH_WPA3_PSK: return WifiAuth::wpa3;
    case WIFI_AUTH_WPA2_WPA3_PSK: return WifiAuth::mixed23;
    case WIFI_AUTH_OWE: return WifiAuth::owe;
    case WIFI_AUTH_WPA2_ENTERPRISE:
    case WIFI_AUTH_WPA3_ENTERPRISE:
    case WIFI_AUTH_WPA2_WPA3_ENTERPRISE:
    case WIFI_AUTH_WPA3_ENT_192:
    case WIFI_AUTH_WPA_ENTERPRISE: return WifiAuth::enterprise;
    default: return WifiAuth::unknown;
    }
}

class BoardSurvey final : public WifiSurvey {
public:
    bool start(int channel, const WifiAccessPoint::Address *bssid) noexcept override {
        if (board_ble_fault() && state_.load(std::memory_order_acquire) == State::idle) {
            state_.store(State::failed, std::memory_order_release);
            return true;
        }
        if (board_ble_busy() || link_radio_ || state_.load(std::memory_order_acquire) != State::idle) return false;
        if (link_disabled_) { state_.store(State::failed, std::memory_order_release); return true; }
        channel_ = channel;
        targeted_ = bssid != nullptr;
        if (bssid) target_ = *bssid;
        state_.store(State::running, std::memory_order_release);
        if (xTaskCreate(worker, "wifi-survey", 4096, this, tskIDLE_PRIORITY + 1, nullptr) != pdPASS)
            state_.store(State::failed, std::memory_order_release);
        return true;
    }

    Result poll(WifiScan &scan) noexcept override {
        const auto state = state_.load(std::memory_order_acquire);
        if (state == State::running || state == State::discarded) return Result::pending;
        if (state == State::complete) scan = result_;
        state_.store(State::idle, std::memory_order_release);
        return state == State::complete ? Result::ready : Result::error;
    }

    void cancel() noexcept override {
        auto state = state_.load(std::memory_order_acquire);
        while (state != State::idle && state != State::discarded) {
            const auto next = state == State::running ? State::discarded : State::idle;
            if (state_.compare_exchange_weak(state, next, std::memory_order_acq_rel)) return;
        }
    }

    bool busy() const noexcept {
        if (link_radio_ || link_disabled_) return true;
        const auto state = state_.load(std::memory_order_acquire);
        return state == State::running || state == State::discarded;
    }

    bool connection_available() const noexcept override { return !link_disabled_ && !board_ble_busy(); }

    bool connect(const WifiAccessPoint &point, std::string_view key) noexcept override {
        const bool manual = point.channel == 0 && point.bssid == WifiAccessPoint::Address{};
        if (board_ble_busy() || link_radio_ || link_disabled_ || state_.load(std::memory_order_acquire) != State::idle ||
            !point.connectable_name || !point.name[0] || !wifi_phase_a_auth(point.auth) ||
            (!manual && (point.channel < 1 || point.channel > 13 || point.bssid == WifiAccessPoint::Address{})) ||
            (wifi_requires_password(point.auth) ? key.size() < 8 || key.size() > 63 : !key.empty())) return false;
        const auto end = std::find(point.name.begin(), point.name.end(), '\0');
        if (end == point.name.end()) return false;
        if (!std::all_of(point.name.begin(), end, [](unsigned char ch) { return ch >= 32 && ch <= 126; }) ||
            !std::all_of(key.begin(), key.end(), [](unsigned char ch) { return ch >= 32 && ch <= 126; })) return false;
        wifi_mode_t existing{};
        if (esp_wifi_get_mode(&existing) != ESP_ERR_WIFI_NOT_INIT) return false; // never take another owner's radio
        // Conservative admission guard, not a measured runtime requirement.
        constexpr auto caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
        if (heap_caps_get_free_size(caps) < 96 * 1024 || heap_caps_get_largest_free_block(caps) < 24 * 1024) return false;
        const auto init_net = esp_netif_init();
        if (init_net != ESP_OK) return false; // v5.5.4 netif initializer can be called repeatedly
        const auto loop = esp_event_loop_create_default();
        if (loop != ESP_OK && loop != ESP_ERR_INVALID_STATE) return false;
        link_loop_ = loop == ESP_OK;
        wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
        init.nvs_enable = 0;
        if (esp_wifi_init(&init) != ESP_OK) return link_failure();
        link_radio_ = true;
        if (esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK ||
            esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK) return link_failure();
        // Unlike the convenience constructor, check each result instead of
        // asserting and resetting under constrained device memory.
        esp_netif_config_t netif_cfg = ESP_NETIF_DEFAULT_WIFI_STA();
        netif_ = esp_netif_new(&netif_cfg);
        if (!netif_) return link_failure();
        link_attached_ = true; // SDK registers netif before attempting attach.
        if (esp_netif_attach_wifi_station(netif_) != ESP_OK) return link_failure();
        if (esp_wifi_set_default_wifi_sta_handlers() != ESP_OK) return link_failure();
        disconnected_.store(false, std::memory_order_release);
        if (esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED,
                link_event, this, &link_handler_) != ESP_OK) return link_failure();
        wifi_config_t cfg{};
        std::memcpy(cfg.sta.ssid, point.name.data(), static_cast<std::size_t>(end - point.name.begin()));
        cfg.sta.bssid_set = !manual;
        if (!manual) std::copy(point.bssid.begin(), point.bssid.end(), cfg.sta.bssid);
        cfg.sta.channel = static_cast<std::uint8_t>(point.channel);
        cfg.sta.pmf_cfg.capable = true;
        switch (point.auth) {
        case WifiAuth::open:
            cfg.sta.threshold.authmode = WIFI_AUTH_OPEN;
            break;
        case WifiAuth::owe:
            cfg.sta.threshold.authmode = WIFI_AUTH_OWE;
            cfg.sta.owe_enabled = true;
            cfg.sta.pmf_cfg.required = true;
            break;
        case WifiAuth::wpa2:
        case WifiAuth::mixed12:
            cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
            break;
        case WifiAuth::wpa3:
        case WifiAuth::mixed23:
            cfg.sta.threshold.authmode = WIFI_AUTH_WPA3_PSK;
            cfg.sta.pmf_cfg.required = true;
            cfg.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
            cfg.sta.transition_disable = 1;
            break;
        default: return link_failure(); // rejected above; never fall back to Open.
        }
        if (!key.empty()) std::memcpy(cfg.sta.password, key.data(), key.size());
        cfg.sta.failure_retry_cnt = 0;
        const auto configured = esp_wifi_set_config(WIFI_IF_STA, &cfg);
        // Explicit wipe of our stack copy even when the API fails.
        volatile unsigned char *secret = reinterpret_cast<volatile unsigned char *>(&cfg);
        for (std::size_t i = 0; i < sizeof cfg; ++i) secret[i] = 0;
        if (configured != ESP_OK || esp_wifi_start() != ESP_OK) return link_failure();
        link_started_ = true;
        link_target_ = point.bssid;
        link_name_ = point.name;
        link_channel_ = point.channel;
        link_auth_ = point.auth;
        // Exactly one explicit connect. No retry or application active scan.
        // The driver may perform its own AP search as part of association.
        if (esp_wifi_connect() != ESP_OK) return link_failure();
        return true;
    }

    LinkResult poll_link(IPv4 &out) noexcept override {
        if (!link_started_ || disconnected_.load(std::memory_order_acquire))
            return linked_ ? LinkResult::lost : LinkResult::error;
        wifi_ap_record_t ap{};
        if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK) return linked_ ? LinkResult::lost : LinkResult::pending;
        if ((!link_channel_ ? false : !std::equal(link_target_.begin(), link_target_.end(), ap.bssid) || ap.primary != link_channel_) ||
            std::strncmp(link_name_.data(), reinterpret_cast<const char *>(ap.ssid), link_name_.size()) != 0 ||
            !wifi_auth_matches(link_auth_, security(ap.authmode))) return LinkResult::error;
        esp_netif_ip_info_t info{};
        if (!esp_netif_is_netif_up(netif_) || esp_netif_get_ip_info(netif_, &info) != ESP_OK || !info.ip.addr)
            return linked_ ? LinkResult::lost : LinkResult::pending;
        // ESP-NETIF IPv4 is stored in network byte order.
        std::memcpy(out.data(), &info.ip.addr, out.size());
        linked_ = true;
        return LinkResult::connected;
    }

    bool disconnect() noexcept override {
        if (link_handler_) {
            if (esp_event_handler_instance_unregister(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, link_handler_) != ESP_OK) link_disabled_ = true;
            link_handler_ = nullptr;
        }
        if (link_started_) {
            esp_wifi_disconnect();
            if (esp_wifi_stop() != ESP_OK) link_disabled_ = true;
        }
        if (netif_) {
            if (link_attached_ && esp_wifi_clear_default_wifi_driver_and_handlers(netif_) != ESP_OK) link_disabled_ = true;
            esp_netif_destroy(netif_);
            netif_ = nullptr;
        }
        if (link_radio_ && esp_wifi_deinit() != ESP_OK) link_disabled_ = true;
        if (link_loop_ && esp_event_loop_delete_default() != ESP_OK) link_disabled_ = true;
        link_radio_ = link_started_ = link_attached_ = link_loop_ = linked_ = false;
        disconnected_.store(false, std::memory_order_release);
        link_target_ = {};
        link_name_ = {};
        link_channel_ = 0;
        link_auth_ = WifiAuth::unknown;
        return !link_disabled_;
    }

    static BoardSurvey &instance() noexcept {
        static BoardSurvey survey;
        return survey;
    }
private:
    enum class State { idle, running, complete, failed, discarded };
    esp_netif_t *netif_ = nullptr;
    esp_event_handler_instance_t link_handler_ = nullptr;
    std::atomic<bool> disconnected_{false};
    WifiAccessPoint::Address link_target_{};
    std::array<char, 33> link_name_{};
    int link_channel_ = 0;
    WifiAuth link_auth_ = WifiAuth::unknown;
    bool link_radio_ = false, link_started_ = false, link_attached_ = false;
    bool link_loop_ = false, linked_ = false, link_disabled_ = false;
    bool link_failure() noexcept { disconnect(); return false; }
    static void link_event(void *context, esp_event_base_t, std::int32_t, void *) noexcept {
        static_cast<BoardSurvey *>(context)->disconnected_.store(true, std::memory_order_release);
    }
    struct Load {
        WifiAccessPoint::Address bssid{};
        int busy = -1;
        int channel = 0;
    };
    std::atomic<State> state_{State::idle};
    portMUX_TYPE loads_lock_ = portMUX_INITIALIZER_UNLOCKED;
    std::array<Load, limit> loads_{};
    std::size_t load_count_ = 0;
    bool listen_ = false;
    int channel_ = 0;
    bool targeted_ = false;
    WifiAccessPoint::Address target_{};
    WifiScan result_{};
    std::array<wifi_ap_record_t, limit> records_{};

    static void worker(void *context) noexcept {
        auto &self = *static_cast<BoardSurvey *>(context);
        const auto ok = self.scan();
        auto expected = State::running;
        if (!self.state_.compare_exchange_strong(expected, ok ? State::complete : State::failed,
                                                 std::memory_order_acq_rel))
            self.state_.store(State::idle, std::memory_order_release);
        vTaskDelete(nullptr);
    }

    static void beacon(void *buffer, wifi_promiscuous_pkt_type_t type) noexcept {
        if (type != WIFI_PKT_MGMT || !buffer) return;
        const auto &packet = *static_cast<const wifi_promiscuous_pkt_t *>(buffer);
        const auto length = packet.rx_ctrl.sig_len; // ESP-IDF counts the FCS.
        const auto *frame = packet.payload;
        if (length < header + fcs + 12 || length > 2304 || frame[0] != 0x80) return;
        const auto busy = advertised_wifi_occupancy(frame + header, length - header - fcs);
        const int channel = packet.rx_ctrl.channel;
        if (busy < 0 || channel < 1 || channel > 13) return;
        WifiAccessPoint::Address bssid;
        std::copy_n(frame + 16, bssid.size(), bssid.begin());
        auto &self = instance();
        portENTER_CRITICAL(&self.loads_lock_);
        if (self.listen_) {
            auto n = std::size_t{0};
            for (; n < self.load_count_; ++n)
                if (self.loads_[n].bssid == bssid && self.loads_[n].channel == channel) break;
            if (n < limit) {
                self.loads_[n] = {bssid, busy, channel};
                if (n == self.load_count_) ++self.load_count_;
            }
        }
        portEXIT_CRITICAL(&self.loads_lock_);
    }

    bool scan() noexcept {
        // Credentials are never loaded or written. No connect API, IP stack or
        // transmit/probe path is used by this provider.
        // Do not reconfigure a radio already owned by another feature.
        wifi_mode_t existing{};
        if (esp_wifi_get_mode(&existing) == ESP_OK) return false;
        const auto event = esp_event_loop_create_default();
        if (event != ESP_OK && event != ESP_ERR_INVALID_STATE) return false;
        struct EventLoop {
            bool owned;
            ~EventLoop() { if (owned) esp_event_loop_delete_default(); }
        } loop{event == ESP_OK};
        wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
        init.nvs_enable = 0;
        if (esp_wifi_init(&init) != ESP_OK) return false;
        struct Radio {
            bool started = false, observe = false;
            ~Radio() {
                if (observe) {
                    esp_wifi_set_promiscuous(false);
                    esp_wifi_set_promiscuous_rx_cb(nullptr);
                }
                if (started) esp_wifi_stop();
                esp_wifi_deinit();
            }
        } radio;
        if (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK || esp_wifi_start() != ESP_OK) return false;
        radio.started = true;
        if (state_.load(std::memory_order_acquire) == State::discarded) return false;
        if (channel_ == 0) {
            // Optional advertised channel load. Only inspect the beacon's public
            // BSS Load element. Do not retain frames, traffic or station data.
            const wifi_promiscuous_filter_t filter{WIFI_PROMIS_FILTER_MASK_MGMT};
            if (esp_wifi_set_promiscuous_filter(&filter) == ESP_OK &&
                esp_wifi_set_promiscuous_rx_cb(beacon) == ESP_OK) {
                portENTER_CRITICAL(&loads_lock_);
                load_count_ = 0;
                listen_ = true;
                portEXIT_CRITICAL(&loads_lock_);
                radio.observe = true;
                esp_wifi_set_promiscuous(true);
            }
        }
        wifi_scan_config_t cfg{};
        cfg.bssid = targeted_ ? target_.data() : nullptr;
        cfg.channel = static_cast<std::uint8_t>(channel_);
        cfg.scan_type = WIFI_SCAN_TYPE_PASSIVE;
        cfg.scan_time.passive = 180;
        cfg.show_hidden = false;
        const auto status = esp_wifi_scan_start(&cfg, true);
        if (radio.observe) esp_wifi_set_promiscuous(false);
        portENTER_CRITICAL(&loads_lock_);
        listen_ = false;
        portEXIT_CRITICAL(&loads_lock_);
        if (status != ESP_OK) {
            esp_wifi_clear_ap_list();
            load_count_ = 0;
            return false;
        }

        auto count = static_cast<std::uint16_t>(records_.size());
        if (esp_wifi_scan_get_ap_records(&count, records_.data()) != ESP_OK) {
            esp_wifi_clear_ap_list();
            load_count_ = 0;
            return false;
        }
        result_.count = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const auto &record = records_[i];
            if (record.primary < 1 || record.primary > 13) continue;
            auto &out = result_.points[result_.count++];
            out = {};
            std::copy_n(record.bssid, out.bssid.size(), out.bssid.begin());
            std::memcpy(out.name.data(), record.ssid, out.name.size() - 1);
            out.rssi = record.rssi;
            out.channel = record.primary;
            out.auth = security(record.authmode);
            if (radio.observe) for (std::size_t j = 0; j < load_count_; ++j) {
                const auto &load = loads_[j];
                if (load.bssid == out.bssid && load.channel == out.channel) { out.busy = load.busy; break; }
            }
        }
        load_count_ = 0;
        return true;
    }
};
} // namespace
WifiSurvey &board_wifi_survey() noexcept { return BoardSurvey::instance(); }
bool board_wifi_busy() noexcept { return BoardSurvey::instance().busy(); }
} // namespace basalt::device
