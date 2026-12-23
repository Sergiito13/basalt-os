#include "basalt/file_browser.hpp"
#include "basalt/file_viewer.hpp"
#include "basalt/shell.hpp"
#include "basalt/text_editor.hpp"
#include "sim_card.hpp"

#include <cstdio>
#include <string>

namespace {
using namespace basalt;
using namespace std::literals;
using Result = Shell::Result;

#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            std::fprintf(stderr, "%d: %s\n", __LINE__, #x);                                        \
            return false;                                                                          \
        }                                                                                          \
    } while (false)

bool type(Shell &shell, std::string_view command) {
    for (char ch : command)
        if (!shell.type(static_cast<char16_t>(ch)))
            return false;
    return true;
}

bool run(Shell &shell, std::string_view command, Result result = Result::redraw) {
    return type(shell, command) && shell.submit() == result;
}

bool documents() {
    preview::SimCard volume;
    const Card card{volume};
    Shell shell{card};
    CHECK(run(shell, "mkdir /sd/123456789"));
    const auto path = "/sd/123456789/" + std::string(Card::name_limit, 'a');
    CHECK(path.size() == Card::path_limit && run(shell, "touch " + path));
    CHECK(run(shell, "less " + path, Result::open_viewer) && shell.view_path().data() == path);
    CHECK(run(shell, "less " + path + "x") && shell.output() == ShellOutput::error);
    CHECK(shell.lines()[0].value.data() == "Ruta demasiado larga"sv);
    const char *name = "/sd/docs/a b.txt";
    CHECK(run(shell, "cd /sd/docs") && run(shell, "touch \"a b.txt\""));
    CHECK(volume.replace_text(name, "a\tb\r\n\xc3\xb1\r\n") == Card::Error::none);
    for (auto command : {"cat \"a b.txt\"", "head \"a b.txt\"", "tail \"a b.txt\""}) {
        CHECK(run(shell, command) && shell.output() == ShellOutput::text);
        CHECK(shell.lines()[0].value.data() == "a b"sv && shell.lines()[1].value.data() == "??"sv);
    }

    FileBrowser files{card};
    files.open();
    while (files.selected_name() != "docs"sv)
        CHECK(files.move(true));
    CHECK(files.enter() && files.path() == "/sd/docs"sv);
    while (files.selected_name() != "a b.txt"sv)
        CHECK(files.move(true));
    const auto selected = files.selected();
    CHECK(files.enter() && files.reading() && files.preview()[0].data() == "a b"sv);
    CHECK(files.preview()[1].data() == "??"sv && !files.move(false));
    CHECK(files.back() && files.selected() == selected && files.selected_name() == "a b.txt"sv);

    CHECK(type(shell, "ver \"a") && shell.complete() && shell.input() == "ver \"a b.txt\""sv);
    CHECK(shell.submit() == Result::open_viewer &&
          shell.view_path().data() == std::string_view(name));
    FileViewer viewer{card};
    viewer.open(shell.view_path());
    for (int n = 0; n < 8 && viewer.busy(); ++n)
        viewer.poll();
    CHECK(!viewer.busy() && viewer.row(0) == "a b"sv && viewer.row(1) == "\xc3\xb1"sv);
    CHECK(run(shell, "editar \"a b.txt\"", Result::open_editor));
    TextEditor editor{card};
    editor.open(shell.edit_path());
    CHECK(editor.ready() && editor.content() == "a\tb\n\xc3\xb1\n"sv);
    CHECK(editor.insert(u'Z') && editor.dirty());

    CHECK(volume.replace_text(name, std::string(Card::text_limit, 'x')) == Card::Error::none);
    CHECK(run(shell, "cat \"a b.txt\"") && shell.output() == ShellOutput::text);
    CHECK(volume.replace_text(name, std::string(Card::text_limit + 1, 'x')) == Card::Error::none);
    CHECK(run(shell, "cat \"a b.txt\"") && shell.output() == ShellOutput::error);
    CHECK(run(shell, "less a b.txt", Result::open_viewer));
    CHECK(run(shell, "edit a b.txt") && shell.output() == ShellOutput::error &&
          !shell.edit_path()[0]);
    CHECK(volume.replace_text(name, "a\0b"sv) == Card::Error::none);
    CHECK(files.enter() && files.error() == Card::Error::binary && !files.preview()[0][0]);
    CHECK(run(shell, "tail \"a b.txt\"") && shell.output() == ShellOutput::error);
    volume.set_present(false);
    editor.detach_storage();
    CHECK(editor.dirty() && !editor.writable() && editor.content() == "Za\tb\n\xc3\xb1\n"sv);
    CHECK(files.back() && files.error() == Card::Error::missing);
    files.close();
    files.close();
    CHECK(files.path() == "/sd"sv && files.empty() && files.selected() == 0);
    CHECK(!files.reading() && !files.preview()[0][0] && !files.available());
    CHECK(files.error() == Card::Error::none);
    volume.set_present(true);
    files.open();
    CHECK(files.available() && !files.empty() && files.error() == Card::Error::none);
    volume.set_present(false);
    CHECK(run(shell, "less \"a b.txt\"") && shell.output() == ShellOutput::error);
    return true;
}

