#include "preview_state.hpp"
#include "windows_credential.hpp"

#include <windows.h>

#include <array>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>

namespace {
using namespace basalt;
using namespace basalt::preview;

bool check_panels() {
    LockOverlay panel = LockOverlay::none;
    const auto press = [&](PanelKey key, PanelAction result, LockOverlay expected) {
        return handle_panel(panel, key) == result && panel == expected;
    };
    return press(PanelKey::control, PanelAction::consume, LockOverlay::help) &&
           press(PanelKey::enter, PanelAction::consume, LockOverlay::help) &&
           press(PanelKey::other, PanelAction::consume, LockOverlay::help) &&
           press(PanelKey::control, PanelAction::consume, LockOverlay::none) &&
           press(PanelKey::escape, PanelAction::consume, LockOverlay::power) &&
           press(PanelKey::control, PanelAction::consume, LockOverlay::power) &&
           press(PanelKey::escape, PanelAction::consume, LockOverlay::none) &&
           press(PanelKey::enter, PanelAction::pass, LockOverlay::none) &&
           press(PanelKey::escape, PanelAction::consume, LockOverlay::power) &&
           press(PanelKey::enter, PanelAction::close_preview, LockOverlay::power);
}

using Frame = std::array<std::uint16_t, screen_width * screen_height>;

struct Frames {
    Frame lock, masked, menu, moved, scratch;
};

const Frame &render(const LockFlow &flow, Frame &frame) {
    frame.fill(0);
    const auto state = ui_state(flow);
    for (int y = 0; y < screen_height; ++y) {
        render_row(state, y, frame.data() + y * screen_width);
    }
    return frame;
}

void type(LockFlow &flow, std::u16string_view password) {
    for (const auto code : password) {
        flow.type(code);
    }
}

bool run(const std::filesystem::path &path) {
    // These example inputs are used only with a disposable test record.
    constexpr std::u16string_view correct = u"Harness-\u00f1-\U0001f331";
    constexpr std::u16string_view wrong = u"Harness-Wrong";
    Credential loaded;
    if (load_credential(path, loaded) != CredentialStatus::missing ||
        verify_credential(&loaded, correct)) {
        return false;
    }
    Credential created;
    if (!create_credential(correct, created) || !save_credential(path, created, false) ||
        save_credential(path, created, false) ||
        load_credential(path, loaded) != CredentialStatus::ready) {
        return false;
    }
    LockFlow flow(verify_credential, &loaded);
    // Keep full-screen buffers off the Windows Debug stack.
    const auto frames = std::make_unique<Frames>();
    auto &scratch = frames->scratch;
    const auto &lock = render(flow, frames->lock);
    type(flow, wrong);
    const auto &masked = render(flow, frames->masked);
    LockFlow same_length(nullptr, nullptr);
    for (std::size_t index = 0; index < wrong.size(); ++index) {
        same_length.type(u'x');
    }
    if (lock == masked || masked != render(same_length, scratch)) {
        return false;
    }
    flow.press(LockKey::enter);
    if (flow.screen() != LockScreen::lock || !flow.invalid() || flow.password_length() ||
        render(flow, scratch) == lock) {
        return false;
    }
    type(flow, correct);
    flow.press(LockKey::enter);
    if (flow.screen() != LockScreen::menu) {
        return false;
    }
    const auto &menu = render(flow, frames->menu);
    for (int i = 0; i < 5; ++i) flow.press(LockKey::down);
    if (flow.selection() != 5 || render(flow, scratch) == menu) {
        return false;
    }
    const auto &moved = render(flow, frames->moved);
    flow.press(LockKey::enter);
    if (flow.screen() != LockScreen::unavailable || render(flow, scratch) == moved) {
        return false;
    }
    flow.press(LockKey::escape);
    if (render(flow, scratch) != moved) {
        return false;
    }
    flow.press(LockKey::escape);
    if (flow.screen() != LockScreen::lock || render(flow, scratch) != lock) {
        return false;
    }

    Credential replacement;
    if (!create_credential(wrong, replacement) || replacement.salt == created.salt ||
        !save_credential(path, replacement, true) ||
        load_credential(path, loaded) != CredentialStatus::ready) {
        return false;
    }
    type(flow, correct);
    flow.press(LockKey::enter);
    if (flow.screen() != LockScreen::lock || !flow.invalid()) {
        return false;
    }
    type(flow, wrong);
    flow.press(LockKey::enter);
    if (flow.screen() != LockScreen::menu) {
        return false;
    }
    std::ofstream(path, std::ios::binary | std::ios::app).put('x');
    if (load_credential(path, loaded) != CredentialStatus::invalid ||
        verify_credential(&loaded, wrong)) {
        return false;
    }
    std::ofstream(path, std::ios::binary | std::ios::trunc).put('x');
    return load_credential(path, loaded) == CredentialStatus::invalid &&
           !verify_credential(&loaded, wrong);
}

} // namespace

int main() {
    const auto directory = std::filesystem::current_path() /
                           (L"preview-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                            std::to_wstring(GetTickCount64()));
    if (!std::filesystem::create_directory(directory)) {
        return 1;
    }
    const auto path = directory / L"credential.bin";
    const bool passed = run(path) && check_panels();
    std::filesystem::remove(path);
    std::filesystem::remove(directory);
    if (!passed) {
        std::cerr << "Preview credential, navigation or rendering invariant failed\n";
    }
    return passed ? 0 : 1;
}
