#include "preview_state.hpp"

#include <algorithm>
#include <iostream>

using namespace basalt;

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " #expr << '\n'; return 1; } } while (false)

static auto row(const UiState &state, int y) {
    std::array<std::uint16_t, screen_width> pixels{};
    render_row(state, y, pixels.data());
    return pixels;
}

int main() {
    LockFlow flow([](const void *, std::u16string_view) noexcept { return true; }, nullptr);
    CHECK(flow.type(u'x') && flow.press(LockKey::enter));
    const auto menu = preview::ui_state(flow);
    CHECK(flow.press(LockKey::enter));
    const auto state = preview::ui_state(flow);
    CHECK(state.screen == Screen::terminal && state.terminal == &flow.shell());
    const auto &shell = flow.shell();
    CHECK(!flow.type(u'\r') && !flow.press(LockKey::backspace));
    for (int y = 0; y <= 13; ++y) CHECK(row(menu, y) == row(state, y));
    constexpr int orange = 0xfc20;
    CHECK(row(state, 119)[8] == 0xffff && row(state, 122)[10] == orange);
    CHECK(row(state, 37)[32] == orange);
    const Shell welcome = shell;
    auto before = state;
    before.terminal = &welcome;
    for (int i = 0; i < Shell::capacity; ++i) CHECK(flow.type(u'x'));
    CHECK(!flow.type(u'y') && shell.input()[Shell::capacity] == 0);
    for (int y = 0; y < screen_height; ++y) {
        if (y < 37 || y >= 45) CHECK(row(before, y) == row(state, y));
        else CHECK(row(state, y)[228] == orange);
    }
    CHECK(flow.press(LockKey::backspace) && shell.length() == Shell::capacity - 1);
    CHECK(flow.press(LockKey::clear) && shell.length() == 0);
    const auto run = [&](std::u16string_view command) {
        for (auto ch : command) if (!flow.type(ch)) return false;
        return flow.press(LockKey::enter);
    };
    CHECK(run(u"ls") && shell.output() == ShellOutput::listing);
    CHECK(std::string_view(shell.submitted()) == "ls" && !shell.length());
    for (int y : {47, 56, 65}) {
        const auto pixels = row(state, y);
        for (int x : {10, 69}) {
            CHECK(pixels[x] == 0xffff);
            CHECK(std::count(pixels.begin() + x + 15, pixels.begin() + x + 45, 0xffff));
        }
    }
    CHECK(row(state, 74)[32] == orange);
    CHECK(run(u"ls; exit") && shell.output() == ShellOutput::unknown);
    CHECK(run(u"help") && shell.output() == ShellOutput::help);
    CHECK(run(u"clear") && shell.output() == ShellOutput::cleared);
    CHECK(row(state, 20)[32] == orange);
    CHECK(flow.press(LockKey::commands) && shell.output() == ShellOutput::commands);
    CHECK(flow.press(LockKey::help) && shell.output() == ShellOutput::help);
    CHECK(flow.type(u'x') && flow.press(LockKey::escape));
    CHECK(flow.screen() == LockScreen::menu && flow.selection() == menu.selection);
    CHECK(flow.press(LockKey::enter) && !shell.length() && shell.output() == ShellOutput::welcome);
    CHECK(run(u"exit") && flow.screen() == LockScreen::menu && flow.selection() == menu.selection);
    for (int i = 1; i < 8; ++i) {
        CHECK(flow.press(LockKey::down) && flow.press(LockKey::enter));
        CHECK(flow.screen() == LockScreen::unavailable && flow.press(LockKey::escape));
        CHECK(flow.selection() == i);
    }
}
