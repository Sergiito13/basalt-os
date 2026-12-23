#include "peripheral_recovery.hpp"
#include "media_poll.hpp"

#include <array>
#include <cstdio>

using namespace basalt::device;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return 1; } } while (false)

int main() {
    PeripheralLease lease;
    unsigned child_calls = 0, bus_calls = 0;
    bool child_ok = false, bus_ok = false;
    auto child = [&] { ++child_calls; return child_ok; };
    auto bus = [&] { ++bus_calls; return bus_ok; };
    CHECK(!lease.pending() && !lease.ready());
    CHECK(lease.release(child, bus) && child_calls == 0 && bus_calls == 0);

    lease.acquired_bus();
    CHECK(lease.pending() && !lease.ready());
    CHECK(!lease.release(child, bus) && child_calls == 0 && bus_calls == 1);
    bus_ok = true;
    CHECK(lease.release(child, bus) && !lease.pending() && bus_calls == 2);

    lease.acquired_bus();
    lease.acquired_child();
    CHECK(!lease.ready()); // setup still in progress
    lease.enable();
    CHECK(lease.ready() && lease.pending());
    bus_ok = false;
    CHECK(!lease.release(child, bus) && !lease.ready() && lease.pending());
    CHECK(child_calls == 1 && bus_calls == 2); // never release parent with a live child
    child_ok = true;
    CHECK(!lease.release(child, bus) && lease.pending() && !lease.ready());
    CHECK(child_calls == 2 && bus_calls == 3);
    CHECK(!lease.release(child, bus) && child_calls == 2 && bus_calls == 4); // no duplicate child release
    bus_ok = true;
    CHECK(lease.release(child, bus) && child_calls == 2 && bus_calls == 5 && !lease.pending());
    // A replacement session may acquire fresh resources only after full teardown.
    lease.acquired_bus();
    lease.acquired_child();
    lease.enable();
    CHECK(lease.ready());
    CHECK(lease.release(child, bus) && !lease.ready() && child_calls == 3 && bus_calls == 6);

    // The production polling policy sees logical detachment even when physical
    // release fails. It never keeps polling the failed medium while locked.
    struct Media {
        PeripheralLease owner;
        bool detach_ok = false;
        unsigned mounts = 0, unmounts = 0;
        bool mounted() const { return owner.ready(); }
        void attach() { owner.acquired_bus(); owner.acquired_child(); owner.enable(); }
        void unmount() {
            ++unmounts;
            owner.release([&] { return detach_ok; }, [] { return true; });
        }
        void mount() {
            ++mounts;
            if (owner.pending()) { unmount(); if (owner.pending()) return; }
            attach();
        }
        basalt::Card::Error space(basalt::Card::Space &out) {
            out = {1024, 512};
            return basalt::Card::Error::none;
        }
    } media;
    MediaPoll poll;
    media.attach();
    CHECK(!poll.update(media, true, 0) && media.mounted());
    CHECK(poll.update(media, false, 10) && !media.mounted() && media.owner.pending());
    for (unsigned i = 11; i < 100; ++i) CHECK(!poll.update(media, false, i));
    CHECK(media.unmounts == 1 && media.mounts == 0);
    CHECK(!poll.update(media, true, 100) && media.mounts == 1 && !media.mounted());
    media.detach_ok = true;
    CHECK(!poll.update(media, true, 5099) && media.mounts == 1);
    CHECK(poll.update(media, true, 5100) && media.mounts == 2 && media.mounted());

    PeripheralRetry retry;
    constexpr std::array<std::uint32_t, 9> expected{3000, 6000, 12000, 24000, 48000, 60000, 60000, 60000, 60000};
    for (auto delay : expected) CHECK(retry.next(PeripheralRetry::stable_ms - 1) == delay);
    for (unsigned i = 0; i < 1000; ++i) CHECK(retry.next(0) == PeripheralRetry::maximum_ms);
    CHECK(retry.next(PeripheralRetry::stable_ms) == 3000);
    CHECK(retry.next(10) == 6000);
    CHECK(retry.next(100000) == 3000);
    CHECK(peripheral_fault_name(PeripheralFault::keyboard_lost) != nullptr);
    std::puts("Peripheral partial setup, failed cleanup, retained ownership and 1000 capped retry failures: OK");
    return 0;
}
