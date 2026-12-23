#include "basalt/lock_flow.hpp"

#include <algorithm>
#include <cstring>
#include <iostream>

using namespace basalt;
#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " #expr << '\n'; return 1; } } while (false)

struct TestCard final : Card::Provider {
    static constexpr std::string_view line = "0123456789\r\n";
    static constexpr std::uint64_t size = line.size() * 1'000'000;
    mutable std::size_t bytes_read = 0, largest_read = 0;
    bool available = true;
    bool bad_read = false;
    enum class Reply { normal, oversized, partial_error, stalled } reply = Reply::normal;
    bool mounted() const noexcept override { return available; }
    Card::Error stat(const char *path, Card::Info &info) const noexcept override {
        const std::string_view name(path);
        if (name == "/sd/LOG.TXT") info = {false, size};
        else if (name == "/sd/SMALL.TXT") info = {false, 4};
        else if (name == "/sd/EMPTY.TXT") info = {false, 0};
        else if (name == "/sd/BINARY.DAT") info = {false, 3};
        else if (name == "/sd/FOLDER") info = {true, 0};
        else return Card::Error::absent;
        return Card::Error::none;
    }
    Card::Error list(const char *path, Card::Visit visit, void *ctx) const noexcept override {
        if (std::string_view(path) == "/sd" &&
            visit(ctx, "FOLDER", {true, 0})) visit(ctx, "LOG.TXT", {false, size});
        return Card::Error::none;
    }
    Card::Error read(const char *path, std::uint64_t offset, char *out, std::size_t cap,
                     std::size_t &count) const noexcept override {
        if (bad_read) return Card::Error::io;
        // Report inconsistent metadata without ever writing beyond the destination.
        if (reply == Reply::oversized) { count = cap + 1; return Card::Error::none; }
        if (reply == Reply::stalled) { count = 0; return Card::Error::none; }
        if (reply == Reply::partial_error) {
            if (cap) out[0] = 'x';
            count = cap ? 1 : 0;
            return Card::Error::missing;
        }
        const std::string_view name(path);
        if (name == "/sd/LOG.TXT") {
            count = static_cast<std::size_t>(std::min<std::uint64_t>(cap, size - offset));
            for (std::size_t i = 0; i < count; ++i) {
                const auto position = offset + i;
                const auto column = position % line.size();
                out[i] = column == 0 ? static_cast<char>('0' + position / line.size() % 10)
                                     : line[column];
            }
        } else {
            const std::string_view data = name == "/sd/SMALL.TXT" ? "ok\r\n"
                                                               : std::string_view{"a\0b", 3};
            count = std::min(cap, data.size() - static_cast<std::size_t>(offset));
            std::memcpy(out, data.data() + offset, count);
        }
        largest_read = std::max(largest_read, count);
        bytes_read += count;
        return Card::Error::none;
    }
    Card::Error space(Card::Space &out) const noexcept override {
        out = {32ull << 30, 20ull << 30};
        return Card::Error::none;
    }
};

