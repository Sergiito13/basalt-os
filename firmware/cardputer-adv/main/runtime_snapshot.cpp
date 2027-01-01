#include "runtime_snapshot.hpp"
#include "basalt/session_ui.hpp"

namespace basalt::device {
UiState snapshot(const LockFlow &flow, bool cursor, const char *notice) {
    auto state = session_ui_state(flow);
    state.cursor = cursor;
    state.physical_keyboard = true;
    const auto *clock = flow.clock_display();
    state.clock = clock ? clock->time.data() : nullptr;
    state.date = clock ? clock->label.data() : "";
    state.lock_notice = notice;
    state.terminal = &flow.shell();
    state.files = &flow.files();
    state.editor = &flow.editor();
    state.viewer = &flow.viewer();
    if (state.screen == Screen::settings)
        state.settings_brightness = flow.brightness();
    state.monitor = &flow.monitor();
    // Hardware PWM replaces simulator pixel dimming.
    return state;
}
} // namespace basalt::device
