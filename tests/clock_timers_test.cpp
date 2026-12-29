#include "basalt/lock_flow.hpp"
#include "basalt/power_manager.hpp"
#include "basalt/resource_monitor.hpp"

#include <cstdio>
#include <limits>
#include <string_view>

namespace {
using namespace basalt;
using K = LockKey;
using S = LockScreen;
std::uint64_t clock_ms = 100;
std::int64_t civil_seconds = 1704067200;
unsigned reads = 0, reboots = 0;
std::uint64_t now() noexcept { ++reads; return clock_ms; }
std::int64_t utc() noexcept { return civil_seconds; }
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); return false; } } while (false)

struct Store final : SettingsStore {
    Record record{};
    unsigned writes = 0;
    explicit Store(UnlockDestination dest, AutoLock lock) {
        SettingsValues value{};
        value.unlock_destination = dest;
        value.auto_lock = lock;
        value.quick_lock = true;
        record = encode(value);
    }
    Read read(Record &out) noexcept override { out = record; return Read::ready; }
    bool write(const Record &next) noexcept override { ++writes; record = next; return true; }
};

struct Rig {
    Store store;
    LockFlow flow{[](const void *, std::u16string_view pin) noexcept { return pin == u"ok"; },
                  nullptr, Card{}, true};
    explicit Rig(UnlockDestination dest, AutoLock lock = AutoLock::never) : store(dest, lock) {
        flow.set_clocks(now, utc);
        flow.set_rebooter([]() noexcept { ++reboots; });
        flow.load_settings(store);
    }
    bool key(K k) { return flow.press(k); }
    bool text(std::u16string_view s) {
        for (auto c : s) if (!flow.type(c)) return false;
        return true;
    }
    bool run(std::u16string_view s) { return text(s) && key(K::enter); }
    std::string_view line(int n = 0) const { return flow.shell().lines()[n].value.data(); }
    bool stopwatch() {
        return run(u"ok") && flow.screen() == S::apps && key(K::right) &&
            key(K::enter) && flow.app_lifecycle().foreground(AppId::stopwatch);
    }
};

// The civil clock is for calendar display, never for elapsed time or deadlines.
bool wall_clock() {
    clock_ms = 90061000;
    civil_seconds = 1704067200;
    Rig r(UnlockDestination::terminal);
    CHECK(r.run(u"ok") && r.flow.screen() == S::terminal);
    CHECK(r.run(u"date") && r.line() == "2024-01-01 00:00:00 UTC" &&
        r.line(1) == "Fuente: reloj del anfitrion");
    CHECK(r.run(u"uptime") && r.line() == "1 d 01:01:01");
    civil_seconds -= 86400;
    CHECK(r.run(u"date") && r.line() == "2023-12-31 00:00:00 UTC");
    CHECK(r.run(u"uptime") && r.line() == "1 d 01:01:01");
    for (const auto invalid : {std::int64_t{0}, std::int64_t{-1}, std::int64_t{253402300800LL}}) {
        civil_seconds = invalid;
        CHECK(r.run(u"date") && r.line() == "Fecha no disponible");
        CHECK(r.run(u"uptime") && r.line() == "1 d 01:01:01");
    }
    CHECK(r.run(u"sleep 2") && r.flow.shell().utility_running());
    for (const auto jump : {std::int64_t{1}, std::int64_t{1704067200}, std::int64_t{0}}) {
        civil_seconds = jump;
        CHECK(!r.flow.poll_network() && r.flow.shell().utility_running());
    }
    clock_ms += 1999;
    CHECK(!r.flow.poll_network());
    ++clock_ms;
    CHECK(r.flow.poll_network() && r.line() == "Espera terminada");
    CHECK(!r.flow.poll_network() && !r.flow.shell().utility_running());
    CHECK(r.store.writes == 0 && reboots == 0);
    std::puts("3 valid/invalid UTC jumps during wait; elapsed time unchanged; exact completion once");
    return true;
}

// Keep sub-second elapsed time over stop/start; crossing 2^32 is not a reset.
bool stopwatch() {
    clock_ms = (1ULL << 32) - 700;
    Rig r(UnlockDestination::apps);
    CHECK(r.stopwatch() && r.key(K::enter) && r.flow.apps().running());
    clock_ms += 650;
    CHECK(!r.flow.poll_app() && r.flow.apps().seconds() == 0);
    CHECK(r.key(K::enter) && !r.flow.apps().running());
    clock_ms += 20000; // paused interval crosses a 32-bit boundary
    CHECK(!r.flow.poll_app() && r.flow.apps().seconds() == 0);
    CHECK(r.key(K::enter));
    clock_ms += 349;
    CHECK(!r.flow.poll_app());
    ++clock_ms;
    CHECK(r.flow.poll_app() && r.flow.apps().seconds() == 1);
    CHECK(!r.flow.poll_app() && !r.key(K::commands)); // no reset while running
    clock_ms += 1400;
    CHECK(r.flow.poll_app() && r.flow.apps().seconds() == 2);
    CHECK(r.key(K::enter) && !r.flow.apps().running() && r.flow.apps().seconds() == 2);
    clock_ms += 500000;
    CHECK(!r.flow.poll_app() && r.flow.apps().seconds() == 2);
    CHECK(r.key(K::enter));
    clock_ms += 599;
    CHECK(!r.flow.poll_app());
    ++clock_ms;
    CHECK(r.flow.poll_app() && r.flow.apps().seconds() == 3);
    CHECK(r.key(K::enter) && r.key(K::commands) && r.flow.apps().seconds() == 0);
    CHECK(r.key(K::escape) && r.flow.screen() == S::apps && !r.flow.poll_app());
    CHECK(r.store.writes == 0 && reboots == 0);
    std::puts("three intervals accumulate 3000 ms excluding paused time; crosses 2^32; reset/cancel");
    return true;
}