bool restart_search() {
    preview::SimCard volume;
    const Card card{volume};
    const Card::Path root{'/'};
    const auto path = "/sd/docs/nota.txt"sv;
    CHECK(volume.replace_text(path.data(), "Uno\r\ndos\n") == Card::Error::none);
    ShellSearch search;
    ShellSearch::Page page{};
    using Tool = ShellSearch::TextTool;
    for (int pass = 0; pass < 16; ++pass) {
        CHECK(search.begin(card, root, true, "uno", path, true) == Card::Error::none);
        CHECK(search.advance(card, page) == Card::Error::none && search.matched());
        CHECK(page[0].data() == "1: Uno"sv);
        CHECK(search.begin_text(card, root, Tool::count_newlines, path) == Card::Error::none);
        CHECK(search.counting() && !search.matched());
        CHECK(search.advance(card, page) == Card::Error::none && page[0].data() == "2 lineas"sv);
        CHECK(search.begin_text(card, root, Tool::tail, path, 1) == Card::Error::none);
        CHECK(search.text_preview() && !search.tail_limited());
        CHECK(search.advance(card, page) == Card::Error::none && page[0].data() == "dos"sv);
        CHECK(search.begin(card, root, true, "", path) == Card::Error::invalid);
        CHECK(!search.active() && !search.matched() && !search.counting());
        CHECK(search.advance(card, page) == Card::Error::none && !page[0][0]);
    }
    return true;
}

bool command_line() {
    Shell shell;
    CHECK(type(shell, "ayuda edi") && shell.complete() && shell.input() == "ayuda editar "sv);
    CHECK(shell.submit() == Result::redraw && shell.lines()[0].value.data() == "edit ruta"sv);
    CHECK(run(shell, "help ver") && shell.lines()[0].value.data() == "less ruta"sv);
    CHECK(shell.history_size() == 2 && type(shell, "draft") && shell.open_palette());
    CHECK(type(shell, "editar") && shell.palette_count() > 0 && shell.close_palette());
    CHECK(shell.input() == "draft"sv && shell.history_size() == 2);
    CHECK(shell.recall(true) && shell.input() == "help ver"sv && shell.recall(false));
    CHECK(shell.input() == "draft"sv);
    Shell paths;
    CHECK(type(paths, "cd /sd/do") && paths.complete() && paths.input() == "cd /sd/docs/"sv);
    CHECK(paths.submit() == Result::redraw && paths.cwd() == "/sd/docs"sv);
    CHECK(run(paths, "ls -l .") && paths.output() == ShellOutput::listing);
    CHECK(run(paths, "history") && paths.lines()[2].value.data() == "history"sv);
    CHECK(run(paths, "less \"nota.txt") && paths.output() == ShellOutput::error);
    return true;
}
} // namespace

int main() { return documents() && restart_search() && command_line() ? 0 : 1; }
