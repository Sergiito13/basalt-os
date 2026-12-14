#include "basalt/lock_flow.hpp"
#include "sim_card.hpp"

#include <iostream>

using namespace basalt;
#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " #expr << '\n'; return 1; } } while (false)

int main() {
    preview::SimCard sim;
    LockFlow flow([](const void *, std::u16string_view) noexcept { return true; }, nullptr, Card{sim});
    CHECK(flow.type(u'x') && flow.press(LockKey::enter) && flow.press(LockKey::enter));
    const auto &shell = flow.shell();
    const auto run = [&](std::u16string_view cmd) {
        for (auto ch : cmd) if (!flow.type(ch)) return false;
        return flow.press(LockKey::enter);
    };
    const auto line = [&] { return std::string_view(shell.lines()[0].value.data()); };
    Card::Info info;
    const auto exists = [&](const char *path, bool directory, std::uint64_t bytes) {
        return sim.stat(path, info) == Card::Error::none && info.directory == directory &&
               info.bytes == bytes;
    };
    const auto absent = [&](const char *path) { return sim.stat(path, info) == Card::Error::absent; };
    CHECK(run(u"mkdir /no") && !exists("/no", true, 0));
    CHECK(run(u"touch /sd/../root.txt") && shell.output() == ShellOutput::error);
    CHECK(run(u"touch C:/temp/a") && shell.output() == ShellOutput::error);
    CHECK(run(u"touch /sd/file.") && shell.output() == ShellOutput::error);
    CHECK(run(u"touch /sd/*.txt") && shell.output() == ShellOutput::error);
    CHECK(run(u"mkdir \"/sd/Mis notas\"") && exists("/sd/Mis notas", true, 0));
    CHECK(run(u"cd \"/sd/Mis notas\"") && line() == "/sd/Mis notas");
    CHECK(run(u"touch limpio.txt") && exists("/sd/Mis notas/limpio.txt", false, 0));
    CHECK(run(u"touch LIMPIO.TXT") && shell.output() == ShellOutput::error);
    CHECK(run(u"cp /sd/readme.txt limpio.txt") && shell.output() == ShellOutput::error);
    CHECK(exists("/sd/Mis notas/limpio.txt", false, 0));
    CHECK(run(u"mv /sd/readme.txt limpio.txt") && shell.output() == ShellOutput::error);
    CHECK(sim.stat("/sd/readme.txt", info) == Card::Error::none && info.bytes > 0);
    CHECK(run(u"cp /sd/readme.txt \"Copia uno.txt\"") && line() == "Archivo copiado");
    CHECK(run(u"cat \"Copia uno.txt\"") && line() == "Basalt OS");
    CHECK(run(u"mv \"Copia uno.txt\" copia.txt") && line() == "Archivo movido");
    CHECK(absent("/sd/Mis notas/Copia uno.txt") && run(u"cat copia.txt") && line() == "Basalt OS");
    CHECK(run(u"rm -r /sd") && !shell.confirming_remove());
    CHECK(run(u"rm /sd/docs") && !shell.confirming_remove());
    CHECK(run(u"rm limpio.txt") && shell.confirming_remove());
    CHECK(!flow.press(LockKey::enter) && exists("/sd/Mis notas/limpio.txt", false, 0));
    CHECK(!flow.press(LockKey::up));
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::terminal);
    CHECK(exists("/sd/Mis notas/limpio.txt", false, 0));
    CHECK(run(u"rm limpio.txt") && run(u"no") && line() == "Borrado cancelado");
    CHECK(exists("/sd/Mis notas/limpio.txt", false, 0));
    CHECK(run(u"rm limpio.txt") && run(u"si") && line() == "Archivo borrado");
    CHECK(absent("/sd/Mis notas/limpio.txt"));
    sim.set_write_protected(true);
    CHECK(run(u"touch no.txt") && absent("/sd/Mis notas/no.txt"));
    sim.set_write_protected(false);
    sim.set_write_fault(true);
    CHECK(run(u"mv copia.txt falla.txt") && line() == "Error de escritura en la SD");
    CHECK(absent("/sd/Mis notas/falla.txt"));
    CHECK(run(u"cat copia.txt") && line() == "Basalt OS");
    sim.set_write_fault(false);
    CHECK(run(u"rm copia.txt") && shell.confirming_remove());
    sim.set_present(false);
    CHECK(run(u"si") && line() == "Sin tarjeta SD");
    sim.set_present(true);
    CHECK(run(u"cat copia.txt") && line() == "Basalt OS");
    CHECK(flow.press(LockKey::escape) && flow.press(LockKey::enter));
    CHECK(run(u"cat \"/sd/Mis notas/copia.txt\"") && line() == "Basalt OS");

    preview::SimCard full{1};
    Shell limited{Card{full}};
    for (char ch : std::string_view{"cp /sd/readme.txt /sd/destino.txt"}) CHECK(limited.type(ch));
    CHECK(limited.submit() == Shell::Result::redraw);
    CHECK(std::string_view(limited.lines()[0].value.data()) == "Tarjeta SD llena");
    CHECK(full.stat("/sd/destino.txt", info) == Card::Error::absent);
    CHECK(full.stat("/sd/readme.txt", info) == Card::Error::none);

    preview::SimCard no_slots;
    char name[] = "/sd/archivo00";
    for (int i = 0; i < 17; ++i) {
        name[11] = static_cast<char>('0' + i / 10);
        name[12] = static_cast<char>('0' + i % 10);
        CHECK(no_slots.mutate(Card::Write::touch, "", name) == Card::Error::none);
    }
    CHECK(no_slots.mutate(Card::Write::touch, "", "/sd/otro") == Card::Error::full);
    CHECK(no_slots.stat("/sd/otro", info) == Card::Error::absent);
    CHECK(no_slots.mutate(Card::Write::move, "/sd/readme.txt", "/sd/otro") == Card::Error::none);
    CHECK(no_slots.stat("/sd/otro", info) == Card::Error::none && info.bytes > 0);
    return 0;
}
