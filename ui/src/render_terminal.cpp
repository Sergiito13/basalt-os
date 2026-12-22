#include "render_internal.hpp"

#include <cstdio>
#include <cstring>
#include <iterator>

namespace basalt::render_detail {

struct TerminalColors {
    Color prompt, text_color, result, failure, art;
    bool original_error, original_text;
};

constexpr TerminalColors terminal_colors(const Row &row, const Appearance &appearance) noexcept {
    const auto get = [&](Tone role) {
        const auto color = tone_rgb(appearance, role);
        return rgb((color >> 16) & 255, (color >> 8) & 255, color & 255);
    };
    const auto inherited = [&](Tone role) { return appearance.source(role) == 0; };
    const bool native_surface = &row.theme == &basalt_dark;
    return {row.custom_accent || inherited(Tone::prompt) || !native_surface ? row.highlight : get(Tone::prompt),
            inherited(Tone::text) || !native_surface ? row.theme.text : get(Tone::text),
            inherited(Tone::result) || !native_surface ? row.theme.text : get(Tone::result),
            !native_surface ? row.theme.danger : get(Tone::error), get(Tone::art),
            appearance.source(Tone::error) == 0,
            appearance.source(Tone::text) == 0 && appearance.source(Tone::result) == 0 &&
            appearance.source(Tone::prompt) == 0};
}

void teide_welcome(const Row& row, const UiState& state) noexcept {
    static constexpr std::string_view art[] = {
        "  .      __       *",
        "     .--(__)--.     .",
        " *    " "\x60" "------'    _",
        R"(             /\    (_))",
        R"(            /##\)",
        R"(    .    __/####\_   .)",
        R"(        /#/\#####\_)",
        R"(     __/#/  \###+++#\)",
        R"(  __/###/    \#+::::#\)",
        R"(_/_____/______\_______\_)",
    };
    static constexpr int art_x = 6, art_y = 19, pitch = 6, line_height = 8, divider_x = 152;
    static_assert([] {
        for (auto line : art)
            if (art_x + static_cast<int>(line.size()) * pitch > divider_x) return false;
        return art_y + static_cast<int>(std::size(art)) * line_height <
               terminal_layout::prompt_top(ShellOutput::welcome);
    }());
    // Only the original volcanic orange changes. Keep the sky and system labels neutral.
    constexpr auto sky = rgb(83, 118, 140), stars = rgb(120, 148, 163);
    constexpr auto divider = rgb(45, 41, 36), title = rgb(255, 243, 230);
    constexpr auto labels = rgb(145, 168, 181);
    const bool original = !row.custom_accent && &row.theme == &basalt_dark;
    const auto accent = original ? welcome_ink : row.highlight;
    const auto lava = original ? rgb(199, 108, 41) : scale_ink(accent, 80);
    const auto glow = original ? rgb(255, 175, 85) : accent;
    const auto shade = original ? rgb(186, 85, 28) : scale_ink(accent, 60);
    const auto rule = original ? rgb(96, 66, 34) : scale_ink(accent, 48);
    constexpr int panel_x = 157;
    if (row.y >= art_y && row.y < art_y + line_height * static_cast<int>(std::size(art))) {
        const auto line = (row.y - art_y) / line_height;
        const int top = art_y + line_height * line;
        if (row.y < top + 7) {
            for (std::size_t column = 0; column < art[line].size(); ++column) {
                const auto ch = art[line][column];
                if (ch == ' ') continue;
                auto ink = accent;
                if (ch == '*') ink = stars;
                else if (line < 3 || ch == '.' || (line == 3 && column > 16)) ink = sky;
                else if (ch == '#') ink = lava;
                else if (ch == '+') ink = glow;
                else if (ch == ':') ink = shade;
                draw_glyph(row, art_x + pitch * static_cast<int>(column), top, 1, ch, ink);
            }
        }
    }

    // Compact 4-by-5 letterforms leave space for the 13-column device label.
    static constexpr unsigned logo[][5] = {
        {14,9,14,9,14}, {6,9,15,9,9}, {7,8,6,1,14}, {6,9,15,9,9},
        {8,8,8,8,15}, {15,6,6,6,6}, {6,9,9,9,6}, {7,8,6,1,14}
    };
    constexpr int logo_top = 25;
    static_assert(panel_x + 10 * static_cast<int>(std::size(logo)) <= screen_width);
    static_assert(panel_x + pitch * 13 <= screen_width);
    if (row.y >= logo_top && row.y < logo_top + 10) {
        const auto letter_row = (row.y - logo_top) / 2;
        for (std::size_t i = 0; i < std::size(logo); ++i) {
            for (int bit = 0; bit < 4; ++bit) {
                if (logo[i][letter_row] & (8u >> bit)) {
                    row.fill(panel_x + 10 * static_cast<int>(i) + 2 * bit, row.y, 2, 1, i < 6 ? title : accent);
                }
            }
        }
    }
    row.fill(divider_x, 22, 1, 74, divider);
    row.fill(panel_x, 42, 78, 1, rule);
    row.fill(6, 105, 229, 1, divider);
    text(row, panel_x, 50, "CARDPUTER ADV", rgb(239, 226, 212));
    text(row, panel_x, 63, "ESP32-S3", rgb(183, 190, 196));
    text(row, panel_x, 79, "WI-FI    --", labels);
    text(row, panel_x, 90, state.welcome_sd_mounted ? "MICROSD    SI" : "MICROSD  --", labels);
}

void peren_welcome(const Row& row, TerminalColors colors) noexcept {
    static constexpr const char* peren[] = {
        R"(        _______)",
        R"(       (O)___(O))",
        R"( \|/    \_v_/    \|/)",
        R"(  *-----/   \-----*)",
        R"(       (     ))",
        R"(  *----/     \----*)",
        R"( /|\   \_____/   /|\    ____)",
        R"(          \  \        /  __ \)",
        R"(           \  \______/  (  )/)",
        R"(            \__________/ \_/)",
    };
    const auto draw = [&](const auto& lines) {
        const int top = 55 - 4 * static_cast<int>(std::size(lines));
        if (row.y < top) return;
        const auto line = static_cast<unsigned>(row.y - top) / 8;
        if (line < std::size(lines))
            text(row, 33, top + 8 * static_cast<int>(line), lines[line], colors.art);
    };
    draw(peren);
    text(row, 185, 97, "BasaltOS", colors.text_color);
}

void scrollback_view(const Row& row, const Shell& session, TerminalColors colors,
                     ReadingFont font) noexcept {
    const bool large = font == ReadingFont::large;
    const int top = large ? 28 : 33, pitch = large ? 11 : 9;
    static_assert(28 + (Shell::output_rows(ReadingFont::large) - 1) * 11 + 10 <=
                  terminal_layout::large_output_prompt_top - 2);
    const int first = session.scrollback_first(font), end = session.scrollback_end();
    if (row.y >= 19 && row.y < 26) {
        char label[32]{};
        std::snprintf(label, sizeof label, "Historial %d-%d/%d",
                      first + 1, end, session.scrollback_size());
        text(row, 8, 19, label, colors.prompt);
    }
    const int index = row.y < top ? end : first + (row.y - top) / pitch;
    if (index >= end) return;
    if (const auto* line = session.scrollback_line(index)) {
        const auto color = line->ink == Shell::HistoryInk::command ? colors.prompt :
                           line->ink == Shell::HistoryInk::error ? (colors.original_error ? row.theme.danger : colors.failure) : colors.result;
        reading_text(row, 8, top + (index - first) * pitch, line->value.data(), color, font);
    }
}

void completion_view(const Row& row, const Shell& session, TerminalColors colors,
                     ReadingFont font) noexcept {
    constexpr int top = 38, pitch = 14, max_columns = 35;
    static_assert(top + (Shell::suggestion_limit - 1) * pitch + 9 <
                  terminal_layout::suggestion_prompt_top);
    if (row.y >= 19 && row.y < 26) {
        char label[32]{};
        std::snprintf(label, sizeof label, "Sugerencias %d/%d%s",
                      session.suggestion_selected() + 1, session.suggestion_count(),
                      session.more_suggestions() ? "+" : "");
        text(row, 8, 19, label, colors.prompt);
        if (session.has_suggestion_prefix()) text(row, 157, 19, "Tab: prefijo", row.theme.neutral_text);
    }
    if (row.y < top - 1) return;
    const int index = (row.y - (top - 1)) / pitch;
    if (index >= session.suggestion_count()) return;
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

void history_search_view(const Row& row, const Shell& session, TerminalColors colors,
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
                reading_glyph(row, 8 + 6 * static_cast<int>(i), 82, candidate[i], colors.text_color, font);
            if (candidate.size() > 36) reading_text(row, 229, 82, ">", colors.prompt, font);
        }
    } else {
        text(row, 8, 68, "Sin coincidencias", row.theme.neutral_text);
    }
}

