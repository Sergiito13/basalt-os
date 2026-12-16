#include "basalt/lock_flow.hpp"
#include "sim_card.hpp"

#include <iostream>
#include <string>
#include <string_view>

namespace {
using namespace basalt;

#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr << '\n'; return false; } } while (false)

struct Network final : NetworkDiagnostics {
    const NetworkInfo info{{192, 0, 2, 10}, {255, 255, 255, 0}};
    IPv4 target{};
    std::uint16_t timeout = 0;
    int sent = 0;
    PingReply reply{PingStatus::pending};

    const char *label() const noexcept override { return "Red simulada"; }
    bool ipv4(NetworkInfo &out) noexcept override { out = info; return true; }
    bool interfaces(Visit visit, void *ctx) noexcept override {
        visit(ctx, {7, true, true, info});
        return true;
    }
    PingStart start_ping(IPv4 address, std::uint16_t ms) noexcept override {
        target = address;
        timeout = ms;
        ++sent;
        return PingStart::started;
    }
    PingReply poll_ping() noexcept override { return reply; }
};

struct Ssh final : SshClient {
    SshTarget target{};
    SshState state = SshState::running;
    int starts = 0, cancels = 0;
    SshStart start(const SshTarget &value) noexcept override {
        target = value;
        ++starts;
        return SshStart::started;
    }
    SshState poll() noexcept override { return state; }
    void cancel() noexcept override { ++cancels; }
};

struct Fixture {
    std::string_view original, alias;
    preview::SimCard card;
    Network net;
    Ssh ssh;
    LockFlow flow{[](const void *, std::u16string_view input) noexcept { return input == u"qa"; },
                  nullptr, Card{card}, true, &net, &ssh};

