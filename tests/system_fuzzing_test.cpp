#include "basalt/lock_flow.hpp"
#include "basalt/utf8.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

namespace {
using namespace basalt;
using K = LockKey;
using Screen = LockScreen;
using Error = Card::Error;

// xorshift32: same stream on every compiler/host, no library random distributions.
constexpr std::array<std::uint32_t, 4> seeds{0x9e3779b9u, 0x13579bdfu, 0xcafef00du, 0x31415926u};
std::uint32_t seed = 0;
unsigned sample = 0, step = 0;
struct Rng {
    std::uint32_t state;
    unsigned next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    unsigned below(unsigned n) { return next() % n; }
};
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, \
    "seed=%08x sample=%u step=%u line=%d: %s\n", static_cast<unsigned>(seed), sample, step, __LINE__, #expr); return false; } } while (false)

struct Store final : SettingsStore {
    Record record{};
    unsigned writes = 0;
    Read read(Record &out) noexcept override { out = record; return Read::ready; }
    bool write(const Record &) noexcept override { ++writes; return false; }
};

bool settings(Rng &rng) {
    for (sample = 0; sample < 1024; ++sample) {
        SettingsValues valid{};
        valid.brightness = 10 + static_cast<int>(rng.below(91));
        valid.accent = static_cast<int>(rng.below(system_accent_count));
        valid.key_repeat = static_cast<KeyRepeatMode>(rng.below(key_repeat_count));
        valid.display_timeout = static_cast<DisplayTimeout>(rng.below(display_timeout_count));
        valid.auto_lock = static_cast<AutoLock>(rng.below(static_cast<unsigned>(AutoLock::count)));
        valid.keep_history = rng.below(2) != 0;
        valid.quick_lock = rng.below(2) != 0;
        valid.battery_saver = static_cast<BatterySaver>(rng.below(static_cast<unsigned>(BatterySaver::count)));
        const auto good = SettingsStore::encode(valid);
        Store store;
        store.record = good;
        if (sample % 4 == 1) {
            // Two different bit positions, making this distinct from the existing single-bit audit.
            const auto a = rng.below(SettingsStore::bytes * 8);
            auto b = rng.below(SettingsStore::bytes * 8 - 1);
            if (b >= a) ++b;
            for (auto bit : {a, b}) store.record[bit / 8] ^= static_cast<std::uint8_t>(1u << (bit % 8));
        } else if (sample % 4 == 2) {
            for (auto &byte : store.record) byte = static_cast<std::uint8_t>(rng.next());
        } else if (sample % 4 == 3) {
            // A well-formed CRC is not enough: reject semantically invalid values.
            auto invalid = valid;
            invalid.brightness = rng.below(2) ? 0 : 101;
            store.record = SettingsStore::encode(invalid);
        }
        SettingsValues out{42, 0};
        const auto before = out;
        const bool ok = SettingsStore::decode(store.record, out);
        if (sample % 4 == 0) CHECK(ok && out == valid);
        else if (sample % 4 != 2) CHECK(!ok);
        if (!ok) CHECK(out == before);
        else {
            CHECK(out.valid());
            SettingsValues roundtrip{};
            CHECK(SettingsStore::decode(SettingsStore::encode(out), roundtrip) && roundtrip == out);
        }
        LockFlow flow([](const void *, std::u16string_view pin) noexcept { return pin == u"qa"; }, nullptr, Card{false}, true);
        flow.load_settings(store);
        CHECK(flow.screen() == Screen::lock);
        CHECK(flow.brightness() >= 10 && flow.brightness() <= 100);
        flow.type(u'x');
        flow.press(K::enter);
        CHECK(flow.screen() == Screen::lock && store.writes == 0);
    }
    return true;
}

bool normalized(std::string_view path) {
    if (path.size() > Card::path_limit || path.substr(0, 4) != "/sd/") return false;
    path.remove_prefix(4);
    while (!path.empty()) {
        auto slash = path.find('/');
        auto part = path.substr(0, slash);
        if (part.empty() || part == "." || part == ".." || part.back() == '.' || part.back() == ' ') return false;
        for (auto c : part) if (c < 32 || c > 126 || c == ':' || c == '\\' || c == '"') return false;
        if (slash == path.npos) return true;
        path.remove_prefix(slash + 1);
    }
    return false;
}

struct Source final : Card::Provider {
    std::string file = "one\ntwo\n";
    mutable unsigned reads = 0, stats = 0;
    mutable bool unsafe_path = false;
    unsigned writes = 0, lifecycle = 0;
    bool present = true;
    unsigned fault = 0;
    bool mounted() const noexcept override { return present; }
    Error stat(const char *path, Card::Info &info) const noexcept override {
        ++stats;
        const std::string_view value(path);
        if (value != "/sd" && !normalized(value)) unsafe_path = true;
        if (value == "/sd/dir") { info = {true, 0}; return Error::none; }
        if (value == "/sd/file.txt" || value == "/sd/dir/file.txt") {
            info = {false, file.size()}; return Error::none;
        }
        return Error::absent;
    }
    Error list(const char *path, Card::Visit visit, void *ctx) const noexcept override {
        if (std::string_view(path) == "/sd" || std::string_view(path) == "/sd/dir") {
            visit(ctx, "file.txt", {false, file.size()});
            return Error::none;
        }
        unsafe_path = true;
        return Error::absent;
    }
    Error read(const char *path, std::uint64_t off, char *out, std::size_t capacity, std::size_t &got) const noexcept override {
        ++reads;
        got = 0;
        if (std::string_view(path) != "/sd/file.txt" && std::string_view(path) != "/sd/dir/file.txt") unsafe_path = true;
        if (fault == 1 || off > file.size()) return Error::io;
        if (fault == 2) return Error::none;
        if (fault == 3) { got = capacity + 1; return Error::none; } // bad count, never write beyond capacity
        got = std::min(capacity, file.size() - static_cast<std::size_t>(off));
        if (fault == 4) got = std::min(got, std::size_t{1});
        std::memcpy(out, file.data() + static_cast<std::size_t>(off), got);
        return Error::none;
    }
    Error space(Card::Space &out) const noexcept override {
        out = {1024, 512}; return Error::none;
    }
    Error mutate(Card::Write, const char *, const char *) noexcept override { ++writes; return Error::read_only; }
    Error append_note(std::string_view) noexcept override { ++writes; return Error::read_only; }
    Error replace_text(const char *, std::string_view) noexcept override { ++writes; return Error::read_only; }
    Error eject() noexcept override { ++lifecycle; return Error::read_only; }
    Error reconnect() noexcept override { ++lifecycle; return Error::read_only; }
};

bool submit(LockFlow &flow, std::u16string_view value) {
    for (auto ch : value) if (!flow.type(ch)) return false;
    return flow.press(K::enter);
}
bool unlock(LockFlow &flow) {
    return submit(flow, u"qa") && flow.press(K::enter) && flow.screen() == Screen::terminal;
}

bool shell_invariants(const Shell &shell) {
    CHECK(shell.length() >= 0 && shell.length() <= Shell::capacity);
    CHECK(shell.cursor() >= 0 && shell.cursor() <= shell.length());
    CHECK(shell.first_visible() >= 0 && shell.first_visible() <= shell.cursor());
    CHECK(std::strlen(shell.input()) == static_cast<std::size_t>(shell.length()));
    CHECK(shell.history_size() >= 0 && shell.history_size() <= Shell::history_limit);
    CHECK(shell.scrollback_size() >= 0 && shell.scrollback_size() <= Shell::scrollback_limit);
    for (const auto &line : shell.lines()) CHECK(line.value.back() == 0);
    return true;
}

bool commands(Rng &rng) {
    const std::array<std::u16string_view, 8> verbs{
        u"cat ", u"head ", u"tail ", u"wc ", u"grep ", u"integrity ", u"cd ", u"help "};
    const std::array<std::u16string_view, 12> args{u"/sd/file.txt",u"../",u"/sd/dir/../file.txt",
        u"\"/sd/file.txt\"",u"/sd/../../",u"99999999999999999999999999",u"\"",u"-1",u"//",
        u" /sd/dir/file.txt",u"/sd/file.txt /sd/foo",u""};
    Source source;
    for (sample = 0; sample < 256; ++sample) {
        LockFlow flow([](const void *, std::u16string_view pin) noexcept { return pin == u"qa"; }, nullptr, Card{source}, true);
        CHECK(unlock(flow));
        std::u16string input(verbs[rng.below(static_cast<unsigned>(verbs.size()))]);
        input += args[rng.below(static_cast<unsigned>(args.size()))];
        const unsigned extras = sample % 4 == 0 ? 0 : rng.below(80);
        for (unsigned i = 0; i < extras; ++i) {
            input += static_cast<char16_t>(rng.below(2) ? rng.below(128) : rng.below(65536));
        }
        step = 0;
        for (char16_t ch : input) {
            ++step;
            flow.type(ch); // controls, Unicode and over-capacity input may be refused
            CHECK(shell_invariants(flow.shell()));
        }
        // Real terminal dispatch; no network, clock, reboot or persistence adapter.
        flow.press(K::enter);
        for (step = 0; step < 256 && (flow.shell().utility_running() || flow.shell().searching()); ++step)
            flow.poll_network();
        CHECK(step < 256);
        CHECK(flow.screen() == Screen::terminal && shell_invariants(flow.shell()));
        CHECK(!source.unsafe_path && source.writes == 0 && source.lifecycle == 0);
    }
    return true;
}

bool paths(Rng &rng) {
    Source source;
    Card card(source);
    const std::array<std::string_view, 16> roots{"/sd/file.txt", "/sd/./file.txt", "/sd/dir/../file.txt",
        "/sd/dir/file.txt/..", "/sd/file.txt/.", "/sd///", "/sd/dir/", "../", "/sd/a.",
        "/sd/a ", "C:\\", "/sd/\"a", "", "/sd\\a", "/sd/../../sd/file.txt", "."};
    for (sample = 0; sample < 1024; ++sample) {
        auto path = std::string(roots[rng.below(static_cast<unsigned>(roots.size()))]);
        if (sample % 3 == 1) path += std::string(rng.below(56), 'z');
        if (sample % 3 == 2) path.insert(rng.below(static_cast<unsigned>(path.size() + 1)), 1, static_cast<char>(rng.next()));
        Card::Path result{};
        Card::Info info{};
        const auto error = card.locate(Card::Path{'/','s','d'}, path, result, info);
        if (error == Error::none) {
            const std::string_view value(result.data());
            CHECK(result.back() == 0);
            CHECK(value == "/" || value == "/sd" || normalized(value));
            if (!info.directory) {
                std::array<char, 18> bytes{};
                bytes.fill('G'); bytes.front() = 'L'; bytes.back() = 'R';
                std::size_t got = 0;
                source.fault = rng.below(5);
                const auto offset = sample % 2 ? std::uint64_t{0} : static_cast<std::uint64_t>(rng.next());
                const auto cap = rng.below(17);
                const auto read = card.read_block(result, offset, bytes.data() + 1, cap, got);
                CHECK(bytes.front() == 'L' && bytes.back() == 'R');
                CHECK(std::all_of(bytes.begin() + 1 + cap, bytes.end() - 1, [](char c) { return c == 'G'; }));
                CHECK(got <= cap && (read == Error::none || got == 0));
                if (offset >= info.bytes) CHECK(read == Error::none && got == 0);
                if (offset < info.bytes && source.fault == 3) CHECK(read == Error::io && got == 0);
            }
        }
        CHECK(!source.unsafe_path && source.writes == 0 && source.lifecycle == 0);
    }
    return true;
}

bool editor_invariants(const TextEditor &editor) {
    CHECK(editor.content().size() <= TextEditor::capacity);
    CHECK(utf8::text(editor.content()));
    CHECK(editor.line() >= 1 && editor.line() <= editor.line_count());
    CHECK(editor.column() >= 1 && editor.column() <= TextEditor::capacity + 1);
    CHECK(editor.cursor_row() >= 0 && editor.cursor_row() < TextEditor::rows);
    CHECK(editor.cursor_col() >= 0 && editor.cursor_col() < TextEditor::columns);
    CHECK(editor.line_count() == 1 + std::count(editor.content().begin(), editor.content().end(), '\n'));
    for (int row = 0; row < TextEditor::rows; ++row) {
        TextEditor::Cells cells{};
        editor.cells(row, cells);
        for (const auto cell : cells) CHECK(cell.ch <= 0x10ffff && !(cell.ch >= 0xd800 && cell.ch <= 0xdfff));
    }
    return true;
}

bool files(Rng &rng) {
    Source source;
    const std::array<std::string_view, 8> atoms{"a", "\xc3\xb1", "\t", "\n", "\xf0\x9f\x98\x80", " ", "\xe2\x82\xac", "}"};
    const std::array<std::string_view, 8> bad{"\xc0\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xe2\x82",
        "\x80", "\x1b", std::string_view("\0", 1), "\r"};
    const std::array<K, 14> keys{K::left,K::right,K::up,K::down,K::line_home,K::line_end,
        K::backspace,K::editor_delete,K::select_left,K::select_right,K::editor_copy,K::editor_cut,K::editor_paste,K::editor_undo};
    for (sample = 0; sample < 128; ++sample) {
        source.file.clear();
        const auto size = rng.below(200);
        for (unsigned i = 0; i < size; ++i) source.file += atoms[rng.below(static_cast<unsigned>(atoms.size()))];
        const auto category = sample % 8;
        if (category == 1) source.file += bad[rng.below(static_cast<unsigned>(bad.size()))];
        if (category == 2) source.file.assign(sample % 16 == 2 ? TextEditor::capacity + 1 : 65536, 'x');
        if (category == 3) source.file.assign(TextEditor::capacity, 'x');
        if (category == 4) source.file = "a\r\nb\nc";
        if (category == 5) source.file.clear();
        if (category == 6) source.file = sample % 16 == 6 ? "a\r\nb\r\n" : "\xef\xbb\xbf" "a\r\nb\r\n";
        source.fault = category == 7 ? 1 + rng.below(3) : 0;
        if (category == 7 && source.file.empty()) source.file = "x";
        const bool expected = category == 0 || category == 3 || category == 5 || category == 6;
        const auto original = source.file;
        const auto initial_reads = source.reads;
        LockFlow flow([](const void *, std::u16string_view pin) noexcept { return pin == u"qa"; }, nullptr, Card{source}, true);
        CHECK(unlock(flow) && submit(flow, u"edit /sd/file.txt"));
        CHECK(flow.screen() == Screen::editor && flow.editor().ready() == expected);
        if (category == 2) CHECK(source.reads == initial_reads);
        if (expected) {
            CHECK(editor_invariants(flow.editor()));
            for (step = 0; step < 128; ++step) {
                if (step % 16 < 5) {
                    constexpr std::array<char16_t, 5> edge{0, 0xd800, 0xdc00, 0xdfff, 0xdbff};
                    flow.type(edge[step % 16]);
                } else if (rng.below(2) == 0) flow.type(static_cast<char16_t>(rng.next()));
                else flow.press(keys[rng.below(static_cast<unsigned>(keys.size()))]);
                CHECK(flow.screen() == Screen::editor && flow.editor().ready());
                CHECK(editor_invariants(flow.editor()));
            }
        }
        CHECK(source.file == original && source.writes == 0 && source.lifecycle == 0 && !source.unsafe_path);
    }
    return true;
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const std::string_view test(argv[1]);
    bool (*run)(Rng &) = nullptr;
    unsigned samples = 0;
    if (test == "settings") { run = settings; samples = 1024; }
    if (test == "commands") { run = commands; samples = 256; }
    if (test == "paths") { run = paths; samples = 1024; }
    if (test == "files") { run = files; samples = 128; }
    if (!run) return 2;
    for (auto value : seeds) {
        seed = value; sample = step = 0;
        Rng rng{seed};
        if (!run(rng)) return 1;
    }
    std::printf("%s: %u samples across %zu deterministic seeds; no unintended writes\n", argv[1], samples * static_cast<unsigned>(seeds.size()), seeds.size());
    return 0;
}
