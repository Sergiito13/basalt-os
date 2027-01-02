#include "application_watchdog.hpp"
#include <iostream>

using namespace basalt::device;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " << #x << '\n'; return 1; } } while (false)

struct FakeWdt {
    std::uint64_t now = 0, last = 0;
    bool subscribed = false, reject = false;
    int feeds = 0;
    bool subscribe() noexcept { subscribed = !reject; last=now; return subscribed; }
    bool feed() noexcept { if (!subscribed || reject) return false; last=now; ++feeds; return true; }
    bool unsubscribe() noexcept { if (reject) return false; subscribed=false; return true; }
    bool expired() const noexcept { return subscribed && now-last>=watchdog_timeout_ms; }
};

int main() {
    WatchdogMarker rtc{};
    CHECK(!rtc.recover(true).qualified);
    rtc.set(WatchdogPhase::sd_write,false);
    CHECK(!rtc.recover(false).qualified); // power/SW/IWDT is not app TWDT evidence
    auto recovery=rtc.recover(true);
    CHECK(recovery.qualified && recovery.sd_blocked && !recovery.nvs_blocked && !recovery.halt);
    rtc.inverse ^= 1;
    CHECK(!rtc.recover(true).qualified);
    rtc.set(WatchdogPhase::nvs_read,false);
    recovery=rtc.recover(true);
    CHECK(recovery.qualified && recovery.nvs_blocked && !recovery.sd_blocked);
    rtc.set(WatchdogPhase::nvs_write,true);
    CHECK(rtc.recover(true).halt && rtc.recover(true).nvs_blocked);
    rtc.set(WatchdogPhase::runtime,false);
    CHECK(rtc.recover(true).qualified && !rtc.recover(true).nvs_blocked && !rtc.recover(true).sd_blocked);

    FakeWdt sdk;
    ApplicationWatchdog<FakeWdt> watchdog(sdk,rtc,{});
    CHECK(watchdog.start() && sdk.subscribed);
    auto old=watchdog.enter(WatchdogPhase::sd_write);
    auto nested=watchdog.enter(WatchdogPhase::sd_read);
    CHECK(rtc.recover(true).phase==WatchdogPhase::sd_write); // do not hide uncertain write
    watchdog.leave(nested);
    CHECK(rtc.recover(true).phase==WatchdogPhase::sd_write);
    sdk.now=watchdog_timeout_ms-1;
    CHECK(!sdk.expired() && sdk.feeds==0);
    ++sdk.now;
    CHECK(sdk.expired() && rtc.recover(true).sd_blocked); // a blocked syscall doesn't feed
    watchdog.leave(old);
    CHECK(watchdog.checkpoint() && !sdk.expired());
    // Deliberate 60-second retry pause feeds only after returned slices.
    for (unsigned remaining=60000; remaining;) {
        const auto slice=watchdog_wait_slice(remaining);
        CHECK(slice>0 && slice<=1000);
        sdk.now+=slice; remaining-=slice;
        CHECK(!sdk.expired() && watchdog.checkpoint());
    }
    watchdog.quarantine_nvs();
    CHECK(rtc.recover(true).nvs_blocked && rtc.recover(true).phase==WatchdogPhase::runtime);
    CHECK(!rtc.recover(false).qualified);
    CHECK(watchdog.finish() && !sdk.subscribed && !rtc.recover(true).qualified);
    sdk.reject=true;
    CHECK(!watchdog.start() && !rtc.recover(true).qualified);
    sdk.reject=false;
    CHECK(watchdog.start());
    sdk.reject=true;
    CHECK(!watchdog.checkpoint() && !watchdog.finish());
    CHECK(rtc.recover(true).qualified); // uncertain subscription, do not claim clean stop
    sdk.reject=false;
    CHECK(watchdog.finish());

    NvsDeadline deadline(10);
    CHECK(deadline.alive(10) && deadline.alive(10+nvs_budget_ms-1));
    CHECK(!deadline.alive(10+nvs_budget_ms) && !deadline.alive(9));
    CHECK(watchdog_wait_slice(0)==0 && watchdog_wait_slice(15)==15 && watchdog_wait_slice(60000)==1000);
    return 0;
}
