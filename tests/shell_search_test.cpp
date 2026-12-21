#include "basalt/lock_flow.hpp"
#include "sim_card.hpp"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <string>

using namespace basalt;
#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " #expr << '\n'; return 1; } } while (false)

struct LogCard final : Card::Provider {
    std::string log = std::string(1100, 'x');
    mutable std::size_t largest = 0, bytes_read = 0;
    mutable int stats = 0;
    int writes = 0;
    bool present = true;
    LogCard() {
        log.replace(93, 5, "ERROR");
        log[98] = '\r';
        log[99] = '\n';
        log.replace(510, 5, "ERROR");
        log[530] = '\n';
        log.replace(1095, 5, "ERROR");
    }
    bool mounted() const noexcept override { return present; }
    Card::Error mutate(Card::Write, const char *, const char *) noexcept override {
        ++writes;
        return Card::Error::read_only;
    }
    Card::Error append_note(std::string_view) noexcept override {
        ++writes;
        return Card::Error::read_only;
    }
    Card::Error stat(const char *path, Card::Info &info) const noexcept override {
        ++stats;
        if (std::string_view(path) != "/sd/LOG.TXT" && std::string_view(path) != "/sd/a | b")
            return Card::Error::absent;
        info = {false, log.size()};
        return Card::Error::none;
    }
    Card::Error list(const char *, Card::Visit, void *) const noexcept override { return Card::Error::none; }
    Card::Error read(const char *, std::uint64_t offset, char *out, std::size_t cap,
                     std::size_t &count) const noexcept override {
        count = std::min(cap, log.size() - static_cast<std::size_t>(offset));
        std::memcpy(out, log.data() + offset, count);
        largest = std::max(largest, count);
        bytes_read += count;
        return Card::Error::none;
    }
    Card::Error space(Card::Space &) const noexcept override { return Card::Error::none; }
};

