#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

using esp_err_t = int;
constexpr int ESP_OK=0, ESP_ERR_INVALID_STATE=1, ESP_ERR_WIFI_NOT_INIT=2;
using wifi_mode_t=int;
constexpr int WIFI_MODE_STA=1, WIFI_STORAGE_RAM=1, WIFI_IF_STA=1;
enum wifi_auth_mode_t { WIFI_AUTH_OPEN, WIFI_AUTH_WEP, WIFI_AUTH_WPA_PSK, WIFI_AUTH_WPA2_PSK,
    WIFI_AUTH_WPA_WPA2_PSK, WIFI_AUTH_WPA3_PSK, WIFI_AUTH_WPA2_WPA3_PSK, WIFI_AUTH_OWE,
    WIFI_AUTH_WPA2_ENTERPRISE, WIFI_AUTH_WPA3_ENTERPRISE, WIFI_AUTH_WPA2_WPA3_ENTERPRISE,
    WIFI_AUTH_WPA3_ENT_192, WIFI_AUTH_WPA_ENTERPRISE };
struct wifi_ap_record_t { std::uint8_t bssid[6]{}, ssid[33]{}; int primary=1, rssi=-50; wifi_auth_mode_t authmode=WIFI_AUTH_OPEN; };
struct wifi_init_config_t { int nvs_enable=1; };
#define WIFI_INIT_CONFIG_DEFAULT() wifi_init_config_t{}
struct wifi_config_t { struct { std::uint8_t ssid[32]{}, bssid[6]{}, channel{}, password[64]{};
    bool bssid_set{}, owe_enabled{}; struct { bool capable{}, required{}; } pmf_cfg;
    struct { wifi_auth_mode_t authmode{}; } threshold;
    int sae_pwe_h2e{}, transition_disable{}, failure_retry_cnt{}; } sta; };
constexpr int WPA3_SAE_PWE_BOTH=1, WIFI_PKT_MGMT=1, WIFI_PROMIS_FILTER_MASK_MGMT=1, WIFI_SCAN_TYPE_PASSIVE=1;
using wifi_promiscuous_pkt_type_t=int;
struct wifi_promiscuous_pkt_t { struct { std::uint16_t sig_len{}; int channel{}; } rx_ctrl; std::uint8_t payload[2304]{}; };
struct wifi_promiscuous_filter_t { int filter_mask{}; };
using wifi_promiscuous_cb_t=void(*)(void *, wifi_promiscuous_pkt_type_t);
struct wifi_scan_config_t { std::uint8_t *bssid=nullptr; std::uint8_t channel{}; int scan_type{};
    struct { int passive{}; } scan_time; bool show_hidden{}; };
struct esp_netif_t {};
struct esp_netif_config_t {};
#define ESP_NETIF_DEFAULT_WIFI_STA() esp_netif_config_t{}
struct esp_netif_ip_info_t { struct { std::uint32_t addr{}; } ip; };
using esp_event_handler_instance_t=void*;
using esp_event_base_t=const char*;
using esp_event_handler_t=void(*)(void*,esp_event_base_t,std::int32_t,void*);
constexpr const char *WIFI_EVENT="WIFI";
constexpr int WIFI_EVENT_STA_DISCONNECTED=1;
constexpr int MALLOC_CAP_INTERNAL=1, MALLOC_CAP_8BIT=2;
constexpr int tskIDLE_PRIORITY=0, pdPASS=1, portMUX_INITIALIZER_UNLOCKED=0;
using portMUX_TYPE=int;
inline void portENTER_CRITICAL(portMUX_TYPE *) {}
inline void portEXIT_CRITICAL(portMUX_TYPE *) {}
inline std::size_t heap_caps_get_free_size(int) { return 200*1024; }
inline std::size_t heap_caps_get_largest_free_block(int) { return 100*1024; }
esp_err_t esp_event_loop_create_default();
esp_err_t esp_event_loop_delete_default();
esp_err_t esp_wifi_get_mode(wifi_mode_t *);
esp_err_t esp_wifi_init(wifi_init_config_t *);
esp_err_t esp_wifi_set_mode(wifi_mode_t);
esp_err_t esp_wifi_start();
esp_err_t esp_wifi_stop();
esp_err_t esp_wifi_deinit();
esp_err_t esp_wifi_set_promiscuous(bool);
esp_err_t esp_wifi_set_promiscuous_rx_cb(wifi_promiscuous_cb_t);
esp_err_t esp_wifi_set_promiscuous_filter(const wifi_promiscuous_filter_t *);
esp_err_t esp_wifi_scan_start(wifi_scan_config_t *,bool);
esp_err_t esp_wifi_scan_get_ap_records(std::uint16_t *,wifi_ap_record_t *);
esp_err_t esp_wifi_clear_ap_list();
esp_err_t esp_wifi_set_storage(int);
esp_err_t esp_wifi_set_config(int,wifi_config_t *);
esp_err_t esp_wifi_connect();
esp_err_t esp_wifi_disconnect();
esp_err_t esp_wifi_sta_get_ap_info(wifi_ap_record_t *);
esp_err_t esp_netif_init();
esp_netif_t *esp_netif_new(esp_netif_config_t *);
void esp_netif_destroy(esp_netif_t *);
esp_err_t esp_netif_attach_wifi_station(esp_netif_t *);
esp_err_t esp_wifi_set_default_wifi_sta_handlers();
esp_err_t esp_wifi_clear_default_wifi_driver_and_handlers(esp_netif_t *);
bool esp_netif_is_netif_up(esp_netif_t *);
esp_err_t esp_netif_get_ip_info(esp_netif_t *,esp_netif_ip_info_t *);
esp_err_t esp_event_handler_instance_register(esp_event_base_t,int,esp_event_handler_t,void *,esp_event_handler_instance_t *);
esp_err_t esp_event_handler_instance_unregister(esp_event_base_t,int,esp_event_handler_instance_t);
int xTaskCreate(void (*)(void *),const char *,int,void *,int,void *);
void vTaskDelete(void *);
