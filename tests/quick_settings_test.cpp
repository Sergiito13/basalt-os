#include "basalt/lock_flow.hpp"
#include "basalt/session_ui.hpp"
#include <array>
#include <cstdio>
#include <fstream>
using namespace basalt;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"%d: %s\n",__LINE__,#x); return 1; } } while(false)
static std::uint64_t clock_ms=1000;
static std::uint64_t now() noexcept { return clock_ms; }
static bool verify(const void *, std::u16string_view k) noexcept { return k==u"x"; }
struct Store final : SettingsStore {
    Record record{}; unsigned writes=0; bool fail=false;
    Store() { SettingsValues v{};v.brightness=80;v.quick_lock=true;v.auto_lock=AutoLock::minute1;record=encode(v); }
    Read read(Record &out) noexcept override { out=record;return Read::ready; }
    bool write(const Record& next) noexcept override { ++writes;if(fail)return false;record=next;return true; }
};
static void unlock(LockFlow &f) { f.type(u'x');f.press(LockKey::enter); }
static bool frame(const LockFlow &f,const char *path=nullptr,int accent=0,bool physical=false) {
    auto state=session_ui_state(f);state.menu_demo_status=!physical;state.physical_keyboard=physical;state.accent_index=accent;state.brightness=f.effective_brightness();state.settings_brightness=f.brightness();
    std::ofstream out;if(path){out.open(path,std::ios::binary);out<<"P6\n240 135\n255\n";}
    std::array<std::uint16_t,242> row{};bool painted=false;
    for(int y=0;y<135;++y){row.fill(0x5a5a);render_row(state,y,row.data()+1);if(row.front()!=0x5a5a||row.back()!=0x5a5a)return false;
      for(int x=1;x<=240;++x){auto p=row[x];painted|=p!=0x5a5a;if(path){out.put(char((p>>11)*255/31));out.put(char(((p>>5)&63)*255/63));out.put(char((p&31)*255/31));}}}
    return painted&&(!path||out.good());
}
int main(int argc,char**) {
    Store store;EventLog log(clock_ms);LockFlow f(verify,nullptr,{},true);f.set_clocks(now,nullptr);f.set_event_log(&log);f.load_settings(store);
    CHECK(!f.press(LockKey::commands));unlock(f);CHECK(f.screen()==LockScreen::menu);
    CHECK(frame(f,argc>1?"quick-settings-desktop.ppm":nullptr,0,true)&&frame(f,nullptr,1,false));
    CHECK(f.press(LockKey::commands)&&f.screen()==LockScreen::quick_settings);
    CHECK(session_ui_state(f).screen==Screen::quick_settings&&f.settings_selection()==0&&f.brightness()==80);
    CHECK(f.hardware_capabilities().state(HardwareCapability::audio)==CapabilityState::unsupported);
    CHECK(frame(f,argc>1?"quick-settings.ppm":nullptr));
    CHECK(f.press(LockKey::up)&&f.settings_selection()==2&&f.press(LockKey::down)&&f.settings_selection()==0&&!f.press(LockKey::tab)&&!f.press(LockKey::enter));
    for(int i=0;i<20;++i)f.press(LockKey::left);
    CHECK(f.brightness()==10&&!f.press(LockKey::left)&&f.settings_status()==SettingsStatus::dirty);
    for(int i=0;i<20;++i)f.press(LockKey::right);
    CHECK(f.brightness()==100&&!f.press(LockKey::right));
    CHECK(f.press(LockKey::down)&&f.press(LockKey::right)&&f.battery_saver()==BatterySaver::auto40);
    CHECK(!f.battery_saver_active()&&store.writes==0);
    CHECK(f.press(LockKey::enter)&&f.press(LockKey::right)&&f.battery_saver()==BatterySaver::manual&&frame(f));
    CHECK(f.press(LockKey::right)&&f.battery_saver()==BatterySaver::off&&frame(f));
    CHECK(f.press(LockKey::left)&&f.press(LockKey::left)&&f.press(LockKey::left)&&f.battery_saver()==BatterySaver::auto40);
    CHECK(f.press(LockKey::down)&&f.settings_selection()==2&&!f.press(LockKey::right)&&!f.press(LockKey::left)&&!f.press(LockKey::enter));
    CHECK(frame(f,argc>1?"quick-settings-accent.ppm":nullptr,2,true));
    CHECK(f.press(LockKey::escape)&&f.screen()==LockScreen::menu&&f.brightness()==80&&f.battery_saver()==BatterySaver::auto20&&store.writes==0);
    f.update_battery_percent(50);CHECK(f.press(LockKey::commands));CHECK(f.press(LockKey::left)&&f.brightness()==70);CHECK(f.press(LockKey::down));
    CHECK(f.press(LockKey::right)&&f.press(LockKey::right)&&f.battery_saver()==BatterySaver::auto60&&!f.battery_saver_active());
    CHECK(frame(f,argc>1?"quick-settings-energy.ppm":nullptr,0));
    CHECK(f.press(LockKey::commands)&&store.writes==1&&f.battery_saver_active()&&f.effective_brightness()==35&&f.settings_status()==SettingsStatus::saved);
    CHECK(frame(f));
    CHECK(f.press(LockKey::up));for(int i=0;i<5;++i)CHECK(f.press(LockKey::left));CHECK(f.brightness()==20&&frame(f));
    CHECK(f.press(LockKey::escape)&&f.brightness()==70&&f.battery_saver()==BatterySaver::auto60);
    CHECK(f.press(LockKey::help)&&f.screen()==LockScreen::notifications&&f.notifications().count()==1&&f.notifications().at(0)->code==EventCode::saver_enabled);
    CHECK(f.press(LockKey::escape));
    CHECK(f.press(LockKey::commands)&&f.press(LockKey::left));store.fail=true;
    CHECK(f.press(LockKey::commands)&&f.settings_status()==SettingsStatus::failed&&store.writes==2);
    CHECK(frame(f,nullptr,3,true));CHECK(f.press(LockKey::escape)&&f.brightness()==70);store.fail=false;
    CHECK(f.press(LockKey::commands)&&f.press(LockKey::left));CHECK(f.press(LockKey::quick_lock)&&f.screen()==LockScreen::lock&&f.brightness()==70);
    unlock(f);CHECK(f.screen()==LockScreen::menu&&f.press(LockKey::commands)&&f.press(LockKey::left));
    clock_ms+=60001;CHECK(f.poll_auto_lock()&&f.screen()==LockScreen::lock&&f.brightness()==70);
    unlock(f);CHECK(f.press(LockKey::tab));for(char16_t c:u"ajustes rapidos")if(c)f.type(c);
    CHECK(frame(f)&&f.press(LockKey::enter)&&f.screen()==LockScreen::quick_settings);
    CHECK(f.press(LockKey::left));f.power_off();CHECK(f.screen()==LockScreen::powered_off&&f.brightness()==70);
    CHECK(store.writes==2);
    LockFlow safe(verify,nullptr);safe.load_settings(store,true);unlock(safe);CHECK(safe.screen()==LockScreen::recovery&&!safe.can_global_search());
    LockFlow parked(verify,nullptr);unlock(parked);CHECK(parked.press(LockKey::enter)&&parked.type(u'a')&&parked.press(LockKey::sessions));
    CHECK(parked.press(LockKey::enter)&&parked.press(LockKey::escape)&&parked.screen()==LockScreen::menu);
    CHECK(!parked.press(LockKey::commands)&&parked.press(LockKey::sessions)&&parked.press(LockKey::enter)&&parked.screen()==LockScreen::terminal);
    CHECK(std::string_view(parked.shell().input())=="a");
    static_assert(sizeof(LockFlow)<12288);
    std::printf("LockFlow=%zu UiState=%zu\n",sizeof(LockFlow),sizeof(UiState));
}