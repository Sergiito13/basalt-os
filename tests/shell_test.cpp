#include "preview_state.hpp"

#include <algorithm>
#include <iostream>
#include <string>

using namespace basalt;

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " #expr << '\n'; return 1; } } while (false)

static auto row(const UiState &state, int y) {
    std::array<std::uint16_t, screen_width> pixels{};
    pixels.fill(0x4a69); // Ensure the renderer covers reused simulator/LCD scanlines.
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
    constexpr int orange = 0xfc20;
    CHECK(row(state, 119)[8] == 0xffff && row(state, 122)[10] == orange);
    static_assert(screen_width == 240 && screen_height == 135);
    static_assert(welcome_ink == 0xec46 && preview::preview_rgb(welcome_ink) == 0xef8b32);
    constexpr int top = terminal_layout::prompt_top(ShellOutput::welcome);
    CHECK(top == 108 && row(state, top)[44] == orange);
    CHECK(state.welcome_art == WelcomeArt::teide && preview::welcome_option(L"") == WelcomeArt::teide);
    const auto peren = preview::ui_state(flow, preview::welcome_option(L"--peren"));
    auto peren_without_clock = peren;
    peren_without_clock.clock = nullptr;
    auto peren_notice = peren;
    peren_notice.header_notice = HeaderNotice::settings_saved;
    auto peren_notice_without_clock = peren_notice;
    peren_notice_without_clock.clock = nullptr;
    unsigned clock_pixels = 0;
    auto hidden = state;
    hidden.cursor = false;
    auto mounted = state;
    mounted.welcome_sd_mounted = true;
    constexpr auto sky = rgb565(83, 118, 140), title = rgb565(255, 243, 230);
    unsigned sky_pixels = 0, teide_pixels = 0, title_pixels = 0, os_pixels = 0, sd_pixels = 0;
    for (int y = 0; y < screen_height; ++y) {
        const auto on = row(state, y), off = row(hidden, y), alternative = row(peren, y);
        const auto sd = row(mounted, y);
        if (y <= 13) {
            const auto no_clock=row(peren_without_clock,y);
            CHECK(row(menu,y)==no_clock);
            CHECK(row(peren_notice,y)==row(peren_notice_without_clock,y));
            for (int x=0;x<screen_width;++x) if (no_clock[x]!=alternative[x]) {
                CHECK(y>=3 && y<11 && x>=132 && x<163);
                ++clock_pixels;
            }
        }
        for (int x = 0; x < screen_width; ++x) {
            const bool cursor = y >= top && y < top + 8 && x >= 44 && x < 49;
            CHECK((on[x] != off[x]) == cursor);
            if (y < 14) CHECK(!on[x]);
            if (y >= 14 && y < 103 && x < 152) {
                sky_pixels += on[x] == sky;
                teide_pixels += on[x] == welcome_ink;
                if (on[x]) CHECK(x >= 6 && y >= 19 && y < 98);
            }
            if (y >= 25 && y < 35 && x >= 157) {
                title_pixels += on[x] == title;
                os_pixels += on[x] == welcome_ink;
            }
            if (on[x] != sd[x]) {
                CHECK(y >= 90 && y < 97 && x >= 157);
                ++sd_pixels;
            }
        }
    }
    CHECK(clock_pixels > 0);
    CHECK(sky_pixels > 70 && teide_pixels > 100 && title_pixels > 200 && os_pixels > 70);
    CHECK(sd_pixels > 20);
    const auto glyph = [&](const UiState& ui, int start, int column, int y) {
        std::array<int, 7> bits{};
        for (auto& mask : bits) {
            const auto pixels = row(ui, y++);
            for (int x = 0; x < 5; ++x)
                mask = 2 * mask + (pixels[start + 6 * column + x] == welcome_ink);
        }
        return bits;
    };
    using Mask = std::array<int, 7>;
    CHECK(glyph(state, 6, 13, 43) == Mask({1,1,2,4,8,16,16}));
    CHECK(glyph(state, 6, 14, 43) == Mask({16,16,8,4,2,1,1}));
    for (int foot : {2, 18}) {
        for (int y : {31, 63}) CHECK(glyph(peren, 33, foot, y) == Mask({4,4,4,4,4,4,4}));
    }
    for (int eye : {8, 14}) CHECK(glyph(peren, 33, eye, 23) == Mask({14,17,17,17,17,17,14}));
    CHECK(glyph(peren, 33, 25, 87) == glyph(state, 6, 14, 43));
    constexpr std::array<std::uint16_t, 5> volcanic_inks{
        welcome_ink, rgb565(199, 108, 41), rgb565(255, 175, 85),
        rgb565(186, 85, 28), rgb565(96, 66, 34),
    };
    for (int i = 1; i < system_accent_count; ++i) {
        auto themed = mounted;
        themed.accent_index = i;
        const auto accent = basalt_dark.accent(i);
        CHECK(row(themed, 25)[219] == accent); // O of the orange OS suffix.
        CHECK(row(themed, 43)[6 + 13 * 6 + 4] == accent); // Teide outline.
        CHECK(row(themed, top)[44] == accent && row(themed, 122)[10] == accent);
        unsigned changed = 0;
        for (int y = 0; y <= 105; ++y) {
            const auto base = row(mounted, y), accented = row(themed, y);
            for (int x = 0; x < screen_width; ++x) {
                const bool volcanic = std::find(volcanic_inks.begin(), volcanic_inks.end(),
                                                base[x]) != volcanic_inks.end();
                // Clouds, stars, BASALT, system information and backdrop remain identical.
                CHECK((base[x] != accented[x]) == volcanic);
                if (volcanic) {
                    CHECK(accented[x] != 0);
                    ++changed;
                }
            }
        }
        CHECK(changed > 250);
    }
    const Shell welcome = shell;
    auto before = state;
    before.terminal = &welcome;
    for (int i = 0; i < Shell::capacity; ++i) CHECK(flow.type(u'x'));
    CHECK(!flow.type(u'y') && shell.input()[Shell::capacity] == 0);
    for (int y = 0; y < screen_height; ++y) {
        if (y < top || y >= top + 8) CHECK(row(before, y) == row(state, y));
        else CHECK(row(state, y)[230] == orange);
    }
    CHECK(shell.first_visible() == Shell::capacity - Shell::visible_input);
    for (int i = 0; i < Shell::capacity; ++i) CHECK(flow.press(LockKey::left));
    CHECK(shell.first_visible() == 0 && !flow.press(LockKey::left));
    CHECK(!flow.press(LockKey::backspace) && !flow.type(u'y'));
    CHECK(row(state, top + 7)[44] == orange);
    CHECK(row(hidden, top + 7)[44] == 0);
    const auto has_more_on_right = [&](int top) {
        for (int y = top; y < top + 7; ++y) {
            const auto pixels = row(hidden, y);
            if (std::find(pixels.begin() + 230, pixels.begin() + 235, orange) != pixels.begin() + 235)
                return true;
        }
        return false;
    };
    CHECK(has_more_on_right(top));
    for (int i = 0; i < Shell::capacity; ++i) CHECK(flow.press(LockKey::right));
    CHECK(!flow.press(LockKey::right));
    CHECK(!has_more_on_right(top));
    CHECK(row(state, top + 3)[39] == orange);
    CHECK(flow.press(LockKey::backspace) && shell.length() == Shell::capacity - 1);
    CHECK(flow.press(LockKey::clear) && shell.length() == 0);
    const auto run = [&](std::u16string_view command) {
        for (auto ch : command) if (!flow.type(ch)) return false;
        return flow.press(LockKey::enter);
    };
    CHECK(run(u"ls") && shell.output() == ShellOutput::listing);
    CHECK(std::string_view(shell.submitted()) == "ls" && !shell.length());
    const auto line = [&](int i = 0) { return std::string_view(shell.lines()[i].value.data()); };
    CHECK(shell.lines()[0].icon == Shell::Icon::directory && line() == "sd");
    CHECK(shell.lines()[1].icon == Shell::Icon::none && row(state, 48)[10] == 0xffff);
    CHECK(row(state, 104)[44] == orange);
    CHECK(run(u"pwd") && line() == "/");
    CHECK(run(u"ls /sd") && shell.lines()[1].icon == Shell::Icon::file);
    CHECK(row(state, 57)[10] == 0xffff);
    CHECK(run(u"pwd") && line() == "/");
    CHECK(run(u"cd //sd/./docs/") && line() == "/sd/docs");
    CHECK(run(u"ls vacio") && line() == "Directorio vacio");
    CHECK(run(u"cat nota.txt") && line() == "Hola desde Basalt.");
    const auto pixels = row(state, 49);
    CHECK(std::count(pixels.begin() + 10, pixels.begin() + 120, 0xffff) > 0);
    CHECK(run(u"  cat  ../readme.txt  ") && line() == "Basalt OS" && line(1) == "Tarjeta SD simulada.");
    CHECK(run(u"cat ../largo.txt") && line(4) == "Cinco" && line(5) == "... Salida truncada");
    CHECK(run(u"cat ../grande.txt") && line() == "Archivo demasiado grande" && line(1).empty());
    const auto idle_footer = row(state, 127);
    CHECK(run(u"more ../largo.txt") && shell.paging() && line() == "Uno");
    CHECK(row(state, 127) != idle_footer);
    CHECK(flow.press(LockKey::enter) && !shell.paging() && line() == "Seis" && line(1) == "Siete");
    CHECK(row(state, 127) == idle_footer);
    CHECK(run(u"more ../largo.txt") && shell.paging());
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::terminal);
    CHECK(line() == "Lectura cancelada" && row(state, 127) == idle_footer);
    CHECK(run(u"pwd") && line() == "/sd/docs");
    CHECK(run(u"cat .") && line() == "Es un directorio");
    CHECK(run(u"cd nota.txt") && line() == "No es un directorio");
    CHECK(run(u"ls nota.txt") && line() == "No es un directorio");
    CHECK(run(u"cat nota.txt/..") && line() == "No es un directorio");
    CHECK(run(u"cat nota.txt/") && line() == "No es un directorio");
    CHECK(run(u"cat C:/demo") && line() == "Ruta no valida");
    CHECK(run(u"cd") && line() == "Ruta no valida");
    CHECK(run(u"cd /sdx") && line() == "No existe la ruta");
    CHECK(run(u"clear") && run(u"pwd") && line() == "/sd/docs");
    CHECK(run(u"cd ../../../../") && line() == "/");
    CHECK(flow.type(u'z') && flow.press(LockKey::up));
    CHECK(std::string_view(shell.input()) == "cd ../../../../");
    CHECK(flow.press(LockKey::backspace) && flow.press(LockKey::down));
    CHECK(std::string_view(shell.input()) == "z" && !flow.press(LockKey::down));
    CHECK(flow.press(LockKey::clear));
    for (char16_t ch = u'a'; ch <= u't'; ++ch) {
        std::u16string cmd = u"pwd ";
        cmd += ch;
        CHECK(run(cmd));
    }
    for (int i = 0; i < Shell::history_limit; ++i)
        CHECK(flow.press(LockKey::up) && shell.length() == 5 && shell.input()[4] == 't' - i);
    CHECK(!flow.press(LockKey::up));
    for (int i = 0; i < Shell::history_limit; ++i) CHECK(flow.press(LockKey::down));
    CHECK(!shell.length() && !flow.press(LockKey::down));

    Shell missing{Card{false}};
    for (auto cmd : {"ls", "cd /sd", "cat /sd/readme.txt", "ls sd", "listar", "ir /sd", "leer /sd/readme.txt"}) {
        for (char c : std::string_view(cmd)) CHECK(missing.type(c));
        CHECK(missing.submit() == Shell::Result::redraw);
        CHECK(std::string_view(missing.lines()[0].value.data()) == "Sin tarjeta SD");
        CHECK(std::string_view(missing.cwd()) == "/");
    }
    Card card;
    const Card::Entry *entry;
    CHECK(card.resolve(card.root(), "01234567890123456789012345678901234567890123456789", entry)
          == Card::Error::too_long && !entry);
    CHECK(run(u"ls; exit") && shell.output() == ShellOutput::unknown);
    CHECK(run(u"salir ahora") && shell.output() == ShellOutput::unknown);
    CHECK(run(u"abrir  archivos") && shell.output() == ShellOutput::unknown);
    CHECK(run(u"bloquear x") && shell.output() == ShellOutput::unknown);
    CHECK(run(u"  leer  \"/sd/docs/Mis notas.txt\"  ") && line() == "Notas de prueba.");
    CHECK(std::string_view(shell.submitted()) == "  leer  \"/sd/docs/Mis notas.txt\"  ");
    CHECK(flow.press(LockKey::up) && std::string_view(shell.input()) == shell.submitted());
    CHECK(flow.press(LockKey::down) && !shell.length());

    const auto tab = [&](std::u16string_view input, std::string_view expected, bool completes = true) {
        flow.press(LockKey::clear);
        for (auto ch : input) if (!flow.type(ch)) return false;
        return flow.press(LockKey::tab) == completes && shell.input() == expected;
    };
    CHECK(tab(u"mov", "mover "));
    CHECK(tab(u"edi", "editar "));
    CHECK(tab(u"edit", "edit "));
    CHECK(tab(u"editar", "editar "));
    CHECK(tab(u"hex", "hex "));
    CHECK(tab(u"rm", "rm "));
    CHECK(tab(u"borrar", "borrar "));
    CHECK(tab(u"ayu", "ayuda "));
    CHECK(tab(u"ayuda mov", "ayuda mover "));
    CHECK(tab(u"ayuda bor", "ayuda bor") && shell.suggestion_count() == 2);
    CHECK(tab(u"mo", "mo") && shell.suggestion_count() == 4);
    CHECK(tab(u"con", "con") && shell.suggestion_count() == 2);
    const auto limit = std::string(Shell::capacity - 3, ' ') + "edi";
    CHECK(tab(std::u16string(limit.begin(), limit.end()), limit, false));
    CHECK(tab(u"cd /sd/d", "cd /sd/docs/"));
    CHECK(tab(u"ir /sd/docs/M", "ir /sd/docs/M", false));
    CHECK(tab(u"edit /sd/docs/M", "edit \"/sd/docs/Mis notas.txt\""));
    CHECK(tab(u"editar \"/sd/docs/M", "editar \"/sd/docs/Mis notas.txt\""));
    CHECK(tab(u"cat /sd/readme.txt | gr", "cat /sd/readme.txt | grep "));
    CHECK(tab(u"  leer \"/sd/docs/Mis notas.txt\" |  fil", "  leer \"/sd/docs/Mis notas.txt\" |  filtrar "));
    CHECK(tab(u"cat /sd/readme.txt | w", "cat /sd/readme.txt | wc "));
    CHECK(tab(u"cat /sd/readme.txt | con", "cat /sd/readme.txt | contar "));
    CHECK(tab(u"cat /sd/readme.txt | ls", "cat /sd/readme.txt | ls", false));
    CHECK(tab(u"cat /sd/readme.txt | ", "cat /sd/readme.txt | ") && shell.suggestion_count() == 2);
    CHECK(tab(u"cat /sd/readme.txt | grep hi | w", "cat /sd/readme.txt | grep hi | w", false));
    CHECK(tab(u"ls /sd | gr", "ls /sd | gr", false));
    CHECK(tab(u"cat | gr", "cat | gr", false));
    CHECK(tab(u"cat /sd/readme.txt | grep hi", "cat /sd/readme.txt | grep hi", false));
    CHECK(tab(u"cat \"/sd/docs/A | gr", "cat \"/sd/docs/A | gr", false));
    CHECK(tab(u"listar -l /sd/d", "listar -l /sd/docs/"));
    CHECK(tab(u"leer /sd/docs/M", "leer \"/sd/docs/Mis notas.txt\""));
    CHECK(flow.press(LockKey::enter) && line() == "Notas de prueba.");
    CHECK(run(u"ayuda") && shell.paging() && line() == "help / ayuda");
    CHECK(flow.press(LockKey::escape) && !shell.paging());
    CHECK(run(u"help") && shell.output() == ShellOutput::help);
    CHECK(run(u"help cat") && line() == "cat ruta");
    CHECK(run(u"help potato") && shell.output() == ShellOutput::error);
    CHECK(run(u"history") && line(5) == "history");
    CHECK(run(u"cat \"/sd/docs/Mis notas.txt\"") && line() == "Notas de prueba.");
    CHECK(run(u"cat \"/sd/docs/Mis notas.txt") && shell.output() == ShellOutput::error);
    CHECK(run(u"cat \"/sd/docs/\" \"Mis notas.txt\"") && shell.output() == ShellOutput::error);
    for (auto ch : std::u16string_view(u"at /sd/docs/M")) CHECK(flow.type(ch));
    while (flow.press(LockKey::left)) {}
    CHECK(flow.type(u'c') && flow.press(LockKey::tab) && shell.suggestion_count() > 1);
    while (flow.press(LockKey::right)) {}
    CHECK(flow.press(LockKey::tab));
    CHECK(std::string_view(shell.input()) == "cat \"/sd/docs/Mis notas.txt\"");
    CHECK(flow.press(LockKey::enter) && line() == "Notas de prueba.");
    CHECK(flow.type(u'l') && flow.press(LockKey::tab) && shell.suggestion_count() > 1);
    CHECK(flow.type(u's') && flow.press(LockKey::tab) && std::string_view(shell.input()) == "ls ");
    CHECK(flow.type(u'/') && flow.press(LockKey::tab));
    CHECK(std::string_view(shell.input()) == "ls /sd/");
    CHECK(flow.press(LockKey::tab) && std::string_view(shell.input()) == "ls /sd/docs/");
    CHECK(flow.press(LockKey::enter) && shell.output() == ShellOutput::listing);
    CHECK(flow.type(u'c') && flow.press(LockKey::tab) && shell.suggestion_count() > 1);
    CHECK(flow.type(u'x') && flow.press(LockKey::left));
    CHECK(flow.press(LockKey::up) && flow.press(LockKey::down));
    CHECK(shell.cursor() == 1 && std::string_view(shell.input()) == "cx");
    CHECK(flow.press(LockKey::backspace) && std::string_view(shell.input()) == "x");
    CHECK(flow.press(LockKey::right) && flow.press(LockKey::backspace) && !shell.length());
    CHECK(run(u"clear") && shell.output() == ShellOutput::cleared);
    CHECK(row(state, 20)[44] == orange);
    CHECK(flow.press(LockKey::help) && shell.output() == ShellOutput::help);
    CHECK(row(state, 108)[44] == orange);
    int pairs = 0;
    for (int page = 0; page < 14; ++page) {
        CHECK(shell.output() == ShellOutput::help);
        for (int i = 0; i < Shell::rows - 1; ++i) {
            if (line(i).empty()) continue;
            CHECK(line(i).size() <= Shell::columns && !line(i).empty());
            bool painted = false;
            for (int glyph_y = 0; glyph_y < 7; ++glyph_y) {
                const auto pixels = row(state, 47 + i * 9 + glyph_y);
                painted |= std::find(pixels.begin(), pixels.end(), 0xffff) != pixels.end();
            }
            CHECK(painted);
            ++pairs;
        }
        CHECK(shell.paging() == (page < 13));
        if (shell.paging()) CHECK(flow.press(LockKey::enter));
    }
    CHECK(pairs == 66 && line() == "integrity / integridad");
    CHECK(flow.press(LockKey::help) && shell.output() == ShellOutput::help);
    CHECK(line() == "help / ayuda" && shell.paging());
    CHECK(flow.type(u'x') && flow.press(LockKey::escape));
    CHECK(flow.screen() == LockScreen::menu && flow.selection() == menu.selection);
    CHECK(flow.press(LockKey::enter) && !shell.length() && shell.output() == ShellOutput::welcome);
    CHECK(!flow.press(LockKey::up));
    for (auto command : {u"clear", u"limpiar", u"pwd"}) {
        CHECK(run(u"   ") && shell.output() == ShellOutput::welcome);
        CHECK(flow.type(u'l') && flow.type(u's') && flow.press(LockKey::tab));
        CHECK(std::string_view(shell.input()) == "ls ");
        for (int y = 14; y < top; ++y) CHECK(row(before, y) == row(state, y));
        for (int i = 0; i < 3; ++i) CHECK(flow.press(LockKey::backspace));
        CHECK(run(command));
        const bool clears = std::u16string_view(command) != u"pwd";
        CHECK(shell.output() == (clears ? ShellOutput::cleared : ShellOutput::text));
        for (int y = 14; y < 119; ++y) {
            const auto pixels = row(state, y);
            CHECK(pixels == row(peren, y));
            CHECK(std::find(pixels.begin(), pixels.end(), welcome_ink) == pixels.end());
            if (clears && y >= 28) CHECK(pixels == decltype(pixels){});
        }
        CHECK(run(u"pwd") && line() == "/" && shell.output() == ShellOutput::text);
        CHECK(run(u"exit") && flow.press(LockKey::enter));
        CHECK(shell.output() == ShellOutput::welcome && row(state, 27) == row(before, 27));
    }
    CHECK(run(u"exit") && flow.screen() == LockScreen::menu && flow.selection() == menu.selection);
    for (int i = 1; i < 8; ++i) {
        CHECK(flow.press(LockKey::down) && flow.press(LockKey::enter));
        CHECK(flow.screen() == (i == 1 ? LockScreen::files : i == 2 ? LockScreen::apps : i == 3 ? LockScreen::settings : LockScreen::unavailable));
        CHECK(flow.press(LockKey::escape));
        CHECK(flow.selection() == i);
    }
}
