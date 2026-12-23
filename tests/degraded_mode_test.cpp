#include "basalt/degraded_mode.hpp"
#include "basalt/lock_flow.hpp"
#include <cstdio>
#include <string_view>

using namespace basalt;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); return 1; } } while (false)

std::uint64_t clock_ms() noexcept { return 1000; }

int main() {
    using C = DegradedCause;
    using T = DegradedChange;
    DegradedMode mode;
    CHECK(!mode.active() && mode.documents_allowed());
    CHECK(mode.media(MediaDiagnostic::deferred) == T::unchanged);
    CHECK(mode.media(MediaDiagnostic::simulated) == T::unchanged);
    CHECK(mode.memory({}) == T::unchanged);
    CHECK(mode.memory(diagnostic_heap_critical + 1) == T::unchanged);
    CHECK(mode.memory(diagnostic_heap_critical) == T::entered && mode.has(C::ram));
    CHECK(!mode.documents_allowed() && mode.memory({}) == T::unchanged);
    CHECK(mode.memory(diagnostic_heap_warn - 1) == T::unchanged);
    CHECK(mode.memory(diagnostic_heap_warn) == T::recovered && mode.documents_allowed());
    CHECK(mode.media(MediaDiagnostic::mount_unavailable) == T::entered);
    CHECK(mode.media(MediaDiagnostic::metadata_pending) == T::unchanged && mode.has(C::sd));
    CHECK(mode.wifi(true) == T::entered && mode.has(C::wifi));
    CHECK(mode.media(MediaDiagnostic::metadata_fault) == T::unchanged);
    CHECK(mode.media(MediaDiagnostic::ready) == T::recovered && mode.documents_allowed());
    CHECK(mode.wifi(false) == T::recovered && !mode.active());

    EventLog journal;
    LockFlow flow([](const void*, std::u16string_view pin) noexcept {return pin == u"qa";}, nullptr);
    flow.set_clocks(clock_ms, nullptr);
    flow.set_event_log(&journal);
    auto run = [&](std::u16string_view input) {
        for (auto c : input) if (!flow.type(c)) return false;
        return flow.press(LockKey::enter);
    };
    CHECK(flow.observe_media_health(MediaDiagnostic::metadata_fault));
    CHECK(!flow.observe_media_health(MediaDiagnostic::metadata_fault) && journal.size() == 1);
    CHECK(flow.screen() == LockScreen::lock && flow.header_notice() == HeaderNotice::none);
    CHECK(run(u"bad") && flow.screen() == LockScreen::lock);
    CHECK(run(u"qa") && flow.screen() == LockScreen::menu);
    CHECK(flow.header_notice() == HeaderNotice::degraded_sd);
    CHECK(flow.press(LockKey::down) && flow.press(LockKey::enter));
    CHECK(flow.screen() == LockScreen::menu);
    CHECK(flow.press(LockKey::up) && flow.press(LockKey::enter));
    CHECK(flow.screen() == LockScreen::terminal);
    CHECK(run(u"open archivos") && flow.screen() == LockScreen::terminal);
    CHECK(flow.shell().output() == ShellOutput::error);
    CHECK(run(u"less /sd/a") && flow.shell().output() == ShellOutput::error);
    CHECK(run(u"edit /sd/a") && flow.shell().output() == ShellOutput::error);
    CHECK(run(u"monitor") && flow.screen() == LockScreen::monitor);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::terminal);
    CHECK(flow.observe_memory_margin(0) && flow.header_notice() == HeaderNotice::degraded_multiple);
    CHECK(flow.observe_wifi_health(true) && flow.degraded_mode().has(C::wifi));
    CHECK(!flow.observe_media_health(MediaDiagnostic::metadata_pending));
    CHECK(flow.observe_media_health(MediaDiagnostic::ready) && !flow.degraded_mode().has(C::sd));
    CHECK(!flow.observe_memory_margin(diagnostic_heap_warn - 1));
    CHECK(flow.observe_memory_margin(diagnostic_heap_warn) && flow.header_notice() == HeaderNotice::degraded_wifi);
    CHECK(flow.degraded_mode().documents_allowed());
    CHECK(flow.observe_wifi_health(false) && flow.header_notice() == HeaderNotice::none);
    CHECK(journal.size() == 6 && journal.newest(0)->code == EventCode::recovered_wifi);
    CHECK(journal.newest(1)->code == EventCode::recovered_ram);
    CHECK(run(u"open archivos") && flow.screen() == LockScreen::files);
    // Loss of margin must not forcibly close currently open work.
    CHECK(flow.observe_memory_margin(0) && flow.screen() == LockScreen::files);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::terminal);
    CHECK(run(u"eventos") && flow.shell().output() == ShellOutput::text);
}