int main() {
    preview::SimCard card;
    LockFlow flow([](const void *, std::u16string_view) noexcept { return true; }, nullptr,
                  Card{card}, true);
    for (auto k : {LockKey::enter, LockKey::enter}) {
        if (flow.screen() == LockScreen::lock) CHECK(flow.type(u'x'));
        CHECK(flow.press(k));
    }
    const auto run = [&](std::u16string_view cmd) {
        for (auto ch : cmd) if (!flow.type(ch)) return false;
        return flow.press(LockKey::enter);
    };
    const auto line = [&](int row = 0) { return std::string_view(flow.shell().lines()[row].value.data()); };
    CHECK(run(u"note \"Revisar el log\"") && line() == "Nota guardada en /sd/notes.txt");
    CHECK(run(u"note \"- guardar seguimiento\""));
    CHECK(run(u"cat /sd/notes.txt") && line() == "Revisar el log" && line(1) == "- guardar seguimiento");
    card.set_write_protected(true);
    CHECK(run(u"note \"No debe entrar\"") && flow.shell().output() == ShellOutput::error);
    card.set_write_protected(false);
    CHECK(run(u"cat /sd/notes.txt") && line(2).empty());
    CHECK(run(u"find nota") && line() == "/sd/docs/nota.txt" &&
          line(1) == "/sd/docs/Mis notas.txt");
    CHECK(run(u"find notas /sd/docs") && line() == "/sd/docs/Mis notas.txt");
    CHECK(run(u"find ZZZ") && line(5) == "Sin coincidencias");
    CHECK(run(u"grep Basalt /sd/readme.txt") && line() == "1: Basalt OS");
    CHECK(run(u"grep nada /sd/readme.txt") && line(5) == "Sin coincidencias");
    CHECK(run(u"grep \"el log\" /sd/notes.txt") && line() == "1: Revisar el log");
    CHECK(run(u"sysinfo") && line(2).find("El Teide") != std::string_view::npos &&
          line(3) == "Modo: simulador");

    LogCard log;
    LockFlow search([](const void *, std::u16string_view) noexcept { return true; }, nullptr, Card{log});
    struct Settings final : SettingsStore {
        Read read(Record &record) noexcept override {
            auto prefs = SettingsValues{};
            prefs.quick_lock = true;
            record = encode(prefs);
            return Read::ready;
        }
        bool write(const Record &) noexcept override { return false; }
    } settings;
    search.load_settings(settings);
    CHECK(search.type(u'p') && search.press(LockKey::enter) && search.press(LockKey::enter));
    const auto submit = [&](std::u16string_view cmd) {
        if (cmd.size() > Shell::capacity) return false;
        for (auto ch : cmd) if (!search.type(ch)) return false;
        return search.press(LockKey::enter);
    };
    const auto grep = [&] { return submit(u"grep ERROR /sd/LOG.TXT"); };
    const auto grep_line = [&] { return std::string_view(search.shell().lines()[0].value.data()); };
    CHECK(grep() && search.shell().searching() && grep_line() == "1: xxxxxxxxxxxxxxxxxxxxxxxx");
    CHECK(log.largest == 96 && log.bytes_read == 512);
    CHECK(search.press(LockKey::enter) && search.shell().searching() &&
          grep_line().substr(0, 3) == "2: " && log.bytes_read == 1024);
    CHECK(search.press(LockKey::enter) && !search.shell().searching() &&
          grep_line().substr(0, 3) == "3: " && log.bytes_read == log.log.size());
    CHECK(grep() && search.shell().searching());
    auto before = log.bytes_read;
    CHECK(search.press(LockKey::escape) && search.screen() == LockScreen::terminal);
    CHECK(!search.shell().searching() && grep_line() == "Busqueda cancelada");
    CHECK(!search.press(LockKey::enter) && log.bytes_read == before);
    CHECK(!search.press(LockKey::up) && !search.shell().length());
    for (auto ch : std::u16string_view(u"pwd")) CHECK(search.type(ch));
    CHECK(search.press(LockKey::enter) && grep_line() == "/" && log.bytes_read == before);

    log.log.assign(99'999, '\n');
    log.log += "abcdefghijklmnopqrstuvwxERROR";
    CHECK(grep());
    for (int page = 0; page < 195; ++page) CHECK(search.press(LockKey::enter));
    CHECK(!search.shell().searching() && grep_line() == "100000: abcdefghijklmnopqrstuvwx");

    CHECK(grep() && search.shell().searching());
    before = log.bytes_read;
    CHECK(search.press(LockKey::output_older) && search.shell().viewing_output());
    for (auto ch : std::u16string_view(u"pwd")) CHECK(search.type(ch));
    CHECK(search.press(LockKey::escape) && search.screen() == LockScreen::terminal);
    CHECK(!search.shell().searching() && !search.shell().viewing_output() && grep_line() == "Busqueda cancelada");
    CHECK(!search.poll_network() && log.bytes_read == before && std::string_view(search.shell().input()) == "pwd");
    CHECK(search.press(LockKey::enter) && grep_line() == "/");

    CHECK(submit(u"wc -l /sd/LOG.TXT") && search.shell().searching());
    before = log.bytes_read;
    CHECK(search.press(LockKey::quick_lock) && search.screen() == LockScreen::lock);
    CHECK(!search.poll_network() && log.bytes_read == before);
    CHECK(search.type(u'p') && search.press(LockKey::enter) && search.screen() == LockScreen::terminal);
    CHECK(!search.poll_network() && !search.shell().searching() && log.bytes_read == before);
    CHECK(grep_line() == "Busqueda cancelada");

    const auto stats = log.stats;
    before = log.bytes_read;
    for (auto bad : {u"|", u"| grep x", u"cat /sd/LOG.TXT |", u"cat | wc -l",
                     u"cat /sd/LOG.TXT | grep", u"cat /sd/LOG.TXT | wc",
                     u"cat /sd/LOG.TXT | grep x | wc -l", u"cat /sd/LOG.TXT | | grep x",
                     u"cat /sd/LOG.TXT x | grep x", u"cat /sd/LOG.TXT | grep x /sd/LOG.TXT",
                     u"cat /sd/LOG.TXT | wc -l extra", u"cat /sd/LOG.TXT | contar -n",
                     u"cat /sd/LOG.TXT | grep -ii x", u"cat /sd/LOG.TXT | grep -x x",
                     u"cat /sd/LOG.TXT | grep \"\"", u"cat /sd/LOG.TXT | grep \"x",
                     u"leer \"/sd/LOG.TXT | contar -l", u"cat /sd/LOG.TXT | head -n 1",
                     u"borrar /sd/LOG.TXT | grep x", u"cat /sd/LOG.TXT | editar /sd/LOG.TXT",
                     u"note x | wc -l", u"crear /sd/x | grep x", u"salir | grep x",
                     u"apagar | wc -l", u"cat /sd/LOG.TXT | eco 127.0.0.1"}) {
        CHECK(submit(bad) && search.screen() == LockScreen::terminal);
        CHECK(search.shell().output() == ShellOutput::error && !search.shell().searching());
        CHECK(!search.shell().confirming_remove() && !search.shell().confirming_poweroff());
        CHECK(log.stats == stats && log.bytes_read == before && !log.writes);
    }
    log.log = "A | B\r\na|b\n-FLAG";
    CHECK(submit(u"leer \"/sd/a | b\" | grep -ni \"a | b\"") && grep_line() == "1: A | B");
    CHECK(submit(u"cat /sd/LOG.TXT | filtrar a|b") && grep_line() == "2: a|b");
    CHECK(submit(u"grep a|b /sd/LOG.TXT") && grep_line() == "2: a|b");
    CHECK(submit(u"grep \"A | B\" /sd/LOG.TXT") && grep_line() == "1: A | B");
    CHECK(submit(u"cat /sd/LOG.TXT | grep \"-FLAG\"") && grep_line() == "3: -FLAG");
    CHECK(submit(u"leer /sd/LOG.TXT | contar -l") && grep_line() == "2 lineas");
    log.log.clear();
    CHECK(submit(u"cat /sd/LOG.TXT | wc -l") && grep_line() == "0 lineas");
    log.log.assign(1, '\0');
    CHECK(submit(u"cat /sd/LOG.TXT | grep x") && grep_line() == "Archivo no es texto legible");
    log.present = false;
    CHECK(submit(u"cat /sd/LOG.TXT | wc -l") && grep_line() == "Sin tarjeta SD");
    log.present = true;

    log.log.assign(1024 * 1024, 'x');
    log.log.replace(510, 6, "ERROR\n");
    log.log.back() = '\n';
    log.bytes_read = 0;
    CHECK(submit(u"leer /sd/LOG.TXT | filtrar -in error") && log.bytes_read == 512);
    CHECK(search.press(LockKey::enter) && log.bytes_read == 1024 && grep_line().substr(0, 3) == "1: ");
    CHECK(search.press(LockKey::escape) && !search.shell().searching());
    CHECK(search.press(LockKey::up));
    CHECK(std::string_view(search.shell().input()) == "cat /sd/LOG.TXT | wc -l");
    CHECK(search.press(LockKey::down) && submit(u"pwd") && grep_line() == "/" && log.bytes_read == 1024);
    log.bytes_read = 0;
    CHECK(submit(u"leer /sd/LOG.TXT | wc -l") && log.bytes_read == 8192);
    CHECK(search.press(LockKey::escape) && !search.poll_network() && log.bytes_read == 8192);
    log.bytes_read = 0;
    CHECK(submit(u"cat /sd/LOG.TXT | contar -l") && log.bytes_read == 8192);
    while (search.shell().searching()) {
        before = log.bytes_read;
        search.poll_network();
        CHECK(log.bytes_read > before && log.bytes_read - before <= 8192);
    }
    CHECK(log.bytes_read == log.log.size() && log.largest == 96 && grep_line() == "2 lineas");
    CHECK(!log.writes);

    preview::SimCard full{1};
    CHECK(Card{full}.append_note("no hay espacio") == Card::Error::full);
    Card::Info info;
    CHECK(full.stat("/sd/notes.txt", info) == Card::Error::absent);
    return 0;
}
