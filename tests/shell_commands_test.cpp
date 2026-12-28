#include "basalt/lock_flow.hpp"
#include "sim_card.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <iterator>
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
    bool finish() {
        for (unsigned i = 0; i < 2048 && shell().utility_running(); ++i) flow.poll_network();
        return !shell().utility_running();
    }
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

// One named case per built-in command. CTest discovers the compiled keys.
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
        CHECK(f.run(u"brightness 010") && f.flow.brightness() == 10 && f.line() == "Brillo: 10%");
        CHECK(f.run(u"brightness 100") && f.flow.brightness() == 100);
        CHECK(f.run(u"brightness 0010") && f.shell().output() == ShellOutput::error && f.flow.brightness() == 100);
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
    {"less", [](Fixture &f) {
        CHECK(f.run(u"less /sd") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"less /sd/docs/nota.txt") && f.flow.screen() == LockScreen::viewer);
        CHECK(f.key(LockKey::escape) && f.flow.screen() == LockScreen::terminal);
        return true;
    }, "ver"},
    {"edit", [](Fixture &f) {
        CHECK(f.run(u"touch /sd/demo.txt") && f.run(u"edit /sd/demo.txt") && f.flow.screen() == LockScreen::editor);
        CHECK(f.flow.type(u'x') && f.key(LockKey::commands) && f.key(LockKey::enter) && f.key(LockKey::escape));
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
    {"tree", [](Fixture &f) {
        CHECK(f.run(u"tree /sd/docs") && f.finish() && f.line() == "/sd/docs");
        CHECK(f.line(1) == "nota.txt" || !f.line(1).empty());
        CHECK(f.run(u"tree /sd/readme.txt") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"tree /sd/inexistente") && f.line() == "No existe la ruta");
        CHECK(f.run(u"tree /sd") && f.finish() && f.shell().paging());
        CHECK(f.key(LockKey::escape) && !f.shell().utility_pending() && f.line() == "Operacion cancelada");
        return true;
    }, "arbol"},
    {"stat", [](Fixture &f) {
        CHECK(f.run(u"stat /sd/readme.txt") && f.line(2) == "Tipo: archivo");
        CHECK(f.line(3).find("Datos: ") == 0);
        CHECK(f.run(u"stat /sd/docs") && f.line(2) == "Tipo: directorio");
        CHECK(f.run(u"stat /sd/nope") && f.line() == "No existe la ruta");
        CHECK(f.run(u"stat /sd/docs extra") && f.shell().output() == ShellOutput::error);
        return true;
    }, "detalle"},
    {"du", [](Fixture &f) {
        CHECK(f.run(u"touch /sd/nuevo.txt") && f.card.replace_text("/sd/nuevo.txt", "abc") == Card::Error::none);
        CHECK(f.run(u"du /sd/nuevo.txt") && f.finish() && f.line() == "3 B (datos)");
        CHECK(f.run(u"mkdir /sd/vacia") && f.run(u"du /sd/vacia") && f.finish() && f.line() == "0 B (datos)");
        CHECK(f.run(u"du /sd/nope") && f.line() == "No existe la ruta");
        return true;
    }, "tamano"},
    {"rename", [](Fixture &f) {
        CHECK(f.run(u"touch /sd/origen.txt") && f.card.replace_text("/sd/origen.txt", "safe") == Card::Error::none);
        CHECK(f.run(u"rename /sd/origen.txt /sd/readme.txt") && f.shell().output() == ShellOutput::error);
        CHECK(f.contents("/sd/origen.txt", "safe"));
        CHECK(f.run(u"rename /sd/origen.txt \"/sd/Mi doc.txt\"") && f.absent("/sd/origen.txt"));
        CHECK(f.contents("/sd/Mi doc.txt", "safe"));
        CHECK(f.run(u"rename /sd/origen.txt /sd/destino") && f.shell().output() == ShellOutput::error);
        return true;
    }, "renombrar"},
    {"echo", [](Fixture &f) {
        CHECK(f.run(u"echo \"hola | mundo\"") && f.line() == "hola | mundo");
        CHECK(f.run(u"echo texto libre") && f.line() == "texto libre");
        CHECK(f.run(u"echo \"\"") && f.line().empty());
        CHECK(f.run(u"echo \"texto") && f.shell().output() == ShellOutput::error);
        return true;
    }, "mostrar"},
    {"date", [](Fixture &f) {
        CHECK(f.run(u"date") && f.line() == "Fecha no disponible");
        f.flow.set_clocks(nullptr, []() noexcept -> std::int64_t { return 1704067200; });
        CHECK(f.run(u"date") && f.line() == "2024-01-01 00:00:00 UTC" && f.line(1) == "Fuente: reloj del anfitrion");
        CHECK(f.run(u"date xyz") && f.shell().output() == ShellOutput::error);
        return true;
    }, "fecha"},
    {"uptime", [](Fixture &f) {
        CHECK(f.run(u"uptime") && f.line() == "Actividad no disponible");
        f.flow.set_clocks([]() noexcept -> std::uint64_t { return 90061000; }, nullptr);
        CHECK(f.run(u"uptime") && f.line() == "1 d 01:01:01");
        CHECK(f.run(u"uptime xyz") && f.shell().output() == ShellOutput::error);
        return true;
    }, "actividad"},
    {"sleep", [](Fixture &f) {
        CHECK(f.run(u"sleep 2") && f.line() == "Temporizador no disponible");
        static std::uint64_t now;
        now = 100;
        f.flow.set_clocks([]() noexcept { return now; }, nullptr);
        CHECK(f.run(u"sleep 2") && f.shell().utility_running() && !f.flow.poll_network());
        now += 1999;
        CHECK(!f.flow.poll_network());
        ++now;
        CHECK(f.flow.poll_network() && f.line() == "Espera terminada");
        CHECK(f.run(u"sleep 60") && f.shell().utility_running());
        CHECK(f.flow.type(u'x') && f.key(LockKey::escape) && f.line() == "Espera cancelada");
        CHECK(std::string_view(f.shell().input()) == "x" && f.key(LockKey::backspace));
        CHECK(f.run(u"sleep 61") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"sleep 0") && !f.shell().utility_running() && f.line() == "Espera terminada");
        return true;
    }, "esperar"},
    {"sort", [](Fixture &f) {
        CHECK(f.run(u"touch /sd/lista.txt") && f.card.replace_text("/sd/lista.txt", "b\na\nb\nc\nd\ne\n") == Card::Error::none);
        CHECK(f.run(u"sort /sd/lista.txt") && f.finish() && f.shell().paging());
        CHECK(f.line() == "a" && f.line(1) == "b" && f.line(2) == "b" && f.line(4) == "d");
        CHECK(f.key(LockKey::enter) && f.finish() && f.line() == "e" && !f.shell().paging());
        CHECK(f.shell().scrollback_size() > 5);
        CHECK(f.run(u"sort /sd/nope") && f.shell().output() == ShellOutput::error);
        return true;
    }, "ordenar"},
    {"uniq", [](Fixture &f) {
        CHECK(f.run(u"touch /sd/lista.txt") && f.card.replace_text("/sd/lista.txt", "b\nb\na\nb\n\n\n") == Card::Error::none);
        CHECK(f.run(u"uniq /sd/lista.txt") && f.finish() && !f.shell().paging());
        CHECK(f.line() == "b" && f.line(1) == "a" && f.line(2) == "b" && f.line(3) == "[linea vacia]");
        CHECK(f.run(u"uniq /sd/docs") && f.shell().output() == ShellOutput::error);
        return true;
    }, "unicos"},
    {"diff", [](Fixture &f) {
        CHECK(f.run(u"touch /sd/a") && f.run(u"touch /sd/b"));
        CHECK(f.run(u"diff /sd/a /sd/b") && f.finish() && f.line() == "Archivos iguales");
        CHECK(f.card.replace_text("/sd/a", "a\n") == Card::Error::none &&
              f.card.replace_text("/sd/b", "a\n\n") == Card::Error::none);
        CHECK(f.run(u"diff /sd/a /sd/b") && f.finish() && f.line() == "L2 A:EOF B:NL");
        CHECK(f.line(1) == "[EOF]" && f.line(2) == "[linea vacia]");
        CHECK(f.card.replace_text("/sd/a", "a") == Card::Error::none &&
              f.card.replace_text("/sd/b", "a\n") == Card::Error::none);
        CHECK(f.run(u"diff /sd/a /sd/b") && f.finish() && f.line() == "L1 A:sin NL B:NL");
        CHECK(f.run(u"diff /sd/a") && f.shell().output() == ShellOutput::error);
        return true;
    }, "comparar"},
    {"calc", [](Fixture &f) {
        CHECK(f.run(u"calc -(2+3)*4 + 19%5") && f.line() == "-16");
        CHECK(f.run(u"calc -9223372036854775808") && f.line() == "-9223372036854775808");
        CHECK(f.run(u"calc -9223372036854775808/-1") && f.line() == "Entero fuera de rango");
        CHECK(f.run(u"calc 9223372036854775807+1") && f.line() == "Entero fuera de rango");
        CHECK(f.run(u"calc (10/0)") && f.line() == "Division por cero");
        CHECK(f.run(u"calc a(2)") && f.line() == "Expresion no valida");
        CHECK(f.run(u"calc (((((((((1)))))))))") && f.line() == "Maximo 8 parentesis anidados");
        return true;
    }, "calcular"},
    {"checksum", [](Fixture &f) {
        CHECK(f.run(u"touch /sd/crc.txt") && f.card.replace_text("/sd/crc.txt", "123456789") == Card::Error::none);
        CHECK(f.run(u"checksum /sd/crc.txt") && f.finish() && f.line() == "CRC32: cbf43926");
        CHECK(f.card.replace_text("/sd/crc.txt", "") == Card::Error::none);
        CHECK(f.run(u"checksum /sd/crc.txt") && f.finish() && f.line() == "CRC32: 00000000");
        CHECK(f.run(u"checksum /sd/nope") && f.shell().output() == ShellOutput::error);
        return true;
    }, "huella"},
    {"integrity", [](Fixture &f) {
        CHECK(f.run(u"touch /sd/a.txt") && f.card.replace_text("/sd/a.txt", "abc") == Card::Error::none);
        CHECK(f.run(u"touch /sd/ref") && f.card.replace_text("/sd/ref", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == Card::Error::none);
        CHECK(f.run(u"integrity /sd/a.txt /sd/ref") && f.finish());
        CHECK(f.line() == "SHA-256 calculado | SIM");
        CHECK(f.line(1) == "ba7816bf8f01cfea414140de5dae2223" && f.line(2) == "b00361a396177a9cb410ff61f20015ad");
        CHECK(f.line(3) == "Coincide con referencia" && f.line(4) == "No verifica autenticidad");
        CHECK(std::string_view(f.shell().submitted()).find("[privado]") != std::string_view::npos);
        CHECK(f.run(u"integrity /sd/a.txt") && f.finish() && f.line(3) == "Referencia ausente: sin comparar");
        CHECK(f.run(u"integrity apps") && f.line() == "Apps internas: N/D");
        CHECK(f.run(u"help integrity") && f.line() == "integrity ruta [ref] | apps");
        CHECK(f.contents("/sd/a.txt", "abc"));
        return true;
    }, "integridad"},
    {"version", [](Fixture &f) {
        CHECK(f.run(u"version") && f.line() == "Basalt OS" && !f.line(1).empty());
        f.flow.set_firmware_version([]() noexcept { return "test-firmware"; });
        CHECK(f.run(u"version") && f.line(1) == "test-firmware");
        CHECK(f.run(u"version xyz") && f.shell().output() == ShellOutput::error);
        return true;
    }, "version"},
    {"reboot", [](Fixture &f) {
        CHECK(f.run(u"reboot") && f.line() == "Reinicio no disponible");
        static int called;
        called = 0;
        f.flow.set_rebooter([]() noexcept { ++called; });
        CHECK(f.run(u"reboot") && f.shell().confirming_poweroff() && called == 0);
        CHECK(f.key(LockKey::escape) && called == 0 && f.line() == "Reinicio cancelado");
        CHECK(f.run(u"reboot") && f.run(u"no") && called == 0);
        CHECK(f.run(u"reboot") && f.run(u"si") && called == 1 && f.line() == "Reinicio solicitado");
        CHECK(f.run(u"reboot xyz") && called == 1 && !f.shell().confirming_poweroff());
        return true;
    }, "reiniciar"},
    {"net", [](Fixture &f) {
        CHECK(f.run(u"net diag") && f.flow.screen() == LockScreen::net_diag);
        CHECK(f.flow.net_diagnostic().states[0] == NetState::unavailable);
        CHECK(f.key(LockKey::escape) && f.flow.screen() == LockScreen::terminal);
        CHECK(f.run(u"red diagnostico") && f.flow.screen() == LockScreen::net_diag);
        CHECK(f.key(LockKey::escape) && f.run(u"net diag extra") && f.shell().output() == ShellOutput::error);
        return true;
    }, "net"},
    {"monitor", [](Fixture &f) {
        CHECK(f.run(u"monitor x") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"monitor") && f.flow.screen() == LockScreen::monitor);
        CHECK(f.line() == "Monitor de recursos" && f.flow.monitor().active());
        CHECK(f.key(LockKey::down) && f.flow.monitor().page() == 1);
        CHECK(f.key(LockKey::escape) && f.flow.screen() == LockScreen::terminal && !f.flow.monitor().active());
        return true;
    }, "recursos"},
    {"events", [](Fixture &f) {
        CHECK(f.run(u"events") && f.shell().output() == ShellOutput::error);
        EventLog journal;
        f.flow.set_event_log(&journal);
        CHECK(f.run(u"eventos") && f.line(1) == "Sin eventos");
        for (unsigned i = 0; i < 35; ++i) journal.record(EventCode::sd_ready, i * 1000);
        CHECK(f.run(u"events") && f.line() == "RAM 32/32 | Perdidos 3");
        CHECK(f.line(1) == "+34s I microSD lista");
        CHECK(f.run(u"events 7") && f.line(1) == "+4s I microSD lista");
        CHECK(f.run(u"events 0") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"events 8") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"events 1 2") && f.shell().output() == ShellOutput::error);
        CHECK(journal.size() == 32 && journal.overwritten() == 3);
        f.flow.set_event_log(nullptr);
        return true;
    }, "eventos"},
    {"peren", [](Fixture &f) {
        CHECK(f.run(u"peren") && f.shell().output() == ShellOutput::mascot);
        CHECK(f.run(u"peren x") && f.shell().output() == ShellOutput::error);
        return true;
    }, "peren"},
    {"basalto", [](Fixture &f) {
        CHECK(f.run(u"version"));
        const auto expected = std::string(f.line(1));
        CHECK(f.run(u"basalto") && f.line() == "Basalt OS" && f.line(1) == expected);
        CHECK(f.run(u"basalto x") && f.shell().output() == ShellOutput::error);
        return true;
    }, "basalto"},
    {"magma", [](Fixture &f) {
        CHECK(f.run(u"magma") && f.line() == "Temperatura no disponible");
        CHECK(f.run(u"magma x") && f.shell().output() == ShellOutput::error);
        return true;
    }, "magma"},
    {"caldera", [](Fixture &f) {
        CHECK(f.run(u"caldera") && f.flow.screen() == LockScreen::monitor);
        CHECK(f.key(LockKey::escape) && f.flow.screen() == LockScreen::terminal);
        CHECK(f.run(u"caldera x") && f.shell().output() == ShellOutput::error);
        return true;
    }, "caldera"},
    {"aliseo", [](Fixture &f) {
        const auto sent = f.net.sent;
        CHECK(f.run(u"aliseo") && f.line() == "Red simulada" && f.net.sent == sent);
        CHECK(f.run(u"aliseo -a") && f.shell().output() == ShellOutput::error && f.net.sent == sent);
        return true;
    }, "aliseo"},
    {"tabaiba", [](Fixture &f) {
        CHECK(f.run(u"tabaiba 40") && f.flow.brightness() == 40);
        CHECK(f.line(1) == "Ahorro automatico no disponible");
        CHECK(f.run(u"tabaiba 9") && f.shell().output() == ShellOutput::error && f.flow.brightness() == 40);
        return true;
    }, "tabaiba"},
    {"tajinaste", [](Fixture &f) {
        CHECK(f.run(u"tajinaste") && f.line() == "Tema: basalto");
        CHECK(f.run(u"tajinaste laurisilva") && f.flow.appearance().theme == Theme::laurisilva);
        CHECK(f.run(u"tajinaste color prompt ceniza") && f.flow.appearance().source(Tone::prompt) == 5);
        CHECK(f.run(u"tajinaste arte peren") && f.shell().output() == ShellOutput::welcome);
        CHECK(f.flow.appearance().welcome == WelcomeChoice::peren);
        CHECK(f.run(u"tajinaste guardar") && f.line() == "Preferencias no disponibles");
        CHECK(f.run(u"tajinaste borrar") && f.line() == "Preferencias no disponibles");
        return true;
    }, "tajinaste"},
    {"gofio", [](Fixture &f) {
        CHECK(f.run(u"gofio") && f.line() == "Gofio: combustible de Peren.");
        CHECK(f.run(u"gofio x") && f.shell().output() == ShellOutput::error);
        return true;
    }, "gofio"},
    {"chacho", [](Fixture &f) {
        CHECK(f.run(u"chacho") && f.line() == "Chacho, que bueno verte.");
        CHECK(f.run(u"chacho x") && f.shell().output() == ShellOutput::error);
        return true;
    }, "chacho"},
    {"alias", [](Fixture &f) {
        CHECK(f.run(u"alias hogar pwd") && f.run(u"hogar") && f.line() == "/");
        CHECK(f.run(u"alias abcdefghijkl checksum"));
        CHECK(f.run(u"alias") && f.line() == "hogar -> pwd" &&
              f.line(1) == "abcdefghijkl -> checksum");
        CHECK(f.run(u"alias abcdefghijklm pwd") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"alias hogar2 hogar") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"alias listar pwd") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"alias hogar reiniciar") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"hogar") && f.line() == "/");
        return true;
    }, "alias"},
    {"unalias", [](Fixture &f) {
        CHECK(f.run(u"alias hogar pwd") && f.run(u"unalias hogar") && f.line() == "Alias quitado");
        CHECK(f.run(u"hogar") && f.shell().output() == ShellOutput::unknown);
        CHECK(f.run(u"unalias hogar") && f.shell().output() == ShellOutput::error);
        return true;
    }, "quitaralias"},
    {"set", [](Fixture &f) {
        CHECK(f.run(u"set nombre \"hola canarias\"") && f.run(u"echo $nombre") && f.line() == "hola canarias");
        CHECK(f.run(u"set nested $nombre") && f.run(u"echo $nested") && f.line() == "$nombre");
        CHECK(f.run(u"set borrar si") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"set path /sd/readme.txt") && f.run(u"cat $path") && f.shell().output() == ShellOutput::error);
        CHECK(f.run(u"echo \"$nested\"") && f.line() == "$nested");
        return true;
    }, "variable"},
    {"unset", [](Fixture &f) {
        CHECK(f.run(u"set nombre demo") && f.run(u"unset nombre") && f.line() == "Variable quitada");
        CHECK(f.run(u"echo $nombre") && f.line() == "Variable no encontrada");
        CHECK(f.run(u"unset nombre") && f.shell().output() == ShellOutput::error);
        return true;
    }, "quitarvar"},
};

