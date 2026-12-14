#include "basalt/lock_flow.hpp"

namespace basalt {

bool LockInput::append(char16_t character) noexcept {
    const char16_t high = pending_high_surrogate_;
    pending_high_surrogate_ = 0;
    if (character >= 0xd800 && character <= 0xdbff) {
        if (length_ + 2 <= capacity) {
            pending_high_surrogate_ = character;
        }
        return false;
    }
    if (character >= 0xdc00 && character <= 0xdfff) {
        if (!high) {
            return false;
        }
        data_[length_++] = high;
    } else if (character < u' ' || (character >= 0x7f && character <= 0x9f) ||
               length_ == capacity) {
        return false;
    }
    data_[length_++] = character;
    return true;
}

bool LockInput::backspace() noexcept {
    pending_high_surrogate_ = 0;
    if (length_ == 0) {
        return false;
    }
    const char16_t last = data_[--length_];
    data_[length_] = 0;
    if (last >= 0xdc00 && last <= 0xdfff && length_ && data_[length_ - 1] >= 0xd800 &&
        data_[length_ - 1] <= 0xdbff) {
        data_[--length_] = 0;
    }
    return true;
}

void LockInput::clear() noexcept {
    volatile char16_t *data = data_.data();
    for (std::size_t index = 0; index < capacity; ++index) {
        data[index] = 0;
    }
    length_ = 0;
    pending_high_surrogate_ = 0;
}

bool LockFlow::type(char16_t character) noexcept {
    if (screen_ == LockScreen::terminal) return shell_.type(character);
    if (screen_ != LockScreen::lock || !input_.append(character)) {
        return false;
    }
    invalid_ = false;
    return true;
}

bool LockFlow::press(LockKey key) noexcept {
    if (screen_ == LockScreen::lock) {
        if (key == LockKey::backspace) {
            return input_.backspace();
        }
        if (key == LockKey::enter) {
            const bool accepted =
                verify_ && !input_.value().empty() && verify_(credential_, input_.value());
            input_.clear();
            invalid_ = !accepted;
            if (accepted) {
                screen_ = LockScreen::menu;
                selection_ = 0;
            }
            return true;
        }
        return false;
    }
    if (screen_ == LockScreen::terminal) {
        switch (key) {
        case LockKey::up: return shell_.recall(true);
        case LockKey::down: return shell_.recall(false);
        case LockKey::left: return shell_.move(false);
        case LockKey::right: return shell_.move(true);
        case LockKey::tab: return shell_.complete();
        case LockKey::backspace: return shell_.backspace();
        case LockKey::help: shell_.show(ShellOutput::help); return true;
        case LockKey::commands: shell_.show(ShellOutput::commands); return true;
        case LockKey::clear: shell_.clear(); return true;
        case LockKey::enter: {
            const auto result = shell_.submit();
            if (result != Shell::Result::exit) return result == Shell::Result::redraw;
            break;
        }
        case LockKey::escape:
            if (shell_.confirming_remove()) {
                shell_.cancel_remove();
                return true;
            }
            break;
        default: return false;
        }
        shell_.reset();
        screen_ = LockScreen::menu;
        return true;
    }
    if (screen_ == LockScreen::unavailable) {
        if (key != LockKey::escape) {
            return false;
        }
        screen_ = LockScreen::menu;
        return true;
    }
    const int previous = selection_;
    switch (key) {
    case LockKey::escape:
        screen_ = LockScreen::lock;
        return true;
    case LockKey::enter:
        screen_ = selection_ == 0 ? LockScreen::terminal : LockScreen::unavailable;
        return true;
    case LockKey::left:
    case LockKey::right:
        break;
    case LockKey::up:
        selection_ = (selection_ + 7) % 8;
        break;
    case LockKey::down:
        selection_ = (selection_ + 1) % 8;
        break;
    case LockKey::backspace:
    case LockKey::help:
    case LockKey::commands:
    case LockKey::clear:
    case LockKey::tab:
        break;
    }
    return previous != selection_;
}

} // namespace basalt
