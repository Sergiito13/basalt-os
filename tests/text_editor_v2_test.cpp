#include "basalt/lock_flow.hpp"
#include "basalt/utf8.hpp"
#include "preview_state.hpp"
#include "sim_card.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <string_view>

using namespace basalt;
using Mode = TextEditor::Mode;
using Ink = TextEditor::Ink;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); return 1; } } while (false)

struct Session {
    preview::SimCard volume;
    LockFlow flow{[](const void *, std::u16string_view pin) noexcept {return pin == u"qa";},
                  nullptr, Card{volume}, true};
    bool type(std::u16string_view s) {
        for (auto c : s) if (!flow.type(c) && !(c >= 0xd800 && c <= 0xdbff)) return false;
        return true;
    }
    bool key(LockKey k) { return flow.press(k); }
    bool run(std::u16string_view s) { return type(s) && key(LockKey::enter); }
    bool open() { return run(u"qa") && key(LockKey::enter); }
    bool file(const char *path, std::string_view text) {
        return volume.mutate(Card::Write::touch, "", path) == Card::Error::none &&
               volume.replace_text(path, text) == Card::Error::none;
    }
    std::string raw(const char *path) {
        std::array<char, Card::editor_limit> bytes{};
        std::size_t n = 0;
        if (volume.read(path, 0, bytes.data(), bytes.size(), n) != Card::Error::none) return {};
        return {bytes.data(), n};
    }
    const TextEditor &editor() const { return flow.editor(); }
    const char *status() const { return editor().status(); }
    bool go(std::u16string_view line) { return key(LockKey::editor_go) && run(line); }
    bool prepare(std::u16string_view from, std::u16string_view to) {
        return key(LockKey::editor_replace) && run(from) && run(to) && editor().mode() == Mode::replace_choice;
    }
};

struct Protected final : Card::Provider {
    unsigned called = 0;
    bool mounted() const noexcept override { return true; }
    Card::Error stat(const char *, Card::Info &info) const noexcept override {
        info = {false, 0}; return Card::Error::none;
    }
    Card::Error list(const char *, Card::Visit, void *) const noexcept override { return Card::Error::none; }
    Card::Error read(const char *, std::uint64_t, char *, std::size_t, std::size_t &out) const noexcept override {
        out = 0; return Card::Error::none;
    }
    Card::Error space(Card::Space &) const noexcept override { return Card::Error::absent; }
    Card::Error replace_text(const char *, std::string_view) noexcept override {
        ++called; return Card::Error::none;
    }
};

