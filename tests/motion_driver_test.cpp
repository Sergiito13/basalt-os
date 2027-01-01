#include "motion_driver.hpp"
#include "bmi270_config.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <vector>

using namespace basalt;
using namespace basalt::device;
struct FakeBus {};
struct FakeChip { unsigned address=0; };
static FakeChip chip;
static bool added=false, fail_stop=false, fail_remove=false, bad_id=false, bad_init=false, ready=true, wrong=false;
static unsigned address=0x69, uploads=0, removal=0, power_off=0, powersave=0, writes=0, word=0, polls=0;
static std::int64_t clock_us=0;
static std::vector<std::uint8_t> blob;
std::int64_t esp_timer_get_time(){return clock_us;}
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t bus,const i2c_device_config_t *cfg,i2c_master_dev_handle_t *out){
    if (!bus||added||cfg->scl_speed_hz!=100000||cfg->dev_addr_length!=7) {wrong=true;return -1;}
    added=true;chip.address=cfg->device_address;*out=&chip;return ESP_OK;
}
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t c){
    if(!added||c!=&chip){wrong=true;return -1;}
    if(fail_remove)return -1;
    added=false;++removal;return ESP_OK;
}
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t c,const std::uint8_t *d,std::size_t n,int timeout){
    if(!added||c!=&chip||c->address!=address||bad_id||timeout!=20||n<2||n>33){wrong=true;return -1;}
    ++writes;
    if(d[0]==0x5b) word=d[1]+16*d[2];
    if(d[0]==0x5e){
        if(word*2!=blob.size()||uploads>=11){wrong=true;return -1;}
        blob.insert(blob.end(),d+1,d+n);++uploads;
    }
    if(d[0]==0x7d&&d[1]==0){++power_off;if(fail_stop)return -1;}
    if(d[0]==0x7c&&d[1]==1)++powersave;
    return ESP_OK;
}
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t c,const std::uint8_t *reg,std::size_t rn,std::uint8_t *out,std::size_t n,int timeout){
    if(!added||c!=&chip||rn!=1||timeout!=20){wrong=true;return -1;}
    if(c->address!=address)return -1;
    std::fill_n(out,n,0);
    if(*reg==0&&n==1){out[0]=bad_id?0xff:0x24;return ESP_OK;}
    if(*reg==0x21&&n==1){out[0]=bad_init?2:1;return ESP_OK;}
    if(*reg==0x03&&n==1){++polls;out[0]=ready?0xc0:0;return ESP_OK;}
    if(*reg==0x0c&&n==12){out[5]=0x20;out[7]=0x40;return ESP_OK;}
    wrong=true;return -1;
}
#define CHECK(x) do { if(!(x)){std::fprintf(stderr,"%d: %s\n",__LINE__,#x);return 1;} }while(false)
void clear(){blob.clear();uploads=power_off=powersave=writes=polls=0;bad_init=bad_id=fail_stop=fail_remove=false;ready=true;}
MotionRead until_sample(BoardMotion &driver,MotionSample &s) {
    for(int i=0;i<60;++i){clock_us+=25000;const auto state=driver.read(s);if(state!=MotionRead::pending)return state;}
    return MotionRead::pending;
}
int main(){
    FakeBus actual; i2c_master_bus_handle_t bus=&actual; BoardMotion sensor(bus); MotionSample sample{};
    // The production UI must distinguish the ADV provider from synthetic sources.
    SensorManager manager(sensor);
    CHECK(!manager.simulated() && sensor.detached() && sensor.quiescent() && sensor.read(sample)==MotionRead::failed);
    CHECK(sensor.begin() && !sensor.quiescent() && !added && !writes);
    CHECK(until_sample(sensor,sample)==MotionRead::sample && added && !wrong);
    CHECK(uploads==11&&blob.size()==sizeof bmi270_config&&std::equal(blob.begin(),blob.end(),bmi270_config));
    CHECK(sample.accel_mg[2]==1000&&sample.gyro_mdps[0]==250000);
    ready=false;CHECK(sensor.read(sample)==MotionRead::pending);
    CHECK(sensor.stop()&&!added&&power_off==1&&sensor.quiescent());
    clear(); address=0x68;
    CHECK(sensor.begin()&&until_sample(sensor,sample)==MotionRead::sample&&sensor.stop()&&!wrong);
    clear();bad_id=true;
    CHECK(sensor.begin()&&until_sample(sensor,sample)==MotionRead::unavailable&&!writes&&!added&&sensor.stop()&&!wrong);
    clear();bad_init=true;
    CHECK(sensor.begin()&&until_sample(sensor,sample)==MotionRead::failed&&sensor.stop()&&!added&&power_off==1&&!wrong);
    clear();
    CHECK(sensor.begin()&&until_sample(sensor,sample)==MotionRead::sample);
    fail_stop=true;CHECK(!sensor.stop()&&!added&&!wrong&&sensor.detached()&&!sensor.quiescent()&&powersave==1);
    CHECK(!sensor.begin()&&!sensor.stop()&&!added&&!wrong);
    fail_stop=false; CHECK(sensor.stop()&&!added&&!wrong&&sensor.quiescent());
    clear();CHECK(sensor.begin()&&until_sample(sensor,sample)==MotionRead::sample);
    const auto removed_before=removal; fail_remove=true;
    CHECK(!sensor.stop()&&!sensor.detached()&&!sensor.quiescent()&&added&&!sensor.begin()&&removal==removed_before);
    fail_remove=false; CHECK(sensor.stop()&&sensor.detached()&&!added&&!wrong&&removal==removed_before+1);
    clear();CHECK(sensor.begin()&&sensor.read(sample)==MotionRead::pending);CHECK(sensor.stop()&&!added&&!writes);
    bus=nullptr;CHECK(!sensor.begin()&&!added&&!wrong);
}
