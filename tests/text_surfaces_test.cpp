#include "basalt/pixel_ui.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>

namespace {
using namespace basalt;
#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            std::cerr << __LINE__ << ": " #condition "\n";                                         \
            return false;                                                                          \
        }                                                                                          \
    } while (false)

// Optional, test-only RGB565 stream for byte comparisons across revisions.
std::ofstream capture;

bool frame_pair(UiState state, int first, int height) {
    using Line = std::array<std::uint16_t, screen_width>;
    Line off{}, on{};
    int changed = 0;
    for (int y = 0; y < screen_height; ++y) {
        state.cursor = false;
        render_row(state, y, off.data());
        state.cursor = true;
        render_row(state, y, on.data());
        if (capture.is_open()) {
            capture.write(reinterpret_cast<const char *>(off.data()), sizeof off);
            capture.write(reinterpret_cast<const char *>(on.data()), sizeof on);
            CHECK(capture.good());
        }
        // The viewer keeps its UTF-8 search caret steady, unlike the editor.
        if (state.viewer && state.viewer->finding() &&
            y == (state.viewer->font() == ReadingFont::large ? 118 : 117)) {
            CHECK(off[28] != off[27] && off[28] == off[32] && off[32] != off[33]);
        }
        if (off == on)
            continue;
        CHECK(y >= first && y < first + height);
        const auto left = std::mismatch(off.begin(), off.end(), on.begin()).first - off.begin();
        const auto right =
            std::mismatch(off.rbegin(), off.rend(), on.rbegin()).first - off.rbegin();
        CHECK(screen_width - left - right <= 5);
        ++changed;
    }
    CHECK(changed == height);
    return true;
}

bool surfaces(UiState state, int first = 0, int height = 0) {
    Appearance appearance{};
    UiTheme custom{};
    custom.text = ink565(0xc7d6ff);
    custom.viewer_selection = ink565(0x324463);
    state.appearance = &appearance;
    for (unsigned theme = 0; theme < std::size(theme_names); ++theme) {
        appearance.theme = static_cast<Theme>(theme);
        for (bool physical : {false, true}) {
            state.physical_keyboard = physical;
            state.menu_demo_status = !physical;
            state.theme = appearance.theme == Theme::ceniza ? &custom : nullptr;
            state.accent_index = appearance.theme == Theme::laurisilva ? 2 : 0;
            CHECK(frame_pair(state, first, height));
        }
    }
    return true;
}

bool terminal(ReadingFont font) {
    Shell shell;
    UiState state{};
    state.screen = Screen::terminal;
    state.terminal = &shell;
    state.reading_font = font;
    const auto check_prompt = [&] {
        return surfaces(state, terminal_layout::prompt_top(shell, font),
                        terminal_layout::prompt_height(shell, font));
    };
    for (int i = 0; i < 5; ++i) {
        for (auto c : std::u16string_view(u"ls /sd"))
            CHECK(shell.type(c));
        shell.submit();
    }
    CHECK(shell.output() == ShellOutput::listing && check_prompt());
    CHECK(shell.scroll_output(true, font) && check_prompt());
    CHECK(shell.follow_output() && shell.history_search() && shell.type(u'l') && check_prompt());
    CHECK(shell.cancel_history_search() && shell.open_palette() && shell.type(u'a') &&
          check_prompt());
    CHECK(shell.close_palette());
    for (auto c : std::u16string_view(u"ayuda bor"))
        CHECK(shell.type(c));
    CHECK(shell.complete() && shell.suggestion_count() == 2 && check_prompt());
    CHECK(shell.dismiss_suggestions());
    for (int i = 0; i < 30; ++i)
        CHECK(shell.type(u'x'));
    CHECK(shell.move(false));
    CHECK(surfaces(state, terminal_layout::prompt_top(shell, font) + reading_height(font), 1));
    return true;
}

constexpr Card::Path note{'/', 's', 'd', '/', 'd', 'o', 'c', 's', '/',
                          'n', 'o', 't', 'a', '.', 't', 'x', 't'};

bool editor() {
    TextEditor model;
    model.open(note);
    UiState state{};
    state.screen = Screen::editor;
    state.editor = &model;
    CHECK(model.ready() && model.insert(u'\u00f1') && model.horizontal(true, true));
    CHECK(surfaces(state, 43, 1));
    CHECK(model.dialog(TextEditor::Mode::find) && model.insert(u'\u00f1'));
    CHECK(surfaces(state, 67, 1));
    CHECK(!model.request_exit() && model.dialog(TextEditor::Mode::help) && surfaces(state));
    CHECK(!model.request_exit() && model.save() && model.mode() == TextEditor::Mode::confirm_save);
    CHECK(surfaces(state));
    return true;
}

bool viewer(ReadingFont font) {
    FileViewer model(Card{});
    model.open(note, font);
    UiState state{};
    state.screen = Screen::viewer;
    state.viewer = &model;
    for (int i = 0; model.busy() && i < 10; ++i)
        model.poll();
    CHECK(model.find() && model.type(u'\u00f1') && surfaces(state));
    CHECK(model.erase() && model.type(u'H') && model.next() && model.searching());
    CHECK(surfaces(state));
    for (int i = 0; model.busy() && i < 10; ++i)
        model.poll();
    CHECK(model.marked(0) && surfaces(state));
    return true;
}
} // namespace

int main(int argc, char **argv) {
    if (argc == 2) {
        capture.open(argv[1], std::ios::binary);
        if (!capture)
            return 2;
    }
    for (auto font : {ReadingFont::compact, ReadingFont::large})
        if (!terminal(font) || !viewer(font))
            return 1;
    return editor() ? 0 : 1;
}
