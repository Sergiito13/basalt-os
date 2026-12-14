#include "basalt/remote_terminal.hpp"

#include <iostream>

using namespace basalt;
#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " #expr << '\n'; return 1; } } while (false)

int main() {
    RemoteTerminal term;
    term.feed("Hi\r\n\x1b[");
    term.feed("31mred\x1b[0m");
    CHECK(term.screen()[0][0].glyph == 'H' && term.screen()[1][2].glyph == 'd');
    CHECK(term.screen()[1][0].ink == 1 && term.cursor_y() == 1);
    term.feed("\x1b]52;clipboard\x07\x1bPignored\x1b\\X");
    CHECK(term.screen()[1][3].glyph == 'X');
    term.feed("\x1b[?1049h\x1b[2;3Halt");
    CHECK(term.screen()[1][2].glyph == 'a' && term.screen()[0][0].glyph == ' ');
    term.feed("\x1b[?25l");
    CHECK(!term.cursor_visible());
    term.feed("\x1b[?25h\x1b[?1049l");
    CHECK(term.cursor_visible() && term.screen()[0][0].glyph == 'H');
    term.feed("\x1b[1;1H\x1b[2K");
    CHECK(term.screen()[0][0].glyph == ' ' && term.screen()[1][0].glyph == 'r');
    RemoteTerminal scrolling;
    for (int i = 0; i < 80; ++i) scrolling.feed("a\r\n");
    CHECK(scrolling.screen()[0][0].glyph == 'a');
    scrolling.page(true);
    CHECK(scrolling.view() == 11 && !scrolling.cursor_visible() && scrolling.snapshot()[0][0].glyph == 'a');
    for (int i = 0; i < 5; ++i) scrolling.page(true);
    CHECK(scrolling.view() == RemoteTerminal::history);
    scrolling.follow();
    CHECK(scrolling.view() == 0);
    RemoteTerminal utf;
    utf.feed("\xc3");
    utf.feed("\xa9" "f");
    CHECK(utf.screen()[0][0].glyph == '?' && utf.screen()[0][1].glyph == 'f');
    return 0;
}
