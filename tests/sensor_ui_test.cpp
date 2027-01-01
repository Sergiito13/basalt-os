#include "basalt/session_ui.hpp"
#include "demo_motion.hpp"
#include <cstdio>
#include <fstream>
#include <array>
using namespace basalt;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"%d: %s\n",__LINE__,#x); return 1; } } while(false)
using K=LockKey; using S=LockScreen;
static std::uint64_t time_ms=0;
static std::uint64_t now() noexcept { return time_ms; }
static bool verify(const void *,std::u16string_view pin) noexcept {return pin==u"ok";}
struct Settings final : SettingsStore {
    Read read(Record &r) noexcept override { auto s=SettingsValues{}; s.quick_lock=true; r=encode(s);return Read::ready; }
    bool write(const Record &) noexcept override { return false; }
};
bool frame(const LockFlow &flow,const char *path=nullptr) {
    auto state=session_ui_state(flow);
    if (state.screen!=Screen::sensor_manager || state.sensors!=flow.sensors()) return false;
    state.menu_demo_status=true;
    std::array<std::uint16_t,screen_width+2> row{};
    std::ofstream out;
    if(path) out.open(path,std::ios::binary);
    for(int y=0;y<screen_height;++y) {
        row.fill(0x5a5a);render_row(state,y,row.data()+1);
        if(row.front()!=0x5a5a||row.back()!=0x5a5a)return false;
        if(path)out.write(reinterpret_cast<const char*>(row.data()+1),screen_width*sizeof(std::uint16_t));
    }
    return !path||static_cast<bool>(out);
}
int main(int argc,char **argv) {
    static_assert(sizeof(LockFlow)<12288);
    static_assert(sizeof(UiState)<=360);
    preview::DemoMotion demo; SensorManager sensors(demo);
    AuxiliaryControls controls{nullptr,nullptr,&sensors}; Settings settings;
    LockFlow flow(verify,nullptr,{},true); flow.set_auxiliary(controls); flow.set_clocks(now,nullptr); flow.load_settings(settings);
    const auto unlock=[&]{return flow.type(u'o')&&flow.type(u'k')&&flow.press(K::enter);};
    CHECK(unlock());
    CHECK(flow.press(K::down)&&flow.press(K::down)&&flow.press(K::enter));
    CHECK(flow.press(K::down)&&flow.press(K::right)&&flow.press(K::enter)&&flow.screen()==S::monitor);
    CHECK(!flow.press(K::clear));
    for(int i=0;i<3;++i)CHECK(flow.press(K::down));
    CHECK(flow.press(K::clear)&&flow.screen()==S::sensor_manager&&!flow.poll_sensors()&&!sensors.sample());
    CHECK(frame(flow,argc>1?argv[1]:nullptr));
    CHECK(flow.press(K::enter)&&flow.poll_sensors()&&sensors.sample());
    CHECK(frame(flow,argc>2?argv[2]:nullptr));
    time_ms=250; CHECK(flow.poll_sensors());
    CHECK(frame(flow,argc>3?argv[3]:nullptr));
    CHECK(flow.press(K::quick_lock)&&flow.screen()==S::lock&&!sensors.sample()&&!flow.poll_sensors());
    CHECK(unlock()&&flow.screen()==S::monitor);
    CHECK(flow.press(K::tab)&&flow.press(K::enter)&&flow.poll_sensors());
    CHECK(flow.press(K::escape)&&flow.screen()==S::monitor&&!sensors.sample());
    CHECK(flow.press(K::clear)&&flow.press(K::enter)&&flow.poll_sensors());
    flow.power_off();CHECK(flow.screen()==S::powered_off&&!sensors.sample()&&!flow.poll_sensors());
    std::printf("LockFlow=%zu UiState=%zu SensorManager=%zu AuxiliaryControls=%zu\n",sizeof(LockFlow),sizeof(UiState),sizeof(SensorManager),sizeof(AuxiliaryControls));
}