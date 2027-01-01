#include "basalt/lock_flow.hpp"
#include <cstdio>
#include <limits>
#include <string_view>

using namespace basalt;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (false)
namespace {
std::uint64_t ticks = 10000;
std::int64_t wall = 1798761600;
std::uint64_t mono() noexcept { return ticks; }
std::int64_t host() noexcept { return wall; }
bool run(Shell &shell, std::string_view text) {
    for (const char c : text) if (!shell.type(c)) return false;
    shell.submit();
    return true;
}
std::string_view line(const Shell &shell, int n=0) { return shell.lines()[n].value.data(); }
}
int main() {
    Shell unconfigured;
    CHECK(run(unconfigured,"date zone canarias") && line(unconfigured)=="Reloj no disponible");
    SystemClock clock;
    CHECK(!clock.reading(ticks).available() && !clock.display(ticks));
    SystemControls controls{};
    controls.monotonic_ms=mono;
    controls.system_clock=&clock; controls.clock_service_registered=true;
    Shell shell{Card{},&controls};
    CHECK(run(shell,"date") && line(shell)=="Fecha no disponible");
    CHECK(run(shell,"date set 2027-01-01 00:00:00") && !clock.reading(ticks).available());
    CHECK(run(shell,"fecha set 2027-01-01 00:00:00 confirm"));
    CHECK(line(shell)=="2027-01-01 00:00:00 UTC" && line(shell,1)=="2027-01-01 00:00");
    CHECK(line(shell,3)=="Fuente: ajuste manual" && line(shell,4)=="TLS: tiempo no verificado");
    CHECK(!clock.reading(ticks).security_verified());
    CHECK(clock.display(ticks) && std::string_view{clock.display(ticks)->time.data()}=="00:00");
    ticks+=61000;
    CHECK(run(shell,"date") && line(shell)=="2027-01-01 00:01:01 UTC");
    CHECK(run(shell,"date zone madrid") && line(shell,1)=="2027-01-01 01:01");
    CHECK(run(shell,"date zone nonsense") && shell.output()==ShellOutput::error && clock.zone()==ClockZone::madrid);
    for (auto bad : {"2027-02-29 12:00:00", "2024-02-30 12:00:00", "2027-13-01 00:00:00",
                     "2027-01-01 24:00:00","2027-01-01 12:60:00","2027-01-01 12:00:60","2100-01-01 00:00:00",
                     "1999-12-31 00:00:00","2027-00-01 00:00:00","2027-01-00 00:00:00"}) {
        CHECK(!clock.set_utc(bad,ticks));
    }
    CHECK(clock.reading(ticks).available());
    CHECK(clock.set_utc("2024-02-29 23:59:59",ticks));
    ++ticks; ticks+=999;
    CHECK(run(shell,"date") && line(shell)=="2024-03-01 00:00:00 UTC");
    // DST begins and ends at 01:00 UTC on the last Sundays in March/October.
    CHECK(clock.set_zone("canarias") && clock.set_utc("2027-03-28 00:59:59",ticks));
    CHECK(std::string_view{clock.display(ticks)->time.data()}=="00:59");
    ticks+=1000;
    CHECK(std::string_view{clock.display(ticks)->time.data()}=="02:00");
    CHECK(clock.set_zone("madrid") && std::string_view{clock.display(ticks)->time.data()}=="03:00");
    CHECK(clock.set_zone("canarias") && clock.set_utc("2027-10-31 00:59:59",ticks));
    CHECK(std::string_view{clock.display(ticks)->time.data()}=="01:59");
    ticks+=1000;
    CHECK(std::string_view{clock.display(ticks)->time.data()}=="01:00");
    CHECK(!clock.reading(ticks-1).available());
    CHECK(!clock.reading(ticks+1).available()); // A rollback requires explicit resync.
    CHECK(clock.set_utc("2099-12-31 23:59:59",ticks));
    CHECK(clock.reading(ticks).available() && !clock.reading(ticks+1000).available());
    CHECK(!clock.reading(std::numeric_limits<std::uint64_t>::max()).available());
    CHECK(clock.set_utc("2027-01-01 00:00:00",ticks));
    CHECK(run(shell,"date clear") && clock.reading(ticks).available());
    CHECK(run(shell,"date clear confirm") && !clock.reading(ticks).available());
    SystemClock simulated{host};
    CHECK(simulated.reading(ticks).source==ClockSource::host);
    CHECK(!simulated.reading(ticks).security_verified());
    wall=0;
    CHECK(!simulated.reading(ticks).available());
    wall=1798761600;
    CHECK(simulated.set_utc("2027-04-02 12:00:00",ticks));
    CHECK(simulated.reading(ticks).source==ClockSource::manual && wall==1798761600);
    simulated.clear();
    CHECK(simulated.reading(ticks).source==ClockSource::host);
    // Session-path projection, legacy provider compatibility and RAM limit.
    LockFlow flow{[](const void *, std::u16string_view pin) noexcept { return pin == u"ok"; }, nullptr, Card{}, true};
    flow.set_clocks(mono,host);
    CHECK(!flow.clock_display());
    flow.set_system_clock(simulated);
    CHECK(flow.clock_display());
    flow.set_clocks(mono,host);
    CHECK(!flow.clock_display());
    static_assert(sizeof(LockFlow)<12288);
    std::printf("LockFlow=%zu SystemClock=%zu; manual UTC, leap dates, DST, rollback, source and confirmation verified\n",
                sizeof(LockFlow),sizeof(SystemClock));
    return 0;
}