// An injected backwards source is outside the monotonic contract; assert only
// the guards actually defined for that fault, not that a physical RTC recovers.
bool rollback() {
    PowerManager power;
    power.reset(90000);
    CHECK(power.configure({5,60,20}, 90000));
    CHECK(!power.update(94999));
    CHECK(power.update(95000) && power.state() == PowerState::idle_short);
    CHECK(power.update(10) && power.state() == PowerState::active);
    CHECK(power.deadline() == 5010);
    CHECK(!power.update(5009));
    CHECK(power.update(5010) && power.state() == PowerState::idle_short);
    const auto measured = power.measurement(5010);
    CHECK(measured.dwell_ms[0] == 10000 && measured.dwell_ms[1] == 0 && measured.wakes == 0);
    CHECK(power.pending_shutdown() == ShutdownReason::none);
    constexpr auto max_tick = std::numeric_limits<std::uint64_t>::max();
    power.reset(max_tick - 4999);
    CHECK(power.configure({5,60,20}, max_tick - 4999));
    CHECK(power.deadline() == max_tick && !power.update(max_tick));
    CHECK(power.pending_shutdown() == ShutdownReason::none);

    clock_ms = 80000;
    Rig r(UnlockDestination::terminal, AutoLock::minute1);
    CHECK(r.run(u"ok") && r.flow.screen() == S::terminal);
    r.flow.post_header_notice(HeaderNotice::sessions_busy);
    CHECK(r.flow.header_notice() == HeaderNotice::sessions_busy);
    clock_ms = 1000;
    r.flow.expire_header_notice();
    CHECK(r.flow.header_notice() == HeaderNotice::none && !r.flow.poll_auto_lock());
    clock_ms = 60999;
    CHECK(!r.flow.poll_auto_lock());
    ++clock_ms;
    CHECK(r.flow.poll_auto_lock() && r.flow.screen() == S::lock && r.flow.password_length() == 0);
    CHECK(r.run(u"ok"));
    CHECK(r.run(u"sleep 2") && r.flow.shell().utility_running());
    clock_ms = 0; // before wait origin, no unsigned underflow or false completion
    CHECK(!r.flow.poll_network() && r.flow.shell().utility_running());
    CHECK(r.key(K::escape) && r.line() == "Espera cancelada" && !r.flow.poll_network());
    CHECK(r.run(u"uptime") && r.line() == "0 d 00:00:00");
    CHECK(r.store.writes == 0 && reboots == 0);

    AppLifecycle app;
    CHECK(app.begin(AppId::stopwatch));
    CHECK(!app.observe_step(100, 10) && !app.over_budget());
    CHECK(!app.observe_step(10, 60) && app.observe_step(10, 61) && app.over_budget());
    CHECK(!app.observe_step(1, 200));
    std::puts("backwards clock: rebase inactivity, expire notices, cancellable sleep, no false overrun");
    return true;
}

// The monitor's adapter intentionally uses uint32_t ticks; test exact changes
// at the wrap, not another long integration soak.
bool monitor_wrap() {
    ResourceMonitor monitor;
    monitor.open(ResourceMonitor::Source::windows);
    ResourceSample sample{};
    constexpr std::uint32_t t = std::numeric_limits<std::uint32_t>::max() - 999;
    CHECK(monitor.due(t));
    monitor.update(t, sample);
    CHECK(!monitor.due(t));
    CHECK(!monitor.due(t + 1999u) && monitor.due(t + 2000u));
    monitor.update(t + 2000u, sample);
    CHECK(!monitor.due(t + 2000u) && !monitor.due(t + 3999u) && monitor.due(t + 4000u));
    monitor.close();
    CHECK(!monitor.due(t + 4000u));
    HeaderNotices notices;
    notices.post(HeaderNotice::sessions_busy, t);
    CHECK(notices.active(static_cast<std::uint64_t>(t) + 1999) == HeaderNotice::sessions_busy);
    notices.expire(static_cast<std::uint64_t>(t) + 2000);
    CHECK(!notices.pending());
    std::puts("monitor 2000 ms sampling exact across uint32 wrap and after close");
    return true;
}

