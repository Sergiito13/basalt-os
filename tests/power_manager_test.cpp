#include "basalt/power_manager.hpp"
#include "basalt/power_store.hpp"
#include <cstdio>
#include <string_view>

using namespace basalt;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return false; } } while (false)

bool transitions() {
    PowerManager p;
    p.reset(100);
    CHECK(p.deadline() == 30100 && p.transfers_allowed());
    CHECK(!p.update(30099) && p.state() == PowerState::active);
    CHECK(p.update(30100) && p.state() == PowerState::idle_short && !p.transfers_allowed());
    CHECK(p.brightness(100) == 20 && p.brightness(10) == 10 && p.deadline() == 120100);
    CHECK(!p.activity(40000) && p.state() == PowerState::active && p.deadline() == 70000);
    CHECK(p.update(160000) && p.state() == PowerState::idle_long && p.brightness(100) == 0 && !p.deadline());
    CHECK(p.activity(161000) && p.transfers_allowed());
    p.presented(161004);
    CHECK(p.first_key_dispatched(2) && !p.first_key_dispatched(9));
    auto m = p.measurement(161004);
    CHECK(m.wakes == 1 && m.last_wake_to_paint_ms == 4 && m.first_key_dispatch_ms == 2);
    CHECK(m.dwell_ms[0] == 150004 && m.dwell_ms[1] == 9900 && m.dwell_ms[2] == 1000);
    CHECK(!p.configure({30, 30, 20}, 161005));
    CHECK(p.configure({15, 120, 10}, 161005) && p.deadline() == 176005);
    CHECK(!p.update(10) && p.deadline() == 15010);
    return true;
}

bool inhibitors() {
    PowerManager p;
    p.reset(0);
    p.set_critical(CriticalTask::build, true, 1);
    CHECK(p.inhibited() && !p.deadline() && !p.update(500000));
    p.set_critical(CriticalTask::serial, true, 500001);
    p.set_critical(CriticalTask::build, false, 500002);
    CHECK(p.inhibited() && !p.request_shutdown(ShutdownReason::requested, 500003));
    p.set_critical(CriticalTask::serial, false, 500004);
    CHECK(!p.inhibited() && p.deadline() == 530004);
    CHECK(p.update(530004) && p.state() == PowerState::idle_short);
    CHECK(p.request_shutdown(ShutdownReason::requested, 530005));
    CHECK(!p.off() && p.pending_shutdown() == ShutdownReason::requested);
    CHECK(!p.complete_checkpoint(false, 530006) && p.checkpoint_failed() && p.state() == PowerState::active);
    CHECK(p.request_shutdown(ShutdownReason::requested, 530007));
    CHECK(p.complete_checkpoint(true, 530008) && p.state() == PowerState::off);
    CHECK(p.activity(530009) && p.state() == PowerState::active);
    return true;
}

bool battery() {
    PowerManager p;
    p.reset(0);
    CHECK(!p.sample_battery(-1, 1) && !p.low_battery() && p.brightness(100) == 100);
    CHECK(p.sample_battery(15, 2) && p.low_battery() && p.brightness(100) == 10);
    CHECK(!p.sample_battery(18, 3) && p.low_battery());
    CHECK(p.sample_battery(20, 4) && !p.low_battery());
    p.set_critical(CriticalTask::serial, true, 5);
    CHECK(p.sample_battery(5, 6) && p.pending_shutdown() == ShutdownReason::battery);
    CHECK(!p.off() && p.brightness(100) == 10);
    CHECK(!p.complete_checkpoint(false, 7) && !p.off() && p.checkpoint_failed());
    CHECK(!p.sample_battery(4, 8) && p.pending_shutdown() == ShutdownReason::none);
    CHECK(p.request_shutdown(ShutdownReason::battery, 9));
    CHECK(p.complete_checkpoint(true, 10) && p.off());
    CHECK(p.activity(11) && p.state() == PowerState::off);
    CHECK(!p.sample_battery(-1, 12) && p.activity(13) && p.off());
    CHECK(p.sample_battery(25, 14) && p.activity(15) && p.state() == PowerState::active);
    return true;
}

bool records() {
    PowerSaved v{{15, 300, 30}, ResumeHint::apps, true};
    const auto durable = PowerStore::encode(v);
    PowerSaved read{};
    CHECK(PowerStore::decode(durable, read) && read == v);
    for (unsigned i = 0; i < durable.size(); ++i) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            auto damaged = durable;
            damaged[i] ^= static_cast<std::uint8_t>(1u << bit);
            CHECK(!PowerStore::decode(damaged, read) && read == v);
        }
    }
    CHECK(!PowerStore::decode(PowerStore::encode({{30, 20, 20}, ResumeHint::lock, false}), read));
    CHECK(!PowerStore::decode(PowerStore::encode({{}, ResumeHint::terminal, false}), read));
    return true;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const std::string_view mode(argv[1]);
    return (mode == "transitions" ? transitions() : mode == "inhibitors" ? inhibitors() :
        mode == "battery" ? battery() : mode == "records" ? records() : false) ? 0 : 1;
}
