#include "wifi_station.hpp"
#include "basalt/wifi_profile.hpp"

#include <cstring>

#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "nvs_flash.h"
#include "mbedtls/platform_util.h"

namespace basalt::device {
namespace {
IPv4 ip_bytes(std::uint32_t raw) noexcept {
    IPv4 bytes{};
    std::memcpy(bytes.data(), &raw, bytes.size());
    return bytes;
}
} // namespace

esp_err_t WifiStation::start(std::string_view ssid, std::string_view passphrase) noexcept {
    wifi_config_t profile{};
    if (!valid_wifi_profile(ssid, passphrase)) return ESP_ERR_INVALID_ARG;
    if (netif_ || initialized_ || started_) return ESP_ERR_INVALID_STATE;

    auto err = nvs_flash_init();
    if (err != ESP_OK) return fail(err);
    err = esp_netif_init();
    if (err != ESP_OK) return fail(err);
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return fail(err);
    netif_ = esp_netif_create_default_wifi_sta();
    if (!netif_) return fail(ESP_ERR_NO_MEM);

    wifi_init_config_t setup = WIFI_INIT_CONFIG_DEFAULT();
    setup.nvs_enable = 0;
    err = esp_wifi_init(&setup);
    if (err != ESP_OK) return fail(err);
    initialized_ = true;

    err = esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, event, this, &link_);
    if (err != ESP_OK) return fail(err);
    err = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, event, this, &address_);
    if (err != ESP_OK) return fail(err);
    err = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_LOST_IP, event, this, &lost_);
    if (err != ESP_OK) return fail(err);
    err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (err != ESP_OK) return fail(err);
    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) return fail(err);

    ssid.copy(reinterpret_cast<char *>(profile.sta.ssid), ssid.size());
    passphrase.copy(reinterpret_cast<char *>(profile.sta.password), passphrase.size());
    profile.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    profile.sta.pmf_cfg.capable = true;
    err = esp_wifi_set_config(WIFI_IF_STA, &profile);
    mbedtls_platform_zeroize(&profile, sizeof(profile));
    if (err != ESP_OK) return fail(err);

    state_.store(WifiState::connecting);
    err = esp_wifi_start();
    if (err != ESP_OK) return fail(err);
    started_ = true;
    err = esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    if (err != ESP_OK) return fail(err);
    err = esp_wifi_connect();
    if (err != ESP_OK) return fail(err);
    return ESP_OK;
}

void WifiStation::stop() noexcept {
    state_.store(WifiState::off);
    if (lost_) {
        esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_LOST_IP, lost_);
        lost_ = nullptr;
    }
    if (address_) {
        esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, address_);
        address_ = nullptr;
    }
    if (link_) {
        esp_event_handler_instance_unregister(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, link_);
        link_ = nullptr;
    }
    if (started_) {
        esp_wifi_disconnect();
        esp_wifi_stop();
        started_ = false;
    }
    if (initialized_) {
        esp_wifi_deinit();
        initialized_ = false;
    }
    if (netif_) {
        esp_netif_destroy_default_wifi(netif_);
        netif_ = nullptr;
    }
}

esp_err_t WifiStation::fail(esp_err_t error) noexcept {
    stop();
    state_.store(WifiState::failed);
    return error;
}

void WifiStation::event(void *self, esp_event_base_t base, std::int32_t id, void *) noexcept {
    auto &station = *static_cast<WifiStation *>(self);
    auto current = station.state_.load();
    if (current == WifiState::off || current == WifiState::failed) return;
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP && current == WifiState::connecting)
        station.state_.compare_exchange_strong(current, WifiState::online);
    else if ((base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) ||
             (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP))
        station.state_.compare_exchange_strong(current, WifiState::disconnected);
}

bool WifiStation::ipv4(NetworkInfo &result) const noexcept {
    if (state() != WifiState::online || !netif_) return false;
    esp_netif_ip_info_t address{};
    if (esp_netif_get_ip_info(netif_, &address) != ESP_OK || !address.ip.addr) return false;
    result = {ip_bytes(address.ip.addr), ip_bytes(address.netmask.addr)};
    return true;
}
} // namespace basalt::device