int main() {
    static_assert(TextEditor::capacity == 1536 && TextEditor::history_limit == 6);
    static_assert(sizeof(TextEditor) < 4096, "Keep editor within the embedded static budget");
    static_assert(sizeof(LockFlow) < 12288);
    Session s;
    CHECK(s.open());
    const std::string body = "\xef\xbb\xbf" "Espa\xc3\xb1" "a\r\n" "L\xc3\xad" "nea\r\n";
    CHECK(s.file("/sd/utf8.md", body) && s.run(u"edit /sd/utf8.md"));
    CHECK(s.editor().ready() && s.editor().format() == TextEditor::Format::markdown);
    CHECK(s.editor().line_count() == 3 && s.editor().line() == 1 && s.editor().column() == 1);
    TextEditor::Cells cells{};
    s.editor().cells(0, cells);
    CHECK(cells[4].ch == 0x00f1);
    CHECK(s.key(LockKey::line_end) && s.editor().column() == 7);
    CHECK(s.key(LockKey::select_left) && s.key(LockKey::select_left) && s.editor().column() == 5);
    s.editor().cells(0, cells);
    CHECK(cells[4].selected && cells[5].selected && !cells[3].selected);
    CHECK(s.key(LockKey::editor_cut) && s.editor().content() == "Espa\nL\xc3\xad" "nea\n");
    CHECK(s.key(LockKey::editor_undo) && !s.editor().dirty() && s.editor().column() == 5);
    CHECK(s.key(LockKey::editor_redo) && s.editor().dirty());
    CHECK(s.key(LockKey::editor_paste) && s.editor().content() == "Espa\xc3\xb1" "a\nL\xc3\xad" "nea\n");
    CHECK(s.go(u"2") && s.editor().line() == 2 && s.editor().column() == 1);
    CHECK(s.type(u"\U0001f600") && s.editor().column() == 2);
    CHECK(s.key(LockKey::backspace) && s.editor().column() == 1 && utf8::text(s.editor().content()));
    CHECK(s.type(u"\u00c1\u00e9\u00ed\u00f3\u00fa\u00fc"));
    CHECK(s.key(LockKey::commands) && s.editor().mode() == Mode::confirm_save && s.raw("/sd/utf8.md") == body);
    CHECK(s.key(LockKey::escape) && s.editor().dirty() && s.raw("/sd/utf8.md") == body);
    s.volume.set_write_fault(true);
    CHECK(s.key(LockKey::commands) && s.key(LockKey::enter) && s.editor().dirty() && s.raw("/sd/utf8.md") == body);
    s.volume.set_write_fault(false);
    CHECK(s.key(LockKey::commands) && s.key(LockKey::enter) && !s.editor().dirty());
    const auto saved = s.raw("/sd/utf8.md");
    CHECK(saved.substr(0, 3) == "\xef\xbb\xbf" && saved.find("\r\n") != saved.npos && utf8::text(saved, true));
    CHECK(s.key(LockKey::editor_undo) && s.editor().dirty());
    CHECK(s.key(LockKey::editor_redo) && !s.editor().dirty());
    CHECK(s.key(LockKey::escape) && s.flow.screen() == LockScreen::terminal);
    CHECK(s.run(u"lock") && s.open() && s.run(u"edit /sd/utf8.md"));
    CHECK(s.key(LockKey::editor_paste) && std::string_view(s.status()) == "Portapapeles vacio");
    CHECK(s.key(LockKey::escape));

    CHECK(s.file("/sd/search.txt", "a x a x\na") && s.run(u"edit /sd/search.txt"));
    CHECK(s.key(LockKey::editor_find) && s.run(u"a") && s.editor().column() == 2);
    CHECK(s.key(LockKey::editor_next) && s.editor().column() == 6);
    CHECK(s.prepare(u"x", u"\u00f1") && s.key(LockKey::enter));
    CHECK(s.editor().content() == "a x a \xc3\xb1\na");
    CHECK(s.prepare(u"a", u"\u00e1\u00e9") && s.type(u"a") && s.editor().mode() == Mode::confirm_all);
    CHECK(s.editor().match_count() == 3 && s.editor().content() == "a x a \xc3\xb1\na");
    CHECK(s.key(LockKey::escape) && s.editor().content() == "a x a \xc3\xb1\na");
    CHECK(s.prepare(u"a", u"\u00e1\u00e9") && s.type(u"a") && s.key(LockKey::enter));
    CHECK(s.editor().content() == "\xc3\xa1\xc3\xa9 x \xc3\xa1\xc3\xa9 \xc3\xb1\n\xc3\xa1\xc3\xa9");
    CHECK(s.key(LockKey::editor_undo) && s.editor().content() == "a x a \xc3\xb1\na");
    CHECK(s.key(LockKey::editor_redo) && utf8::text(s.editor().content()));
    CHECK(s.key(LockKey::escape) && s.editor().mode() == Mode::confirm_exit);
    CHECK(s.key(LockKey::enter) && s.editor().mode() == Mode::edit && s.editor().dirty());
    CHECK(s.key(LockKey::escape) && s.key(LockKey::escape) && s.flow.screen() == LockScreen::terminal);
    CHECK(s.raw("/sd/search.txt") == "a x a x\na");

    CHECK(s.file("/sd/large.txt", std::string(1535, 'x') + "a") && s.run(u"edit /sd/large.txt"));
    CHECK(s.editor().ready() && s.editor().content().size() == TextEditor::capacity);
    CHECK(s.key(LockKey::line_end) && s.editor().column() == 1537 && s.editor().first_column() > 1);
    CHECK(s.prepare(u"a", u"exceso") && s.type(u"a") && s.key(LockKey::enter));
    CHECK(s.editor().content() == std::string(1535, 'x') + "a" && !s.editor().dirty());
    CHECK(std::string_view(s.status()) == "Limite del editor: 1536 B");
    CHECK(s.key(LockKey::line_home) && s.editor().first_column() == 1 && s.key(LockKey::escape));

    CHECK(s.file("/sd/many.txt", std::string(25, 'a')) && s.run(u"edit /sd/many.txt"));
    CHECK(s.prepare(u"a", u"b") && s.type(u"a") && s.editor().mode() == Mode::replace_choice);
    CHECK(s.editor().content() == std::string(25, 'a') && !s.editor().dirty());
    CHECK(s.key(LockKey::escape) && s.key(LockKey::escape) && s.key(LockKey::escape));

    CHECK(s.file("/sd/lines.txt", "uno\ndos\ntres\n4\n5\n6\n7\n8\n9\n") && s.run(u"edit /sd/lines.txt"));
    CHECK(s.go(u"9") && s.editor().line() == 9 && s.editor().first_line() == 3);
    CHECK(s.key(LockKey::output_older) && s.editor().line() == 2 && s.editor().first_line() == 2);
    CHECK(s.go(u"999") && std::string_view(s.status()) == "Linea fuera del archivo");
    CHECK(s.key(LockKey::escape));
    CHECK(s.key(LockKey::escape));

    struct Highlight { const char *path; std::u16string_view edit; const char *text; unsigned col; Ink shade; };
    for (const auto &f : {
         Highlight{"/sd/t.txt", u"edit /sd/t.txt", "normal", 0, Ink::text},
         Highlight{"/sd/t.log", u"edit /sd/t.log", "ERROR fallo", 0, Ink::keyword},
         Highlight{"/sd/t.json", u"edit /sd/t.json", "{\"a\":2}", 5, Ink::number},
         Highlight{"/sd/t.ini", u"edit /sd/t.ini", "x=y", 2, Ink::string},
         Highlight{"/sd/t.csv", u"edit /sd/t.csv", "a,b", 1, Ink::delimiter},
         Highlight{"/sd/t.md", u"edit /sd/t.md", "# titulo", 0, Ink::keyword}}) {
        CHECK(s.file(f.path, f.text) && s.run(f.edit));
        s.editor().cells(0,cells);
        CHECK(cells[f.col].ink == f.shade);
        CHECK(s.key(LockKey::escape));
    }

    CHECK(s.file("/sd/bad.txt", "\xed\xa0\x80") && s.run(u"edit /sd/bad.txt"));
    CHECK(!s.editor().ready() && std::string_view(s.status()) == "Texto UTF-8 no valido");
    CHECK(s.key(LockKey::escape));
    CHECK(s.file("/sd/mix.txt", "a\r\nb\nc") && s.run(u"edit /sd/mix.txt") && !s.editor().ready());
    CHECK(s.key(LockKey::escape));
    CHECK(!utf8::text("\xc0\x80") && !utf8::text("\xf4\x90\x80\x80") && !utf8::text("\xe2\x82"));
    Protected physical;
    const Card readonly(physical);
    CHECK(!readonly.writable_editor() &&
          readonly.replace_text(Card::Path{'/','s','d','/','a'}, std::string(900, 'x')) == Card::Error::read_only);
    CHECK(physical.called == 0);

    CHECK(s.file("/sd/undo.txt", "") && s.run(u"edit /sd/undo.txt"));
    CHECK(s.type(u"12345678"));
    for (int i = 0; i < TextEditor::history_limit + 1; ++i) CHECK(s.key(LockKey::editor_undo));
    CHECK(s.editor().content() == "12" && s.editor().column() == 3);
    CHECK(s.key(LockKey::editor_redo) && s.editor().content() == "123");
    CHECK(s.type(u"Q") && s.key(LockKey::editor_redo) && s.editor().content() == "123Q");
    auto state = preview::ui_state(s.flow);
    std::array<std::uint16_t, screen_width> line{};
    render_row(state, 101, line.data());
    CHECK(std::any_of(line.begin(), line.end(), [](auto color) { return color != 0; }));
    // A real editor draft remains in RAM, inaccessible until the same PIN succeeds.
    struct QuickLockSettings final : SettingsStore {
        Read read(Record &out) noexcept override {
            SettingsValues values;
            values.quick_lock = true;
            out = encode(values);
            return Read::ready;
        }
        bool write(const Record &) noexcept override { return false; }
    } settings;
    Session draft;
    draft.flow.load_settings(settings);
    CHECK(draft.open() && draft.file("/sd/lock.txt", "a") && draft.run(u"edit /sd/lock.txt"));
    CHECK(draft.key(LockKey::line_end) && draft.type(u"9") && draft.editor().dirty());
    CHECK(draft.key(LockKey::quick_lock) && draft.flow.screen() == LockScreen::lock);
    CHECK(draft.run(u"wrong") && draft.flow.screen() == LockScreen::lock);
    CHECK(draft.run(u"qa") && draft.flow.screen() == LockScreen::editor);
    CHECK(draft.editor().content() == "a9" && draft.editor().dirty() && draft.raw("/sd/lock.txt") == "a");
    std::printf("Editor=%zu LockFlow=%zu\n", sizeof(TextEditor), sizeof(LockFlow));
}
