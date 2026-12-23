#include "basalt/lock_flow.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string_view>

using namespace basalt;

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); return 1; } } while (false)

struct Source final : Card::Provider {
    using Error = Card::Error;
    enum class Mode { bytes, short_reads, fault, wide, deep, overflow, many, binary } mode = Mode::bytes;
    std::uint64_t size = ShellTools::file_limit;
    std::string_view text{};
    mutable unsigned reads = 0, visits = 0, largest = 0;
    bool mounted() const noexcept override { return true; }
    Error stat(const char *path, Card::Info &info) const noexcept override {
        const std::string_view x(path);
        if (x == "/sd/a" || x == "/sd/b") { info = {false, size}; return Error::none; }
        if (x == "/sd" || (mode == Mode::deep && x.size() < 24)) {
            info = {true, 0}; return Error::none;
        }
        return Error::absent;
    }
    Error list(const char *, Card::Visit visit, void *ctx) const noexcept override {
        unsigned count = mode == Mode::wide ? 130 : mode == Mode::overflow ? 2 : 1;
        const auto n = mode == Mode::overflow ? std::numeric_limits<std::uint64_t>::max() : 1;
        for (unsigned i = 0; i < count; ++i) {
            ++visits;
            char name[16]{};
            std::snprintf(name, sizeof name, "%u", i);
            if (!visit(ctx, name, {mode == Mode::deep, n})) break;
        }
        return Error::none;
    }
    Error read(const char *, std::uint64_t offset, char *out, std::size_t capacity,
               std::size_t &got) const noexcept override {
        ++reads;
        largest = std::max(largest, static_cast<unsigned>(capacity));
        got = 0;
        if (mode == Mode::fault && reads == 2) return Error::io;
        if (mode == Mode::fault && reads > 2) return Error::none;
        got = std::min<std::uint64_t>(capacity, size - offset);
        if (mode == Mode::short_reads) got = std::min<std::size_t>(got, 1);
        for (std::size_t i = 0; i < got; ++i) {
            const auto idx = offset + i;
            out[i] = idx < text.size() ? text[static_cast<std::size_t>(idx)] :
                     mode == Mode::many ? '\n' : mode == Mode::binary ? '\0' : 'a';
        }
        return Error::none;
    }
    Error space(Card::Space &) const noexcept override { return Error::absent; }
};

