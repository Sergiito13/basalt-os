#include "basalt/lock_flow.hpp"
#include "basalt/session_ui.hpp"
#include <array>
#include <cstdio>
#include <fstream>
using namespace basalt;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"%d: %s\n",__LINE__,#x); return 1; } } while(false)
static std::uint64_t clock_ms=1000;
static std::uint64_t clock_read() noexcept { return clock_ms; }
static bool verify(const void *, std::u16string_view k) noexcept { return k==u"x"; }
struct Store final : SettingsStore {
    Record record{}; unsigned writes=0;
    Store() { SettingsValues v{}; v.quick_lock=true; v.auto_lock=AutoLock::minute1; record=encode(v); }
    Read read(Record &out) noexcept override { out=record; return Read::ready; }
    bool write(const Record&) noexcept override { ++writes; return true; }
};
static void unlock(LockFlow &f) { f.type(u'x'); f.press(LockKey::enter); }
static bool capture(const char *path,const LockFlow &f,int accent=0) {
 auto s=session_ui_state(f);s.menu_demo_status=true;s.accent_index=accent;
 std::ofstream out(path,std::ios::binary);out<<"P6\n240 135\n255\n";std::array<std::uint16_t,242> row{};
 for(int y=0;y<135;++y){row.fill(0x5a5a);render_row(s,y,row.data()+1);if(row.front()!=0x5a5a||row.back()!=0x5a5a)return false;for(int x=1;x<=240;++x){auto p=row[x];out.put(char((p>>11)*255/31));out.put(char(((p>>5)&63)*255/63));out.put(char((p&31)*255/31));}}
 return out.good();
}
int main(int argc,char**) {
 EventLog log(1000);NotificationCenter n;
 log.record(EventCode::sd_failed,1000);n.begin(&log);
 CHECK(n.count()==0);log.record(EventCode::sd_unavailable,2000);log.record(EventCode::saver_enabled,3000);log.record(EventCode::app_finished,4000);
 CHECK(n.sync()&&n.count()==3&&n.unread()==3&&n.at(0)->code==EventCode::app_finished);
 CHECK(n.enter()&&n.details()&&n.unread()==2);
 CHECK(n.back()&&!n.details()&&n.move(1));CHECK(n.discard()&&n.count()==2);
 CHECK(n.request_clear()&&n.confirming());log.record(EventCode::sd_ready,5000);
 CHECK(n.sync()&&!n.confirming()&&n.count()==3);CHECK(n.request_clear()&&n.enter()&&n.count()==0&&log.size()==5);
 for(unsigned i=0;i<40;++i)log.record(EventCode::sd_ready,6000+i*1000);
 CHECK(n.sync()&&n.count()==32&&n.unread()==32&&n.at(0)->seconds==44);
 CHECK(n.enter()&&n.details());for(unsigned i=0;i<32;++i)log.record(EventCode::boot,46000+i*1000);
 CHECK(n.sync()&&n.count()==0&&!n.details());
 n.reset();log.record(EventCode::sd_failed,100000);CHECK(!n.sync()&&n.count()==0);
 EventLog flowLog(clock_ms); Store store; LockFlow f(verify,nullptr,{},true);f.set_event_log(&flowLog);f.set_clocks(clock_read,nullptr);f.load_settings(store);
 CHECK(!f.press(LockKey::help));unlock(f);CHECK(f.screen()==LockScreen::menu);
 CHECK(f.press(LockKey::down)&&f.press(LockKey::down)&&f.press(LockKey::enter)&&f.screen()==LockScreen::apps);
 CHECK(f.press(LockKey::enter)&&f.screen()==LockScreen::app_tool);
 CHECK(f.press(LockKey::escape)&&f.press(LockKey::escape)&&f.screen()==LockScreen::menu);
 clock_ms+=1000;f.update_battery_percent(19);clock_ms+=1000;f.observe_media_health(MediaDiagnostic::ready);f.observe_media_health(MediaDiagnostic::mount_unavailable);
 CHECK(f.press(LockKey::help)&&f.screen()==LockScreen::notifications&&f.notifications().count()==3);
 CHECK(f.notifications().at(0)->code==EventCode::degraded_sd&&f.notifications().at(1)->code==EventCode::saver_enabled&&f.notifications().at(2)->code==EventCode::app_finished);
 CHECK(session_ui_state(f).screen==Screen::notifications);
 if(argc>1){CHECK(capture("notifications.ppm",f));CHECK(capture("notifications-accent.ppm",f,2));}
 CHECK(f.press(LockKey::enter)&&f.notifications().details());
 if(argc>1)CHECK(capture("notification-detail.ppm",f));
 CHECK(f.press(LockKey::escape));
 flowLog.record(EventCode::sd_ready,clock_ms);CHECK(f.poll_notifications()&&f.notifications().count()==4);
 CHECK(f.press(LockKey::commands)&&f.notifications().confirming());
 CHECK(f.press(LockKey::escape)&&!f.notifications().confirming());
 CHECK(f.press(LockKey::escape)&&f.screen()==LockScreen::menu);
 CHECK(f.press(LockKey::tab));for(char16_t c:u"notificaciones")if(c)f.type(c);
 CHECK(f.press(LockKey::enter)&&f.screen()==LockScreen::notifications);
 CHECK(f.press(LockKey::quick_lock)&&f.screen()==LockScreen::lock&&f.notifications().count()==0);
 flowLog.record(EventCode::sd_failed,clock_ms);unlock(f);CHECK(f.press(LockKey::help)&&f.notifications().count()==0);
 flowLog.record(EventCode::sd_failed,clock_ms);CHECK(f.poll_notifications()&&f.notifications().count()==1);
 clock_ms+=60001;CHECK(f.poll_auto_lock()&&f.screen()==LockScreen::lock&&f.notifications().count()==0);
 unlock(f);CHECK(f.press(LockKey::help)&&f.notifications().count()==0);
 f.power_off();CHECK(f.notifications().count()==0&&store.writes==0);
 LockFlow no_source(verify,nullptr);unlock(no_source);CHECK(no_source.press(LockKey::help)&&!no_source.notifications().available());
 LockFlow safe(verify,nullptr);safe.set_event_log(&flowLog);safe.set_clocks(clock_read,nullptr);safe.load_settings(store,true);unlock(safe);CHECK(safe.screen()==LockScreen::recovery&&!safe.notifications().available()&&!safe.can_notifications());
 static_assert(sizeof(LockFlow)<12288);
 std::printf("LockFlow=%zu NotificationCenter=%zu UiState=%zu\n",sizeof(LockFlow),sizeof(NotificationCenter),sizeof(UiState));
}