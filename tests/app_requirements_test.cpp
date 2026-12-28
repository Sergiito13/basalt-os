#include "basalt/lock_flow.hpp"
#include "basalt/session_ui.hpp"

#include <array>
#include <cstdio>
#include <string_view>

using namespace basalt;
using R = RequirementResource;
using S = CapabilityState;
using K = LockKey;
using A = AppRequirement;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); return false; } } while (false)

namespace {
bool verify(const void *, std::u16string_view pin) noexcept { return pin == u"ok"; }
std::uint64_t clock_ms() noexcept { return 1000; }

bool type_submit(LockFlow &flow, std::u16string_view text) {
    for (auto c : text) if (!flow.type(c)) return false;
    return flow.press(K::enter);
}

bool memory_budget() {
    AppMemoryAdmission budget;
    CHECK(budget.state() == AppMemoryState::unknown);
    CHECK(budget.allows(document_app_memory));
    for (unsigned i = 0; i < 1000; ++i) {
        CHECK(budget.observe(document_app_memory.additional_headroom_bytes - 1));
        CHECK(!budget.allows(document_app_memory) && budget.allows(fixed_app_memory));
        CHECK(!budget.observe(document_app_memory.additional_headroom_bytes));
        CHECK(budget.observe({}) && budget.state() == AppMemoryState::unknown_limited);
        CHECK(!budget.allows(document_app_memory));
        CHECK(budget.observe(admission_recovery_bytes - 1) && budget.state() == AppMemoryState::limited);
        CHECK(budget.observe(admission_recovery_bytes) && budget.allows(document_app_memory));
    }
    CHECK(budget.observe({}) && budget.allows(document_app_memory));
    CHECK(budget.observe(0) && !budget.allows(document_app_memory));
    for (const auto &app : installed_apps) CHECK(budget.allows(app.memory));
    return true;
}

bool unit_policy() {
    SystemControls controls{};
    CHECK(controls.requirements(A::none).allowed);
    CHECK(controls.requirements(A::clock).resource == R::clock && !controls.requirements(A::clock).allowed);
    controls.monotonic_ms = clock_ms;
    CHECK(controls.requirements(A::clock).allowed);
    constexpr S states[]{S::unknown, S::pending, S::observed, S::simulated,
                         S::unavailable, S::failed, S::unsupported};
    for (auto value : states) {
        controls.hardware.set(HardwareCapability::wifi, value);
        auto wifi = controls.requirements(A::optional_wifi);
        CHECK(wifi.allowed && wifi.resource == R::wifi && wifi.state == value && requirement_note(wifi));
        controls.hardware.set(HardwareCapability::storage, value);
        auto storage = controls.requirements(A::documents);
        CHECK(storage.allowed == (value != S::unavailable && value != S::failed));
        CHECK(storage.resource == R::storage && storage.state == value);
        CHECK(storage.allowed == controls.documents_allowed());
        CHECK((value == S::observed) == (requirement_note(storage) == nullptr));
    }
    controls.degraded.media(MediaDiagnostic::metadata_fault);
    for (auto value : states) {
        controls.hardware.set(HardwareCapability::storage, value);
        auto storage = controls.requirements(A::documents);
        CHECK(!storage.allowed && requirement_note(storage));
    }
    controls.hardware.media(MediaDiagnostic::metadata_pending, false);
    auto blocked = controls.requirements(A::documents);
    CHECK(!blocked.allowed && blocked.state == S::pending);
    controls.degraded.memory(diagnostic_heap_critical);
    CHECK(controls.requirements(A::documents).resource == R::memory);
    CHECK(!controls.documents_allowed());
    controls.degraded.memory(diagnostic_heap_warn);
    CHECK(!controls.documents_allowed());
    controls.degraded.media(MediaDiagnostic::ready);
    CHECK(controls.documents_allowed());
    CHECK(controls.requirements(A::none).allowed);
    for (const auto &app : installed_apps) {
        const auto expected = app.id == AppId::stopwatch ? A::clock :
                              app.id == AppId::network ? A::optional_wifi : A::none;
        CHECK(app.requirement == expected);
    }
    return true;
}

std::uint64_t digest(const UiState &state, int first, int last) {
    std::array<std::uint16_t, screen_width + 2> row{};
    std::uint64_t hash = 14695981039346656037ull;
    for (int y = first; y < last; ++y) {
        row.fill(0x5a5a);
        render_row(state, y, row.data() + 1);
        if (row.front() != 0x5a5a || row.back() != 0x5a5a) return 0;
        for (int x = 1; x <= screen_width; ++x) { hash ^= row[x]; hash *= 1099511628211ull; }
    }
    return hash;
}

bool launcher_and_terminal() {
    LockFlow flow(verify, nullptr);
    CHECK(type_submit(flow, u"bad") && flow.screen() == LockScreen::lock);
    CHECK(type_submit(flow, u"ok") && flow.screen() == LockScreen::menu);
    CHECK(flow.press(K::down));
    auto initial = session_ui_state(flow);
    CHECK(initial.document_requirement.state == S::unknown && initial.document_requirement.allowed);
    const auto unknown = digest(initial, 56, 64);
    CHECK(unknown);
    CHECK(flow.observe_memory_margin(document_app_memory.additional_headroom_bytes - 1));
    CHECK(!flow.document_requirement().allowed && flow.document_requirement().resource == R::memory);
    CHECK(digest(session_ui_state(flow), 56, 64) != unknown);
    CHECK(flow.press(K::enter) && flow.screen() == LockScreen::menu);
    CHECK(flow.press(K::up) && flow.press(K::enter) && flow.screen() == LockScreen::terminal);
    CHECK(type_submit(flow, u"edit /sd/test") && flow.shell().output() == ShellOutput::error);
    CHECK(std::string_view(flow.shell().lines()[0].value.data()) == "RAM: margen bajo");
    CHECK(type_submit(flow, u"less /sd/test") && flow.shell().output() == ShellOutput::error);
    CHECK(type_submit(flow, u"open archivos") && flow.shell().output() == ShellOutput::error);
    CHECK(flow.press(K::escape) && flow.screen() == LockScreen::menu);
    CHECK(flow.observe_memory_margin(admission_recovery_bytes));
    CHECK(flow.press(K::down));
    CHECK(flow.observe_media_health(MediaDiagnostic::metadata_pending));
    CHECK(!flow.observe_media_health(MediaDiagnostic::metadata_pending));
    CHECK(flow.document_requirement().allowed && flow.document_requirement().state == S::pending);
    CHECK(flow.observe_media_health(MediaDiagnostic::metadata_fault));
    auto failed = session_ui_state(flow);
    CHECK(!failed.document_requirement.allowed && failed.document_requirement.state == S::failed);
    CHECK(digest(failed, 56, 64) != unknown);
    CHECK(flow.press(K::enter) && flow.screen() == LockScreen::menu);
    CHECK(flow.press(K::up) && flow.press(K::enter) && flow.screen() == LockScreen::terminal);
    CHECK(type_submit(flow, u"open archivos") && flow.shell().output() == ShellOutput::error);
    CHECK(std::string_view(flow.shell().lines()[0].value.data()) == "microSD: fallo");
    CHECK(type_submit(flow, u"edit /sd/test") && flow.shell().output() == ShellOutput::error);
    CHECK(type_submit(flow, u"less /sd/test") && flow.shell().output() == ShellOutput::error);
    CHECK(flow.press(K::escape) && flow.screen() == LockScreen::menu);
    CHECK(flow.observe_memory_margin(diagnostic_heap_critical));
    CHECK(flow.document_requirement().resource == R::memory);
    CHECK(flow.press(K::down) && flow.press(K::down) && flow.press(K::enter));
    CHECK(flow.screen() == LockScreen::apps && flow.selected_app_requirement().allowed);
    CHECK(flow.press(K::enter) && flow.screen() == LockScreen::app_tool);
    CHECK(flow.type(u'2') && flow.type(u'+') && flow.type(u'2') && flow.press(K::enter));
    CHECK(std::string_view(flow.apps().result()) == "4");
    CHECK(flow.press(K::escape) && flow.press(K::right));
    auto no_clock = session_ui_state(flow);
    CHECK(!no_clock.app_requirement.allowed && no_clock.app_requirement.resource == R::clock);
    const auto blocked_clock = digest(no_clock, 19, 27);
    CHECK(flow.press(K::enter) && flow.screen() == LockScreen::recovery);
    CHECK(flow.app_lifecycle().last_exit() == AppExit::launch_failed && !flow.apps().running());
    CHECK(flow.press(K::escape) && flow.screen() == LockScreen::apps);
    flow.set_clocks(clock_ms, nullptr);
    CHECK(flow.selected_app_requirement().allowed && digest(session_ui_state(flow), 19, 27) != blocked_clock);
    CHECK(flow.press(K::enter) && flow.screen() == LockScreen::app_tool);
    CHECK(flow.press(K::escape) && flow.press(K::left) && flow.press(K::down) && flow.press(K::down));
    CHECK(flow.apps().selected() == AppId::network);
    CHECK(flow.selected_app_requirement().state == S::unsupported && flow.selected_app_requirement().allowed);
    const auto no_wifi = digest(session_ui_state(flow), 19, 27);
    CHECK(flow.observe_wifi_health(false));
    CHECK(flow.selected_app_requirement().state == S::observed);
    CHECK(!flow.observe_wifi_health(false));
    CHECK(flow.observe_wifi_health(true));
    CHECK(flow.selected_app_requirement().state == S::failed && digest(session_ui_state(flow), 19, 27) != no_wifi);
    CHECK(flow.press(K::enter) && flow.screen() == LockScreen::net_diag);
    CHECK(flow.press(K::escape) && flow.press(K::right) && flow.apps().selected() == AppId::subnet);
    CHECK(flow.press(K::enter) && flow.screen() == LockScreen::app_tool);
    CHECK(flow.press(K::escape) && flow.press(K::escape));
    CHECK(flow.observe_memory_margin(diagnostic_heap_warn));
    CHECK(flow.observe_media_health(MediaDiagnostic::ready));
    CHECK(flow.document_requirement().allowed);
    CHECK(flow.press(K::up) && flow.press(K::enter) && flow.screen() == LockScreen::files);
    return true;
}
} // namespace

int main() {
    static_assert(sizeof(LockFlow) <= 12288);
    static_assert(sizeof(ResourceMonitor) <= 480);
    std::printf("RequirementCheck=%zu InstalledApp=%zu LockFlow=%zu Monitor=%zu UiState=%zu\n",
                sizeof(RequirementCheck), sizeof(InstalledApp), sizeof(LockFlow), sizeof(ResourceMonitor),
                sizeof(UiState));
    return memory_budget() && unit_policy() && launcher_and_terminal() ? 0 : 1;
}
