#include "runtime_snapshot.hpp"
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
    return state.screen == Screen::lock && state.cursor && state.lock_notice == nullptr ? 0 : 1;
}
