#include "basalt/lock_flow.hpp"

#include <iostream>

namespace {

bool verify(const void *context, std::u16string_view input) noexcept {
    return input == *static_cast<const std::u16string_view *>(context);
}

bool check_flow() {
    using namespace basalt;
    const std::u16string_view password = u"test";
    LockFlow flow(verify, &password);
    if (flow.screen() != LockScreen::lock || flow.press(LockKey::escape)) {
        return false;
    }
    for (std::size_t index = 0; index < LockInput::capacity; ++index) {
        if (!flow.type(u'x')) {
            return false;
        }
    }
    if (flow.type(u'x') || flow.password_length() != static_cast<int>(LockInput::capacity) ||
        !flow.press(LockKey::enter) || !flow.invalid() || flow.password_length() ||
        flow.screen() != LockScreen::lock) {
        return false;
    }
    for (char16_t code : password) {
        flow.type(code);
    }
    if (flow.invalid() || !flow.type(u'x') || !flow.press(LockKey::backspace) ||
        !flow.press(LockKey::enter) || flow.screen() != LockScreen::menu ||
        flow.password_length() || flow.selection() != 0 || flow.type(u'x')) {
        return false;
    }
    if (flow.press(LockKey::left) || flow.press(LockKey::up) || !flow.press(LockKey::right) ||
        !flow.press(LockKey::right) || !flow.press(LockKey::right) || flow.press(LockKey::right) ||
        flow.selection() != 3 || !flow.press(LockKey::down) || flow.press(LockKey::down) ||
        flow.selection() != 7 || !flow.press(LockKey::enter) ||
        flow.screen() != LockScreen::unavailable || flow.press(LockKey::left) ||
        !flow.press(LockKey::escape) || flow.screen() != LockScreen::menu ||
        flow.selection() != 7 || !flow.press(LockKey::left) || !flow.press(LockKey::up) ||
        flow.selection() != 2 || !flow.press(LockKey::escape) ||
        flow.screen() != LockScreen::lock) {
        return false;
    }
    flow.press(LockKey::enter);
    if (!flow.invalid() || flow.screen() != LockScreen::lock) {
        return false;
    }
    LockFlow closed(nullptr, nullptr);
    closed.type(u'x');
    closed.press(LockKey::enter);
    return closed.invalid() && closed.screen() == LockScreen::lock;
}

} // namespace

int main() {
    if (!check_flow()) {
        std::cerr << "Lock flow state or input invariant failed\n";
        return 1;
    }
    return 0;
}