    const Shell &shell() const { return flow.shell(); }
    bool key(LockKey value) { return flow.press(value); }
    bool run(std::u16string_view command) {
        // Replay the same scenario with only the operation under test in Spanish.
        if (!alias.empty() && command.substr(0, command.find(u' ')) ==
                                  std::u16string(original.begin(), original.end())) {
            for (auto ch : alias) if (!flow.type(ch)) return false;
            command.remove_prefix(original.size());
        }
        for (auto ch : command) if (!flow.type(ch)) return false;
        return key(LockKey::enter);
    }
    std::string_view line(int n = 0) const { return shell().lines()[n].value.data(); }
    bool exists(const char *path, bool directory = false) const {
        Card::Info info{};
        return card.stat(path, info) == Card::Error::none && info.directory == directory;
    }
    bool absent(const char *path) const {
        Card::Info info{};
        return card.stat(path, info) == Card::Error::absent;
    }
    bool contents(const char *path, std::string_view expected) const {
        char bytes[128]{};
        std::size_t count = 0;
        return card.read(path, 0, bytes, sizeof(bytes), count) == Card::Error::none &&
               std::string_view(bytes, count) == expected;
    }
};

struct Case {
    std::string_view name;
    bool (*test)(Fixture &);
    std::string_view spanish;
};

// Keep one named case per command. CMake compares these names with Shell's help catalogue.
const Case cases[] = {
    {"help", [](Fixture &f) {
        CHECK(f.run(u"help") && f.shell().output() == ShellOutput::help);
        CHECK(f.run(u"help cat") && f.line() == "cat ruta");
        CHECK(f.run(u"help nope") && f.shell().output() == ShellOutput::error);
        return true;
    }, "ayuda"},
    {"clear", [](Fixture &f) {
        CHECK(f.run(u"cd /sd") && f.run(u"clear"));
        CHECK(f.shell().output() == ShellOutput::cleared && f.line().empty());
        CHECK(f.run(u"pwd") && f.line() == "/sd");
        return true;
    }, "limpiar"},
    {"history", [](Fixture &f) {
        const auto expected = f.alias.empty() ? "history" : "historial";
        CHECK(f.run(u"pwd") && f.run(u"history") && f.line() == "pwd" && f.line(1) == expected);
        CHECK(f.flow.type(u'x') && f.key(LockKey::up) && std::string_view(f.shell().input()) == expected);
        CHECK(f.key(LockKey::down) && std::string_view(f.shell().input()) == "x");
        return true;
    }, "historial"},
    {"pwd", [](Fixture &f) {
        CHECK(f.run(u"pwd") && f.line() == "/");
        CHECK(f.run(u"cd /sd/docs") && f.run(u"pwd") && f.line() == "/sd/docs");
        return true;
    }, "ruta"},
    {"ls", [](Fixture &f) {
        CHECK(f.run(u"ls /sd") && f.shell().output() == ShellOutput::listing);
        CHECK(f.line() == "docs" && f.shell().lines()[0].icon == Shell::Icon::directory);
        CHECK(f.run(u"ls -l /sd") && f.line() == "dir  docs");
        CHECK(f.run(u"ls /sd/readme.txt") && f.line() == "No es un directorio");
        return true;
    }, "listar"},
    {"cd", [](Fixture &f) {
        CHECK(f.run(u"cd /sd/./docs/") && std::string_view(f.shell().cwd()) == "/sd/docs");
        CHECK(f.run(u"cd nota.txt") && f.line() == "No es un directorio");
        CHECK(f.run(u"cd ../../../../") && std::string_view(f.shell().cwd()) == "/");
        return true;
    }, "ir"},
    {"cat", [](Fixture &f) {
        CHECK(f.run(u"cat \"/sd/docs/Mis notas.txt\"") && f.line() == "Notas de prueba.");
        CHECK(f.run(u"cat /sd/no.txt") && f.line() == "No existe la ruta");
        return true;
    }, "leer"},
    {"head", [](Fixture &f) {
        CHECK(f.run(u"head /sd/largo.txt") && f.line() == "Uno" && f.line(4) == "Cinco");
        CHECK(!f.shell().paging() && f.line(5) == "... Usa more para seguir");
        CHECK(f.run(u"head -n 2 /sd/largo.txt") && f.line() == "Uno" && f.line(1) == "Dos" && f.line(2).empty());
        CHECK(f.run(u"head -n 7 /sd/largo.txt") && f.shell().searching() && f.line(4) == "Cinco");
        CHECK(f.key(LockKey::enter) && f.line() == "Seis" && f.line(1) == "Siete" && !f.shell().searching());
        CHECK(f.run(u"head -n 25 /sd/largo.txt") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"head -n 0 /sd/largo.txt") && !f.shell().searching() && f.line().empty());
        CHECK(f.run(u"head -n 1 \"/sd/docs/Mis notas.txt\"") && f.line() == "Notas de prueba.");
        return true;
    }, "inicio"},
    {"more", [](Fixture &f) {
        CHECK(f.run(u"more /sd/largo.txt") && f.shell().paging() && f.line(4) == "Cinco");
        CHECK(f.key(LockKey::enter) && f.line() == "Seis" && f.line(1) == "Siete" && !f.shell().paging());
        CHECK(f.run(u"more /sd/largo.txt") && f.key(LockKey::escape));
        CHECK(f.flow.screen() == LockScreen::terminal && f.line() == "Lectura cancelada");
        return true;
    }, "paginar"},
    {"hex", [](Fixture &f) {
        CHECK(f.run(u"hex /sd/readme.txt") && f.shell().paging());
        CHECK(f.line().substr(17, 11) == "42 61 73 61");
        CHECK(f.key(LockKey::enter) && f.line().substr(0, 16) == "0000000000000014");
        return true;
    }, "hexadecimal"},
    {"df", [](Fixture &f) {
        CHECK(f.run(u"df /sd") && f.line().substr(0, 7) == "Total: " && f.line(1).substr(0, 7) == "Libre: ");
        f.card.set_present(false);
        CHECK(f.run(u"df") && f.line() == "Sin tarjeta SD");
        return true;
    }, "espacio"},
    {"mkdir", [](Fixture &f) {
        CHECK(f.run(u"mkdir \"/sd/Mis archivos\"") && f.exists("/sd/Mis archivos", true));
        CHECK(f.run(u"mkdir /fuera") && f.shell().output() == ShellOutput::error && f.absent("/fuera"));
        return true;
    }, "carpeta"},
    {"touch", [](Fixture &f) {
        f.card.set_write_protected(true);
        CHECK(f.run(u"touch /sd/demo.txt") && f.shell().output() == ShellOutput::error);
        CHECK(f.absent("/sd/demo.txt"));
        f.card.set_write_protected(false);
        CHECK(f.run(u"touch /sd/demo.txt") && f.contents("/sd/demo.txt", ""));
        CHECK(f.run(u"touch /sd/demo.txt") && f.shell().output() == ShellOutput::error);
        return true;
    }, "crear"},
    {"cp", [](Fixture &f) {
        CHECK(f.run(u"cp /sd/readme.txt /sd/copia.txt") && f.line() == "Archivo copiado");
        CHECK(f.exists("/sd/readme.txt") && f.run(u"cat /sd/copia.txt") && f.line() == "Basalt OS");
        CHECK(f.run(u"cp /sd/largo.txt /sd/copia.txt") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"cat /sd/copia.txt") && f.line() == "Basalt OS");
        return true;
    }, "copiar"},
    {"mv", [](Fixture &f) {
        f.card.set_write_fault(true);
        CHECK(f.run(u"mv /sd/readme.txt /sd/movido.txt") && f.line() == "Error de escritura en la SD");
        CHECK(f.exists("/sd/readme.txt") && f.absent("/sd/movido.txt"));
        f.card.set_write_fault(false);
        CHECK(f.run(u"mv /sd/readme.txt /sd/movido.txt") && f.line() == "Archivo movido");
        CHECK(f.absent("/sd/readme.txt") && f.run(u"cat /sd/movido.txt") && f.line() == "Basalt OS");
        CHECK(f.run(u"mv /sd/movido.txt \"/sd/salir mover.txt\"") && f.exists("/sd/salir mover.txt"));
        return true;
    }, "mover"},
    {"rm", [](Fixture &f) {
        CHECK(f.run(u"rm /sd/readme.txt") && f.run(u"salir") && f.line() == "Borrado cancelado");
        CHECK(f.exists("/sd/readme.txt"));
        CHECK(f.run(u"rm /sd/readme.txt") && f.shell().confirming_remove());
        CHECK(f.key(LockKey::escape) && f.exists("/sd/readme.txt"));
        CHECK(f.run(u"rm /sd/readme.txt") && f.run(u"si") && f.absent("/sd/readme.txt"));
        return true;
    }, "borrar"},
    {"status", [](Fixture &f) {
        CHECK(f.run(u"status") && f.line() == "SIMULADOR - datos de ejemplo" && f.line(4) == "Brillo: 100%");
        return true;
    }, "estado"},
    {"ifconfig", [](Fixture &f) {
        CHECK(f.run(u"ifconfig") && f.line(1) == "IPv4: 192.0.2.10");
        CHECK(f.run(u"ifconfig -a") && f.line(1) == "if7 UP 192.0.2.10");
        CHECK(f.run(u"ifconfig if7") && f.line(3) == "Mascara: 255.255.255.0");
        CHECK(f.run(u"ifconfig if8") && f.line(1) == "Interfaz no encontrada");
        return true;
    }, "red"},
    {"ping", [](Fixture &f) {
        CHECK(f.run(u"ping -c 2 -W 1 127.0.0.1") && f.shell().ping_pending());
        CHECK((f.net.target == IPv4{127, 0, 0, 1}) && f.net.timeout == 1000 && f.net.sent == 1);
        f.net.reply = {PingStatus::reply, 2};
        CHECK(f.flow.poll_network() && f.net.sent == 2);
        f.net.reply = {PingStatus::timeout};
        CHECK(f.flow.poll_network() && f.line(3) == "2 env / 1 rec / 50% perdidos");
        CHECK(f.run(u"ping 127.0.0.1") && f.key(LockKey::escape) && f.line() == "Ping cancelado");
        return true;
    }, "eco"},
    {"ssh", [](Fixture &f) {
        CHECK(f.run(u"ssh -p 2222 qa@127.0.0.1") && f.shell().ssh_active() && f.ssh.starts == 1);
        CHECK(f.ssh.target.port == 2222 && std::string_view(f.ssh.target.user.data()) == "qa");
        f.ssh.state = SshState::closed;
        CHECK(f.flow.poll_network() && f.line() == "SSH cerrado. Terminal local.");
        CHECK(f.run(u"ssh qa@127.0.0.1") && f.key(LockKey::escape) && f.ssh.cancels == 1);
        CHECK(f.run(u"pwd") && f.line() == "/");
        return true;
    }, "conectar"},
    {"brightness", [](Fixture &f) {
        CHECK(f.run(u"brightness 40") && f.flow.brightness() == 40 && f.line() == "Brillo: 40%");
        CHECK(f.run(u"brightness 101") && f.shell().output() == ShellOutput::error && f.flow.brightness() == 40);
        return true;
    }, "brillo"},
    {"open", [](Fixture &f) {
        CHECK(f.run(u"open archivos") && f.flow.screen() == LockScreen::files);
        CHECK(std::string_view(f.flow.files().path()) == "/sd");
        CHECK(f.key(LockKey::escape) && f.flow.screen() == LockScreen::terminal);
        return true;
    }, "abrir"},
    {"lock", [](Fixture &f) {
        CHECK(f.run(u"lock") && f.flow.screen() == LockScreen::lock);
        CHECK(f.run(u"bad") && f.flow.screen() == LockScreen::lock);
        CHECK(f.run(u"qa") && f.flow.screen() == LockScreen::menu);
        return true;
    }, "bloquear"},
    {"poweroff", [](Fixture &f) {
        CHECK(f.run(u"poweroff") && f.shell().confirming_poweroff() && !f.key(LockKey::enter));
        CHECK(f.key(LockKey::escape) && f.flow.screen() == LockScreen::terminal);
        CHECK(f.run(u"poweroff") && f.run(u"si") && f.flow.screen() == LockScreen::powered_off);
        return true;
    }, "apagar"},
    {"note", [](Fixture &f) {
        CHECK(f.run(u"note \"Basalt QA\"") && f.line() == "Nota guardada en /sd/notes.txt");
        CHECK(f.run(u"cat /sd/notes.txt") && f.line() == "Basalt QA");
        return true;
    }, "nota"},
    {"find", [](Fixture &f) {
        CHECK(f.run(u"find notas /sd/docs") && f.line() == "/sd/docs/Mis notas.txt");
        CHECK(f.run(u"find se-inexistente") && f.line(5) == "Sin coincidencias");
        return true;
    }, "buscar"},
    {"grep", [](Fixture &f) {
        CHECK(f.run(u"grep Basalt /sd/readme.txt") && f.line() == "1: Basalt OS");
        CHECK(f.run(u"grep -in bASALT /sd/readme.txt") && f.line() == "1: Basalt OS");
        CHECK(f.run(u"grep -n bASALT /sd/readme.txt") && f.line(5) == "Sin coincidencias");
        CHECK(f.run(u"grep -x Basalt /sd/readme.txt") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"touch /sd/dash.txt") && f.card.replace_text("/sd/dash.txt", "-FLAG\r\n") == Card::Error::none);
        CHECK(f.run(u"grep \"-FLAG\" /sd/dash.txt") && f.line() == "1: -FLAG");
        CHECK(f.run(u"grep -- -FLAG /sd/dash.txt") && f.line() == "1: -FLAG");
        CHECK(f.run(u"grep inexistente /sd/readme.txt") && f.line(5) == "Sin coincidencias");
        return true;
    }, "filtrar"},
    {"sysinfo", [](Fixture &f) {
        CHECK(f.run(u"sysinfo") && f.line(2).find("El Teide") != std::string_view::npos);
        CHECK(f.line(3) == "Modo: simulador" && f.line(4) == "Pantalla: 240 x 135");
        return true;
    }, "teide"},
    {"tail", [](Fixture &f) {
        CHECK(f.run(u"tail /sd/largo.txt") && f.line() == "Dos" && f.line(5) == "Siete");
        CHECK(f.run(u"tail -n 2 /sd/largo.txt") && f.line() == "Seis" && f.line(1) == "Siete" && f.line(2).empty());
        CHECK(f.run(u"tail -n 7 /sd/largo.txt") && f.shell().searching() && f.line() == "Uno");
        CHECK(f.key(LockKey::escape) && !f.shell().searching() && f.flow.screen() == LockScreen::terminal);
        CHECK(f.run(u"tail -n -2 /sd/largo.txt") && f.shell().output() == ShellOutput::error);
        return true;
    }, "final"},
    {"wc", [](Fixture &f) {
        CHECK(f.run(u"wc -l /sd/largo.txt") && f.line() == "6 lineas");
        CHECK(f.run(u"touch /sd/wc.txt") && f.run(u"wc -l /sd/wc.txt") && f.line() == "0 lineas");
        CHECK(f.run(u"wc -l /sd/docs") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"wc /sd/largo.txt") && f.shell().output() == ShellOutput::error);
        return true;
    }, "contar"},
    {"edit", [](Fixture &f) {
        CHECK(f.run(u"touch /sd/demo.txt") && f.run(u"edit /sd/demo.txt") && f.flow.screen() == LockScreen::editor);
        CHECK(f.flow.type(u'x') && f.key(LockKey::commands) && f.key(LockKey::escape));
        CHECK(f.flow.screen() == LockScreen::terminal && f.contents("/sd/demo.txt", "x"));
        return true;
    }, "editar"},
    {"rmdir", [](Fixture &f) {
        CHECK(f.run(u"rmdir /sd/docs") && !f.shell().confirming_remove());
        CHECK(f.run(u"mkdir /sd/vacia") && f.run(u"rmdir /sd/vacia") && f.shell().confirming_remove());
        CHECK(f.run(u"si") && f.absent("/sd/vacia"));
        return true;
    }, "borrardir"},
    {"exit", [](Fixture &f) {
        CHECK(f.run(u"cd /sd") && f.run(u"exit") && f.flow.screen() == LockScreen::menu);
        CHECK(f.key(LockKey::enter) && f.run(u"pwd") && f.line() == "/");
        return true;
    }, "salir"},
};
} // namespace

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    for (const auto &entry : cases) {
        if (entry.name != argv[1]) continue;
        for (auto spelling : {entry.name, entry.spanish}) {
            Fixture fixture;
            if (!fixture.run(u"qa") || !fixture.key(LockKey::enter) ||
                fixture.flow.screen() != LockScreen::terminal) return 1;
            const auto pair = std::string(entry.name) + " / " + std::string(entry.spanish);
            std::string usage, summary;
            for (auto help : {"help ", "ayuda "}) {
                for (auto target : {entry.name, entry.spanish}) {
                    const auto query = help + std::string(target);
                    if (!fixture.run(std::u16string(query.begin(), query.end())) ||
                        fixture.shell().output() != ShellOutput::text ||
                        fixture.line().substr(0, entry.name.size()) != entry.name ||
                        fixture.line(1).empty() || fixture.line(2) != pair) return 1;
                    if (usage.empty()) {
                        usage = fixture.line();
                        summary = fixture.line(1);
                    }
                    if (usage != fixture.line() || summary != fixture.line(1)) return 1;
                }
            }
            if (!fixture.key(LockKey::escape) || !fixture.key(LockKey::enter)) return 1;
            fixture.original = entry.name;
            if (spelling == entry.spanish) fixture.alias = spelling;
            if (!entry.test(fixture)) {
                std::cerr << "Command case failed: " << spelling << '\n';
                return 1;
            }
        }
        return 0;
    }
    std::cerr << "Unknown command test: " << argv[1] << '\n';
    return 2;
}
