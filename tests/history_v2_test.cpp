#include "preview_state.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string_view>

using namespace basalt;

#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #condition); return 1; } } while (false)

struct MemoryStore final : HistoryStore {
    Record data{};
    int reads = 0, writes = 0, erases = 0;
    bool exists = false, reject_write = false, reject_erase = false;
    Read read(Record &out) noexcept override {
        ++reads;
        out = data;
        return exists ? Read::ready : Read::missing;
    }
    bool write(const Record &record) noexcept override {
        ++writes;
        if (reject_write) return false;
        data = record;
        exists = true;
        return true;
    }
    bool erase() noexcept override {
        ++erases;
        if (reject_erase) return false;
        data.fill(0);
        exists = false;
        return true;
    }
    void checksum() noexcept {
        std::uint32_t sum = 2166136261u;
        for (std::size_t i = 0; i < data.size() - 4; ++i) sum = (sum ^ data[i]) * 16777619u;
        for (int i = 0; i < 4; ++i)
            data[data.size() - 4 + i] = static_cast<std::uint8_t>(sum >> (8 * i));
    }
};

struct Session {
    LockFlow flow;
    explicit Session(HistoryStore *store = nullptr)
        : flow([](const void *, std::u16string_view pin) noexcept { return pin == u"qa"; },
               nullptr, Card{}, false, nullptr, nullptr, store) {}
    bool key(LockKey k) { return flow.press(k); }
    bool open() { return flow.type(u'q') && flow.type(u'a') && key(LockKey::enter) && key(LockKey::enter); }
    bool type(std::u16string_view text) {
        for (auto ch : text) if (!flow.type(ch)) return false;
        return true;
    }
    bool run(std::u16string_view command) { return type(command) && key(LockKey::enter); }
    const Shell &shell() const { return flow.shell(); }
    std::string_view input() const { return shell().input(); }
    std::string_view line() const { return shell().lines()[0].value.data(); }
};

static auto pixels(const UiState &state, int y) {
    std::array<std::uint16_t, screen_width> out{};
    out.fill(0x4a69);
    render_row(state, y, out.data());
    return out;
}