void command_palette_view(const Row& row, const Shell& session, TerminalColors colors,
                          bool cursor, bool physical) noexcept {
    constexpr int top = terminal_layout::palette_prompt_top;
    text(row, 8, 19, "Buscar comandos", colors.prompt);
    if (row.y >= 19 && row.y < 26) {
        char label[15]{};
        std::snprintf(label, sizeof label, "%d/%d",
                      session.palette_count() ? session.palette_selected() + 1 : 0, session.palette_count());
        text(row, 195, 19, label, row.theme.neutral_text);
    }
    outline(row, {6, 30, 234, 45}, colors.prompt);
    text(row, 10, top, "/", colors.prompt);
    text(row, 22, top, session.palette_query(), colors.text_color);
    if (cursor) row.fill(22 + 6 * static_cast<int>(std::strlen(session.palette_query())), top, 5, 8, colors.prompt);
    row.fill(4, 119, 232, 1, colors.text_color);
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
        if (!hit.name) return;
        if (index == session.palette_selected()) {
            row.fill(6, y - 1, 228, pitch, row.theme.selection);
            text(row, 9, y, ">", colors.prompt);
        }
        text(row, 20, y, hit.name, colors.text_color);
        if (hit.alternate) text(row, 129, y, hit.alternate, row.theme.neutral_text);
    }
    if (row.y >= 96 && row.y < 115) {
        const auto hit = session.palette_hit(session.palette_selected());
        if (!hit.name) return;
        text(row, 8, 96, hit.summary, row.theme.neutral_text);
        if (row.y >= 107 && row.y < 114) {
            char usage[38]{};
            const auto written = std::snprintf(usage, sizeof usage, "%s%s", hit.name, hit.example ? hit.example : hit.arguments);
            if (written >= static_cast<int>(sizeof usage)) std::memcpy(usage + 34, "...", 3);
            text(row, 8, 107, usage, colors.prompt);
        }
    }
}