int main() {
    TestCard card;
    LockFlow flow([](const void *, std::u16string_view) noexcept {return true;}, nullptr, Card{card});
    CHECK(flow.type(u'x') && flow.press(LockKey::enter) && flow.press(LockKey::enter));
    const auto &shell = flow.shell();
    const auto run = [&](std::u16string_view command) {
        for (auto ch : command) if (!flow.type(ch)) return false;
        return flow.press(LockKey::enter);
    };
    const auto line = [&](int row = 0) { return std::string_view(shell.lines()[row].value.data()); };
    CHECK(run(u"df") && line() == "Total: 34359738368 B");
    CHECK(run(u"ls -l /sd") && line() == "dir  FOLDER" && line(1) == "12000000 B LOG.TXT");
    CHECK(run(u"cd /sd") && std::string_view(shell.cwd()) == "/sd");
    CHECK(run(u"head LOG.TXT") && line() == "0123456789" && line(4) == "4123456789");
    CHECK(line(5) == "... Usa more para seguir" && !shell.paging());
    CHECK(card.largest_read <= 96 && card.bytes_read < 512);
    CHECK(run(u"more LOG.TXT") && shell.paging() && line(5) == "Enter: mas  ESC: cancelar");
    const auto before = card.bytes_read;
    CHECK(flow.press(LockKey::enter) && shell.paging() && line() == "5123456789");
    CHECK(line(4) == "9123456789");
    CHECK(flow.press(LockKey::enter) && shell.paging() && line() == "0123456789");
    CHECK(card.bytes_read > before && card.bytes_read - before <= 512);
    CHECK(run(u"more SMALL.TXT") && !shell.paging() && line() == "ok" && line(5) == "Fin del archivo");
    CHECK(run(u"more EMPTY.TXT") && !shell.paging() && line() == "Archivo vacio");
    CHECK(run(u"head BINARY.DAT") && line() == "Archivo no es texto legible");
    CHECK(run(u"cat LOG.TXT") && line() == "Archivo demasiado grande");
    CHECK(run(u"more LOG.TXT") && shell.paging());
    card.bad_read = true;
    CHECK(flow.press(LockKey::enter) && !shell.paging() && line() == "Error de lectura de la SD");
    card.bad_read = false;
    CHECK(run(u"more LOG.TXT") && shell.paging());
    card.available = false;
    CHECK(flow.press(LockKey::enter) && !shell.paging() && line() == "Sin tarjeta SD");
    CHECK(run(u"df") && line() == "Sin tarjeta SD");
    card.available = true;
    CHECK(run(u"more LOG.TXT") && shell.paging());
    const auto pre_cancel = card.bytes_read;
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::terminal);
    CHECK(!shell.paging() && line() == "Lectura cancelada");
    CHECK(!flow.press(LockKey::enter) && card.bytes_read == pre_cancel);
    const auto before_tail = card.bytes_read;
    CHECK(run(u"tail -n 10 LOG.TXT") && shell.searching() && line() == "0123456789");
    CHECK(flow.press(LockKey::enter) && !shell.searching() && line() == "5123456789" && line(4) == "9123456789");
    CHECK(card.bytes_read - before_tail < 512 && card.largest_read <= 96);
    const auto before_wc = card.bytes_read;
    CHECK(run(u"wc -l LOG.TXT") && shell.searching());
    CHECK(card.bytes_read - before_wc == 8192 && card.largest_read <= 96);
    CHECK(flow.press(LockKey::escape) && !shell.searching());
    const auto cancelled_wc = card.bytes_read;
    CHECK(!flow.poll_network() && card.bytes_read == cancelled_wc);
    CHECK(run(u"wc -l SMALL.TXT") && !shell.searching() && line() == "1 lineas");
    CHECK(run(u"wc -l LOG.TXT") && shell.searching());
    unsigned work = 0;
    while (shell.searching() && work++ < 2000) flow.poll_network();
    CHECK(!shell.searching() && line() == "1000000 lineas");
    CHECK(run(u"help hex") && line() == "hex ruta");
    CHECK(run(u"hex BINARY.DAT") && line().substr(17, 8) == "61 00 62");
    CHECK(line().substr(29) == "a.b" && line(5) == "Fin del archivo" && !shell.paging());
    CHECK(run(u"hex EMPTY.TXT") && !shell.paging() && line() == "Archivo vacio");
    CHECK(run(u"hex FOLDER") && line() == "Es un directorio");
    const auto before_hex = card.bytes_read;
    CHECK(run(u"hex LOG.TXT") && shell.paging() && line().substr(0, 16) == "0000000000000000");
    CHECK(card.bytes_read - before_hex == 20);
    CHECK(flow.press(LockKey::enter) && line().substr(0, 16) == "0000000000000014");
    CHECK(card.bytes_read - before_hex == 40);
    CHECK(run(u"more SMALL.TXT") && !shell.paging() && line() == "ok");
    CHECK(run(u"hex LOG.TXT") && shell.paging());
    CHECK(flow.press(LockKey::escape) && !shell.paging() && line() == "Lectura cancelada");
    CHECK(run(u"hex LOG.TXT") && shell.paging());
    card.bad_read = true;
    CHECK(flow.press(LockKey::enter) && !shell.paging() && line() == "Error de lectura de la SD");
    card.bad_read = false;
    // Card owns the byte-count contract. Failures never publish a partial count.
    const Card reader{card};
    const Card::Path small{"/sd/SMALL.TXT"};
    char data[4]{};
    std::size_t count = 99;
    const auto read = [&] { return reader.read_block(small, 0, data, sizeof data, count); };
    CHECK(read() == Card::Error::none && count == sizeof data);
    CHECK(reader.read_block(small, sizeof data, data, sizeof data, count) == Card::Error::none && !count);
    card.reply = TestCard::Reply::stalled;
    CHECK(read() == Card::Error::none && !count);
    card.reply = TestCard::Reply::partial_error;
    CHECK(read() == Card::Error::missing && !count);
    card.reply = TestCard::Reply::oversized;
    CHECK(read() == Card::Error::io && !count);
    for (auto reply : {TestCard::Reply::oversized, TestCard::Reply::partial_error,
                       TestCard::Reply::stalled}) {
        card.reply = reply;
        const bool missing = reply == TestCard::Reply::partial_error;
        for (auto command : {u"more SMALL.TXT", u"hex SMALL.TXT", u"tail -n 1 SMALL.TXT"}) {
            CHECK(run(command) && shell.output() == ShellOutput::error);
            CHECK(!shell.paging() && !shell.searching() && line(1).empty());
            CHECK(line() == (missing ? "Sin tarjeta SD" : "Error de lectura de la SD"));
        }
        FileViewer viewer{Card{card}};
        viewer.open(Card::Path{"/sd/SMALL.TXT"});
        CHECK(viewer.poll() && !viewer.busy() && !viewer.row(0)[0]);
        CHECK(viewer.error() == (missing ? Card::Error::missing : Card::Error::io));
        TextEditor editor{Card{card}};
        editor.open(Card::Path{"/sd/SMALL.TXT"});
        CHECK(!editor.ready() && !editor.dirty() && editor.content().empty());
        card.reply = TestCard::Reply::normal;
        CHECK(run(u"cat SMALL.TXT") && line() == "ok");
    }
    CHECK(run(u"cd ..") && line() == "/");
    CHECK(run(u"ls /sdx") && line() == "No existe la ruta");
    card.available = true;
    CHECK(flow.press(LockKey::escape) && flow.press(LockKey::enter));
    CHECK(run(u"df") && line() == "Total: 34359738368 B");
    return 0;
}