// An empty palette query returns the Spanish name and the English alternate
// (or a single name for identical spellings). Compare by identity, not rank.
bool matches_catalogue(const Shell &shell, const Case *entries, std::size_t count) {
    std::array<bool, std::size(cases)> seen{};
    if (count != seen.size() || count != static_cast<std::size_t>(shell.palette_count())) return false;
    for (int i = 0; i < shell.palette_count(); ++i) {
        const auto hit = shell.palette_hit(i);
        if (!hit.name) return false;
        const std::string_view name = hit.alternate ? hit.alternate : hit.name;
        unsigned matches = 0;
        for (std::size_t j = 0; j < count; ++j) {
            if (entries[j].name != name) continue;
            if (seen[j] || entries[j].spanish != hit.name) return false;
            seen[j] = true;
            ++matches;
        }
        if (matches != 1) return false;
    }
    return true;
}

bool check_catalogue() {
    Shell shell;
    CHECK(shell.open_palette());
    constexpr auto count = std::size(cases);
    CHECK(matches_catalogue(shell, cases, count));
    CHECK(!matches_catalogue(shell, cases, count - 1));
    std::array<Case, count> edited{};
    std::copy_n(cases, count, edited.begin());
    edited[0].spanish = "invalid";
    CHECK(!matches_catalogue(shell, edited.data(), count));
    edited[0] = edited[1];
    CHECK(!matches_catalogue(shell, edited.data(), count));
    return true;
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    if (std::string_view(argv[1]) == "--catalogue") return check_catalogue() ? 0 : 1;
    if (std::string_view(argv[1]) == "--list") {
        for (const auto &entry : cases) std::cout << entry.name << ' ';
        return std::cout ? 0 : 1;
    }
    for (const auto &entry : cases) {
        if (entry.name != argv[1]) continue;
        for (auto spelling : {entry.name, entry.spanish}) {
            Fixture fixture;
            if (!fixture.run(u"qa") || !fixture.key(LockKey::enter) ||
                fixture.flow.screen() != LockScreen::terminal) return 1;
            const auto pair = entry.name == entry.spanish ? std::string(entry.name)
                : std::string(entry.name) + " / " + std::string(entry.spanish);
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
