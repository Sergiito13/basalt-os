#include "runtime_snapshot.hpp"
#include "display.hpp"
#include "basalt/lock_flow.hpp"

#include <iostream>

int main() {
    using namespace basalt;
    const auto reject = [](const void*, std::u16string_view) noexcept { return false; };
    LockFlow flow(reject, nullptr);
    const char notice[] = "Synthetic notice";
    auto state = device::snapshot(flow, false, notice);
    if (state.screen != Screen::lock || !state.physical_keyboard || state.cursor ||
        state.clock != nullptr || state.lock_notice != notice || state.terminal != &flow.shell() ||
        state.files != &flow.files() || state.editor != &flow.editor() ||
        state.viewer != &flow.viewer() || state.monitor != &flow.monitor() ||
        state.apps != &flow.apps() || state.appearance != &flow.appearance()) {
        std::cerr << "Initial device snapshot changed\n";
        return 1;
    }
    state = device::snapshot(flow, true, nullptr);
    if (state.screen != Screen::lock || !state.cursor || state.lock_notice != nullptr) return 1;
    static std::uint64_t ticks = 10000;
    SystemClock clock;
    flow.set_clocks([]() noexcept { return ticks; },nullptr);
    flow.set_system_clock(clock);
    state=device::snapshot(flow,true,nullptr);
    if (state.clock || !clock.set_utc("2027-01-01 23:59:59",ticks)) return 1;
    state=device::snapshot(flow,true,nullptr);
    if (std::string_view{state.clock}!="23:59" || std::string_view{state.date}!="Vie, 01 Ene 2027") return 1;
    device::Refresh refresh;
    if (refresh.update(0,false,state)!=device::Redraw::full ||
        refresh.update(100,false,state)!=device::Redraw::none) return 1;
    ticks+=1000;
    state=device::snapshot(flow,true,nullptr);
    if (std::string_view{state.clock}!="00:00" || std::string_view{state.date}!="S\xc3\xa1" "b, 02 Ene 2027" ||
        refresh.update(1000,false,state)!=device::Redraw::full) return 1;
    if (refresh.update(1200,false,state)!=device::Redraw::none) return 1;
    clock.clear();
    state=device::snapshot(flow,true,nullptr);
    return !state.clock && refresh.update(1300,false,state)==device::Redraw::full ? 0 : 1;
}
