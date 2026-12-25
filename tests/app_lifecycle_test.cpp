#include "basalt/app_lifecycle.hpp"
#include "basalt/lock_flow.hpp"

#include <iostream>

using namespace basalt;
namespace {
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr << '\n'; return false; } } while (false)
using K = LockKey;
using S = LockScreen;
std::uint64_t clock_ms = 100;
std::uint64_t increment = 0;
std::uint64_t now() noexcept { const auto value = clock_ms; clock_ms += increment; return value; }
bool verify(const void *, std::u16string_view input) noexcept { return input == u"ok"; }
bool unlock(LockFlow &flow) { return flow.type(u'o') && flow.type(u'k') && flow.press(K::enter); }

class Settings final : public SettingsStore {
public:
    Record record{};
    int writes = 0;
    Read read(Record &out) noexcept override { out = record; return Read::ready; }
    bool write(const Record &next) noexcept override { record = next; ++writes; return true; }
    Settings() {
        SettingsValues values{};
        values.unlock_destination = UnlockDestination::apps;
        values.quick_lock = true;
        values.app_favorites = app_bit(AppId::calculator);
        record = encode(values);
    }
};

class Survey final : public WifiSurvey {
public:
    Result response = Result::pending;
    int starts = 0, polls = 0, cancels = 0;
    bool start(int, const WifiAccessPoint::Address *) noexcept override { ++starts; return true; }
    Result poll(WifiScan &) noexcept override { ++polls; return response; }
    void cancel() noexcept override { ++cancels; }
};

bool state_machine() {
    static_assert(sizeof(AppLifecycle) <= 16, "Lifecycle must stay bounded");
    AppLifecycle app;
    CHECK(app.state() == AppState::idle && !app.app());
    CHECK(!app.suspend() && !app.resume() && !app.enter_recovery() && !app.leave_recovery());
    CHECK(!app.begin(static_cast<AppId>(255)));
    CHECK(app.begin(AppId::calculator) && app.foreground(AppId::calculator));
    CHECK(!app.begin(AppId::stopwatch) && !app.finish(AppExit::none));
    CHECK(app.suspend() && app.state() == AppState::suspended && !app.foreground());
    CHECK(!app.suspend() && app.resume() && app.foreground());
    CHECK(app.finish(AppExit::returned) == AppId::calculator);
    CHECK(!app.finish(AppExit::powered_off) && app.last_exit() == AppExit::returned);
    CHECK(app.begin(AppId::network) && app.last_exit() == AppExit::none);
    CHECK(app.enter_recovery() && app.state() == AppState::recovering);
    CHECK(app.suspend() && app.resume() && app.state() == AppState::recovering);
    CHECK(app.leave_recovery() && app.foreground(AppId::network));
    CHECK(app.finish(AppExit::powered_off) == AppId::network && app.state() == AppState::idle);
    return true;
}

bool supervisor_steps() {
    AppLifecycle life;
    CHECK(life.supervision() == SupervisorState::idle && !life.request_cancel());
    CHECK(life.begin(AppId::calculator) && life.supervision() == SupervisorState::active);
    CHECK(!life.observe_step(100, 99) && !life.observe_step(100, 150));
    CHECK(life.observe_step(100, 151) && life.over_budget());
    CHECK(!life.observe_step(100, 500));
    CHECK(life.suspend() && life.supervision() == SupervisorState::paused);
    CHECK(!life.request_cancel() && !life.observe_step(0, 1000));
    CHECK(life.resume() && life.request_cancel() && !life.suspend());
    CHECK(life.supervision() == SupervisorState::cancellation_requested);
    CHECK(life.finish(AppExit::returned) == AppId::calculator && life.supervision() == SupervisorState::finished);
    CHECK(life.begin(AppId::stopwatch) && !life.over_budget());
    CHECK(life.finish(AppExit::provider_failed) && life.supervision() == SupervisorState::failed);
    Settings settings;
    EventLog journal;
    LockFlow flow(verify, nullptr);
    flow.set_clocks(now, nullptr);
    flow.set_event_log(&journal);
    flow.load_settings(settings);
    CHECK(unlock(flow) && flow.press(K::enter) && flow.type(u'7'));
    increment = 51;
    CHECK(flow.press(K::enter) && flow.app_lifecycle().over_budget());
    CHECK(std::string_view(flow.apps().result()) == "7");
    const auto revision = journal.revision();
    CHECK(journal.newest(0)->code == EventCode::app_step_overrun);
    CHECK(flow.press(K::enter) && journal.revision() == revision);
    increment = 0;
    CHECK(flow.press(K::quick_lock) && flow.app_lifecycle().supervision() == SupervisorState::paused);
    CHECK(unlock(flow) && std::string_view(flow.apps().result()) == "7");
    CHECK(flow.press(K::escape) && flow.app_lifecycle().supervision() == SupervisorState::finished);
    CHECK(journal.newest(0)->code == EventCode::app_finished && journal.newest(1)->code == EventCode::app_cancel_requested);
    CHECK(settings.writes == 0);
    return true;
}

