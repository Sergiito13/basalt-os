#include "basalt/file_viewer.hpp"
#include "basalt/lock_flow.hpp"
#include "basalt/pixel_ui.hpp"
#include "input.hpp"
#include "preview_state.hpp"
#include "sim_card.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <cstring>
#include <string>

using namespace basalt;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr << '\n'; std::exit(1); } } while (false)

struct Storage final : Card::Provider {
    std::string bytes;
    bool present = true, read_error = false;
    mutable std::size_t largest = 0, transferred = 0;
    int writes = 0;
    bool mounted() const noexcept override { return present; }
    Card::Error stat(const char *p, Card::Info &info) const noexcept override {
        if (std::string_view(p) != "/sd/log grande.txt") return Card::Error::absent;
        info = {false, bytes.size()};
        return Card::Error::none;
    }
    Card::Error list(const char *, Card::Visit, void *) const noexcept override { return Card::Error::absent; }
    Card::Error space(Card::Space &) const noexcept override { return Card::Error::io; }
    Card::Error mutate(Card::Write, const char *, const char *) noexcept override {
        ++writes;
        return Card::Error::read_only;
    }
    Card::Error read(const char *, std::uint64_t at, char *out, std::size_t amount,
                     std::size_t &got) const noexcept override {
        largest = std::max(largest, amount);
        if (read_error || at >= bytes.size()) return Card::Error::io;
        got = std::min(amount, bytes.size() - static_cast<std::size_t>(at));
        transferred += got;
        std::memcpy(out, bytes.data() + at, got);
        return Card::Error::none;
    }
};

template<class T> void settle(T &viewer) {
    for (unsigned i = 0; i < 8192 && viewer.busy(); ++i) viewer.poll();
    CHECK(!viewer.busy());
}

void write_command(LockFlow &flow, std::u16string_view command) {
    for (const auto ch : command) CHECK(flow.type(ch));
    CHECK(flow.press(LockKey::enter));
}

unsigned raw(int key) {
    for (unsigned i = 1; i <= 68; ++i) if (device::position(i) == key) return i;
    CHECK(false);
    return 0;
}

void tap(device::Keyboard &keyboard, LockFlow &flow, int key) {
    CHECK(keyboard.apply(raw(key) | 128, flow));
    keyboard.apply(raw(key), flow);
}

// Optional native 240x135 capture using the exact renderer under test.
void capture(const UiState &state, const char *path) {
    std::ofstream out(path, std::ios::binary);
    const auto le = [&](unsigned value, int bytes) {
        for (int i = 0; i < bytes; ++i) out.put(static_cast<char>(value >> (8 * i)));
    };
    constexpr unsigned size = screen_width * screen_height * 3;
    static_assert((screen_width * 3) % 4 == 0);
    out.write("BM", 2);
    le(54 + size, 4); le(0, 4); le(54, 4);
    le(40, 4); le(screen_width, 4); le(screen_height, 4);
    le(1, 2); le(24, 2); le(0, 4); le(size, 4);
    for (int i = 0; i < 4; ++i) le(0, 4);
    std::array<std::uint16_t, screen_width> row{};
    for (int y = screen_height - 1; y >= 0; --y) {
        render_row(state, y, row.data());
        for (const auto pixel : row) le(preview::preview_rgb(pixel), 3);
    }
    CHECK(out.good());
}