// Production ordering: auto-lock before app/network poll; power gates
// transfers. At a simultaneous deadline the old screen must not see input.
bool coincident_deadlines() {
    clock_ms = (1ULL << 32) - 30000;
    Rig r(UnlockDestination::apps, AutoLock::minute1);
    CHECK(r.stopwatch() && r.key(K::enter) && r.flow.apps().running());
    const auto origin = clock_ms;
    PowerManager power;
    power.reset(clock_ms);
    CHECK(power.configure({5,60,20}, clock_ms));
    power.set_critical(CriticalTask::serial, true, clock_ms);
    for (int i = 1; i <= 59; ++i) {
        clock_ms = origin + static_cast<std::uint64_t>(i) * 1000;
        CHECK(!r.flow.poll_auto_lock());
        CHECK(!power.update(clock_ms) && power.transfers_allowed());
        const auto before_poll = reads;
        CHECK(r.flow.poll_app() && r.flow.apps().seconds() == static_cast<unsigned>(i));
        CHECK(reads - before_poll <= 3);
    }
    // Critical work must not bypass authentication, even on a stopwatch tick.
    clock_ms = origin + 60000;
    CHECK(r.key(K::enter) && r.flow.screen() == S::lock && r.flow.password_length() == 0);
    CHECK(r.flow.app_lifecycle().state() == AppState::suspended && r.flow.apps().running());
    const auto locked_reads = reads;
    CHECK(!r.flow.poll_app() && r.flow.apps().seconds() == 59 && reads == locked_reads);
    CHECK(!power.update(clock_ms) && power.transfers_allowed());
    power.set_critical(CriticalTask::serial, false, clock_ms);
    CHECK(power.deadline() == clock_ms + 5000);
    clock_ms += 59999;
    CHECK(power.update(clock_ms) && power.state() == PowerState::idle_short);
    CHECK(!r.flow.poll_auto_lock() && !r.flow.poll_app());
    ++clock_ms;
    CHECK(power.update(clock_ms) && power.state() == PowerState::idle_long);
    CHECK(power.activity(clock_ms)); // first event consumed, not delivered
    CHECK(r.flow.password_length() == 0 && r.flow.screen() == S::lock);
    CHECK(r.run(u"wrong") && r.flow.screen() == S::lock && !r.flow.poll_app());
    CHECK(r.run(u"ok") && r.flow.screen() == S::app_tool && r.flow.apps().running());
    CHECK(r.flow.poll_app() && r.flow.apps().seconds() == 120);
    CHECK(r.key(K::enter) && !r.flow.apps().running());
    CHECK(power.measurement(clock_ms).wakes == 1);
    CHECK(r.store.writes == 0 && reboots == 0);
    std::puts("59 tick polls; expiry wins at 60 s; serial hold cannot bypass lock; one wake; resumed timer 120 s");
    return true;
}

bool wait_lock() {
    clock_ms = (1ULL << 32) - 500;
    Rig r(UnlockDestination::terminal, AutoLock::minute1);
    CHECK(r.run(u"ok") && r.run(u"sleep 60") && r.flow.shell().utility_running());
    const auto origin = clock_ms;
    for (unsigned i = 0; i < 128; ++i) {
        clock_ms = origin + i * 400;
        CHECK(!r.flow.poll_auto_lock() && !r.flow.poll_network());
    }
    clock_ms = origin + 60000;
    CHECK(r.flow.poll_auto_lock() && r.flow.screen() == S::lock);
    const auto locked_reads = reads;
    CHECK(!r.flow.poll_network() && r.flow.shell().utility_running() && reads == locked_reads);
    CHECK(r.run(u"ok") && r.flow.screen() == S::terminal);
    CHECK(r.flow.poll_network() && r.line() == "Espera terminada" && !r.flow.poll_network());
    CHECK(r.run(u"sleep 60") && r.key(K::escape) && r.line() == "Espera cancelada");
    CHECK(!r.flow.shell().utility_running() && !r.flow.poll_network());
    CHECK(r.run(u"uptime"));
    CHECK(r.store.writes == 0 && reboots == 0);
    std::puts("128 bounded wait polls; lock before completion; authenticated resume and immediate cancellation");
    return true;
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const std::string_view scenario = argv[1];
    if (scenario == "wall-clock") return wall_clock() ? 0 : 1;
    if (scenario == "stopwatch") return stopwatch() ? 0 : 1;
    if (scenario == "rollback") return rollback() ? 0 : 1;
    if (scenario == "monitor-wrap") return monitor_wrap() ? 0 : 1;
    if (scenario == "coincident-deadlines") return coincident_deadlines() ? 0 : 1;
    if (scenario == "wait-lock") return wait_lock() ? 0 : 1;
    return 2;
}
