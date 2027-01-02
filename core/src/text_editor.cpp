#include "basalt/text_editor.hpp"
#include "basalt/utf8.hpp"

#include <algorithm>
#include <cstring>
#include <new>

namespace basalt {
namespace {
const char *error_message(Card::Error error) noexcept {
    using Error = Card::Error;
    switch (error) {
    case Error::missing: return "Sin tarjeta SD";
    case Error::absent: return "Archivo no encontrado";
    case Error::too_large: return "Limite del editor: 1536 B";
    case Error::read_only: return "Tarjeta de solo lectura";
    case Error::full: return "Tarjeta SD llena; no guardado";
    case Error::binary: return "Texto UTF-8 no valido";
    default: return "No se pudo leer o guardar";
    }
}

TextEditor::Format file_format(std::string_view path) noexcept {
    const auto dot = path.rfind('.');
    if (dot == path.npos) return TextEditor::Format::text;
    const auto ext = path.substr(dot + 1);
    const auto eq = [&](std::string_view lower) {
        return ext.size() == lower.size() && std::equal(ext.begin(), ext.end(), lower.begin(),
          [](char a, char b) { return (a >= 'A' && a <= 'Z' ? a + 'a' - 'A' : a) == b; });
    };
    if (eq("log")) return TextEditor::Format::log;
    if (eq("json")) return TextEditor::Format::json;
    if (eq("ini")) return TextEditor::Format::ini;
    if (eq("csv")) return TextEditor::Format::csv;
    if (eq("md") || eq("markdown")) return TextEditor::Format::markdown;
    return TextEditor::Format::text;
}

void wipe(void *ptr, std::size_t n) noexcept {
    auto *p = static_cast<volatile unsigned char *>(ptr);
    while (n--) *p++ = 0;
}
} // namespace

TextEditor::~TextEditor() {
    wipe(text_.data(), text_.size());
    wipe(history_.data(), sizeof(history_));
    wipe(clipboard_.data(), clipboard_.size());
    wipe(query_.data(), query_.size());
    wipe(pattern_.data(), pattern_.size());
    wipe(replacement_.data(), replacement_.size());
}

void TextEditor::close() noexcept {
    const Card card = card_;
    this->~TextEditor();
    ::new (this) TextEditor{card};
}

void TextEditor::open(const Card::Path &name) noexcept {
    const auto requested = name;
    close();
    path_ = requested;
    format_ = file_format(path_.data());
    Card::Path resolved;
    Card::Info info;
    const auto error = card_.locate(Card::Path{'/'}, path_.data(), resolved, info);
    if (error != Card::Error::none || info.directory) {
        message_ = error_message(info.directory && error == Card::Error::none ? Card::Error::is_directory : error);
        return;
    }
    if (info.bytes > text_.size()) { message_ = error_message(Card::Error::too_large); return; }
    for (std::size_t offset = 0; offset < info.bytes;) {
        const auto request = static_cast<std::size_t>(std::min<std::uint64_t>(96, info.bytes - offset));
        std::size_t got = 0;
        const auto status = card_.read_block(resolved, offset, text_.data() + offset, request, got);
        if (status != Card::Error::none || !got) {
            message_ = error_message(status == Card::Error::none ? Card::Error::io : status);
            return;
        }
        offset += got;
    }
    const std::string_view original(text_.data(), static_cast<std::size_t>(info.bytes));
    if (!utf8::text(original, true)) { message_ = error_message(Card::Error::binary); return; }
    bom_ = original.substr(0, 3) == "\xef\xbb\xbf";
    bool regular_lf = false;
    for (std::size_t i = bom_ ? 3 : 0; i < original.size(); ++i) {
        char ch = text_[i];
        if (ch == '\r') {
            crlf_ = true;
            ++i;
            ch = '\n';
        } else if (ch == '\n') regular_lf = true;
        text_[length_++] = ch;
    }
    if (crlf_ && regular_lf) { message_ = "Saltos de linea mixtos"; return; }
    ready_ = true;
    message_ = "Texto de la SD";
    refresh();
}

int TextEditor::previous(int at) const noexcept {
    if (!at) return 0;
    --at;
    while (at && continuation(text_[at])) --at;
    return at;
}

int TextEditor::next(int at) const noexcept {
    if (at == length_) return at;
    ++at;
    while (at < length_ && continuation(text_[at])) ++at;
    return at;
}

int TextEditor::line_start(int at) const noexcept {
    while (at && text_[at - 1] != '\n') --at;
    return at;
}

int TextEditor::line_end(int at) const noexcept {
    while (at < length_ && text_[at] != '\n') ++at;
    return at;
}

int TextEditor::at_column(int start, int want) const noexcept {
    while (want-- > 0 && start < length_ && text_[start] != '\n') start = next(start);
    return start;
}

void TextEditor::refresh() noexcept {
    line_ = 0;
    column_ = 0;
    for (int i = 0; i < cursor_; i = next(i)) {
        if (text_[i] == '\n') { ++line_; column_ = 0; }
        else ++column_;
    }
    if (line_ < top_) top_ = line_;
    if (line_ >= top_ + rows) top_ = line_ - rows + 1;
    if (column_ < left_) left_ = column_;
    if (column_ >= left_ + columns) left_ = column_ - columns + 1;
    view_start_.fill(static_cast<std::uint16_t>(capacity + 1));
    int row = 0;
    for (int i = 0;;) {
        if (row >= top_ && row < top_ + rows) view_start_[row - top_] = static_cast<std::uint16_t>(i);
        i = line_end(i);
        if (i == length_) break;
        ++i;
        ++row;
    }
    line_count_ = row + 1;
}

void TextEditor::move_to(int at, bool extend, bool sticky) noexcept {
    if (extend || mark_) {
        if (anchor_ < 0) anchor_ = cursor_;
    } else anchor_ = -1;
    cursor_ = at;
    surrogate_ = 0;
    if (!sticky) wanted_ = -1;
    mode_ = Mode::edit;
    message_ = mark_ ? "Seleccion activa" : dirty() ? "Cambios sin guardar" : "Texto de la SD";
    refresh();
}

bool TextEditor::horizontal(bool right, bool extend) noexcept {
    if (!ready_ || mode_ != Mode::edit) return false;
    const int at = right ? next(cursor_) : previous(cursor_);
    if (at == cursor_ && (extend || anchor_ < 0)) return false;
    move_to(at, extend);
    return true;
}

bool TextEditor::vertical(bool down, bool extend, int lines) noexcept {
    if (!ready_ || mode_ != Mode::edit) return false;
    if (wanted_ < 0) wanted_ = column_;
    int start = line_start(cursor_);
    const auto original = start;
    for (int i = 0; i < lines; ++i) {
        if (down) {
            const auto end = line_end(start);
            if (end == length_) break;
            start = end + 1;
        } else {
            if (!start) break;
            start = line_start(start - 1);
        }
    }
    if (start == original) return false;
    move_to(at_column(start, wanted_), extend, true);
    return true;
}

bool TextEditor::boundary(bool end, bool extend) noexcept {
    if (!ready_ || mode_ != Mode::edit) return false;
    move_to(end ? line_end(cursor_) : line_start(cursor_), extend);
    return true;
}

bool TextEditor::select() noexcept {
    if (!ready_ || mode_ != Mode::edit) return false;
    mark_ = !mark_;
    anchor_ = mark_ ? cursor_ : -1;
    message_ = mark_ ? "Seleccion activa" : "Seleccion cancelada";
    return true;
}

void TextEditor::change_bytes(int site, int remove, std::string_view added) noexcept {
    std::memmove(text_.data() + site + added.size(), text_.data() + site + remove,
                 static_cast<std::size_t>(length_ - site - remove));
    if (!added.empty()) std::memcpy(text_.data() + site, added.data(), added.size());
    const int updated = length_ - remove + static_cast<int>(added.size());
    if (updated < length_) std::fill(text_.begin() + updated, text_.begin() + length_, '\0');
    length_ = updated;
}

bool TextEditor::apply(const Sites &sites, unsigned count, int remove, std::string_view added) noexcept {
    if (!count) return false;
    const int add = static_cast<int>(added.size());
    if (count > sites.size() || remove > clip_limit || add > clip_limit) {
        message_ = "Limite por cambio: 96 B";
        return true;
    }
    // A replacement plan only contains exact, disjoint occurrences of the same text.
    const std::string_view removed(text_.data() + sites[0], static_cast<std::size_t>(remove));
    if (removed == added) { message_ = "Sin cambios"; return true; }
    const auto encoded = [&](std::string_view s) {
        return static_cast<int>(s.size()) + (crlf_ ? static_cast<int>(std::count(s.begin(), s.end(), '\n')) : 0);
    };
    const int delta = encoded(added) - encoded(removed);
    if (encoded(content()) + (bom_ ? 3 : 0) + static_cast<int>(count) * delta > capacity) {
        message_ = error_message(Card::Error::too_large);
        return true;
    }
    // Validation is complete. Only now change any text, positions or undo records.
    used_ = applied_;
    if (used_ == history_limit) {
        for (unsigned i = 1; i < used_; ++i) history_[i - 1] = history_[i];
        --used_;
    }
    auto &patch = history_[used_++];
    patch = {};
    patch.positions = sites;
    patch.count = static_cast<std::uint8_t>(count);
    patch.old_size = static_cast<std::uint8_t>(remove);
    patch.new_size = static_cast<std::uint8_t>(add);
    if (!removed.empty()) removed.copy(patch.removed.data(), removed.size());
    if (add) added.copy(patch.added.data(), added.size());
    patch.before = cursor_;
    patch.after = sites[0] + add;
    patch.prev = revision_;
    patch.next = ++sequence_;
    for (unsigned i = count; i; --i) change_bytes(sites[i - 1], remove, {patch.added.data(), patch.new_size});
    applied_ = used_;
    revision_ = patch.next;
    mark_ = false;
    move_to(patch.after, false);
    return true;
}

bool TextEditor::edit(std::string_view added, bool erase_forward, bool erase_backward) noexcept {
    int a = cursor_, b = cursor_;
    if (anchor_ >= 0 && cursor_ != anchor_) {
        a = std::min(cursor_, anchor_);
        b = std::max(cursor_, anchor_);
    } else if (erase_forward) b = next(cursor_);
    else if (erase_backward) a = previous(cursor_);
    if (a == b && added.empty()) return false;
    return apply(Sites{static_cast<std::uint16_t>(a)}, 1, b - a, added);
}

bool TextEditor::copy(bool cut) noexcept {
    if (!ready_ || mode_ != Mode::edit) return false;
    if (anchor_ < 0 || anchor_ == cursor_) { message_ = "Selecciona texto primero"; return true; }
    const auto begin = std::min(anchor_, cursor_);
    const auto n = std::max(anchor_, cursor_) - begin;
    if (n > clip_limit) { message_ = "Portapapeles: maximo 96 B"; return true; }
    clipboard_.fill(0);
    clip_size_ = n;
    std::copy_n(text_.data() + begin, n, clipboard_.data());
    if (cut) edit({});
    message_ = cut ? "Cortado" : "Copiado";
    return true;
}

bool TextEditor::paste() noexcept {
    if (!ready_ || mode_ != Mode::edit) return false;
    if (!clip_size_) { message_ = "Portapapeles vacio"; return true; }
    return edit({clipboard_.data(), static_cast<std::size_t>(clip_size_)});
}

bool TextEditor::undo(bool redo) noexcept {
    if (!ready_ || mode_ != Mode::edit) return false;
    if ((!redo && !applied_) || (redo && applied_ == used_)) {
        message_ = redo ? "Nada para rehacer" : "Nada para deshacer";
        return true;
    }
    const auto &p = history_[redo ? applied_ : applied_ - 1];
    if (revision_ != (redo ? p.prev : p.next)) {
        message_ = "No se pudo restaurar el cambio";
        return true;
    }
    for (int i = p.count - 1; i >= 0; --i) {
        const int at = p.positions[i] + (redo ? 0 : i * (p.new_size - p.old_size));
        if (redo) change_bytes(at, p.old_size, {p.added.data(), p.new_size});
        else change_bytes(at, p.new_size, {p.removed.data(), p.old_size});
    }
    if (redo) ++applied_;
    else --applied_;
    revision_ = redo ? p.next : p.prev;
    mark_ = false;
    move_to(redo ? p.after : p.before, false);
    message_ = redo ? "Cambio rehecho" : "Cambio deshecho";
    return true;
}

bool TextEditor::text_input() const noexcept {
    return mode_ == Mode::find || mode_ == Mode::replace_find || mode_ == Mode::replace_text || mode_ == Mode::go_to;
}

void TextEditor::reset_query() noexcept {
    query_.fill(0);
    query_len_ = 0;
    surrogate_ = 0;
}

bool TextEditor::dialog(Mode mode) noexcept {
    if (mode == Mode::help) {
        mode_ = mode_ == Mode::help ? Mode::edit : Mode::help;
        surrogate_ = 0;
        return true;
    }
    if (!ready_) return false;
    if (mode != Mode::find && mode != Mode::replace_find && mode != Mode::go_to) return false;
    mode_ = mode;
    reset_query();
    message_ = "";
    match_count_ = 0;
    return true;
}

bool TextEditor::insert(char16_t ch) noexcept {
    if (!ready_) return false;
    if (mode_ == Mode::replace_choice && (ch == u'a' || ch == u'A')) {
        mode_ = Mode::confirm_all;
        return replace(true);
    }
    if (mode_ != Mode::edit && !text_input()) return false;
    if (ch >= 0xd800 && ch <= 0xdbff) { surrogate_ = ch; return false; }
    char32_t cp = ch;
    const auto prior = surrogate_;
    surrogate_ = 0;
    if (ch >= 0xdc00 && ch <= 0xdfff) {
        if (!prior) return false;
        cp = 0x10000 + ((char32_t(prior) - 0xd800) << 10) + (ch - 0xdc00);
    }
    if (mode_ == Mode::go_to && (cp < '0' || cp > '9')) return false;
    if (text_input() && (cp == '\n' || cp == '\t')) return false;
    char bytes[4]{};
    const auto n = utf8::encode(cp, bytes);
    if (!n) return false;
    if (mode_ == Mode::edit) return edit({bytes, n});
    if (query_len_ + static_cast<int>(n) > query_limit) {
        message_ = "Consulta: maximo 32 B";
        return true;
    }
    std::copy_n(bytes, n, query_.data() + query_len_);
    query_len_ += static_cast<int>(n);
    query_[query_len_] = 0;
    message_ = "";
    return true;
}

bool TextEditor::erase(bool forward) noexcept {
    if (!ready_) return false;
    surrogate_ = 0;
    if (text_input()) {
        if (forward || !query_len_) return false;
        --query_len_;
        while (query_len_ && continuation(query_[query_len_])) --query_len_;
        query_[query_len_] = 0;
        message_ = "";
        return true;
    }
    if (mode_ != Mode::edit) return false;
    return edit({}, forward, !forward);
}

bool TextEditor::locate_next() noexcept {
    const std::string_view needle(pattern_.data());
    if (needle.empty()) { message_ = "Escribe un texto para buscar"; return true; }
    const auto from = static_cast<std::size_t>(cursor_);
    auto index = content().find(needle, from);
    const bool wrapped = index == std::string_view::npos && from != 0;
    if (wrapped) index = content().find(needle);
    if (index == std::string_view::npos) {
        mark_ = false;
        anchor_ = -1;
        message_ = "Sin coincidencias";
        return true;
    }
    mark_ = false;
    move_to(static_cast<int>(index + needle.size()), false);
    anchor_ = static_cast<int>(index);
    message_ = wrapped ? "Coincidencia desde el inicio" : "Coincidencia";
    return true;
}

bool TextEditor::find_next() noexcept {
    if (!ready_ || (mode_ != Mode::edit && mode_ != Mode::replace_choice)) return false;
    const auto prior = mode_;
    locate_next();
    mode_ = prior;
    return true;
}

bool TextEditor::replace(bool global) noexcept {
    const std::string_view needle(pattern_.data()), with(replacement_.data());
    if (needle.empty()) return false;
    Sites sites{};
    unsigned count = 0;
    if (global) {
        for (std::size_t pos = 0; (pos = content().find(needle, pos)) != std::string_view::npos; pos += needle.size()) {
            if (count == sites.size()) {
                message_ = "Maximo 24 coincidencias";
                mode_ = Mode::replace_choice;
                return true;
            }
            sites[count++] = static_cast<std::uint16_t>(pos);
        }
        if (!count) { message_ = "Sin coincidencias"; mode_ = Mode::replace_choice; return true; }
        if (!match_count_) { match_count_ = count; return true; }
    } else {
        const int from = anchor_ >= 0 ? std::min(anchor_, cursor_) : cursor_;
        auto pos = content().find(needle, static_cast<std::size_t>(from));
        if (pos == std::string_view::npos) pos = content().find(needle);
        if (pos == std::string_view::npos) { message_ = "Sin coincidencias"; return true; }
        sites[count++] = static_cast<std::uint16_t>(pos);
    }
    const auto before = revision_;
    apply(sites, count, static_cast<int>(needle.size()), with);
    if (before != revision_) message_ = global ? "Reemplazo global aplicado" : "Coincidencia reemplazada";
    match_count_ = 0;
    mode_ = Mode::edit;
    return true;
}

bool TextEditor::enter() noexcept {
    if (!ready_ && mode_ != Mode::help) return false;
    switch (mode_) {
    case Mode::edit: return insert(u'\n');
    case Mode::help: mode_ = Mode::edit; return true;
    case Mode::find:
    case Mode::replace_find:
        if (!query_len_) { message_ = "La busqueda no puede estar vacia"; return true; }
        pattern_ = query_;
        if (mode_ == Mode::replace_find) {
            mode_ = Mode::replace_text;
            reset_query();
            return true;
        }
        mode_ = Mode::edit;
        return locate_next();
    case Mode::replace_text:
        replacement_ = query_;
        locate_next();
        mode_ = Mode::replace_choice;
        return true;
    case Mode::replace_choice: return replace(false);
    case Mode::confirm_all: return replace(true);
    case Mode::go_to: {
        int wanted = 0;
        for (int i = 0; i < query_len_ && wanted <= line_count_; ++i) wanted = wanted * 10 + query_[i] - '0';
        if (wanted < 1 || wanted > line_count_) { message_ = "Linea fuera del archivo"; return true; }
        int at = 0;
        for (int i = 1; i < wanted; ++i) at = line_end(at) + 1;
        mark_ = false;
        move_to(at, false);
        return true;
    }
    case Mode::confirm_save: return write();
    case Mode::confirm_exit:
        mode_ = Mode::edit;
        message_ = "Descartar cancelado";
        return true;
    }
    return false;
}

void TextEditor::cancel_save_confirmation() noexcept {
    if (mode_ == Mode::confirm_save) {
        mode_ = Mode::edit;
        message_ = "Confirmacion cancelada";
    }
}

void TextEditor::detach_storage() noexcept {
    storage_detached_ = true;
    if (mode_ == Mode::confirm_save) mode_ = Mode::edit;
    message_ = "SD retirada: copia en RAM";
}

bool TextEditor::save() noexcept {
    if (!ready_) return false;
    if (mode_ == Mode::confirm_save) return write();
    if (mode_ != Mode::edit) return false;
    if (!dirty()) { message_ = "Sin cambios"; return true; }
    if (storage_detached_) { message_ = "SD retirada: copia en RAM"; return true; }
    mode_ = Mode::confirm_save;
    message_ = copy_only() ? "Nueva copia, original intacto" : "Enter/F2: guardar  Esc: cancelar";
    return true;
}

bool TextEditor::write() noexcept {
    mode_ = Mode::edit;
    if (!writable()) { message_ = error_message(Card::Error::read_only); return true; }
    std::array<char, capacity> encoded{};
    std::size_t n = 0;
    if (bom_) {
        encoded[n++] = static_cast<char>(0xef);
        encoded[n++] = static_cast<char>(0xbb);
        encoded[n++] = static_cast<char>(0xbf);
    }
    for (const char c : content()) {
        const bool cr = crlf_ && c == '\n';
        if (n + 1 + cr > encoded.size()) {
            card_.disarm_safe_write();
            wipe(encoded.data(), encoded.size());
            message_ = error_message(Card::Error::too_large);
            return true;
        }
        if (cr) encoded[n++] = '\r';
        encoded[n++] = c;
    }
    Card::CopyNumber number{};
    const auto result = copy_only() ? card_.save_new_text(Card::CopyKind::edit, {encoded.data(), n}, number)
                                    : card_.replace_text(path_, {encoded.data(), n});
    wipe(encoded.data(), encoded.size());
    if (result != Card::Error::none) { message_ = error_message(result); return true; }
    saved_ = revision_;
    if (copy_only()) {
        path_ = Card::copy_path(Card::CopyKind::edit, number);
        message_ = "Copia guardada, original intacto";
    } else message_ = "Guardado en la SD";
    return true;
}

bool TextEditor::request_exit() noexcept {
    if (mode_ == Mode::confirm_exit) return true;
    if (mode_ != Mode::edit) {
        mode_ = Mode::edit;
        reset_query();
        match_count_ = 0;
        message_ = "Accion cancelada";
        return false;
    }
    if (anchor_ >= 0) {
        mark_ = false;
        anchor_ = -1;
        message_ = "Seleccion cancelada";
        return false;
    }
    if (!dirty()) return true;
    mode_ = Mode::confirm_exit;
    message_ = "Esc descarta, Enter sigue";
    return false;
}

void TextEditor::cells(int row, Cells &out) const noexcept {
    out = {};
    if (row < 0 || row >= rows || !ready_) return;
    const int start = view_start_[row];
    if (start > length_) return;
    const auto original = content().substr(start, line_end(start) - start);
    auto trimmed = original;
    while (!trimmed.empty() && (trimmed.front() == ' ' || trimmed.front() == '\t')) trimmed.remove_prefix(1);
    Ink whole = Ink::text;
    if (!trimmed.empty()) {
        const auto first = trimmed.front();
        if (format_ == Format::markdown && first == '#') whole = Ink::keyword;
        if (format_ == Format::markdown && trimmed.substr(0, 3) == "```") whole = Ink::comment;
        if (format_ == Format::ini && (first == ';' || first == '#')) whole = Ink::comment;
        if (format_ == Format::ini && first == '[') whole = Ink::keyword;
        if (format_ == Format::log) {
            if (original.find("ERROR") != original.npos || original.find("FATAL") != original.npos)
                whole = Ink::keyword;
            else if (original.find("WARN") != original.npos) whole = Ink::number;
            else if (original.find("INFO") != original.npos) whole = Ink::comment;
        }
    }
    const int low = anchor_ >= 0 ? std::min(anchor_, cursor_) : -1;
    const int high = anchor_ >= 0 ? std::max(anchor_, cursor_) : -1;
    const auto equals = original.find('=');
    bool quoted = false, escaped = false, digits = false;
    int col = 0;
    for (std::size_t offset = 0; offset < original.size() && col < left_ + columns; ++col) {
        const auto cp = utf8::decode(original.substr(offset));
        if (!cp.bytes) return;
        auto ink = whole;
        const auto ch = cp.value;
        if (whole == Ink::text) {
            if (format_ == Format::json || format_ == Format::csv || format_ == Format::markdown) {
                const auto fence = format_ == Format::markdown ? U'`' : U'"';
                if (ch == fence && !escaped) {
                    quoted = !quoted;
                    ink = Ink::string;
                } else if (quoted) ink = Ink::string;
                else if (format_ == Format::json) {
                    const bool sign_or_number = ch == '-' || (ch >= '0' && ch <= '9');
                    if (sign_or_number || (digits && (ch == '.' || ch == '+' || ch == 'E' || ch == 'e')))
                        ink = Ink::number;
                    else if (ch == '{' || ch == '}' || ch == '[' || ch == ']' || ch == ':' || ch == ',')
                        ink = Ink::delimiter;
                    else if (ch >= 'a' && ch <= 'z') ink = Ink::keyword;
                    digits = ink == Ink::number;
                } else if (format_ == Format::csv && ch == ',') ink = Ink::delimiter;
                else if (format_ == Format::markdown && (ch == '*' || ch == '>' || ch == '-')) ink = Ink::delimiter;
                escaped = format_ == Format::json && quoted && ch == '\\' && !escaped;
            } else if (format_ == Format::ini && equals != original.npos) {
                if (offset > equals) ink = Ink::string;
                else if (offset == equals) ink = Ink::delimiter;
                else ink = Ink::keyword;
            }
        }
        const int address = start + static_cast<int>(offset);
        if (col >= left_) out[col - left_] = {ch == '\t' ? U' ' : ch, ink, address >= low && address < high};
        offset += cp.bytes;
    }
}

} // namespace basalt
