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
        screen_ = LockScreen::unavailable;
        return true;
    case LockKey::left:
        if (selection_ % 4 != 0) {
            --selection_;
        }
        break;
    case LockKey::right:
        if (selection_ % 4 != 3) {
            ++selection_;
        }
        break;
    case LockKey::up:
        if (selection_ >= 4) {
            selection_ -= 4;
        }
        break;
    case LockKey::down:
        if (selection_ < 4) {
            selection_ += 4;
        }
        break;
    case LockKey::backspace:
        break;
    }
    return previous != selection_;
}

} // namespace basalt