int main() {
    static_assert(sizeof(Shell) < 6144, "Keep shell within its pre-existing static budget");
    static_assert(sizeof(ShellTools) < 1800);
    using Kind = ShellTools::Kind;
    using Step = ShellTools::Step;
    using Mode = Source::Mode;
    Source source;
    const Card card(source);
    const Card::Path cwd{'/'};
    ShellTools tool;
    ShellTools::Row row{};
    const auto run = [&] {
        unsigned bound = 2048;
        Step state = Step::pending;
        while (bound-- && tool.active()) state = tool.step(card, row);
        return state;
    };
    CHECK(tool.begin(Kind::checksum, card, cwd, "/sd/a", {}) == Card::Error::none && tool.active());
    CHECK(tool.step(card, row) == Step::pending && source.reads == 1 && source.largest == ShellTools::block_size);
    tool.cancel();
    CHECK(tool.step(card, row) == Step::end && source.reads == 1);
    source.reads = 0;
    CHECK(tool.begin(Kind::checksum, card, cwd, "/sd/a", {}) == Card::Error::none);
    for (unsigned i = 0; i < ShellTools::file_limit / ShellTools::block_size; ++i)
        CHECK(tool.step(card, row) == Step::pending && source.reads == i + 1);
    CHECK(tool.step(card, row) == Step::row && std::string_view(row.data()) == "CRC32: c32091ff");
    CHECK(tool.step(card, row) == Step::end && !tool.active());
    ++source.size;
    CHECK(tool.begin(Kind::checksum, card, cwd, "/sd/a", {}) == Card::Error::too_large && !tool.active());
    source.size = 260;
    source.mode = Mode::fault;
    source.reads = 0;
    CHECK(tool.begin(Kind::checksum, card, cwd, "/sd/a", {}) == Card::Error::none);
    CHECK(run() == Step::failed && tool.error() == Card::Error::io && source.reads == 2);
    CHECK(tool.begin(Kind::checksum, card, cwd, "/sd/a", {}) == Card::Error::none);
    CHECK(run() == Step::failed && tool.error() == Card::Error::io && source.reads == 3);

    source.mode = Mode::short_reads;
    source.text = "a\r\nb\n";
    source.size = source.text.size();
    source.reads = 0;
    {
        Shell local{card};
        const auto submit = [&](std::string_view command) {
            for (char ch : command)
                if (!local.type(static_cast<char16_t>(ch))) return false;
            return local.submit() == Shell::Result::redraw;
        };
        // Hex and numbered tail fill a window across partial reads. Plain tail requires one read.
        CHECK(submit("hex /sd/a") && source.reads == 5);
        CHECK(std::string_view(local.lines()[0].value.data()).substr(17, 11) == "61 0D 0A 62");
        CHECK(submit("tail -n 1 /sd/a") && std::string_view(local.lines()[0].value.data()) == "b");
        CHECK(source.reads == 12);
        CHECK(submit("tail /sd/a") && local.output() == ShellOutput::error && source.reads == 13);
        source.mode = Mode::fault;
        CHECK(submit("hex /sd/a") && local.output() == ShellOutput::error && source.reads == 14);
        CHECK(submit("tail -n 1 /sd/a") && local.output() == ShellOutput::error && source.reads == 15);
        source.mode = Mode::short_reads;
        source.reads = 0;
    }
    CHECK(tool.begin(Kind::diff, card, cwd, "/sd/a", "/sd/b") == Card::Error::none);
    for (unsigned i = 0; tool.active() && i < 50; ++i) {
        const auto reads = source.reads;
        if (tool.step(card, row) == Step::row) CHECK(std::string_view(row.data()) == "Archivos iguales");
        CHECK(source.reads - reads <= 2);
    }
    CHECK(!tool.active() && source.reads == 10);
    source.mode = Mode::bytes;
    source.text = {};
    source.size = 35;
    CHECK(tool.begin(Kind::uniq, card, cwd, "/sd/a", {}) == Card::Error::none);
    CHECK(run() == Step::failed && std::string_view(tool.limit_error()) == "Limite: 34 columnas por linea");
    source.mode = Mode::many;
    CHECK(tool.begin(Kind::sort, card, cwd, "/sd/a", {}) == Card::Error::none);
    CHECK(run() == Step::failed && std::string_view(tool.limit_error()) == "Limite: 32 lineas para ordenar");
    source.size = 129;
    CHECK(tool.begin(Kind::uniq, card, cwd, "/sd/a", {}) == Card::Error::none);
    CHECK(run() == Step::failed && std::string_view(tool.limit_error()) == "Limite: 128 lineas por texto");
    source.mode = Mode::binary;
    CHECK(tool.begin(Kind::sort, card, cwd, "/sd/a", {}) == Card::Error::none);
    CHECK(run() == Step::failed && tool.error() == Card::Error::binary);
    source.mode = Mode::wide;
    CHECK(tool.begin(Kind::tree, card, cwd, "/sd", {}) == Card::Error::none);
    CHECK(run() == Step::failed && std::string_view(tool.limit_error()) == "Limite: 128 entradas");
    CHECK(source.visits <= (ShellTools::entry_limit + 1) * (ShellTools::entry_limit + 2) / 2);
    source.mode = Mode::deep;
    CHECK(tool.begin(Kind::du, card, cwd, "/sd", {}) == Card::Error::none);
    CHECK(run() == Step::failed && std::string_view(tool.limit_error()) == "Limite: 4 carpetas de fondo");
    source.mode = Mode::overflow;
    CHECK(tool.begin(Kind::du, card, cwd, "/sd", {}) == Card::Error::none);
    CHECK(run() == Step::failed && std::string_view(tool.limit_error()) == "Suma de bytes fuera de rango");

    // Shared lock-flow entry: read-only provider still cannot rename; Esc retains the prompt.
    LockFlow flow([](const void *, std::u16string_view pin) noexcept {return pin == u"qa";},
                  nullptr, card);
    auto type = [&](std::u16string_view s) {
        for (auto c : s) if (!flow.type(c)) return false;
        return true;
    };
    auto key = [&](LockKey k) { return flow.press(k); };
    auto submit = [&](std::u16string_view s) { return type(s) && key(LockKey::enter); };
    CHECK(submit(u"qa") && key(LockKey::enter));
    CHECK(submit(u"renombrar /sd/a /sd/c"));
    CHECK(std::string_view(flow.shell().lines()[0].value.data()) == "Solo lectura fuera de la SD demo");
    CHECK(submit(u"checksum /sd/a") && flow.shell().utility_running() && key(LockKey::escape));
    CHECK(flow.screen() == LockScreen::terminal && !flow.shell().utility_pending());
    CHECK(!flow.poll_network() && key(LockKey::up) && std::string_view(flow.shell().input()) == "checksum /sd/a");
    std::printf("Shell=%zu ShellTools=%zu LockFlow=%zu\n", sizeof(Shell), sizeof(ShellTools), sizeof(LockFlow));
}
