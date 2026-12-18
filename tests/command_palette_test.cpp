#include "input.hpp"
#include "preview_state.hpp"
#include "sim_card.hpp"

#include <array>
#include <cstdio>
#include <string_view>

using namespace basalt;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return 1; } } while (false)

unsigned raw(int key) {
    for (unsigned i = 1; i <= 68; ++i) if (device::position(i) == key) return i;
    return 0;
}

bool tap(device::Keyboard &keyboard, LockFlow &flow, int key) {
    const auto code = raw(key);
    const bool changed = keyboard.apply(code | 128, flow);
    keyboard.apply(code, flow);
    return code && changed;
}

int main() {
    static_assert(sizeof(Shell) < 6144, "Keep shell state within the embedded budget");
    preview::SimCard card;
    LockFlow flow{[](const void *, std::u16string_view pin) noexcept { return pin == u"qa"; },
                  nullptr, Card{card}, true};
    const auto press = [&](LockKey key) { return flow.press(key); };
    const auto type = [&](std::u16string_view input) {
        for (auto ch : input) if (!flow.type(ch)) return false;
        return true;
    };
    const auto run = [&](std::u16string_view command) { return type(command) && press(LockKey::enter); };
    const auto& shell = flow.shell();
    CHECK(type(u"qa") && press(LockKey::enter) && press(LockKey::enter));
    CHECK(run(u"cd /sd") && type(u"echo borrador") && press(LockKey::left));
    const auto cursor = shell.cursor();
    const auto history = shell.history_size();
    CHECK(press(LockKey::commands) && shell.palette_active() && shell.palette_count() == 63);
    CHECK(preview::terminal_view(shell) == preview::TerminalView::palette);
    CHECK(!preview::terminal_prompt_only(true, preview::TerminalView::palette, preview::TerminalView::palette));
    CHECK(press(LockKey::output_newer) && shell.palette_selected() == 5);
    while (press(LockKey::down)) {}
    CHECK(shell.palette_selected() == 62 && !press(LockKey::down));
    CHECK(type(u"ARCH") && shell.palette_count() >= 3 && shell.palette_selected() == 0);
    CHECK(std::string_view(shell.palette_query()) == "arch" && !shell.history_search_active());
    CHECK(std::string_view(shell.palette_hit(0).name) == "buscar");
    CHECK(std::string_view(shell.palette_hit(1).name) == "ver");
    CHECK(std::string_view(shell.palette_hit(2).name) == "editar");
    CHECK(std::string_view(shell.palette_hit(1).example) == " /sd/docs/nota.txt");
    CHECK(press(LockKey::down) && shell.palette_selected() == 1);

    auto shown = preview::ui_state(flow);
    auto hidden = shown;
    hidden.cursor = false;
    const auto top = terminal_layout::prompt_top(shell);
    CHECK(top == terminal_layout::palette_prompt_top);
    std::array<std::uint16_t, screen_width> footer{}, physical_footer{};
    render_row(shown, 124, footer.data());
    auto physical = shown;
    physical.physical_keyboard = true;
    render_row(physical, 124, physical_footer.data());
    const auto accent = footer[8];
    CHECK(accent && footer[20] == accent && footer[87] == accent && footer[111] == accent);
    CHECK(footer[170] == accent && footer[186] == accent && !footer[190]);
    CHECK(physical_footer[8] == accent && physical_footer[32] == accent && !physical_footer[20]);
    CHECK(physical_footer[87] == accent && physical_footer[111] == accent);
    CHECK(physical_footer[170] == accent && physical_footer[190] == accent && !physical_footer[186]);
    for (int y = 0; y < screen_height; ++y) {
        std::array<std::uint16_t, screen_width + 2> a{}, b{};
        a.fill(0x1234); b.fill(0x5678);
        render_row(shown, y, a.data() + 1);
        render_row(hidden, y, b.data() + 1);
        CHECK(a.front() == 0x1234 && a.back() == 0x1234);
        CHECK(b.front() == 0x5678 && b.back() == 0x5678);
        for (int x = 0; x < screen_width; ++x) {
            CHECK((a[x + 1] != b[x + 1]) == (y >= top && y < top + 8 && x >= 46 && x < 51));
        }
    }

    CHECK(press(LockKey::escape) && !shell.palette_active());
    CHECK(std::string_view(shell.input()) == "echo borrador" && shell.cursor() == cursor);
    render_row(preview::ui_state(flow), 124, footer.data());
    CHECK(footer[8] == accent && footer[20] == accent); // Identical footer keycap styling to F1.
    CHECK(shell.history_size() == history && std::string_view(shell.cwd()) == "/sd");
    CHECK(press(LockKey::commands) && type(u"zzzznoexiste") && !shell.palette_count());
    CHECK(!press(LockKey::enter) && !press(LockKey::down) && shell.palette_active());
    CHECK(press(LockKey::commands) && !shell.palette_active());

    CHECK(press(LockKey::commands) && type(u"less") && press(LockKey::enter));
    CHECK(!shell.palette_active() && std::string_view(shell.input()) == "less ");
    CHECK(shell.history_size() == history && flow.screen() == LockScreen::terminal);
    CHECK(run(u"docs/nota.txt") && flow.screen() == LockScreen::viewer);
    CHECK(press(LockKey::escape) && flow.screen() == LockScreen::terminal);

    CHECK(press(LockKey::history_search) && shell.history_search_active());
    CHECK(press(LockKey::commands) && shell.palette_active() && !*shell.palette_query());
    for (int i = 0; i < Shell::history_query_limit; ++i) CHECK(flow.type(u'x'));
    CHECK(!flow.type(u'x') && press(LockKey::backspace));
    CHECK(press(LockKey::escape) && press(LockKey::history_search) && !*shell.history_query());
    CHECK(press(LockKey::escape));

    device::Keyboard keyboard;
    keyboard.apply(raw(28) | 128, flow); // Fn
    CHECK(tap(keyboard, flow, 2)); // Fn+2
    keyboard.apply(raw(28), flow);
    CHECK(type(u"bloquear") && tap(keyboard, flow, 41)); // Physical Enter fills only.
    CHECK(std::string_view(shell.input()) == "bloquear" && flow.screen() == LockScreen::terminal);
    CHECK(tap(keyboard, flow, 41) && flow.screen() == LockScreen::lock);

    CHECK(type(u"qa") && press(LockKey::enter) && press(LockKey::enter));
    CHECK(run(u"poweroff") && shell.confirming_poweroff() && !press(LockKey::commands));
    CHECK(press(LockKey::escape) && !shell.confirming_poweroff());
}
