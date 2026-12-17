#include "preview_state.hpp"
#include "sim_card.hpp"

#include <algorithm>
#include <cstring>
#include <iostream>

using namespace basalt;
#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " #expr << '\n'; return 1; } } while (false)

struct BigLog final : Card::Provider {
    static constexpr std::string_view sample = "0123456789\r\n";
    static constexpr std::uint64_t size = sample.size() * 1'000'000;
    mutable std::uint64_t lowest = size;
    mutable std::size_t count = 0, maximum = 0;
    bool mounted() const noexcept override { return true; }
    Card::Error stat(const char *path, Card::Info &info) const noexcept override {
        const auto key = std::string_view(path);
        if (key != "/sd/log" && key != "/sd/long") return Card::Error::absent;
        info = {false, size};
        return Card::Error::none;
    }
    Card::Error list(const char *, Card::Visit, void *) const noexcept override { return Card::Error::none; }
    Card::Error read(const char *path, std::uint64_t start, char *out, std::size_t capacity,
                     std::size_t &bytes) const noexcept override {
        bytes = static_cast<std::size_t>(std::min<std::uint64_t>(capacity, size - start));
        const auto key = std::string_view(path);
        for (std::size_t i = 0; i < bytes; ++i) {
            const auto part = (start + i) % sample.size();
            out[i] = key == "/sd/long" ? 'X' : part == 0 ?
                     static_cast<char>('0' + (start + i) / sample.size() % 10) : sample[part];
        }
        count += bytes;
        maximum = std::max(maximum, bytes);
        lowest = std::min(lowest, start);
        return Card::Error::none;
    }
    Card::Error space(Card::Space &) const noexcept override { return Card::Error::none; }
};

int main() {
    BigLog log;
    Shell tail{Card{log}};
    const auto tail_run = [&](std::string_view cmd) {
        for (auto ch : cmd) if (!tail.type(ch)) return false;
        return tail.submit() == Shell::Result::redraw;
    };
    CHECK(tail_run("tail /sd/log"));
    CHECK(std::string_view(tail.lines()[0].value.data()) == "4123456789");
    CHECK(std::string_view(tail.lines()[5].value.data()) == "9123456789");
    CHECK(log.maximum == 96 && log.count == 96 && log.lowest == BigLog::size - 96);
    log.count = 0;
    CHECK(tail_run("tail /sd/long"));
    CHECK(log.count == 4096);
    CHECK(std::string_view(tail.lines()[0].value.data()) == "...XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX");
    CHECK(std::string_view(tail.lines()[1].value.data()) == "Cola limitada a 4 KiB");

    preview::SimCard sim;
    LockFlow flow([](const void *, std::u16string_view) noexcept { return true; }, nullptr,
                  Card{sim}, true);
    CHECK(flow.type(u'p') && flow.press(LockKey::enter) && flow.press(LockKey::enter));
    const auto run = [&](std::u16string_view command) {
        for (auto ch : command) if (!flow.type(ch)) return false;
        return flow.press(LockKey::enter);
    };
    const auto line = [&](int row = 0) { return std::string_view(flow.shell().lines()[row].value.data()); };
    Card::Info info;
    CHECK(run(u"tail /sd/largo.txt") && line() == "Dos" && line(5) == "Siete");
    CHECK(run(u"mkdir /sd/prueba") && run(u"rmdir /sd/prueba") && flow.shell().confirming_remove());
    CHECK(!flow.press(LockKey::enter));
    CHECK(sim.mutate(Card::Write::touch, "", "/sd/prueba/archivo") == Card::Error::none);
    CHECK(run(u"si") && line() == "Carpeta no vacia");
    CHECK(sim.stat("/sd/prueba/archivo", info) == Card::Error::none);
    CHECK(run(u"rmdir /sd/prueba") && !flow.shell().confirming_remove());
    CHECK(run(u"rm /sd/prueba/archivo") && run(u"si"));
    CHECK(run(u"cd /sd/PRUEBA") && run(u"rmdir /sd/prueba") && line() == "Sal primero de esa carpeta");
    CHECK(run(u"cd /") && run(u"rmdir /sd/prueba") && flow.press(LockKey::escape));
    CHECK(sim.stat("/sd/prueba", info) == Card::Error::none);
    CHECK(run(u"rmdir /sd/prueba") && run(u"si") && line() == "Carpeta borrada");
    CHECK(sim.stat("/sd/prueba", info) == Card::Error::absent);
    CHECK(run(u"rmdir /sd") && !flow.shell().confirming_remove());

    CHECK(run(u"touch \"/sd/Mi texto.txt\"") && run(u"edit \"/sd/Mi texto.txt\""));
    CHECK(flow.screen() == LockScreen::editor && flow.editor().ready());
    CHECK(preview::ui_state(flow).screen == Screen::editor);
    CHECK(flow.type(u'H') && flow.type(u'L'));
    CHECK(flow.press(LockKey::left) && flow.type(u'O') && flow.press(LockKey::right) &&
          flow.type(u'A') && flow.press(LockKey::enter));
    CHECK(flow.type(u'X') && flow.editor().dirty() && flow.press(LockKey::up));
    CHECK(flow.editor().cursor_row() == 0 && flow.press(LockKey::down));
    CHECK(flow.press(LockKey::commands) && flow.editor().dirty() &&
          flow.editor().mode() == TextEditor::Mode::confirm_save);
    CHECK(flow.press(LockKey::enter) && !flow.editor().dirty());
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::terminal);
    CHECK(run(u"cat \"/sd/Mi texto.txt\"") && line() == "HOLA" && line(1) == "X");
    CHECK(run(u"edit \"/sd/Mi texto.txt\"") && flow.type(u'!'));
    sim.set_write_fault(true);
    CHECK(flow.press(LockKey::commands) && flow.press(LockKey::enter) && flow.editor().dirty());
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::editor);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::terminal);
    sim.set_write_fault(false);
    CHECK(run(u"cat \"/sd/Mi texto.txt\"") && line() == "HOLA");
    CHECK(run(u"cat /sd/no.txt") && flow.shell().output() == ShellOutput::error);

    // Complete a quoted path longer than the 32 visible prompt columns.
    CHECK(run(u"touch \"/sd/Notas de la prueba de pantalla.txt\""));
    for (auto ch : std::u16string_view(u"cat /sd/Notas de la")) CHECK(flow.type(ch));
    CHECK(flow.press(LockKey::tab));
    const auto &shell = flow.shell();
    CHECK(std::string_view(shell.input()) == "cat \"/sd/Notas de la prueba de pantalla.txt\"");
    CHECK(shell.first_visible() > 0 && shell.cursor() == shell.length());
    CHECK(flow.press(LockKey::enter) && line() == "Archivo vacio");
    CHECK(flow.press(LockKey::up) && std::string_view(shell.input()) == shell.submitted());
    CHECK(flow.press(LockKey::down) && !shell.length());

    CHECK(run(u"touch /sd/crlf.txt"));
    Card::Path target{};
    std::copy_n("/sd/crlf.txt", 12, target.begin());
    CHECK(Card{sim}.replace_text(target, "uno\r\ndos\r\n") == Card::Error::none);
    CHECK(run(u"edit /sd/crlf.txt") && flow.type(u'!') && flow.press(LockKey::commands) && flow.press(LockKey::enter));
    CHECK(flow.press(LockKey::escape));
    char data[20]{};
    std::size_t bytes = 0;
    CHECK(sim.read("/sd/crlf.txt", 0, data, sizeof(data), bytes) == Card::Error::none);
    CHECK(std::string_view(data, bytes) == "!uno\r\ndos\r\n");
    return 0;
}
