#include "render_text.hpp"

#include <cstdio>
#include <cstring>
#include <string_view>

namespace basalt::render_detail {

TerminalColors terminal_colors(const Row &row, const Appearance &appearance) noexcept {
    const auto get = [&](Tone role) {
        const auto color = tone_rgb(appearance, role);
        return rgb((color >> 16) & 255, (color >> 8) & 255, color & 255);
    };
    const auto inherited = [&](Tone role) { return appearance.source(role) == 0; };
    const bool native_surface = &row.theme == &basalt_dark;
    return {row.custom_accent || inherited(Tone::prompt) || !native_surface ? row.highlight
                                                                            : get(Tone::prompt),
            inherited(Tone::text) || !native_surface ? row.theme.text : get(Tone::text),
            inherited(Tone::result) || !native_surface ? row.theme.text : get(Tone::result),
            !native_surface ? row.theme.danger : get(Tone::error),
            get(Tone::art),
            appearance.source(Tone::error) == 0,
            appearance.source(Tone::text) == 0 && appearance.source(Tone::result) == 0 &&
                appearance.source(Tone::prompt) == 0};
}

namespace {
void scrollback_view(const Row &row, const Shell &session, TerminalColors colors,
                     ReadingFont font) noexcept {
    const bool large = font == ReadingFont::large;
    const int top = large ? 28 : 33, pitch = large ? 11 : 9;
    static_assert(28 + (Shell::output_rows(ReadingFont::large) - 1) * 11 + 10 <=
                  terminal_layout::large_output_prompt_top - 2);
    const int first = session.scrollback_first(font), end = session.scrollback_end();
    if (row.y >= 19 && row.y < 26) {
        char label[32]{};
        std::snprintf(label, sizeof label, "Historial %d-%d/%d", first + 1, end,
                      session.scrollback_size());
        text(row, 8, 19, label, colors.prompt);
    }
    const int index = row.y < top ? end : first + (row.y - top) / pitch;
    if (index >= end)
        return;
    if (const auto *line = session.scrollback_line(index)) {
        const auto color = line->ink == Shell::HistoryInk::command ? colors.prompt
                           : line->ink == Shell::HistoryInk::error
                               ? (colors.original_error ? row.theme.danger : colors.failure)
                               : colors.result;
        reading_text(row, 8, top + (index - first) * pitch, line->value.data(), color, font);
    }
}

void completion_view(const Row &row, const Shell &session, TerminalColors colors,
                     ReadingFont font) noexcept {
    constexpr int top = 38, pitch = 14, max_columns = 35;
    static_assert(top + (Shell::suggestion_limit - 1) * pitch + 9 <
                  terminal_layout::suggestion_prompt_top);
    if (row.y >= 19 && row.y < 26) {
        char label[32]{};
        std::snprintf(label, sizeof label, "Sugerencias %d/%d%s", session.suggestion_selected() + 1,
                      session.suggestion_count(), session.more_suggestions() ? "+" : "");
        text(row, 8, 19, label, colors.prompt);
        if (session.has_suggestion_prefix())
            text(row, 157, 19, "Tab: prefijo", row.theme.neutral_text);
    }
    if (row.y < top - 1)
        return;
    const int index = (row.y - (top - 1)) / pitch;
    if (index >= session.suggestion_count())
        return;
    const int y = top + index * pitch;
    const bool selected = index == session.suggestion_selected();
    if (selected) {
        row.fill(6, y - 1, 228, font == ReadingFont::large ? 11 : 9, row.theme.selection);
        reading_text(row, 10, y, ">", colors.prompt, font);
    }
    const auto *candidate = session.suggestion(index);
    const auto count = std::strlen(candidate);
    if (count > max_columns) {
        reading_text(row, 20, y, "<", row.theme.neutral_text, font);
        candidate += count - (max_columns - 1);
    }
    reading_text(row, count > max_columns ? 26 : 20, y, candidate, colors.text_color, font);
}

void history_search_view(const Row &row, const Shell &session, TerminalColors colors,
                         ReadingFont font) noexcept {
    text(row, 8, 24, "Buscar en historial", colors.prompt);
    const char *query = session.history_query();
    reading_text(row, 8, 42, "?", colors.prompt, font);
    reading_text(row, 20, 42, query, colors.text_color, font);
    if (*session.history_match()) {
        text(row, 8, 68, "Coincidencia", row.theme.neutral_text);
        const auto candidate = std::string_view(session.history_match());
        if (row.y >= 82 && row.y < 82 + reading_height(font)) {
            for (std::size_t i = 0; i < std::min(candidate.size(), std::size_t{36}); ++i)
                reading_glyph(row, 8 + 6 * static_cast<int>(i), 82, candidate[i], colors.text_color,
                              font);
            if (candidate.size() > 36)
                reading_text(row, 229, 82, ">", colors.prompt, font);
        }
    } else {
        text(row, 8, 68, "Sin coincidencias", row.theme.neutral_text);
    }
}

void command_palette_view(const Row &row, const Shell &session, TerminalColors colors, bool cursor,
                          bool physical) noexcept {
    constexpr int top = terminal_layout::palette_prompt_top;
    text(row, 8, 19, "Buscar comandos", colors.prompt);
    if (row.y >= 19 && row.y < 26) {
        char label[15]{};
        std::snprintf(label, sizeof label, "%d/%d",
                      session.palette_count() ? session.palette_selected() + 1 : 0,
                      session.palette_count());
        text(row, 195, 19, label, row.theme.neutral_text);
    }
    outline(row, {6, 30, 234, 45}, colors.prompt);
    text(row, 10, top, "/", colors.prompt);
    text(row, 22, top, session.palette_query(), colors.text_color);
    if (cursor)
        row.fill(22 + 6 * static_cast<int>(std::strlen(session.palette_query())), top, 5, 8,
                 colors.prompt);
    row.fill(4, terminal_layout::footer_top, 232, 1, colors.text_color);
    if (row.y >= 122 && row.y < 133) {
        key_hint(row, 8, physical ? "FN+^v" : "^v", "Mover", colors.prompt, colors.text_color);
        key_hint(row, 87, "ENTER", "Poner", colors.prompt, colors.text_color);
        key_hint(row, 170, physical ? "FN+`" : "ESC", "Salir", colors.prompt, colors.text_color);
    }
    if (!session.palette_count()) {
        text(row, 8, 58, "Sin coincidencias", row.theme.neutral_text);
        return;
    }
    const int first = std::max(0, session.palette_selected() - Shell::palette_rows + 1);
    constexpr int list_top = 49, pitch = 9;
    if (row.y >= list_top && row.y < list_top + Shell::palette_rows * pitch) {
        const int slot = (row.y - list_top) / pitch;
        const int index = first + slot;
        const int y = list_top + 1 + slot * pitch;
        const auto hit = session.palette_hit(index);
        if (!hit.name)
            return;
        if (index == session.palette_selected()) {
            row.fill(6, y - 1, 228, pitch, row.theme.selection);
            text(row, 9, y, ">", colors.prompt);
        }
        text(row, 20, y, hit.name, colors.text_color);
        if (hit.alternate)
            text(row, 129, y, hit.alternate, row.theme.neutral_text);
    }
    if (row.y >= 96 && row.y < 115) {
        const auto hit = session.palette_hit(session.palette_selected());
        if (!hit.name)
            return;
        text(row, 8, 96, hit.summary, row.theme.neutral_text);
        if (row.y >= 107 && row.y < 114) {
            char usage[38]{};
            const auto written = std::snprintf(usage, sizeof usage, "%s%s", hit.name,
                                               hit.example ? hit.example : hit.arguments);
            if (written >= static_cast<int>(sizeof usage))
                std::memcpy(usage + 34, "...", 3);
            text(row, 8, 107, usage, colors.prompt);
        }
    }
}

void terminal_footer(const Row &row, const Shell &session, const TerminalColors &colors,
                     bool physical) noexcept {
    row.fill(4, terminal_layout::footer_top, 232, 1, colors.text_color);
    const auto key = text_keys(row, colors);
    const auto back = back_key(physical);
    if (session.history_search_active()) {
        key(8, physical ? "Fn+R" : "Ctrl+R", "Buscar");
        key(87, "ENTER", "Aceptar");
        key(170, back, "Cancelar");
        return;
    }
    if (session.suggestion_count()) {
        key(8, "Tab", "Completar");
        key(73, physical ? "Fn+^v" : "^v", "Mover");
        key(132, "ENTER", "OK");
        key(181, back, "Cancelar");
        return;
    }
    if (session.viewing_output()) {
        key(8, physical ? "Fn+4/5" : "PgUp/Dn", "Historial");
        key(114, physical ? "Fn+6" : "End", "Final");
        return;
    }
    key(8, physical ? "Fn+1" : "F1", "Ayuda");
    key(63, physical ? "Fn+2" : "F2", "Buscar");
    key(120, physical ? "Fn+3" : "F3", "Limpiar");
    const bool cancels = session.searching() || session.paging() || session.ping_pending() ||
                         session.utility_pending() || session.ssh_active() ||
                         session.confirming_remove() || session.confirming_poweroff();
    key(181, back, cancels ? "Cancelar" : "Salir");
}

void terminal_output(const Row &row, const Shell &session, const TerminalColors &colors,
                     ReadingFont font) noexcept {
    const auto output = session.output();
    const bool large = font == ReadingFont::large;
    const int height = reading_height(font);
    constexpr int large_echo_top = 27, large_lines_top = 39, large_pitch = 11;
    constexpr auto big = ReadingFont::large;
    static_assert(large_echo_top + reading_height(big) < large_lines_top);
    static_assert(large_lines_top + (Shell::rows - 1) * large_pitch + reading_height(big) <=
                  terminal_layout::large_output_prompt_top - 2);
    static_assert(terminal_layout::large_welcome_prompt_top + reading_height(big) + 1 <
                  terminal_layout::footer_top);
    const auto prompt = [&](int y, std::string_view value) {
        reading_text(row, 8, y, "bs>", colors.prompt, font);
        if (row.y < y || row.y >= y + height)
            return;
        const auto visible = value.substr(0, Shell::visible_input);
        for (std::size_t i = 0; i < visible.size(); ++i)
            reading_glyph(row, 32 + 6 * static_cast<int>(i), y, visible[i], colors.text_color,
                          font);
        if (value.size() > visible.size())
            reading_glyph(row, 230, y, '>', colors.prompt, font);
    };
    if (output != ShellOutput::mascot && *session.submitted())
        prompt(large ? large_echo_top : 37, session.submitted());
    switch (output) {
    case ShellOutput::help:
    case ShellOutput::commands:
    case ShellOutput::error:
    case ShellOutput::text:
    case ShellOutput::listing: {
        static_assert(25 + 6 * Card::name_limit <= screen_width);
        int y = large ? large_lines_top : 47;
        for (const auto &line : session.lines()) {
            constexpr int x = 10;
            if (line.icon == Shell::Icon::none) {
                reading_text(row, x, y, line.value.data(),
                             output == ShellOutput::error ? colors.failure : colors.result, font);
            } else {
                if (line.icon == Shell::Icon::directory) {
                    row.fill(x, y, 4, 2, colors.text_color);
                    row.box(x, y + 1, 10, 6, colors.text_color);
                } else {
                    row.box(x, y - 1, 7, 9, colors.text_color);
                    row.fill(x + 2, y + 2, 3, 1, colors.text_color);
                    row.fill(x + 2, y + 4, 3, 1, colors.text_color);
                }
                reading_text(row, x + 15, y, line.value.data(), colors.result, font);
            }
            y += large ? large_pitch : 9;
        }
        break;
    }
    case ShellOutput::unknown:
        reading_text(row, 8, 61, "Comando desconocido. Prueba 'help'.",
                     colors.original_error ? row.theme.neutral_text : colors.failure, font);
        break;
    default:
        break;
    }
}

void terminal_input(const Row &row, const Shell &session, const TerminalColors &colors,
                    const UiState &state) noexcept {
    const auto font = state.reading_font;
    const int height = reading_height(font);
    const int top = terminal_layout::prompt_top(session, font);
    if (row.y < top || row.y >= top + height + 1)
        return;
    // Keep at least 18 input columns on the Cardputer, even inside deep paths.
    constexpr int path_columns = 14, glyph_width = 6, right_marker = 230;
    const char *path = session.cwd();
    const char *scan = path;
    int count = 0;
    while (*scan) {
        next_character(scan);
        ++count;
    }
    const bool shortened = count > path_columns;
    if (shortened) {
        for (int skip = count - (path_columns - 3); skip > 0; --skip)
            next_character(path);
        count = path_columns;
    }

    reading_text(row, 8, top, shortened ? "bs:..." : "bs:", colors.prompt, font);
    reading_text(row, shortened ? 44 : 26, top, path, colors.prompt, font);
    const int separator = 26 + glyph_width * count;
    const int input_x = separator + 2 * glyph_width;
    const int columns = (right_marker - input_x) / glyph_width;
    const int first =
        std::clamp(session.first_visible(), std::max(0, session.cursor() - columns),
                   std::min(session.cursor(), std::max(0, session.length() - columns)));
    reading_text(row, separator, top, ">", colors.prompt, font);
    if (first)
        reading_text(row, separator + glyph_width, top, "<", colors.prompt, font);
    if (row.y < top + height) {
        const auto visible =
            std::string_view(session.input() + first).substr(0, static_cast<std::size_t>(columns));
        for (std::size_t i = 0; i < visible.size(); ++i)
            reading_glyph(row, input_x + glyph_width * static_cast<int>(i), top, visible[i],
                          colors.text_color, font);
        if (session.length() - first > columns)
            reading_text(row, right_marker, top, ">", colors.prompt, font);
    }
    if (!state.cursor)
        return;
    const int cursor_x = input_x + glyph_width * (session.cursor() - first);
    if (session.cursor() == session.length())
        row.fill(cursor_x, top, 5, height + 1, colors.prompt);
    else
        row.fill(cursor_x, top + height, 5, 1, colors.prompt);
}

} // namespace

void terminal_screen(const Row &row, const Shell &session, const UiState &state) noexcept {
    const auto &appearance = state.appearance ? *state.appearance : session.appearance();
    const auto colors = terminal_colors(row, appearance);
    const auto art = appearance.welcome == WelcomeChoice::initial ? state.welcome_art
                     : appearance.welcome == WelcomeChoice::peren ? WelcomeArt::peren
                                                                  : WelcomeArt::teide;
    const auto font = state.reading_font;
    const bool large = font == ReadingFont::large;
    const int height = reading_height(font);
    const bool physical = state.physical_keyboard;
    const auto header = [&] {
        launcher_header(row, !physical, colors.prompt, colors.text_color);
        // Keep the system notice area unobstructed while a notice is displayed.
        if (state.clock && state.header_notice == HeaderNotice::none)
            text(row, 132, 3, state.clock, row.theme.neutral_text);
    };
    if (session.palette_active()) {
        header();
        if (row.y >= 14)
            command_palette_view(row, session, colors, state.cursor, physical);
        return;
    }
    const bool history = session.history_search_active();
    const bool completing = session.suggestion_count() != 0;
    const bool teide_start = !history && !completing && session.output() == ShellOutput::welcome &&
                             art == WelcomeArt::teide;
    if (teide_start)
        row.fill(0, row.y, screen_width, 1,
                 row.y < 107 ? 0
                             : row.theme.background); // Keep the illustrated Teide surface dark.
    else
        header();
    if (row.y < 14)
        return;
    if (row.y >= terminal_layout::footer_top) {
        terminal_footer(row, session, colors, physical);
        return;
    }

    if (history) {
        history_search_view(row, session, colors, font);
        if (state.cursor) {
            const auto cursor = 20 + 6 * static_cast<int>(std::strlen(session.history_query()));
            row.fill(cursor, 42, 5, height + 1, colors.prompt);
        }
        return;
    }
    const auto output = session.output();
    const bool scrolling = session.viewing_output();
    if (completing) {
        completion_view(row, session, colors, font);
    } else if (scrolling) {
        scrollback_view(row, session, colors, font);
    } else if (output == ShellOutput::welcome || output == ShellOutput::mascot) {
        if (teide_start)
            teide_welcome(row, state);
        else
            peren_welcome(row, colors);
    } else if (output != ShellOutput::cleared) {
        text(row, 8, 19, "Basalt Shell", colors.text_color);
        text(row, 83, 19, "v0.1.0", row.theme.neutral_text);
        if (session.scrollback_size())
            text(row, 151, 19, physical ? "Fn+4 Historial" : "PgUp Historial",
                 row.theme.neutral_text);
        if (!large) {
            text(row, 8, 27, "Escribe '", row.theme.neutral_text);
            text(row, 62, 27, "help", colors.prompt);
            text(row, 86, 27, "' para ver los comandos.", row.theme.neutral_text);
        }
    }
    if (!completing && !scrolling)
        terminal_output(row, session, colors, font);
    terminal_input(row, session, colors, state);
}

} // namespace basalt::render_detail
