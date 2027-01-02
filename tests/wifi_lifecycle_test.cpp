#include "wifi_survey.hpp"
#include "standby_policy.hpp"
#include "sdk.hpp"
#include <cstdio>
#include <string_view>

using namespace basalt;
using namespace basalt::device;
namespace {
enum class Step { none, promiscuous, callback, stop, deinit, event_loop, handler, netif };
Step failure=Step::none;
int remaining=0, attempts=0, invalid_order=0, worker_calls=0;
bool loop=false, radio=false, started=false, promiscuous=false, callback=false, handler=false, netif=false, attached=false;
bool scan_error=false, cancel_in_scan=false;
std::string_view acquisition{};
int stop_calls=0, init_calls=0, deinit_calls=0, loop_delete_calls=0;
void (*task)(void*)=nullptr;
void *argument=nullptr;
esp_netif_t station;
wifi_promiscuous_cb_t beacon_callback=nullptr;
esp_event_handler_t disconnected_callback=nullptr;
void *disconnected_context=nullptr;
wifi_ap_record_t connected_ap{};
bool dhcp_ready=false;
esp_err_t inject(Step step) {
    if (failure!=step) return ESP_OK;
    ++attempts;
    if (remaining==0) return ESP_OK;
    if (remaining>0) --remaining;
    return -1;
}
void run_worker() { auto fn=task; task=nullptr; ++worker_calls; fn(argument); }
bool released() { return !radio&&!started&&!promiscuous&&!callback&&!loop&&!handler&&!netif&&!attached; }
}
namespace basalt::device {
bool board_ble_busy() noexcept { return false; }
bool board_ble_fault() noexcept { return false; }
}
esp_err_t esp_event_loop_create_default(){if(loop)return ESP_ERR_INVALID_STATE;loop=true;return ESP_OK;}
esp_err_t esp_event_loop_delete_default(){++loop_delete_calls;if(radio||handler||netif)++invalid_order; if(inject(Step::event_loop)!=ESP_OK)return -1;loop=false;return ESP_OK;}
esp_err_t esp_wifi_get_mode(wifi_mode_t *){return acquisition=="unknown"?-1:radio?ESP_OK:ESP_ERR_WIFI_NOT_INIT;}
esp_err_t esp_wifi_init(wifi_init_config_t *c){++init_calls;if(radio||c->nvs_enable)++invalid_order;
    if(acquisition=="init-clean")return -1;
    radio=true;
    return acquisition=="init-partial"?-1:ESP_OK;
}
esp_err_t esp_wifi_set_mode(wifi_mode_t){return ESP_OK;}
esp_err_t esp_wifi_start(){if(acquisition=="start-clean")return -1;started=true;return acquisition=="start-partial"?-1:ESP_OK;}
esp_err_t esp_wifi_stop(){++stop_calls;if(promiscuous||callback)++invalid_order;if(inject(Step::stop)!=ESP_OK)return -1;started=false;return ESP_OK;}
esp_err_t esp_wifi_deinit(){++deinit_calls;if(started||netif||handler||callback||promiscuous)++invalid_order;if(inject(Step::deinit)!=ESP_OK)return -1;radio=false;return ESP_OK;}
esp_err_t esp_wifi_set_promiscuous(bool enable){if(!enable&&inject(Step::promiscuous)!=ESP_OK)return -1;promiscuous=enable;return ESP_OK;}
esp_err_t esp_wifi_set_promiscuous_rx_cb(wifi_promiscuous_cb_t cb){if(!cb&&inject(Step::callback)!=ESP_OK)return -1;callback=cb!=nullptr;beacon_callback=cb;return ESP_OK;}
esp_err_t esp_wifi_set_promiscuous_filter(const wifi_promiscuous_filter_t *){return ESP_OK;}
esp_err_t esp_wifi_scan_start(wifi_scan_config_t *,bool){
    if(cancel_in_scan) board_wifi_survey().cancel();
    if(beacon_callback && promiscuous){
        wifi_promiscuous_pkt_t packet{};
        packet.rx_ctrl.channel=1;
        packet.rx_ctrl.sig_len=47; // management header + fixed body + BSS Load + FCS
        packet.payload[0]=0x80;
        packet.payload[16]=1; // matches the synthetic AP record
        packet.payload[36]=11; packet.payload[37]=5; packet.payload[40]=184;
        beacon_callback(&packet,WIFI_PKT_MGMT);
    }
    return scan_error?-1:ESP_OK;
}
esp_err_t esp_wifi_scan_get_ap_records(std::uint16_t *n,wifi_ap_record_t *r){*n=1;*r={};r->ssid[0]='A';r->bssid[0]=1;return ESP_OK;}
esp_err_t esp_wifi_clear_ap_list(){return ESP_OK;}
esp_err_t esp_wifi_set_storage(int){return ESP_OK;}
esp_err_t esp_wifi_set_config(int,wifi_config_t *cfg){
    connected_ap={};
    std::memcpy(connected_ap.ssid,cfg->sta.ssid,sizeof cfg->sta.ssid);
    std::memcpy(connected_ap.bssid,cfg->sta.bssid,sizeof cfg->sta.bssid);
    connected_ap.authmode=cfg->sta.threshold.authmode;
    connected_ap.primary=cfg->sta.channel;
    return ESP_OK;
}
esp_err_t esp_wifi_connect(){return ESP_OK;}
esp_err_t esp_wifi_disconnect(){return ESP_OK;}
esp_err_t esp_wifi_sta_get_ap_info(wifi_ap_record_t *ap){*ap=connected_ap;return ESP_OK;}
esp_err_t esp_netif_init(){return ESP_OK;}
esp_netif_t *esp_netif_new(esp_netif_config_t *){netif=true;return &station;}
void esp_netif_destroy(esp_netif_t *){if(attached||handler||started)++invalid_order;netif=false;}
esp_err_t esp_netif_attach_wifi_station(esp_netif_t *){attached=true;return ESP_OK;}
esp_err_t esp_wifi_set_default_wifi_sta_handlers(){return ESP_OK;}
esp_err_t esp_wifi_clear_default_wifi_driver_and_handlers(esp_netif_t *){if(inject(Step::netif)!=ESP_OK)return -1;attached=false;return ESP_OK;}
bool esp_netif_is_netif_up(esp_netif_t *){return true;}
esp_err_t esp_netif_get_ip_info(esp_netif_t *,esp_netif_ip_info_t *info){info->ip.addr=dhcp_ready?1:0;return ESP_OK;}
esp_err_t esp_event_handler_instance_register(esp_event_base_t,int,esp_event_handler_t cb,void *arg,esp_event_handler_instance_t *p){handler=true;disconnected_callback=cb;disconnected_context=arg;*p=&station;return ESP_OK;}
esp_err_t esp_event_handler_instance_unregister(esp_event_base_t,int,esp_event_handler_instance_t){if(inject(Step::handler)!=ESP_OK)return -1;handler=false;disconnected_callback=nullptr;disconnected_context=nullptr;return ESP_OK;}
int xTaskCreate(void (*fn)(void *),const char *,int,void *arg,int,void *){if(task)++invalid_order;task=fn;argument=arg;return pdPASS;}
void vTaskDelete(void *){}
#define CHECK(x) do { if(!(x)){std::fprintf(stderr,"%d: %s\n",__LINE__,#x);return 1;} }while(false)
int main(int argc,char **argv) {
    CHECK(argc==4);
    const std::string_view mode=argv[1], stage=argv[2], outcome=argv[3];
    if(stage=="promiscuous")failure=Step::promiscuous;
    else if(stage=="callback")failure=Step::callback;
    else if(stage=="stop")failure=Step::stop;
    else if(stage=="deinit")failure=Step::deinit;
    else if(stage=="loop")failure=Step::event_loop;
    else if(stage=="handler")failure=Step::handler;
    else if(stage=="netif")failure=Step::netif;
    const bool permanent=outcome=="persistent";
    remaining=permanent?-1:outcome=="retry"?1:0;
    auto &survey=board_wifi_survey();
    WifiScan result{};
    WifiAccessPoint ap{};ap.name[0]='A';ap.auth=WifiAuth::open;
    if(mode=="scan-acq"||mode=="link-acq"){
        acquisition=stage;
        if(stage=="foreign") radio=loop=true;
        const bool uncertain=stage=="foreign"||stage=="unknown"||stage=="init-partial";
        if(mode=="scan-acq"){
            CHECK(survey.start(0,nullptr));
            run_worker();
            CHECK(survey.poll(result)==WifiSurvey::Result::error);
        }else CHECK(!survey.connect(ap,{}));
        CHECK(board_wifi_busy()==uncertain && survey.cleanup_fault()==uncertain);
        CHECK(invalid_order==0 && !result.count);
        if(stage=="foreign"||stage=="unknown") CHECK(!init_calls&&!stop_calls&&!deinit_calls&&!loop_delete_calls);
        else if(stage=="init-partial") CHECK(init_calls==1&&!stop_calls&&!deinit_calls&&!loop_delete_calls);
        else if(stage=="init-clean") CHECK(init_calls==1&&!stop_calls&&!deinit_calls&&loop_delete_calls==1&&released());
        else CHECK(init_calls==1&&stop_calls==1&&deinit_calls==1&&loop_delete_calls==1&&released());
        survey.cancel();
        CHECK(board_wifi_busy()==uncertain);
        return 0;
    }
    if(mode=="link-nominal"){
        using Link=WifiSurvey::LinkResult;
        ap.auth=WifiAuth::wpa2;
        ap.bssid[0]=1;
        ap.channel=6;
        CHECK(survey.connect(ap,"synthetic-key"));
        IPv4 ip{};
        CHECK(survey.poll_link(ip)==Link::pending && ip==IPv4{});
        dhcp_ready=true;
        CHECK(survey.poll_link(ip)==Link::connected && ip!=IPv4{});
        CHECK(disconnected_callback && disconnected_context);
        disconnected_callback(disconnected_context,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,nullptr);
        CHECK(survey.poll_link(ip)==Link::lost);
        CHECK(survey.disconnect() && !disconnected_callback && !disconnected_context);
    }else if(mode=="link"){
        CHECK(survey.connect(ap,{}));
        CHECK(board_wifi_busy());
        CHECK(survey.disconnect()!=permanent);
    }else{
        CHECK(survey.start(0,nullptr));
        CHECK(board_wifi_busy() && survey.poll(result)==WifiSurvey::Result::pending);
        if(mode=="cancel")cancel_in_scan=true;
        if(mode=="scan-error")scan_error=true;
        run_worker();
        CHECK(survey.poll(result)==(permanent||mode!="scan"?WifiSurvey::Result::error:WifiSurvey::Result::ready));
        if(permanent||mode!="scan")CHECK(result.count==0);
        else CHECK(result.count==1 && result.points[0].busy==72);
    }
    CHECK(board_wifi_busy()==permanent);
    CHECK(standby_delay_ms({true,true,true,true,!board_wifi_busy(),true,true,true})==(permanent?10u:25u));
    CHECK(invalid_order==0);
    if(failure!=Step::none)CHECK(attempts==2 || (!permanent && outcome!="retry" && attempts==1));
    if(permanent){
        CHECK(!released() && !survey.connection_available() && survey.cleanup_fault());
        const auto previous=attempts;
        survey.cancel(); // UI exit/lock must not erase the fault
        CHECK(board_wifi_busy());
        CHECK(survey.start(0,nullptr)); // explicit request reports error, not pending forever
        CHECK(survey.poll(result)==WifiSurvey::Result::error);
        CHECK(!task && attempts==previous && board_wifi_busy());
        CHECK(!survey.connect(ap,{}));
    }else{
        CHECK(released() && survey.connection_available() && !survey.cleanup_fault());
        // A recovered or clean release permits the next job.
        CHECK(survey.start(0,nullptr)); survey.cancel(); run_worker();
        CHECK(!board_wifi_busy() && released() && invalid_order==0);
    }
    std::printf("Wi-Fi lifecycle %s %s %s: attempts=%d workers=%d\n",argv[1],argv[2],argv[3],attempts,worker_calls);
}
