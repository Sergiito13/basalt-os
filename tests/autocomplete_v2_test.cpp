#include "preview_state.hpp"
#include "sim_card.hpp"

#include <array>
#include <cstdio>
#include <string_view>

using namespace basalt;

#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #condition); return 1; } } while (false)

struct Session {
    preview::SimCard card;
    LockFlow flow{[](const void *, std::u16string_view pin) noexcept { return pin == u"qa"; },
                  nullptr, Card{card}, true};

    bool key(LockKey key) { return flow.press(key); }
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

struct Listing final : Card::Provider {
    using Error = Card::Error;
    enum class Mode { divergent, common, saturated, faulty } mode = Mode::divergent;
    mutable unsigned visited = 0;
    bool mounted() const noexcept override { return true; }
    Error stat(const char *path, Card::Info &info) const noexcept override {
        if (std::string_view(path) != "/sd") return Error::absent;
        info.directory = true;
        return Error::none;
    }
    Error list(const char *, Card::Visit visit, void *ctx) const noexcept override {
        const auto yield = [&](std::string_view name) {
            ++visited; return visit(ctx, name, {false, 0});
        };
        visited = 0;
        if (mode == Mode::faulty) {
            yield("common-one.txt");
            return Error::io;
        }
        if (mode == Mode::saturated) {
            yield("common-one.txt");
            for (unsigned i = 0; i < Shell::suggestion_scan_limit; ++i) {
                char name[16]{};
                std::snprintf(name, sizeof name, "other-%u", i);
                if (!yield(name)) return Error::none;
            }
            yield("cross.txt");
        } else {
            for (auto name : {"common-one.txt", "common-two.txt", "common-three.txt", "common-four.txt"})
                if (!yield(name)) return Error::none;
            yield(mode == Mode::divergent ? "cross.txt" : "compact.txt");
        }
        return Error::none;
    }
    Error read(const char *, std::uint64_t, char *, std::size_t, std::size_t &) const noexcept override {
        return Error::absent;
    }
    Error space(Card::Space &) const noexcept override { return Error::none; }
};

static auto pixels(const UiState &state, int y) {
    std::array<std::uint16_t, screen_width> out{};
    out.fill(0x4a69);
    render_row(state, y, out.data());
    return out;
}

int main() {
    static_assert(Shell::suggestion_limit == 4 && Shell::suggestion_scan_limit == 256);
    static_assert(sizeof(Shell) < 6144, "Keep the complete embedded shell within the static budget");
    Session s;
    CHECK(s.open());
    CHECK(s.type(u"   ayuda bor") && s.key(LockKey::tab));
    CHECK(s.input() == "   ayuda bor" && s.shell().suggestion_count() == 2);
    CHECK(s.shell().has_suggestion_prefix());
    CHECK(std::string_view(s.shell().suggestion(0)) == "borrar ");
    CHECK(std::string_view(s.shell().suggestion(1)) == "borrardir ");
    CHECK(std::string_view(s.shell().suggestion(-1)).empty());
    CHECK(std::string_view(s.shell().suggestion(2)).empty());
    CHECK(s.key(LockKey::tab) && s.input() == "   ayuda borrar" && !s.shell().has_suggestion_prefix());
    const auto popup = preview::ui_state(s.flow);
    auto hidden = popup;
    hidden.cursor = false;
    const int top = terminal_layout::suggestion_prompt_top;
    const int cursor = 32 + 6 * (s.shell().cursor() - s.shell().first_visible());
    for (int y = 0; y < screen_height; ++y) {
        const auto on = pixels(popup, y), off = pixels(hidden, y);
        for (int x = 0; x < screen_width; ++x)
            CHECK((on[x] != off[x]) == (y >= top && y < top + 8 && x >= cursor && x < cursor + 5));
    }
    CHECK(s.key(LockKey::down) && s.shell().suggestion_selected() == 1);
    CHECK(s.key(LockKey::enter) && !s.shell().suggestion_count());
    CHECK(s.input() == "   ayuda borrardir " && s.shell().output() == ShellOutput::welcome);
    CHECK(s.key(LockKey::enter) && s.line() == "rmdir ruta");

    CHECK(s.key(LockKey::clear) && s.type(u"  hel   ls"));
    for (int i = 0; i < 5; ++i) CHECK(s.key(LockKey::left));
    CHECK(s.key(LockKey::tab) && s.input() == "  help   ls");
    CHECK(s.key(LockKey::enter) && s.line() == "ls [-l] [ruta]");
    CHECK(s.key(LockKey::clear) && s.type(u"di"));
    CHECK(s.key(LockKey::tab) && !s.shell().suggestion_count() && s.input() == "diff ");
    CHECK(s.key(LockKey::clear) && s.type(u"zz"));
    CHECK(!s.key(LockKey::tab) && !s.shell().suggestion_count() && s.input() == "zz");
    CHECK(s.key(LockKey::clear) && s.type(u"ls -") && s.key(LockKey::tab) && s.input() == "ls -l ");
    CHECK(s.key(LockKey::clear) && s.type(u"wc ") && s.key(LockKey::tab) && s.input() == "wc -l ");
    CHECK(s.key(LockKey::clear) && s.type(u"inicio -n 2 /sd/re") && s.key(LockKey::tab));
    CHECK(s.input() == "inicio -n 2 /sd/readme.txt ");
    CHECK(s.key(LockKey::clear) && s.type(u"filtrar -in \"dos lineas\" /sd/re") && s.key(LockKey::tab));
    CHECK(s.input() == "filtrar -in \"dos lineas\" /sd/readme.txt ");
    CHECK(s.key(LockKey::clear) && s.type(u"cat /sd/readme.txt | wc -") && s.key(LockKey::tab));
    CHECK(s.input() == "cat /sd/readme.txt | wc -l ");
    CHECK(s.key(LockKey::clear) && s.type(u"leer /sd/docs/Mis n") && s.key(LockKey::tab));
    CHECK(s.input() == "leer \"/sd/docs/Mis notas.txt\"");
    CHECK(s.key(LockKey::clear) && s.type(u"leer \"/sd/docs/Mis n --\"   sin tocar"));
    for (std::size_t i = 0; i < std::u16string_view(u"s n --\"   sin tocar").size(); ++i)
        CHECK(s.key(LockKey::left));
    CHECK(s.key(LockKey::tab) && s.input() == "leer \"/sd/docs/Mis notas.txt\"   sin tocar");
    CHECK(s.key(LockKey::clear) && s.type(u"cat /sd/docs/M") && s.key(LockKey::tab));
    CHECK(s.input() == "cat \"/sd/docs/Mis notas.txt\"");
    CHECK(s.key(LockKey::clear) && s.type(u"cd /sd/docs/M") && !s.key(LockKey::tab));
    CHECK(s.key(LockKey::clear) && s.type(u"arbol /sd/d") && s.key(LockKey::tab) &&
          s.input() == "arbol /sd/docs/");
    CHECK(s.key(LockKey::clear) && s.type(u"comparar /sd/largo.txt /sd/re") && s.key(LockKey::tab) &&
          s.input() == "comparar /sd/largo.txt /sd/readme.txt ");
    CHECK(s.key(LockKey::clear) && s.type(u"huella /sd/re") && s.key(LockKey::tab) &&
          s.input() == "huella /sd/readme.txt ");

    CHECK(s.key(LockKey::clear) && s.run(u"pwd") && s.run(u"estado"));
    CHECK(s.key(LockKey::output_older) && s.type(u"ayuda bor") && s.key(LockKey::tab));
    CHECK(s.shell().viewing_output() && s.key(LockKey::escape) && !s.shell().suggestion_count());
    CHECK(s.shell().viewing_output() && s.input() == "ayuda bor");
    CHECK(s.key(LockKey::output_latest) && !s.shell().viewing_output());
    CHECK(s.key(LockKey::clear) && s.key(LockKey::commands));
    CHECK(s.type(u"ayuda bor") && s.key(LockKey::tab) && s.key(LockKey::escape));
    CHECK(s.line() == "help / ayuda" && s.input() == "ayuda bor");
    while (s.key(LockKey::backspace)) {}
    CHECK(s.shell().paging() && s.key(LockKey::enter) && s.line() == "cd / ir");

    Listing listing;
    Shell shell{Card{listing}};
    const auto prepare = [&] {
        shell.clear();
        for (auto ch : std::u16string_view(u"cat /sd/c")) CHECK(shell.type(ch));
        return 0;
    };
    CHECK(!prepare() && shell.complete());
    CHECK(shell.suggestion_count() == 4 && shell.more_suggestions() && listing.visited == 5);
    CHECK(!shell.has_suggestion_prefix() && shell.complete() && shell.suggestion_selected() == 1);
    CHECK(std::string_view(shell.input()) == "cat /sd/c");
    listing.mode = Listing::Mode::common;
    CHECK(!prepare() && shell.complete() && shell.more_suggestions());
    CHECK(shell.has_suggestion_prefix() && shell.complete() && std::string_view(shell.input()) == "cat /sd/com");
    listing.mode = Listing::Mode::saturated;
    CHECK(!prepare() && shell.complete() && shell.suggestion_count() == 1 && shell.more_suggestions());
    CHECK(listing.visited == Shell::suggestion_scan_limit + 1 && !shell.has_suggestion_prefix());
    CHECK(std::string_view(shell.input()) == "cat /sd/c" && shell.accept_suggestion());
    CHECK(std::string_view(shell.input()) == "cat /sd/common-one.txt ");
    listing.mode = Listing::Mode::faulty;
    CHECK(!prepare() && !shell.complete() && !shell.suggestion_count());
    CHECK(std::string_view(shell.input()) == "cat /sd/c");
    std::printf("Shell=%zu bytes, %d bounded candidates\n", sizeof(Shell), Shell::suggestion_limit);
}
