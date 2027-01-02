#include "diagnostic_telemetry.hpp"
#include "driver/usb_serial_jtag.h"
#include "esp_heap_caps.h"
#include "freertos/task.h"
#include <iostream>
#include <string>
using namespace basalt::device;
using namespace basalt::device::bsm1;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " << #x << '\n';return 1;} } while(false)
static bool connected=false,installed=false,ready=true,enabled=false,temp_fail=false,foreign=false,temp_slow=false;
static unsigned installs=0,stops=0,enables=0,disables=0,reads=0,uninstalls=0,writes=0,snapshots=0,wrong_wait=0;
static unsigned tasks=2; static bool slow=false; static std::int64_t us=0; static std::string wire;
esp_reset_reason_t esp_reset_reason(){return ESP_RST_TASK_WDT;}
std::int64_t esp_timer_get_time(){return us;}
std::size_t heap_caps_get_free_size(unsigned){return 128000;}
std::size_t heap_caps_get_largest_free_block(unsigned){return 64000;}
std::size_t heap_caps_get_total_size(unsigned){return 200000;}
void heap_caps_get_info(multi_heap_info_t *m,unsigned){*m={128000,100000};}
UBaseType_t uxTaskGetNumberOfTasks(){return tasks;}
TaskHandle_t xTaskGetCurrentTaskHandle(){return reinterpret_cast<void*>(1);}
UBaseType_t uxTaskGetSystemState(TaskStatus_t *out,UBaseType_t cap,void*){
    ++snapshots;if(tasks>cap)return 0;
    for(unsigned i=0;i<tasks;++i) out[i]={reinterpret_cast<void*>(static_cast<std::uintptr_t>(i+1)),reinterpret_cast<const char*>(1),i+1,4096};
    if(slow) us+=25000;
    return tasks;
}
bool usb_serial_jtag_is_connected(){return connected;}
bool usb_serial_jtag_is_driver_installed(){return installed||foreign;}
int usb_serial_jtag_driver_install(usb_serial_jtag_driver_config_t *c){++installs;if(c->tx_buffer_size<1024||c->rx_buffer_size>128)return ESP_FAIL;installed=true;return ESP_OK;}
int usb_serial_jtag_driver_uninstall(){++stops;installed=false;return ESP_OK;}
int usb_serial_jtag_wait_tx_done(unsigned ticks){if(ticks)++wrong_wait;return ready?ESP_OK:ESP_FAIL;}
int usb_serial_jtag_write_bytes(const void *p,std::size_t n,unsigned ticks){if(ticks)++wrong_wait;++writes;wire.assign(static_cast<const char*>(p),n);return static_cast<int>(n);}
int temperature_sensor_install(const temperature_sensor_config_t *c,temperature_sensor_handle_t *h){if(c->range_min!=-10||c->range_max!=80)return ESP_FAIL;*h=reinterpret_cast<void*>(1);return ESP_OK;}
int temperature_sensor_enable(temperature_sensor_handle_t){++enables;enabled=true;return ESP_OK;}
int temperature_sensor_get_celsius(temperature_sensor_handle_t,float *out){++reads;if(temp_slow)us+=60000;*out=42.1f;return enabled&&!temp_fail?ESP_OK:ESP_FAIL;}
int temperature_sensor_disable(temperature_sensor_handle_t){++disables;enabled=false;return ESP_OK;}
int temperature_sensor_uninstall(temperature_sensor_handle_t){++uninstalls;return !enabled?ESP_OK:ESP_FAIL;}

int main(){
    DiagnosticTelemetry telemetry;
    auto tick=[&](bool eligible,std::uint64_t t){telemetry.poll(eligible,t,Radio::idle,Radio::idle,3980);};
    tick(false,0); tick(true,0); CHECK(installs==0&&reads==0&&writes==0);
    connected=true;tick(false,2000);CHECK(installs==0);
    tick(true,2000);CHECK(installs==1&&reads==1&&writes==1&&snapshots==1&&!enabled&&disables==1&&enables==1);
    CHECK(wire.find("\"tempDeciC\":421")!=std::string::npos && wire.find("\"task-2\"")!=std::string::npos && wire.find("\"tasksComplete\":true")!=std::string::npos);
    CHECK(wire.find("\"reset\":\"task_wdt\"")!=std::string::npos);
    tick(true,2001);CHECK(writes==1);
    ready=false;tick(true,4000);CHECK(writes==1&&reads==1&&snapshots==1);
    ready=true;tasks=10;tick(true,6000);CHECK(writes==2&&wire.find("\"tasksComplete\":false")!=std::string::npos&&wire.find("task-9")==std::string::npos);
    tasks=33;tick(true,8000);CHECK(writes==3&&snapshots==2&&wire.find("\"tasks\":[]")!=std::string::npos);
    tasks=2;slow=true;temp_fail=true;tick(true,10000);CHECK(writes==4&&snapshots==3&&wire.find("\"tempDeciC\":null")!=std::string::npos&&wire.find("\"tasks\":[]")!=std::string::npos);
    slow=false;temp_fail=false;temp_slow=true;tick(true,12000);CHECK(snapshots==3&&writes==5&&wire.find("\"tempDeciC\":null")!=std::string::npos); // stop expensive introspection and sensor
    tick(false,12001);CHECK(stops==1&&uninstalls==1&&!installed&&telemetry.quiescent());
    tick(false,16000);CHECK(writes==5&&installs==1);
    foreign=true;tick(true,16000);CHECK(installs==1&&writes==5&&wrong_wait==0);
    return 0;
}
