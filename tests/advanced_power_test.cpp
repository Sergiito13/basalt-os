#include "basalt/lock_flow.hpp"
#include "basalt/session_ui.hpp"
#include "display.hpp"
#include "input.hpp"
#include "standby_policy.hpp"

#include <array>
#include <cstdio>
#include <fstream>
#include <string>

using namespace basalt;
using namespace basalt::device;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"%d: %s\n",__LINE__,#x); return 1; } } while(false)

static std::uint64_t time_ms=1000;
static std::uint64_t now() noexcept { return time_ms; }
static bool verify(const void*,std::u16string_view k) noexcept { return k==u"x"; }
struct Store final : SettingsStore {
    Record data=encode(SettingsValues{}); unsigned writes=0;
    Read read(Record &out) noexcept override { out=data; return Read::ready; }
    bool write(const Record &next) noexcept override { data=next; ++writes; return true; }
};
static void enter_battery(LockFlow &flow) {
    for(int i=0;i<3;++i) flow.press(LockKey::down);
    flow.press(LockKey::enter);
    for(int i=0;i<static_cast<int>(SettingsRow::battery);++i) flow.press(LockKey::down);
    flow.press(LockKey::enter);
}
static bool frame(const LockFlow &flow,const char *path) {
    auto state=session_ui_state(flow); state.physical_keyboard=true;
    std::ofstream out(path,std::ios::binary); out<<"P6\n240 135\n255\n";
    std::array<std::uint16_t,screen_width> row{};
    for(int y=0;y<screen_height;++y) {
        render_row(state,y,row.data());
        for(auto p:row) { out.put(char((p>>11)*255/31));out.put(char(((p>>5)&63)*255/63));out.put(char((p&31)*255/31)); }
    }
    return out.good();
}
int main(int argc,char**) {
    DisplayIdle idle;
    idle.update(0,DisplayTimeout::never,true);
    idle.standby(20);
    CHECK(idle.off() && idle.brightness(100)==0);
    CHECK(!idle.update(50,DisplayTimeout::never,true) && idle.off());
    CHECK(!idle.update(1,DisplayTimeout::seconds30,true) && idle.off());
    CHECK(idle.activity(51) && !idle.off() && idle.brightness(80)==80);
    CHECK(!idle.update(52,DisplayTimeout::never,true));

    StandbyConditions gate{true,true,true,true,true,true,true,true};
    CHECK(standby_delay_ms(gate)==25);
    for(auto field : {&StandbyConditions::display_dark,&StandbyConditions::locked,
        &StandbyConditions::session_ready,&StandbyConditions::input_idle,
        &StandbyConditions::radios_idle,&StandbyConditions::audio_idle,
        &StandbyConditions::motion_idle,&StandbyConditions::storage_idle}) {
        auto unsafe=gate; unsafe.*field=false; CHECK(standby_delay_ms(unsafe)==10);
    }

    PanelPower panel;
    std::string calls;
    bool ok=true;
    const auto light=[&](int brightness){calls+=brightness?'L':'l';return true;};
    const auto sw=[&](bool on){calls+=on?'P':'p';return true;};
    const auto draw=[&](Redraw redraw){calls+=redraw==Redraw::full?'F':'d';return ok;};
    CHECK(panel.present(0,Redraw::full,light,sw,draw)&&calls=="lp");
    calls.clear();CHECK(panel.present(0,Redraw::none,light,sw,draw)&&calls=="l");
    calls.clear();ok=false;CHECK(!panel.present(80,Redraw::cursor,light,sw,draw)&&calls=="F");
    calls.clear();ok=true;CHECK(panel.present(80,Redraw::cursor,light,sw,draw)&&calls=="FPL");
    calls.clear();CHECK(panel.present(50,Redraw::cursor,light,sw,draw)&&calls=="dL");
    const auto fail_switch=[&](bool on){calls+=on?'P':'p';return false;};
    calls.clear();CHECK(!panel.present(0,Redraw::none,light,fail_switch,draw)&&calls=="lp");
    calls.clear();CHECK(panel.present(0,Redraw::none,light,sw,draw)&&calls=="lp");
    calls.clear();CHECK(!panel.present(80,Redraw::full,light,fail_switch,draw)&&calls=="FP");
    calls.clear();CHECK(panel.present(80,Redraw::full,light,sw,draw)&&calls=="FPL");

    const auto fail_light=[&](int brightness){calls+=brightness?'L':'l';return false;};
    calls.clear();CHECK(!panel.present(0,Redraw::none,fail_light,sw,draw)&&calls=="l");
    calls.clear();CHECK(panel.present(0,Redraw::none,light,sw,draw)&&calls=="lp");
    panel.reset();calls.clear();CHECK(panel.present(80,Redraw::full,light,sw,draw)&&calls=="FL");

    Store store;DisplayIdle owned;
    AuxiliaryControls auxiliary{nullptr,nullptr,nullptr,&owned};
    LockFlow flow(verify,nullptr);
    flow.set_clocks(now,nullptr);flow.set_auxiliary(auxiliary);flow.load_settings(store);
    CHECK(flow.type(u'x')&&flow.press(LockKey::enter));
    enter_battery(flow);CHECK(flow.screen()==LockScreen::battery_settings);
    CHECK(flow.standby_available()&&session_ui_state(flow).standby_available);
    CHECK(flow.settings_selection()==0&&flow.press(LockKey::down)&&flow.settings_selection()==1);
    CHECK(flow.press(LockKey::right)&&flow.display_timeout()==DisplayTimeout::seconds30);
    CHECK(flow.press(LockKey::left)&&flow.display_timeout()==DisplayTimeout::never);
    CHECK(flow.press(LockKey::down)&&flow.settings_selection()==2&&!flow.press(LockKey::right));
    CHECK(flow.press(LockKey::down)&&flow.settings_selection()==0);
    CHECK(flow.press(LockKey::down)&&flow.press(LockKey::right)&&flow.display_timeout()==DisplayTimeout::seconds30);
    CHECK(flow.press(LockKey::escape)&&flow.screen()==LockScreen::settings&&flow.display_timeout()==DisplayTimeout::never);
    CHECK(flow.press(LockKey::enter)&&flow.screen()==LockScreen::battery_settings&&flow.settings_selection()==0&&store.writes==0);
    if(argc>1)CHECK(frame(flow,"adv-power-standby.ppm"));
    CHECK(flow.press(LockKey::right)&&flow.settings_status()==SettingsStatus::dirty);
    CHECK(!flow.press(LockKey::clear)&&!owned.off()); // No silent loss of unsaved settings.
    CHECK(flow.press(LockKey::commands)&&store.writes==1);
    // Real keyboard chord, then wake chord. The wake key must not become password text.
    Keyboard keys;
    CHECK(keys.quiescent());
    keys.apply(131,flow,0,&owned,time_ms);
    CHECK(!keys.quiescent());
    CHECK(keys.apply(143,flow,0,&owned,time_ms)&&flow.screen()==LockScreen::lock&&owned.off());
    keys.apply(15,flow,0,&owned,time_ms);keys.apply(3,flow,0,&owned,time_ms);
    CHECK(keys.quiescent()&&owned.off()&&flow.password_length()==0);
    CHECK(keys.apply(134,flow,1,&owned,++time_ms)&&!owned.off()&&flow.password_length()==0);
    keys.apply(6,flow,1,&owned,time_ms);
    CHECK(keys.quiescent()&&flow.screen()==LockScreen::lock);
    CHECK(flow.type(u'x')&&flow.press(LockKey::enter)&&flow.screen()==LockScreen::menu);
    CHECK(store.writes==1);
    LockFlow unavailable(verify,nullptr);unavailable.set_clocks(now,nullptr);
    unavailable.type(u'x');unavailable.press(LockKey::enter);enter_battery(unavailable);
    CHECK(!unavailable.standby_available()&&!unavailable.press(LockKey::clear));
    static_assert(sizeof(LockFlow)<12288);
    static_assert(sizeof(UiState)<=360);
    std::printf("LockFlow=%zu UiState=%zu DisplayIdle=%zu\n",sizeof(LockFlow),sizeof(UiState),sizeof(DisplayIdle));
    return 0;
}