int main(int argc, char **argv) {
    static_assert(sizeof(FileViewer) <= 768, "Keep reader state bounded for ESP32");
    Storage storage;
    const Card::Path path{"/sd/log grande.txt"};

    // CRLF and blank rows are preserved; jumping back across multiple pages remains exact.
    for (int i = 0; i < 80; ++i) storage.bytes += "line " + std::to_string(i) + "\r\n";
    FileViewer viewer{Card{storage}};
    viewer.open(path);
    settle(viewer);
    CHECK(std::string_view(viewer.row(0)) == "line 0");
    CHECK(viewer.move(true, true));
    settle(viewer);
    CHECK(std::string_view(viewer.row(0)) == "line 9");
    CHECK(viewer.move(true));
    settle(viewer);
    CHECK(std::string_view(viewer.row(0)) == "line 10");
    CHECK(viewer.move(false));
    settle(viewer);
    CHECK(std::string_view(viewer.row(0)) == "line 9");
    CHECK(viewer.move(false, true));
    settle(viewer);
    CHECK(viewer.offset() == 0 && !viewer.move(false));
    CHECK(storage.largest <= 192 && !storage.writes);

    // Large text changes pagination, not the content or the number of columns.
    viewer.open(path, ReadingFont::large);
    settle(viewer);
    CHECK(viewer.visible_rows() == 6 && std::string_view(viewer.row(5)) == "line 5");
    CHECK(viewer.move(true, true));
    settle(viewer);
    CHECK(std::string_view(viewer.row(0)) == "line 6");
    CHECK(viewer.move(false, true));
    settle(viewer);
    CHECK(viewer.offset() == 0);
    CHECK(viewer.find());
    for (auto ch : std::u16string_view(u"line 7")) CHECK(viewer.type(ch));
    CHECK(viewer.next());
    settle(viewer);
    CHECK(viewer.marked(0) && std::string_view(viewer.row(0)) == "line 7");
    // A close during a pending page cancels all reads, including after repeated closes.
    storage.bytes.assign(2048, 'x');
    viewer.open(path, ReadingFont::large);
    const auto before_close = storage.transferred;
    viewer.poll();
    CHECK(viewer.busy() && storage.transferred == before_close + 768);
    viewer.close();
    viewer.close();
    CHECK(!viewer.busy() && !viewer.finding() && !viewer.marked(0) && !viewer.query()[0]);
    CHECK(!viewer.row(0)[0] && !viewer.path()[0] && !viewer.size() && !viewer.offset());
    CHECK(viewer.font() == ReadingFont::compact && viewer.error() == Card::Error::none);
    for (int i = 0; i < 16; ++i) CHECK(!viewer.poll());
    CHECK(storage.transferred == before_close + 768 && !storage.writes);

    storage.bytes = std::string(120, 'A');
    viewer.open(path, ReadingFont::large);
    settle(viewer);
    CHECK(viewer.clipped(0) && std::strlen(viewer.row(0)) == FileViewer::columns);
    CHECK(viewer.pan(true));
    settle(viewer);
    CHECK(std::strlen(viewer.row(0)) == FileViewer::columns);

    // Verify that the last visible row and a full search query leave the footer alone.
    UiState large_state{};
    large_state.screen = Screen::viewer;
    large_state.viewer = &viewer;
    std::array<std::uint16_t, screen_width> footer_before{}, footer_after{}, query_line{};
    render_row(large_state, 125, footer_before.data());
    CHECK(viewer.find());
    for (int i = 0; i < FileViewer::query_limit; ++i) CHECK(viewer.type(u'A'));
    render_row(large_state, 118, query_line.data());
    CHECK(query_line[214] == basalt_dark.accent(0) && query_line[220] != basalt_dark.accent(0));
    render_row(large_state, 125, footer_after.data());
    // The footer actions change on entering search, but its separator and bounds do not.
    CHECK(footer_before[0] == footer_after[0] && footer_before[screen_width - 1] == footer_after[screen_width - 1]);

    // Search continues through file blocks and can hit two terms on the same long line.
    // Accented lookup, UTF-8 removal in the input and block-boundary search.
    storage.bytes = "\n" + std::string(4000, 'x') + "\n" + std::string(766, 'z') +
                    "ERROR mi\xc3\xb1" "a ERROR\n" + std::string(31, 'a') + "\xc3\xb1" "\n";
    viewer.open(path);
    const auto pre_read = storage.transferred;
    viewer.poll();
    CHECK(storage.transferred - pre_read <= 768 && viewer.busy());
    settle(viewer);
    CHECK(std::string_view(viewer.row(0)).empty() && viewer.clipped(1));
    CHECK(viewer.pan(true));
    settle(viewer);
    CHECK(viewer.pan(false));
    settle(viewer);
    CHECK(viewer.type(u'/') && viewer.type(u'\u00f1') && viewer.erase());
    CHECK(viewer.type(u'E') && std::string_view(viewer.query()) == "E");
    for (const auto ch : std::u16string_view(u"RROR")) CHECK(viewer.type(ch));
    CHECK(viewer.next());
    viewer.poll();  // First slice doesn't reach the hit.
    CHECK(viewer.busy());
    settle(viewer);
    CHECK(viewer.marked(0) && std::string_view(viewer.row(0)).substr(0, 5) == "ERROR");
    const auto matched_line = viewer.offset();
    CHECK(viewer.next());
    settle(viewer);
    CHECK(viewer.marked(0) && viewer.offset() == matched_line);
    CHECK(viewer.next());
    settle(viewer);
    CHECK(std::string_view(viewer.status()) == "Sin coincidencias");
    CHECK(viewer.find() && viewer.type(u'\u00f1') && viewer.next());
    settle(viewer);
    CHECK(viewer.marked(0) && std::string_view(viewer.row(0)).substr(0, 2) == "\xc3\xb1");

    storage.bytes = std::string(767, 'x') + "ERROR\nfin\n";
    viewer.open(path);
    settle(viewer);
    CHECK(viewer.find());
    for (const auto ch : std::u16string_view(u"ERROR")) CHECK(viewer.type(ch));
    CHECK(viewer.next());
    viewer.poll();
    CHECK(viewer.busy());
    settle(viewer);
    CHECK(viewer.marked(0) && std::string_view(viewer.row(0)) == "ERROR");
    CHECK(viewer.move(true));
    settle(viewer);
    CHECK(viewer.pan(false));
    settle(viewer);
    CHECK(viewer.move(false));
    settle(viewer);
    CHECK(viewer.offset() == 0);

    storage.bytes.clear();
    viewer.open(path);
    CHECK(!viewer.busy() && std::string_view(viewer.status()) == "Archivo vacio");
    storage.bytes = std::string("abc\0rest", 8);
    viewer.open(path);
    settle(viewer);
    CHECK(viewer.error() == Card::Error::binary && std::string_view(viewer.row(0)).empty());
    storage.bytes = "hello";
    viewer.open(path);
    storage.present = false;
    settle(viewer);
    CHECK(viewer.error() == Card::Error::missing);
    storage.present = true;
    storage.read_error = true;
    viewer.open(path);
    settle(viewer);
    CHECK(viewer.error() == Card::Error::io);

    // A long search is cooperative. Esc stops it while keeping the open page.
    Storage long_file;
    for (int i = 0; i < 2048; ++i) long_file.bytes += "line " + std::to_string(i) + "\n";
    long_file.bytes += "needle\n";
    LockFlow reader([](const void *, std::u16string_view pin) noexcept { return pin == u"qa"; },
                    nullptr, Card{long_file}, true);
    struct Settings final : SettingsStore {
        Read read(Record &record) noexcept override {
            auto prefs = SettingsValues{};
            prefs.quick_lock = true;
            record = encode(prefs);
            return Read::ready;
        }
        bool write(const Record &) noexcept override { return false; }
    } settings;
    reader.load_settings(settings);
    write_command(reader, u"qa");
    CHECK(reader.press(LockKey::enter));
    write_command(reader, u"ver \"/sd/log grande.txt\"");
    while (reader.viewer().busy()) reader.poll_viewer();
    CHECK(reader.press(LockKey::down));
    while (reader.viewer().busy()) reader.poll_viewer();
    const auto origin = reader.viewer().offset();
    const auto begin = [&] {
        CHECK(reader.type(u'/'));
        for (auto ch : std::u16string_view(u"needle")) CHECK(reader.type(ch));
        CHECK(reader.press(LockKey::enter) && reader.viewer().searching());
        const auto transferred = long_file.transferred;
        reader.poll_viewer();
        CHECK(reader.viewer().searching() && long_file.transferred > transferred &&
              long_file.transferred - transferred <= 768);
    };
    begin();
    const auto before_cancel = long_file.transferred;
    device::Keyboard board;
    board.apply(raw(28) | 128, reader);
    tap(board, reader, 0); // Fn+backtick Esc cancels the active search only.
    board.apply(raw(28), reader);
    CHECK(reader.screen() == LockScreen::viewer && !reader.viewer().busy());
    CHECK(reader.viewer().offset() == origin && std::string_view(reader.viewer().row(0)) == "line 1");
    CHECK(std::string_view(reader.viewer().status()) == "Busqueda cancelada");
    CHECK(!reader.poll_viewer() && long_file.transferred == before_cancel);

    begin();
    const auto before_lock = long_file.transferred;
    CHECK(reader.press(LockKey::quick_lock));
    CHECK(reader.screen() == LockScreen::lock && !reader.poll_viewer());
    write_command(reader, u"qa");
    CHECK(reader.screen() == LockScreen::viewer && !reader.poll_viewer());
    CHECK(!reader.viewer().busy() && long_file.transferred == before_lock);
    CHECK(reader.viewer().offset() == origin && std::string_view(reader.viewer().row(0)) == "line 1");
    begin();
    while (reader.viewer().busy()) reader.poll_viewer();
    CHECK(reader.viewer().marked(0) && std::string_view(reader.viewer().row(0)) == "needle");
    CHECK(reader.press(LockKey::escape) && reader.screen() == LockScreen::terminal && !long_file.writes);

    // Desktop state and the physical keyboard both use the same flow and renderer.
    preview::SimCard sim;
    LockFlow flow{[](const void *, std::u16string_view pin) noexcept { return pin == u"qa"; },
                  nullptr, Card{sim}, true};
    write_command(flow, u"qa");
    CHECK(flow.screen() == LockScreen::menu && flow.press(LockKey::enter));
    for (const auto command : {u"ver docs/nota.txt", u"less /sd/docs/nota.txt"}) {
        if (command[0] == u'v') write_command(flow, u"cd /sd");
        write_command(flow, command);
        CHECK(flow.screen() == LockScreen::viewer);
        while (flow.viewer().busy()) flow.poll_viewer();
        CHECK(std::string_view(flow.viewer().row(0)).find("Basalt") != std::string_view::npos);
        auto state = preview::ui_state(flow);
        CHECK(state.screen == Screen::viewer && state.viewer == &flow.viewer());
        std::array<std::uint16_t, screen_width + 2> pixels{};
        pixels.front() = pixels.back() = 0x1234;
        // The firmware and preview reuse a single row buffer. Every pixel must
        // be defined even when the previous scanline came from another screen.
        std::array<std::uint16_t, screen_width + 2> different{};
        for (int y = 0; y < screen_height; ++y) {
            pixels.fill(0x1234);
            different.fill(0x5678);
            render_row(state, y, pixels.data() + 1);
            render_row(state, y, different.data() + 1);
            CHECK(pixels.front() == 0x1234 && pixels.back() == 0x1234);
            CHECK(different.front() == 0x5678 && different.back() == 0x5678);
            CHECK(std::equal(pixels.begin() + 1, pixels.end() - 1, different.begin() + 1));
            CHECK(pixels[1] == 0 && pixels[screen_width] == 0);
        }
        CHECK(!flow.type(u'q') && flow.screen() == LockScreen::viewer);
        CHECK(flow.type(u'/') && flow.viewer().finding());
        render_row(state, 117, pixels.data() + 1);
        CHECK(pixels[23] != pixels[40] && pixels[28] == pixels[40]); // Empty-field caret at x=22.
        for (auto ch : std::u16string_view(u"Basalt")) CHECK(flow.type(ch));
        CHECK(std::string_view(flow.viewer().query()) == "Basalt");
        render_row(state, 117, pixels.data() + 1);
        CHECK(pixels[23] == pixels[40] && pixels[59] != pixels[40]); // Caret follows the query.
        CHECK(flow.press(LockKey::enter) && !flow.viewer().finding());
        while (flow.viewer().busy()) flow.poll_viewer();
        CHECK(flow.viewer().marked(0));
        CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::terminal);
        write_command(flow, command);
        while (flow.viewer().busy()) flow.poll_viewer();
        device::Keyboard board;
        tap(board, flow, 54); // Unmodified '/' opens search on Cardputer.
        CHECK(flow.viewer().finding());
        board.apply(raw(28) | 128, flow);
        tap(board, flow, 0); // Fn+backtick cancels the search box.
        CHECK(flow.screen() == LockScreen::viewer && !flow.viewer().finding());
        tap(board, flow, 0); // Same key exits the viewer.
        CHECK(flow.screen() == LockScreen::terminal);
    }
    write_command(flow, u"cd /sd/docs");
    write_command(flow, u"less nota.txt");
    CHECK(flow.screen() == LockScreen::viewer);
    while (flow.viewer().busy()) flow.poll_viewer();
    CHECK(*flow.viewer().row(0) && flow.type(u'/') && flow.type(u's'));
    sim.set_present(false);
    flow.storage_changed(false);
    CHECK(flow.screen() == LockScreen::terminal && !*flow.viewer().row(0));
    CHECK(!flow.viewer().finding() && !*flow.viewer().query() && !flow.viewer().busy());
    CHECK(std::string_view(flow.shell().cwd()) == "/");
    CHECK(std::string_view(flow.shell().lines()[0].value.data()) == "SD no disponible. Ruta: /");
    sim.set_present(true);
    flow.storage_changed(true);
    CHECK(flow.screen() == LockScreen::terminal && !*flow.viewer().row(0));
    write_command(flow, u"ver /sd/docs/nota.txt");
    while (flow.viewer().busy()) flow.poll_viewer();
    CHECK(*flow.viewer().row(0) && flow.press(LockKey::escape));
    write_command(flow, u"edit /sd/docs/nota.txt");
    CHECK(flow.editor().ready() && flow.type(u'Q') && flow.press(LockKey::commands));
    sim.set_present(false);
    flow.storage_changed(false);
    CHECK(flow.editor().dirty() && !flow.editor().writable() && flow.editor().content().front() == 'Q');
    CHECK(flow.editor().mode() == TextEditor::Mode::edit);
    sim.set_present(true);
    flow.storage_changed(true);
    CHECK(flow.editor().dirty() && !flow.editor().writable() && flow.press(LockKey::commands));
    CHECK(flow.editor().dirty() && !flow.editor().writable() && flow.editor().content().front() == 'Q');
    CHECK(flow.press(LockKey::escape) && flow.press(LockKey::escape));
    write_command(flow, u"ver /sd/docs/nota.txt");
    while (flow.viewer().busy()) flow.poll_viewer();
    CHECK(std::string_view(flow.viewer().row(0)).find("Basalt") != std::string_view::npos);
    CHECK(flow.viewer().row(0)[0] != 'Q');
    LockFlow failed{[](const void *, std::u16string_view pin) noexcept { return pin == u"qa"; },
                    nullptr, Card{storage}, true};
    storage.present = true;
    storage.read_error = false;
    write_command(failed, u"qa");
    CHECK(failed.press(LockKey::enter));
    write_command(failed, u"ver \"/sd/log grande.txt\"");
    CHECK(failed.screen() == LockScreen::viewer && failed.viewer().busy());
    storage.read_error = true;
    CHECK(failed.poll_viewer() && failed.screen() == LockScreen::terminal);
    CHECK(!*failed.viewer().row(0) && !failed.viewer().busy());
    CHECK(std::string_view(failed.shell().cwd()) == "/");
    CHECK(std::string_view(failed.shell().lines()[0].value.data()) == "SD no disponible. Ruta: /");
    storage.read_error = false;
    write_command(failed, u"ver \"/sd/log grande.txt\"");
    CHECK(failed.screen() == LockScreen::viewer);
    while (failed.viewer().busy()) failed.poll_viewer();
    CHECK(*failed.viewer().row(0));
    CHECK(!storage.writes);
    if (argc == 2 || argc == 3) {
        Storage sample;
        sample.bytes = "08:15:00 INFO  Arranque de Basalt\n"
                       "08:15:01 INFO  microSD lista\n"
                       "08:15:02 INFO  Montado en /sd\n"
                       "08:15:05 WARN  Reloj sin ajustar\n"
                       "08:15:06 INFO  Terminal lista\n"
                       "08:15:08 INFO  Teclado operativo\n"
                       "08:15:10 INFO  Leyendo archivo\n"
                       "08:15:12 INFO  Solo lectura\n";
        LockFlow demo{[](const void *, std::u16string_view pin) noexcept { return pin == u"qa"; },
                      nullptr, Card{sample}, true};
        write_command(demo, u"qa");
        CHECK(demo.press(LockKey::enter));
        write_command(demo, u"ver \"/sd/log grande.txt\"");
        CHECK(demo.screen() == LockScreen::viewer);
        while (demo.viewer().busy()) demo.poll_viewer();
        capture(preview::ui_state(demo), argv[1]);
        if (argc == 3) {
            CHECK(demo.type(u'/'));
            for (auto ch : std::u16string_view(u"INFO")) CHECK(demo.type(ch));
            capture(preview::ui_state(demo), argv[2]);
        }
    }
}
