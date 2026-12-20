#include "preview_state.hpp"
#include "sim_card.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string_view>

using namespace basalt;

#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #condition); return 1; } } while (false)

struct Session {
    preview::SimCard card;
    LockFlow flow{[](const void *, std::u16string_view pin) noexcept { return pin == u"qa"; },
                  nullptr, Card{card}, true};

    bool key(LockKey key) { return flow.press(key); }
    bool open() { return flow.type(u'q') && flow.type(u'a') && key(LockKey::enter) && key(LockKey::enter); }
    bool run(std::u16string_view command) {
        for (auto ch : command) if (!flow.type(ch)) return false;
        return key(LockKey::enter);
    }
    const Shell &shell() const { return flow.shell(); }
    int find(std::string_view value) const {
        for (int i = 0; i < shell().scrollback_size(); ++i)
            if (value == shell().scrollback_line(i)->value.data()) return i;
        return -1;
    }
};

static auto pixels(const UiState &state, int y) {
    std::array<std::uint16_t, screen_width> out{};
    out.fill(0x4a69);
    render_row(state, y, out.data());
    return out;
}

int main() {
    static_assert(Shell::scrollback_limit == 48 && Shell::scrollback_visible == 8);
    static_assert(Shell::scrollback_limit * sizeof(Shell::VisualLine) == 1728);
    static_assert(sizeof(Shell) < 6144, "Keep the complete embedded shell within the static budget");
    Session s;
    CHECK(s.open());
    CHECK(s.shell().output() == ShellOutput::welcome && !s.key(LockKey::output_older));
    CHECK(s.run(u"pwd") && s.run(u"estado"));
    CHECK(s.shell().scrollback_size() == 2);
    CHECK(s.find("bs> pwd") == 0 && s.find("/") == 1);
    CHECK(s.shell().scrollback_line(0)->ink == Shell::HistoryInk::command);
    CHECK(!s.shell().scrollback_line(-1) && !s.shell().scrollback_line(2));
    CHECK(s.flow.type(u'x') && s.key(LockKey::output_older));
    CHECK(s.shell().viewing_output() && s.shell().scrollback_first() == 0 && s.shell().scrollback_end() == 2);
    CHECK(!s.key(LockKey::output_older) && std::string_view(s.shell().input()) == "x");
    CHECK(s.key(LockKey::up) && std::string_view(s.shell().input()) == "estado");
    CHECK(s.key(LockKey::down) && std::string_view(s.shell().input()) == "x");
    CHECK(s.shell().viewing_output() && s.flow.type(u'y'));
    const auto visible = preview::ui_state(s.flow);
    auto hidden = visible;
    hidden.cursor = false;
    const int top = terminal_layout::scrollback_prompt_top;
    CHECK(terminal_layout::prompt_top(s.shell()) == top);
    for (int y = 0; y < screen_height; ++y) {
        const auto on = pixels(visible, y), off = pixels(hidden, y);
        for (int x = 0; x < screen_width; ++x) {
            const bool cursor = y >= top && y < top + 8 && x >= 56 && x < 61;
            CHECK((on[x] != off[x]) == cursor);
        }
    }
    CHECK(s.key(LockKey::output_latest) && !s.shell().viewing_output());
    CHECK(std::string_view(s.shell().input()) == "xy");
    CHECK(s.key(LockKey::output_older) && s.key(LockKey::output_newer));
    CHECK(s.key(LockKey::output_older) && s.key(LockKey::escape));
    CHECK(s.flow.screen() == LockScreen::terminal && !s.shell().viewing_output());

    CHECK(s.key(LockKey::clear) && !s.shell().scrollback_size());
    CHECK(s.key(LockKey::up) && std::string_view(s.shell().input()) == "estado");
    CHECK(s.key(LockKey::clear) && s.run(u"pwd") && s.run(u"limpiar"));
    CHECK(s.shell().output() == ShellOutput::cleared && !s.key(LockKey::output_older));
    CHECK(s.run(u"pwd") && s.run(u"clear"));
    CHECK(s.shell().output() == ShellOutput::cleared && !s.key(LockKey::output_older));

    CHECK(Card{s.card}.write(Card::Write::touch, Card::Path{'/'}, "/sd/scroll.txt") == Card::Error::none);
    CHECK(s.card.replace_text("/sd/scroll.txt",
          "primera\n\ntercera\nabcdefghijklmnopqrstuvwxyz1234567890\nsexta\nseptima\noctava\n") == Card::Error::none);
    CHECK(s.run(u"more /sd/scroll.txt") && s.shell().paging());
    CHECK(s.key(LockKey::enter));
    CHECK(s.find("bs> more /sd/scroll.txt") == 0);
    CHECK(s.find("primera") == 1 && s.find("") == 2 && s.find("tercera") == 3);
    CHECK(s.find("abcdefghijklmnopqrstuvwxyz12345678") == 4 && s.find("90") == 5);
    CHECK(s.find("Enter: mas  ESC: cancelar") < 0);
    const auto page = std::string_view(s.shell().lines()[0].value.data());
    CHECK(page == "sexta");
    CHECK(s.key(LockKey::output_older) && s.key(LockKey::enter) && !s.shell().viewing_output());
    CHECK(std::string_view(s.shell().lines()[0].value.data()) == "sexta");
    CHECK(s.run(u"pwd"));
    CHECK(s.find("octava") >= 0);
    int commands = 0;
    for (int i = 0; i < s.shell().scrollback_size(); ++i)
        if (std::string_view(s.shell().scrollback_line(i)->value.data()) == "bs> more /sd/scroll.txt") ++commands;
    CHECK(commands == 1);

    CHECK(s.run(u"abcdefghijklmnopqrstuvwxyz123456789012345678901234567890"));
    CHECK(s.run(u"pwd"));
    CHECK(s.find("bs> abcdefghijklmnopqrstuvwxyz1234") >= 0);
    CHECK(s.find("56789012345678901234567890") >= 0);
    CHECK(s.key(LockKey::clear));
    for (int i = 0; i < 40; ++i) {
        const char16_t mark[] = {u'm',u'a',u'r',u'c',u'a',
                                 char16_t(u'0' + i / 10), char16_t(u'0' + i % 10),0};
        CHECK(s.run(mark));
    }
    CHECK(s.shell().scrollback_size() == Shell::scrollback_limit);
    CHECK(s.find("bs> marca14") < 0 && s.find("bs> marca15") == 0 && s.find("bs> marca38") == 46);
    CHECK(s.key(LockKey::output_older));
    CHECK(s.shell().scrollback_first() == 40 && s.shell().scrollback_end() == 48);
    for (int i = 0; i < 40; ++i) CHECK(s.key(LockKey::output_older));
    CHECK(!s.key(LockKey::output_older) && s.shell().scrollback_first() == 0 && s.shell().scrollback_end() == 8);
    CHECK(s.key(LockKey::output_latest) && !s.shell().viewing_output());
    // Large uses seven spaced rows, and still reaches the oldest retained line.
    Shell large;
    for (int i = 0; i < 30; ++i) {
        for (auto c : std::u16string_view(u"pwd")) CHECK(large.type(c));
        CHECK(large.submit() == Shell::Result::redraw);
    }
    const auto font = ReadingFont::large;
    CHECK(large.scroll_output(true, font));
    CHECK(large.scrollback_end() - large.scrollback_first(font) == 7);
    for (int i = 0; i < Shell::scrollback_limit && large.scroll_output(true, font); ++i) {}
    CHECK(large.scrollback_first(font) == 0 && large.scrollback_end() == 7);
    CHECK(large.follow_output());

    CHECK(s.key(LockKey::output_older) && s.run(u"pwd") && !s.shell().viewing_output());

    CHECK(s.run(u"lock") && s.flow.screen() == LockScreen::lock);
    CHECK(!s.key(LockKey::output_older) && s.open() && !s.shell().scrollback_size());
    CHECK(s.shell().output() == ShellOutput::welcome && !s.key(LockKey::output_older));
    CHECK(s.run(u"cd /sd"));
    auto sd = preview::ui_state(s.flow);
    auto sd_hidden = sd;
    sd_hidden.cursor = false;
    const int sd_top = terminal_layout::prompt_top(s.shell());
    CHECK(pixels(sd, sd_top + 7)[56] != pixels(sd_hidden, sd_top + 7)[56]);
    CHECK(s.run(u"cd docs"));
    auto docs = preview::ui_state(s.flow);
    auto docs_hidden = docs;
    docs_hidden.cursor = false;
    const int docs_top = terminal_layout::prompt_top(s.shell());
    CHECK(pixels(docs, docs_top + 7)[86] != pixels(docs_hidden, docs_top + 7)[86]);
    CHECK(s.run(u"cd /sd/does-not-exist") && std::string_view(s.shell().cwd()) == "/sd/docs");
    CHECK(s.run(u"mkdir una-carpeta-larga") && s.run(u"cd una-carpeta-larga"));
    CHECK(std::string_view(s.shell().cwd()) == "/sd/docs/una-carpeta-larga");
    for (char16_t ch : std::u16string_view(u"echo abcdefghijklmnopqrstuvwxyz")) CHECK(s.flow.type(ch));
    auto deep = preview::ui_state(s.flow);
    auto deep_hidden = deep;
    deep_hidden.cursor = false;
    const int deep_top = terminal_layout::prompt_top(s.shell());
    CHECK(pixels(deep, deep_top + 7)[230] != pixels(deep_hidden, deep_top + 7)[230]);
    CHECK(s.key(LockKey::line_home));
    deep = preview::ui_state(s.flow);
    deep_hidden = deep;
    deep_hidden.cursor = false;
    CHECK(pixels(deep, deep_top + 7)[122] != pixels(deep_hidden, deep_top + 7)[122]);
    std::printf("Shell=%zu bytes; visual ring=%zu bytes\n",
                sizeof(Shell), Shell::scrollback_limit * sizeof(Shell::VisualLine));
}
