#pragma once

#include "basalt/lock_flow.hpp"

#include <windows.h>

#include <optional>

namespace basalt::preview {

// Win32 virtual keys only. The window still handles focus, wake, AltGr and repeat.
inline std::optional<LockKey> editor_key(WPARAM key, bool control, bool shift) noexcept {
    if (control) {
        switch (key) {
        case 'C':
            return LockKey::editor_copy;
        case 'X':
            return LockKey::editor_cut;
        case 'V':
            return LockKey::editor_paste;
        case 'Z':
            return shift ? LockKey::editor_redo : LockKey::editor_undo;
        case 'Y':
            return LockKey::editor_redo;
        case 'F':
            return LockKey::editor_find;
        case 'H':
            return LockKey::editor_replace;
        case 'G':
            return LockKey::editor_go;
        case 'S':
            return LockKey::commands;
        default:
            break;
        }
    }
    if (shift) {
        switch (key) {
        case VK_LEFT:
            return LockKey::select_left;
        case VK_RIGHT:
            return LockKey::select_right;
        case VK_UP:
            return LockKey::select_up;
        case VK_DOWN:
            return LockKey::select_down;
        default:
            break;
        }
    }
    if (key == VK_DELETE)
        return LockKey::editor_delete;
    return std::nullopt;
}

inline std::optional<LockKey> session_key(WPARAM key, unsigned modifiers) noexcept {
    return key == VK_F8 && modifiers == 0 ? std::optional<LockKey>{LockKey::sessions} : std::nullopt;
}

inline std::optional<LockKey> lock_key(WPARAM key, bool control) noexcept {
    switch (key) {
    case VK_F1:
        return LockKey::help;
    case VK_F2:
        return LockKey::commands;
    case VK_F3:
        return LockKey::clear;
    case VK_TAB:
        return LockKey::tab;
    case VK_PRIOR:
        return LockKey::output_older;
    case VK_NEXT:
        return LockKey::output_newer;
    case VK_HOME:
        return LockKey::line_home;
    case VK_END:
        return LockKey::line_end;
    case VK_DELETE:
        return control ? std::optional<LockKey>{LockKey::erase_word_right} : std::nullopt;
    case 'R':
        return control ? std::optional<LockKey>{LockKey::history_search} : std::nullopt;
    case VK_BACK:
        return control ? LockKey::erase_word_left : LockKey::backspace;
    case VK_RETURN:
        return LockKey::enter;
    case VK_ESCAPE:
        return LockKey::escape;
    case VK_LEFT:
        return control ? LockKey::word_left : LockKey::left;
    case VK_RIGHT:
        return control ? LockKey::word_right : LockKey::right;
    case VK_UP:
        return LockKey::up;
    case VK_DOWN:
        return LockKey::down;
    default:
        return std::nullopt;
    }
}

} // namespace basalt::preview