int main() {
    static_assert(Shell::history_limit == 16 && HistoryStore::bytes == 25);
    static_assert(sizeof(Shell) < 6144, "Keep shell state within the static budget");
    Session s;
    CHECK(s.open() && s.run(u"pwd") && s.run(u"pwd") && s.shell().history_size() == 1);
    CHECK(s.run(u"ls /sd/docs") && s.run(u"ls /sd") && s.shell().history_size() == 3);
    CHECK(s.type(u"  borrador x") && s.key(LockKey::left));
    const auto draft_cursor = s.shell().cursor();
    CHECK(s.key(LockKey::history_search) && s.shell().history_search_active());
    CHECK(s.type(u"ls") && std::string_view(s.shell().history_query()) == "ls");
    CHECK(std::string_view(s.shell().history_match()) == "ls /sd");
    CHECK(s.key(LockKey::up) && std::string_view(s.shell().history_match()) == "ls /sd/docs");
    CHECK(s.key(LockKey::down) && std::string_view(s.shell().history_match()) == "ls /sd");
    const auto search = preview::ui_state(s.flow);
    auto hidden = search;
    hidden.cursor = false;
    CHECK(preview::terminal_view(s.shell()) == preview::TerminalView::search);
    CHECK(!preview::terminal_prompt_only(true, preview::TerminalView::search, preview::TerminalView::search));
    CHECK(!preview::terminal_prompt_only(true, preview::TerminalView::live, preview::TerminalView::suggestions));
    CHECK(preview::terminal_prompt_only(true, preview::TerminalView::live, preview::TerminalView::live));
    const int top = terminal_layout::prompt_top(s.shell());
    CHECK(top == 42);
    for (int y = 0; y < screen_height; ++y) {
        const auto on = pixels(search, y), off = pixels(hidden, y);
        for (int x = 0; x < screen_width; ++x)
            CHECK((on[x] != off[x]) == (y >= top && y < top + 8 && x >= 32 && x < 37));
    }
    CHECK(s.type(u" nonmatch") && std::string_view(s.shell().history_match()).empty());
    CHECK(s.key(LockKey::escape) && !s.shell().history_search_active());
    CHECK(s.input() == "  borrador x" && s.shell().cursor() == draft_cursor);
    CHECK(s.key(LockKey::history_search) && s.type(u"docs") && s.key(LockKey::enter));
    CHECK(s.input() == "ls /sd/docs" && !s.shell().history_search_active());
    CHECK(std::string_view(s.shell().submitted()) == "ls /sd" && s.shell().history_size() == 3);
    CHECK(s.key(LockKey::down));
    CHECK(s.key(LockKey::down) && s.input() == "  borrador x" && s.shell().cursor() == draft_cursor);

    CHECK(s.key(LockKey::output_older) && s.shell().viewing_output());
    CHECK(s.key(LockKey::line_end) && !s.shell().viewing_output() && s.shell().cursor() == draft_cursor);
    CHECK(s.key(LockKey::line_end) && s.shell().cursor() == s.shell().length());
    CHECK(s.key(LockKey::clear) && s.type(u"  abc def  ghi "));
    CHECK(s.key(LockKey::line_home) && !s.shell().first_visible() && s.shell().cursor() == 0);
    CHECK(s.key(LockKey::word_right) && s.shell().cursor() == 5);
    CHECK(s.key(LockKey::word_right) && s.shell().cursor() == 9);
    CHECK(s.key(LockKey::erase_word_left) && s.input() == "  abc   ghi ");
    CHECK(s.key(LockKey::word_left) && s.shell().cursor() == 2);
    CHECK(s.key(LockKey::line_home) && s.key(LockKey::erase_word_right) && s.input() == "   ghi ");
    CHECK(s.key(LockKey::clear));
    for (int i = 0; i < Shell::capacity; ++i) CHECK(s.flow.type(i == 30 ? u' ' : u'x'));
    CHECK(s.shell().first_visible() > 0 && s.key(LockKey::line_home) && !s.shell().first_visible());
    CHECK(s.key(LockKey::word_right) && s.shell().cursor() == 30);
    CHECK(s.key(LockKey::word_right) && s.shell().cursor() == Shell::capacity);
    CHECK(s.key(LockKey::erase_word_left) && s.shell().length() == 31);
    CHECK(s.key(LockKey::clear) && s.type(u"ayuda bor") && s.key(LockKey::tab));
    CHECK(s.shell().suggestion_count() == 2);
    CHECK(s.key(LockKey::history_search) && s.shell().history_search_active() && !s.shell().suggestion_count());
    CHECK(s.key(LockKey::escape) && s.input() == "ayuda bor");
    CHECK(s.key(LockKey::clear) && s.key(LockKey::commands) && s.shell().paging());
    CHECK(s.key(LockKey::history_search) && s.key(LockKey::escape) && s.shell().paging());
    CHECK(s.key(LockKey::enter) && s.line() == "cd / ir");

    MemoryStore store;
    Session p{&store};
    CHECK(p.open() && p.run(u"pwd") && !p.shell().history_persistent() && !store.reads && !store.writes);
    CHECK(p.run(u"historial guardar") && p.shell().history_persistent() && store.reads == 1);
    CHECK(p.run(u"pwd") && p.run(u"pwd") && store.writes == 1);
    CHECK(p.run(u"listar ") && p.run(u"ls /sd") && store.writes == 1);
    const int visible_count = p.shell().history_size();
    CHECK(p.run(u"note \"made-up token=demo\"") && std::string_view(p.shell().submitted()) == "note [privado]");
    CHECK(p.run(u"ssh qa@127.0.0.1") && std::string_view(p.shell().submitted()) == "ssh [privado]");
    CHECK(p.run(u"grep token=example /sd/readme.txt") && std::string_view(p.shell().submitted()) == "grep [privado]");
    CHECK(p.run(u"singleUnknownSecret") && p.shell().history_size() == visible_count);
    CHECK(p.run(u"pwd TOKEN=not-a-real-secret") && std::string_view(p.shell().submitted()) == "pwd [privado]");
    CHECK(p.shell().history_size() == visible_count && store.writes == 1);
    CHECK(p.run(u"estado") && store.writes == 2 && store.data[4] == 2);
    CHECK(p.run(u"lock") && p.open() && !p.shell().history_persistent() && !p.shell().history_size());
    CHECK(store.reads == 1);
    CHECK(p.run(u"history save") && store.reads == 2 && !p.shell().history_search_active());
    CHECK(p.key(LockKey::up) && p.input() == "estado");
    CHECK(p.key(LockKey::up) && p.input() == "pwd" && !p.key(LockKey::up));
    CHECK(p.key(LockKey::clear) && p.run(u"history no-save"));
    CHECK(!p.shell().history_persistent() && !store.exists && store.erases == 1);
    CHECK(p.run(u"ls") && store.writes == 2 && p.shell().history_size() == 3);
    CHECK(p.run(u"history off") && !p.shell().history_enabled() && !p.shell().history_size());
    CHECK(!p.shell().scrollback_size() && !p.key(LockKey::up) && !p.key(LockKey::history_search));
    CHECK(p.run(u"lock") && p.open() && !p.shell().history_enabled());
    CHECK(p.run(u"pwd") && !p.shell().history_size());
    CHECK(p.run(u"historial activar") && p.run(u"pwd") && p.shell().history_size() == 1);
    CHECK(p.run(u"historial borrar") && !p.shell().history_size());

    CHECK(p.run(u"history save"));
    for (int i = 0; i < 25; ++i) CHECK(p.run(i % 2 ? u"df" : u"pwd"));
    CHECK(store.exists && store.data[4] == HistoryStore::slots);
    Session again{&store};
    CHECK(again.open() && again.run(u"history save") && again.shell().history_size() == Shell::history_limit);
    CHECK(again.key(LockKey::up) && again.input() == "pwd");
    CHECK(again.key(LockKey::up) && again.input() == "df");
    const auto valid = store.data;
    const auto corrupt = [&](int mode) {
        store.data = valid;
        if (!mode) store.data.back() ^= 1;
        else if (mode == 1) { store.data[5] = 99; store.checksum(); }
        else { store.data[6] = store.data[5]; store.checksum(); }
        Session next{&store};
        return next.open() && next.run(u"history save") && !next.shell().history_persistent() &&
               !next.shell().history_size() && next.line() == "Historial guardado no valido";
    };
    CHECK(corrupt(0) && corrupt(1) && corrupt(2));
    store.data = valid;
    store.reject_write = true;
    CHECK(again.key(LockKey::clear) && again.run(u"estado") && store.data == valid);
    CHECK(again.run(u"history save") && again.line() == "Error de historial guardado");
    store.reject_erase = true;
    CHECK(again.run(u"history no-save") && !again.shell().history_persistent() && store.exists);
    store.reject_erase = false;
    CHECK(again.run(u"history clear-saved") && !store.exists);

    Session board;
    CHECK(board.open() && board.run(u"history save") && !board.shell().history_persistent());
    CHECK(board.line() == "Guardado no disponible");
    std::printf("Shell=%zu bytes, HistoryStore::Record=%u bytes\n", sizeof(Shell), HistoryStore::bytes);
}