bool foreground_apps() {
    Settings settings;
    LockFlow flow(verify, nullptr);
    flow.set_clocks(now, nullptr);
    flow.load_settings(settings);
    CHECK(unlock(flow) && flow.screen() == S::apps);
    CHECK(flow.app_lifecycle().state() == AppState::idle && flow.apps().favorite(AppId::calculator));
    for (int i = 0; i < 32; ++i) {
        CHECK(flow.press(K::enter) && flow.app_lifecycle().foreground(AppId::calculator));
        CHECK(flow.type(u'4') && flow.press(K::enter));
        CHECK(std::string_view(flow.apps().result()) == "4");
        CHECK(flow.press(K::quick_lock) && flow.screen() == S::lock &&
              flow.app_lifecycle().state() == AppState::suspended && !flow.poll_app());
        CHECK(flow.type(u'x') && flow.press(K::enter) && flow.invalid() &&
              flow.app_lifecycle().state() == AppState::suspended);
        CHECK(unlock(flow) && flow.screen() == S::app_tool &&
              flow.app_lifecycle().foreground(AppId::calculator));
        CHECK(std::string_view(flow.apps().result()) == "4");
        CHECK(flow.press(K::escape) && flow.screen() == S::apps &&
              flow.app_lifecycle().last_exit() == AppExit::returned &&
              !flow.app_lifecycle().app() && !flow.apps().input()[0] && !flow.apps().result()[0]);
        CHECK(flow.apps().favorite(AppId::calculator) && flow.apps().selection() == 0);
    }
    CHECK(flow.press(K::right) && flow.press(K::enter));
    CHECK(flow.app_lifecycle().foreground(AppId::stopwatch) && flow.press(K::enter) && flow.apps().running());
    CHECK(flow.press(K::quick_lock));
    clock_ms += 3000;
    CHECK(!flow.poll_app());
    CHECK(unlock(flow) && flow.poll_app() && flow.apps().seconds() == 3);
    flow.set_clocks(nullptr, nullptr);
    CHECK(flow.poll_app() && flow.screen() == S::recovery &&
          flow.recovery_fault() == RecoveryFault::stopwatch &&
          flow.app_lifecycle().last_exit() == AppExit::provider_failed && !flow.apps().running());
    CHECK(flow.press(K::escape) && flow.screen() == S::apps);
    CHECK(flow.press(K::enter) && flow.screen() == S::recovery &&
          flow.app_lifecycle().last_exit() == AppExit::launch_failed);
    CHECK(flow.press(K::escape) && flow.screen() == S::apps);
    flow.set_clocks(now, nullptr);
    CHECK(flow.press(K::enter) && flow.app_lifecycle().foreground(AppId::stopwatch));
    CHECK(flow.press(K::enter) && flow.apps().running());
    flow.power_off();
    CHECK(flow.screen() == S::powered_off && !flow.apps().running() &&
          !flow.app_lifecycle().app() && flow.app_lifecycle().last_exit() == AppExit::powered_off &&
          !flow.poll_app() && settings.writes == 0);
    return true;
}

bool resource_owners() {
    Settings settings;
    WifiInspector inspector;
    Survey radio;
    LockFlow flow(verify, nullptr);
    flow.set_clocks(now, nullptr);
    flow.set_wifi_inspector(inspector, radio);
    flow.load_settings(settings);
    CHECK(unlock(flow) && flow.screen() == S::apps);
    CHECK(flow.press(K::down) && flow.press(K::right) && flow.press(K::enter));
    CHECK(flow.screen() == S::monitor && flow.monitor().active() && flow.app_lifecycle().foreground(AppId::monitor));
    CHECK(flow.press(K::quick_lock) && flow.screen() == S::lock && flow.poll_monitor(0) == 0);
    CHECK(unlock(flow) && flow.screen() == S::monitor && flow.monitor().active());
    CHECK(flow.press(K::escape) && !flow.monitor().active() && flow.screen() == S::apps &&
          flow.app_lifecycle().state() == AppState::idle);
    CHECK(flow.press(K::down) && flow.press(K::left) && flow.press(K::enter));
    CHECK(flow.screen() == S::net_diag && flow.app_lifecycle().foreground(AppId::network));
    radio.response = WifiSurvey::Result::error;
    CHECK(flow.press(K::commands) && flow.poll_wifi() && flow.poll_wifi());
    CHECK(flow.screen() == S::recovery && flow.app_lifecycle().state() == AppState::recovering &&
          !inspector.available());
    CHECK(flow.degraded_mode().has(DegradedCause::wifi));
    CHECK(flow.press(K::quick_lock) && flow.app_lifecycle().state() == AppState::suspended);
    CHECK(unlock(flow) && flow.screen() == S::recovery && flow.app_lifecycle().state() == AppState::recovering);
    CHECK(flow.press(K::enter) && flow.screen() == S::monitor && flow.monitor().active());
    CHECK(flow.press(K::escape) && flow.screen() == S::recovery && !flow.monitor().active());
    CHECK(flow.press(K::escape) && flow.screen() == S::net_diag && flow.app_lifecycle().foreground(AppId::network));
    radio.response = WifiSurvey::Result::pending;
    CHECK(flow.press(K::commands) && flow.poll_wifi() && inspector.scanning());
    const auto polls = radio.polls;
    CHECK(flow.press(K::quick_lock) && !flow.poll_wifi() && radio.polls == polls && !inspector.scanning());
    CHECK(unlock(flow) && flow.screen() == S::wifi_inspector && flow.app_lifecycle().foreground(AppId::network));
    CHECK(flow.press(K::escape) && flow.screen() == S::net_diag && !inspector.available());
    CHECK(flow.press(K::escape) && flow.screen() == S::apps && !flow.app_lifecycle().app() &&
          flow.app_lifecycle().last_exit() == AppExit::returned && !flow.poll_wifi());
    CHECK(settings.writes == 0);
    return true;
}
}
int main() { return state_machine() && supervisor_steps() && foreground_apps() && resource_owners() ? 0 : 1; }
