#include "preview_state.hpp"

#include <algorithm>
#include <iostream>
#include <string>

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
    CHECK(shell.first_visible() == Shell::capacity - Shell::visible_input);
    for (int i = 0; i < Shell::capacity; ++i) CHECK(flow.press(LockKey::left));
    CHECK(shell.first_visible() == 0 && !flow.press(LockKey::left));
    CHECK(!flow.press(LockKey::backspace) && !flow.type(u'y'));
    CHECK(row(state, 44)[32] == orange);
    const auto has_more_on_right = [&](int top) {
        for (int y = top; y < top + 7; ++y) {
            const auto pixels = row(state, y);
            if (std::find(pixels.begin() + 230, pixels.begin() + 235, orange) != pixels.begin() + 235)
                return true;
        }
        return false;
    };
    CHECK(has_more_on_right(37));
    for (int i = 0; i < Shell::capacity; ++i) CHECK(flow.press(LockKey::right));
    CHECK(!flow.press(LockKey::right));
    CHECK(!has_more_on_right(37));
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
    CHECK(row(state, 104)[32] == orange);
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
    for (char16_t ch = u'a'; ch <= u'j'; ++ch) CHECK(flow.type(ch) && flow.press(LockKey::enter));
    for (int i = 0; i < Shell::history_limit; ++i) {
        CHECK(flow.press(LockKey::up) && shell.length() == 1 && shell.input()[0] == 'j' - i);
    }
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
    CHECK(tab(u"ayuda bor", "ayuda bor", false));
    CHECK(tab(u"mo", "mo", false));
    CHECK(tab(u"con", "con", false));
    std::u16string limit(Shell::capacity - 3, u' ');
    limit += u"edi";
    CHECK(tab(limit, std::string(limit.begin(), limit.end()), false));
    CHECK(tab(u"cd /sd/d", "cd /sd/docs/"));
    CHECK(tab(u"ir /sd/docs/M", "ir /sd/docs/M", false));
    CHECK(tab(u"edit /sd/docs/M", "edit \"/sd/docs/Mis notas.txt\""));
    CHECK(tab(u"editar \"/sd/docs/M", "editar \"/sd/docs/Mis notas.txt\""));
    CHECK(tab(u"cat /sd/readme.txt | gr", "cat /sd/readme.txt | grep "));
    CHECK(tab(u"  leer \"/sd/docs/Mis notas.txt\" |  fil", "  leer \"/sd/docs/Mis notas.txt\" |  filtrar "));
    CHECK(tab(u"cat /sd/readme.txt | w", "cat /sd/readme.txt | wc "));
    CHECK(tab(u"cat /sd/readme.txt | con", "cat /sd/readme.txt | contar "));
    CHECK(tab(u"cat /sd/readme.txt | ls", "cat /sd/readme.txt | ls", false));
    CHECK(tab(u"cat /sd/readme.txt | ", "cat /sd/readme.txt | ", false));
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
    CHECK(flow.type(u'c') && !flow.press(LockKey::tab));
    while (flow.press(LockKey::right)) {}
    CHECK(flow.press(LockKey::tab));
    CHECK(std::string_view(shell.input()) == "cat \"/sd/docs/Mis notas.txt\"");
    CHECK(flow.press(LockKey::enter) && line() == "Notas de prueba.");
    CHECK(flow.type(u'l') && !flow.press(LockKey::tab)); // ls and lock share the prefix.
    CHECK(flow.type(u's') && flow.press(LockKey::tab) && std::string_view(shell.input()) == "ls ");
    CHECK(flow.type(u'/') && flow.press(LockKey::tab));
    CHECK(std::string_view(shell.input()) == "ls /sd/");
    CHECK(flow.press(LockKey::tab) && std::string_view(shell.input()) == "ls /sd/docs/");
    CHECK(flow.press(LockKey::enter) && shell.output() == ShellOutput::listing);
    CHECK(flow.type(u'c') && !flow.press(LockKey::tab));
    CHECK(flow.type(u'x') && flow.press(LockKey::left));
    CHECK(flow.press(LockKey::up) && flow.press(LockKey::down));
    CHECK(shell.cursor() == 1 && std::string_view(shell.input()) == "cx");
    CHECK(flow.press(LockKey::backspace) && std::string_view(shell.input()) == "x");
    CHECK(flow.press(LockKey::right) && flow.press(LockKey::backspace) && !shell.length());
    CHECK(run(u"clear") && shell.output() == ShellOutput::cleared);
    CHECK(row(state, 20)[32] == orange);
    CHECK(flow.press(LockKey::commands) && shell.output() == ShellOutput::commands);
    CHECK(row(state, 111)[32] == orange);
    int pairs = 0;
    for (int page = 0; page < 7; ++page) {
        CHECK(shell.output() == ShellOutput::commands);
        for (int i = 0; i < Shell::rows - 1; ++i) {
            if (line(i).empty()) continue;
            CHECK(line(i).size() <= Shell::columns && line(i).find(" / ") != line(i).npos);
            const auto pixels = row(state, 47 + i * 9);
            CHECK(std::find(pixels.begin(), pixels.end(), 0xffff) != pixels.end());
            ++pairs;
        }
        CHECK(shell.paging() == (page < 6));
        if (shell.paging()) CHECK(flow.press(LockKey::enter));
    }
    CHECK(pairs == 33 && line(2) == "exit / salir");
    CHECK(flow.press(LockKey::help) && shell.output() == ShellOutput::help);
    CHECK(line() == "help / ayuda" && shell.paging());
    CHECK(flow.type(u'x') && flow.press(LockKey::escape));
    CHECK(flow.screen() == LockScreen::menu && flow.selection() == menu.selection);
    CHECK(flow.press(LockKey::enter) && !shell.length() && shell.output() == ShellOutput::welcome);
    CHECK(!flow.press(LockKey::up));
    CHECK(run(u"exit") && flow.screen() == LockScreen::menu && flow.selection() == menu.selection);
    for (int i = 1; i < 8; ++i) {
        CHECK(flow.press(LockKey::down) && flow.press(LockKey::enter));
        CHECK(flow.screen() == (i == 1 ? LockScreen::files : LockScreen::unavailable));
        CHECK(flow.press(LockKey::escape));
        CHECK(flow.selection() == i);
    }
}