void terminal_screen(const Row& row, const Shell& session, const UiState& state) noexcept {
    const auto &appearance = state.appearance ? *state.appearance : session.appearance();
    const auto colors = terminal_colors(row, appearance);
    const auto art = appearance.welcome == WelcomeChoice::initial ? state.welcome_art :
                     appearance.welcome == WelcomeChoice::peren ? WelcomeArt::peren : WelcomeArt::teide;
    const auto font = state.reading_font;
    const bool large = font == ReadingFont::large;
    const int height = reading_height(font);
    constexpr int large_echo_top = 27, large_lines_top = 39, large_pitch = 11;
    constexpr auto big = ReadingFont::large;
    static_assert(large_echo_top + reading_height(big) < large_lines_top);
    static_assert(large_lines_top + (Shell::rows - 1) * large_pitch + reading_height(big)
                  <= terminal_layout::large_output_prompt_top - 2);
    static_assert(terminal_layout::large_welcome_prompt_top + reading_height(big) + 1
                  < terminal_layout::footer_top);
    const bool physical = state.physical_keyboard;
    if (session.palette_active()) {
        launcher_header(row, !physical, colors.prompt, colors.text_color);
        if (row.y >= 14) command_palette_view(row, session, colors, state.cursor, physical);
        return;
    }
    const bool history = session.history_search_active();
    const bool completing = session.suggestion_count() != 0;
    const bool teide_start = !history && !completing && session.output() == ShellOutput::welcome &&
                             art == WelcomeArt::teide;
    if (teide_start) row.fill(0, row.y, screen_width, 1, row.y < 107 ? 0 : row.theme.background); // Keep the illustrated Teide surface dark.
    else launcher_header(row, !physical, colors.prompt, colors.text_color);
    if (row.y < 14) return;
    if (row.y >= terminal_layout::footer_top) {
        row.fill(4, terminal_layout::footer_top, 232, 1, colors.text_color);
        const auto key = [&](int x, const char* cap, const char* label) {
            key_hint(row, x, cap, label, colors.prompt, colors.text_color);
        };
        const auto back = physical ? "Fn+`" : "ESC";
        if (history) {
            key(8, physical ? "Fn+R" : "Ctrl+R", "Buscar");
            key(87, "ENTER", "Aceptar");
            key(170, back, "Cancelar");
            return;
        }
        if (completing) {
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
                             session.utility_pending() ||
                             session.ssh_active() || session.confirming_remove() ||
                             session.confirming_poweroff();
        key(181, back, cancels ? "Cancelar" : "Salir");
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
    if (completing) {
        completion_view(row, session, colors, font);
    } else if (session.viewing_output()) {
        scrollback_view(row, session, colors, font);
    } else if (output == ShellOutput::welcome || output == ShellOutput::mascot) {
        if (teide_start) teide_welcome(row, state);
        else peren_welcome(row, colors);
    } else if (output != ShellOutput::cleared) {
        text(row, 8, 19, "Basalt Shell", colors.text_color);
        text(row, 83, 19, "v0.1.0", row.theme.neutral_text);
        if (session.scrollback_size())
            text(row, 151, 19, physical ? "Fn+4 Historial" : "PgUp Historial", row.theme.neutral_text);
        if (!large) {
            text(row, 8, 27, "Escribe '", row.theme.neutral_text);
            text(row, 62, 27, "help", colors.prompt);
            text(row, 86, 27, "' para ver los comandos.", row.theme.neutral_text);
        }
    }
    const auto prompt = [&](int y, std::string_view value) {
        reading_text(row, 8, y, "bs>", colors.prompt, font);
        if (row.y < y || row.y >= y + height) return;
        const auto visible = value.substr(0, Shell::visible_input);
        for (std::size_t i = 0; i < visible.size(); ++i)
            reading_glyph(row, 32 + 6 * static_cast<int>(i), y, visible[i], colors.text_color, font);
        if (value.size() > visible.size()) reading_glyph(row, 230, y, '>', colors.prompt, font);
    };
    if (!completing && !session.viewing_output() && output != ShellOutput::mascot && *session.submitted())
        prompt(large ? large_echo_top : 37, session.submitted());
    switch (completing || session.viewing_output() ? ShellOutput::cleared : output) {
    case ShellOutput::help:
    case ShellOutput::commands:
    case ShellOutput::error:
    case ShellOutput::text:
    case ShellOutput::listing: {
        static_assert(25 + 6 * Card::name_limit <= screen_width);
        int y = large ? large_lines_top : 47;
        for (const auto& line : session.lines()) {
            constexpr int x = 10;
            if (line.icon == Shell::Icon::none) {
                reading_text(row, x, y, line.value.data(), output == ShellOutput::error ? colors.failure : colors.result, font);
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
        reading_text(row, 8, 61, "Comando desconocido. Prueba 'help'.", colors.original_error ? row.theme.neutral_text : colors.failure, font);
        break;
    default: break;
    }
    const int top = terminal_layout::prompt_top(session, font);
    if (row.y < top || row.y >= top + height + 1) return;
    // Keep at least 18 input columns on the Cardputer, even inside deep paths.
    constexpr int path_columns = 14, glyph_width = 6, right_marker = 230;
    const char* path = session.cwd();
    const char* scan = path;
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
    const int first = std::clamp(session.first_visible(), std::max(0, session.cursor() - columns),
                                 std::min(session.cursor(), std::max(0, session.length() - columns)));
    reading_text(row, separator, top, ">", colors.prompt, font);
    if (first) reading_text(row, separator + glyph_width, top, "<", colors.prompt, font);
    if (row.y < top + height) {
        const auto visible = std::string_view(session.input() + first).substr(0, columns);
        for (std::size_t i = 0; i < visible.size(); ++i)
            reading_glyph(row, input_x + glyph_width * static_cast<int>(i), top, visible[i], colors.text_color, font);
        if (session.length() - first > columns) reading_text(row, right_marker, top, ">", colors.prompt, font);
    }
    if (!state.cursor) return;
    const int cursor_x = input_x + glyph_width * (session.cursor() - first);
    if (session.cursor() == session.length()) row.fill(cursor_x, top, 5, height + 1, colors.prompt);
    else row.fill(cursor_x, top + height, 5, 1, colors.prompt);
}

void editor_screen(const Row& row, const UiState& state) noexcept {
    static constexpr Appearance original{};
    const auto colors = terminal_colors(row, state.appearance ? *state.appearance : original);
    launcher_header(row, state.menu_demo_status, colors.prompt, colors.text_color);
    const auto *editor = state.editor;
    if (!editor) return;
    const auto *last = std::strrchr(editor->path(), '/');
    text(row, 8, 21, last ? last + 1 : editor->path(), colors.text_color);
    if (editor->dirty()) text(row, 225, 21, "*", colors.prompt);
    row.fill(4, 31, 232, 1, row.theme.border);

    using Mode = TextEditor::Mode;
    if (editor->mode() == Mode::help) {
        const char *card[] = {"Fn+1 Ayuda  Fn+2 Guardar", "Fn+F Buscar  Fn+N Siguiente",
            "Fn+H Reemplazar  Fn+G Ir a linea", "Fn+C Copia X Corta V Pega",
            "Fn+Z Deshace Y Rehace", "Fn+Espacio / Fn+Mayus+flechas",
            "Fn+A/E/I/O/U/J/K: \xc3\xa1\xc3\xa9\xc3\xad\xc3\xb3\xc3\xba\xc3\xb1\xc3\xbc"};
        const char *host[] = {"F1 Ayuda  F2 Guardar  Esc Volver", "Ctrl+F Busca  F3 Siguiente",
            "Ctrl+H Reemplazar  Ctrl+G Ir a linea", "Ctrl+C Copia X Corta V Pega",
            "Ctrl+Z Deshace Y Rehace", "Mayus+flechas para seleccionar",
            "Inicio/Fin  RePag/AvPag Navegan"};
        for (int i = 0; i < TextEditor::rows; ++i)
            text(row, 8, 39 + i * 10, state.physical_keyboard ? card[i] : host[i], i ? colors.text_color : colors.prompt);
    } else if (editor->ready() && (editor->mode() == Mode::edit || editor->mode() == Mode::confirm_exit)) {
        const int view_row = (row.y - 36) / 9;
        if (row.y >= 36 && view_row < TextEditor::rows) {
            const int y = 36 + view_row * 9;
            const int number = editor->first_line() + view_row;
            if (number <= editor->line_count()) {
                char id[12]{};
                std::snprintf(id, sizeof id, "%02d", number);
                text(row, 4, y, id, row.theme.muted);
            }
            row.fill(28, y, 1, 8, row.theme.border);
            TextEditor::Cells cells{};
            editor->cells(view_row, cells);
            for (int i = 0; i < TextEditor::columns; ++i) {
                const auto &cell = cells[i];
                const int x = 33 + i * 6;
                if (cell.selected) row.fill(x - 1, y - 1, 6, 9, row.theme.panel);
                if (cell.ch && row.y < y + 7) {
                    const auto ink = cell.ink == TextEditor::Ink::comment ? row.theme.subdued :
                        cell.ink == TextEditor::Ink::keyword ? (colors.original_text ? row.theme.emphasis : colors.prompt) : cell.ink == TextEditor::Ink::number ? row.theme.soft_text :
                        cell.ink == TextEditor::Ink::string ? (colors.original_text ? row.theme.syntax_string : colors.result) :
                        cell.ink == TextEditor::Ink::delimiter ? row.theme.muted : colors.text_color;
                    draw_glyph(row, x, y, 1, cell.ch, ink);
                }
            }
            if (editor->first_column() > 1) text(row, 233, y, "<", row.theme.muted);
            if (state.cursor && editor->cursor_row() == view_row)
                row.fill(33 + 6 * editor->cursor_col(), y + 7, 5, 1, colors.prompt);
        }
    } else if (editor->ready()) {
        const auto mode = editor->mode();
        if (mode == Mode::confirm_save) {
            text(row, 8, 42, "Confirmar guardado", colors.prompt);
        } else if (mode == Mode::confirm_all) {
            char count[28]{};
            std::snprintf(count, sizeof count, "%u coincidencias", editor->match_count());
            text(row, 8, 42, "Confirmar reemplazo global", colors.prompt);
            text(row, 8, 59, count, colors.text_color);
        } else if (mode == Mode::replace_choice) {
            text(row, 8, 42, "Reemplazar texto", colors.prompt);
            text(row, 8, 59, editor->pattern(), colors.text_color);
        } else {
            const char *title = mode == Mode::find ? "Buscar texto" :
                                mode == Mode::replace_find ? "Texto a reemplazar" :
                                mode == Mode::replace_text ? "Nuevo texto (vacio: borrar)" : "Ir a linea";
            text(row, 8, 42, title, colors.prompt);
            text(row, 8, 60, ">", colors.prompt);
            text(row, 20, 60, editor->input(), colors.text_color);
            if (state.cursor && row.y == 67) {
                int x = 20;
                for (auto scan = editor->input(); *scan; x += 6) next_character(scan);
                row.fill(x, 67, 5, 1, colors.prompt);
            }
        }
    }
    char position[36]{};
    if (editor->ready()) {
        std::snprintf(position, sizeof position, "Ln %d  Col %d", editor->line(), editor->column());
        text(row, 8, 101, position, row.theme.muted);
        text(row, 168, 101, editor->dirty() ? "Modificado" : editor->writable() ? "Sin cambios" : "Solo RAM",
             editor->dirty() ? colors.prompt : row.theme.muted);
    }
    if (editor->mode() != Mode::confirm_save && editor->mode() != Mode::confirm_exit)
        text(row, 8, 112, editor->status(),
             !editor->ready() ? colors.failure : editor->dirty() ? colors.prompt : colors.text_color);
    row.fill(4, 119, 232, 1, row.theme.border);
    const auto key = [&](int x, const char* cap, const char* label) {
        key_hint(row, x, cap, label, colors.prompt, colors.text_color);
    };
    const auto back = state.physical_keyboard ? "Fn+`" : "ESC";
    switch (editor->mode()) {
    case Mode::help:
        key(8, back, "Volver");
        break;
    case Mode::confirm_exit:
        key(8, back, "Descartar");
        key(125, "ENTER", "Continuar");
        break;
    case Mode::confirm_save:
    case Mode::confirm_all:
        key(8, "ENTER", editor->mode() == Mode::confirm_save ? "Guardar" : "Aplicar");
        key(125, back, "Cancelar");
        break;
    case Mode::replace_choice:
        key(8, "ENTER", "Uno");
        key(92, "A", "Todos");
        key(170, back, "Salir");
        break;
    case Mode::find:
    case Mode::replace_find:
    case Mode::replace_text:
    case Mode::go_to:
        key(8, "ENTER", "Aceptar");
        key(125, back, "Cancelar");
        break;
    default:
        key(8, state.physical_keyboard ? "Fn+1" : "F1", "Ayuda");
        key(87, state.physical_keyboard ? "Fn+2" : "F2", "Guardar");
        key(170, back, "Volver");
        break;
    }
}

void viewer_screen(const Row &row, const UiState &state) noexcept {
    // Both targets reuse a scanline; fully paint it before adding any glyphs.
    row.fill(0, row.y, screen_width, 1, row.theme.background);
    const auto *viewer = state.viewer;
    if (!viewer) return;
    static constexpr Appearance original{};
    const auto colors = terminal_colors(row, state.appearance ? *state.appearance : original);
    const auto divider = row.theme.viewer_divider;
    const auto secondary = row.theme.viewer_hint;
    const auto selected = row.theme.viewer_selection;

    text(row, 8, 6, "ver", colors.prompt);
    std::string_view name = viewer->path();
    const auto slash = name.rfind('/');
    if (slash != name.npos) name.remove_prefix(slash + 1);
    text(row, 32, 6, name.data(), colors.text_color);
    text(row, 8, 17, "SOLO LECTURA", secondary);
    row.fill(4, 27, 232, 1, divider);

    const auto font = viewer->font();
    const bool large = font == ReadingFont::large;
    const int pitch = large ? 12 : 8;
    static_assert(31 + (FileViewer::page_rows(ReadingFont::large) - 1) * 12 + 10 <= 105 - 4);
    static_assert(31 + (FileViewer::rows - 1) * 8 + 7 <= 105);
    for (int i = 0; i < viewer->visible_rows(); ++i) {
        const int y = 31 + i * pitch;
        if (viewer->marked(i)) {
            row.fill(4, y - 1, 232, large ? pitch - 1 : 9, selected);
            row.fill(4, y - 1, 2, large ? pitch - 1 : 9, colors.prompt);
        }
        reading_text(row, 8, y, viewer->row(i), viewer->marked(i) ? row.theme.soft_text : colors.text_color, font);
        if (viewer->clipped(i)) reading_text(row, 230, y, ">", colors.prompt, font);
    }

    row.fill(4, 105, 232, 1, divider);
    if (viewer->finding()) {
        row.fill(5, 106, 230, 14, selected);
        outline(row, {4, 105, 236, 120}, colors.prompt);
        reading_text(row, 10, 109, "/", colors.prompt, font);
        constexpr int input_left = 22;
        reading_text(row, input_left, 109, viewer->query(), colors.text_color, font);
        int caret = input_left;
        for (auto scan = viewer->query(); *scan; caret += 6) next_character(scan);
        row.fill(caret, font == ReadingFont::large ? 118 : 117, 5, 1, colors.prompt);
    } else if (*viewer->status()) {
        text(row, 8, 110, viewer->status(), viewer->error() == Card::Error::none ? secondary : colors.failure);
    } else if (viewer->size() != 0) {
        char position[48]{};
        const auto n = std::snprintf(position, sizeof position, "%llu/%llu B",
                                     static_cast<unsigned long long>(viewer->offset() + 1),
                                     static_cast<unsigned long long>(viewer->size()));
        if (n > 0) text(row, std::max(8, 232 - n * 6), 110, position, secondary);
    }

    row.fill(4, 120, 232, 1, divider);
    const auto key = [&](int x, const char* cap, const char* label) {
        key_hint(row, x, cap, label, colors.prompt, colors.text_color);
    };
    const auto back = state.physical_keyboard ? "Fn+`" : "ESC";
    if (viewer->finding() || viewer->searching()) {
        if (viewer->finding()) key(8, "ENTER", "Buscar");
        key(125, back, "Cancelar");
    } else {
        key(8, "/", "Buscar");
        key(75, "n", "Siguiente");
        key(155, back, "Salir");
    }
}

} // namespace basalt::render_detail
