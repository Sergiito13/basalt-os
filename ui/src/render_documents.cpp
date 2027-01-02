#include "render_text.hpp"

#include <cstdio>
#include <cstring>

namespace basalt::render_detail {

namespace {
using Mode = TextEditor::Mode;

TerminalColors document_colors(const Row &row, const UiState &state) noexcept {
    static constexpr Appearance original{};
    return terminal_colors(row, state.appearance ? *state.appearance : original);
}

const char *document_name(const char *path) noexcept {
    const auto *last = std::strrchr(path, '/');
    return last ? last + 1 : path;
}

// Count glyphs, not UTF-8 bytes. The caller owns the cursor's row and blink policy.
int input_end(int x, const char *scan) noexcept {
    while (*scan) {
        next_character(scan);
        x += 6;
    }
    return x;
}

Color editor_ink(TextEditor::Ink ink, const UiTheme &theme, const TerminalColors &colors) noexcept {
    using Ink = TextEditor::Ink;
    switch (ink) {
    case Ink::comment:
        return theme.subdued;
    case Ink::keyword:
        return colors.original_text ? theme.emphasis : colors.prompt;
    case Ink::number:
        return theme.soft_text;
    case Ink::string:
        return colors.original_text ? theme.syntax_string : colors.result;
    case Ink::delimiter:
        return theme.muted;
    default:
        return colors.text_color;
    }
}

void editor_help(const Row &row, const TerminalColors &colors, bool physical_keyboard) noexcept {
    const char *card[] = {
        "Fn+1 Ayuda  Fn+2 Guardar",
        "Fn+F Buscar  Fn+N Siguiente",
        "Fn+H Reemplazar  Fn+G Ir a linea",
        "Fn+C Copia X Corta V Pega",
        "Fn+Z Deshace Y Rehace",
        "Fn+Espacio / Fn+Mayus+flechas",
        "Fn+A/E/I/O/U/J/K: \xc3\xa1\xc3\xa9\xc3\xad\xc3\xb3\xc3\xba\xc3\xb1\xc3\xbc"};
    const char *host[] = {"F1 Ayuda  F2 Guardar  Esc Volver",
                          "Ctrl+F Busca  F3 Siguiente",
                          "Ctrl+H Reemplazar  Ctrl+G Ir a linea",
                          "Ctrl+C Copia X Corta V Pega",
                          "Ctrl+Z Deshace Y Rehace",
                          "Mayus+flechas para seleccionar",
                          "Inicio/Fin  RePag/AvPag Navegan"};
    for (int i = 0; i < TextEditor::rows; ++i)
        text(row, 8, 39 + i * 10, physical_keyboard ? card[i] : host[i],
             i ? colors.text_color : colors.prompt);
}

void editor_cells(const Row &row, const TerminalColors &colors, const TextEditor &editor,
                  bool cursor) noexcept {
    const int view_row = (row.y - 36) / 9;
    if (row.y >= 36 && view_row < TextEditor::rows) {
        const int y = 36 + view_row * 9;
        const int number = editor.first_line() + view_row;
        if (number <= editor.line_count()) {
            char id[12]{};
            std::snprintf(id, sizeof id, "%02d", number);
            text(row, 4, y, id, row.theme.muted);
        }
        row.fill(28, y, 1, 8, row.theme.border);
        TextEditor::Cells cells{};
        editor.cells(view_row, cells);
        for (int i = 0; i < TextEditor::columns; ++i) {
            const auto &cell = cells[static_cast<std::size_t>(i)];
            const int x = 33 + i * 6;
            if (cell.selected)
                row.fill(x - 1, y - 1, 6, 9, row.theme.panel);
            if (cell.ch && row.y < y + 7) {
                draw_glyph(row, x, y, 1, cell.ch, editor_ink(cell.ink, row.theme, colors));
            }
        }
        if (editor.first_column() > 1)
            text(row, 233, y, "<", row.theme.muted);
        if (cursor && editor.cursor_row() == view_row)
            row.fill(33 + 6 * editor.cursor_col(), y + 7, 5, 1, colors.prompt);
    }
}

void editor_dialog(const Row &row, const TerminalColors &colors, const TextEditor &editor,
                   bool cursor) noexcept {
    const auto mode = editor.mode();
    if (mode == Mode::confirm_save) {
        text(row, 8, 42, editor.copy_only() ? "Confirmar copia nueva" : "Confirmar guardado", colors.prompt);
        if (editor.copy_only()) text(row, 8, 59, "ENTER autoriza una copia", colors.text_color);
    } else if (mode == Mode::confirm_all) {
        char count[28]{};
        std::snprintf(count, sizeof count, "%u coincidencias", editor.match_count());
        text(row, 8, 42, "Confirmar reemplazo global", colors.prompt);
        text(row, 8, 59, count, colors.text_color);
    } else if (mode == Mode::replace_choice) {
        text(row, 8, 42, "Reemplazar texto", colors.prompt);
        text(row, 8, 59, editor.pattern(), colors.text_color);
    } else {
        const char *title = mode == Mode::find           ? "Buscar texto"
                            : mode == Mode::replace_find ? "Texto a reemplazar"
                            : mode == Mode::replace_text ? "Nuevo texto (vacio: borrar)"
                                                         : "Ir a linea";
        text(row, 8, 42, title, colors.prompt);
        text(row, 8, 60, ">", colors.prompt);
        text(row, 20, 60, editor.input(), colors.text_color);
        if (cursor && row.y == 67) {
            row.fill(input_end(20, editor.input()), 67, 5, 1, colors.prompt);
        }
    }
}

void editor_status(const Row &row, const TerminalColors &colors,
                   const TextEditor &editor) noexcept {
    char position[36]{};
    if (editor.ready()) {
        std::snprintf(position, sizeof position, "Ln %d  Col %d", editor.line(), editor.column());
        text(row, 8, 101, position, row.theme.muted);
        text(row, 168, 101,
             editor.dirty()      ? "Modificado"
             : editor.copy_only() ? (editor.writable() ? "Copia permitida" : "Solo lectura")
             : editor.writable() ? "Sin cambios"
                                 : "Solo RAM",
             editor.dirty() ? colors.prompt : row.theme.muted);
    }
    if (editor.mode() != Mode::confirm_save && editor.mode() != Mode::confirm_exit)
        text(row, 8, 112, editor.status(),
             !editor.ready()  ? colors.failure
             : editor.dirty() ? colors.prompt
                              : colors.text_color);
}

void editor_footer(const Row &row, const TerminalColors &colors, const TextEditor &editor,
                   bool physical_keyboard) noexcept {
    row.fill(4, 119, 232, 1, row.theme.border);
    const auto key = text_keys(row, colors);
    const auto back = back_key(physical_keyboard);
    switch (editor.mode()) {
    case Mode::help:
        key(8, back, "Volver");
        break;
    case Mode::confirm_exit:
        key(8, back, "Descartar");
        key(125, "ENTER", "Continuar");
        break;
    case Mode::confirm_save:
    case Mode::confirm_all:
        key(8, "ENTER", editor.mode() == Mode::confirm_save ? "Guardar" : "Aplicar");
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
        key(8, physical_keyboard ? "Fn+1" : "F1", "Ayuda");
        key(87, physical_keyboard ? "Fn+2" : "F2", "Guardar");
        key(170, back, "Volver");
        break;
    }
}

void viewer_lines(const Row &row, const TerminalColors &colors, const FileViewer &viewer) noexcept {
    const auto font = viewer.font();
    const bool large = font == ReadingFont::large;
    const int pitch = large ? 12 : 8;
    static_assert(31 + (FileViewer::page_rows(ReadingFont::large) - 1) * 12 + 10 <= 105 - 4);
    static_assert(31 + (FileViewer::rows - 1) * 8 + 7 <= 105);
    for (int i = 0; i < viewer.visible_rows(); ++i) {
        const int y = 31 + i * pitch;
        const bool marked = viewer.marked(i);
        if (marked) {
            row.fill(4, y - 1, 232, large ? pitch - 1 : 9, row.theme.viewer_selection);
            row.fill(4, y - 1, 2, large ? pitch - 1 : 9, colors.prompt);
        }
        reading_text(row, 8, y, viewer.row(i), marked ? row.theme.soft_text : colors.text_color,
                     font);
        if (viewer.clipped(i))
            reading_text(row, 230, y, ">", colors.prompt, font);
    }
}

void viewer_status(const Row &row, const TerminalColors &colors,
                   const FileViewer &viewer) noexcept {
    const auto font = viewer.font();
    row.fill(4, 105, 232, 1, row.theme.viewer_divider);
    if (viewer.finding()) {
        row.fill(5, 106, 230, 14, row.theme.viewer_selection);
        outline(row, {4, 105, 236, 120}, colors.prompt);
        reading_text(row, 10, 109, "/", colors.prompt, font);
        constexpr int input_left = 22;
        reading_text(row, input_left, 109, viewer.query(), colors.text_color, font);
        const int caret_y = font == ReadingFont::large ? 118 : 117;
        if (row.y == caret_y)
            row.fill(input_end(input_left, viewer.query()), caret_y, 5, 1, colors.prompt);
    } else if (*viewer.status()) {
        text(row, 8, 110, viewer.status(),
             viewer.error() == Card::Error::none ? row.theme.viewer_hint : colors.failure);
    } else if (viewer.size() != 0) {
        char position[48]{};
        const auto n = std::snprintf(position, sizeof position, "%llu/%llu B",
                                     static_cast<unsigned long long>(viewer.offset() + 1),
                                     static_cast<unsigned long long>(viewer.size()));
        if (n > 0)
            text(row, std::max(8, 232 - n * 6), 110, position, row.theme.viewer_hint);
    }
}

void viewer_footer(const Row &row, const TerminalColors &colors, const FileViewer &viewer,
                   bool physical_keyboard) noexcept {
    row.fill(4, 120, 232, 1, row.theme.viewer_divider);
    const auto key = text_keys(row, colors);
    const auto back = back_key(physical_keyboard);
    if (viewer.finding() || viewer.searching()) {
        if (viewer.finding())
            key(8, "ENTER", "Buscar");
        key(125, back, "Cancelar");
    } else {
        key(8, "/", "Buscar");
        key(75, "n", "Siguiente");
        key(155, back, "Salir");
    }
}

} // namespace

void editor_screen(const Row &row, const UiState &state) noexcept {
    const auto colors = document_colors(row, state);
    launcher_header(row, state.menu_demo_status, colors.prompt, colors.text_color);
    const auto *editor = state.editor;
    if (!editor)
        return;
    text(row, 8, 21, document_name(editor->path()), colors.text_color);
    if (editor->dirty())
        text(row, 225, 21, "*", colors.prompt);
    row.fill(4, 31, 232, 1, row.theme.border);

    const auto mode = editor->mode();
    if (mode == Mode::help)
        editor_help(row, colors, state.physical_keyboard);
    else if (editor->ready()) {
        if (mode == Mode::edit || mode == Mode::confirm_exit)
            editor_cells(row, colors, *editor, state.cursor);
        else
            editor_dialog(row, colors, *editor, state.cursor);
    }
    editor_status(row, colors, *editor);
    editor_footer(row, colors, *editor, state.physical_keyboard);
}

void viewer_screen(const Row &row, const UiState &state) noexcept {
    // Both targets reuse a scanline; fully paint it before adding any glyphs.
    row.fill(0, row.y, screen_width, 1, row.theme.background);
    const auto *viewer = state.viewer;
    if (!viewer)
        return;
    const auto colors = document_colors(row, state);
    const auto divider = row.theme.viewer_divider;
    const auto secondary = row.theme.viewer_hint;

    text(row, 8, 6, "ver", colors.prompt);
    text(row, 32, 6, document_name(viewer->path()), colors.text_color);
    text(row, 8, 17, "SOLO LECTURA", secondary);
    row.fill(4, 27, 232, 1, divider);

    viewer_lines(row, colors, *viewer);
    viewer_status(row, colors, *viewer);
    viewer_footer(row, colors, *viewer, state.physical_keyboard);
}

} // namespace basalt::render_detail
