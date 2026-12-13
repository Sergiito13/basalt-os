#pragma once

#include "basalt/lock_flow.hpp"
#include "basalt/pixel_ui.hpp"

namespace basalt::preview {

inline UiState ui_state(const LockFlow &flow) noexcept {
    UiState state;
    switch (flow.screen()) {
    case LockScreen::lock:
        state.screen = Screen::lock;
        break;
    case LockScreen::menu:
        state.screen = Screen::menu;
        break;
    case LockScreen::unavailable:
        state.screen = Screen::unavailable;
        break;
    }
    state.selection = flow.selection();
    state.password_length = flow.password_length();
    state.invalid = flow.invalid();
    return state;
}

} // namespace basalt::preview
