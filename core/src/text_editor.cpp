#include "basalt/text_editor.hpp"

#include <algorithm>
#include <cstring>

namespace basalt {
namespace {
const char *error_message(Card::Error error) noexcept {
    using Error = Card::Error;
    switch (error) {
    case Error::missing: return "Sin tarjeta SD";
    case Error::absent: return "Archivo no encontrado";
    case Error::too_large: return "Limite del editor: 512 B";
    case Error::read_only: return "Tarjeta de solo lectura";
    case Error::full: return "Tarjeta SD llena; no guardado";
    case Error::binary: return "Solo texto ASCII";
    default: return "No se pudo leer o guardar";
    }
}
} // namespace

void TextEditor::open(const Card::Path &name) noexcept {
    const auto requested = name;
    close();
    path_ = requested;
    Card::Path resolved;
    Card::Info info;
    const auto error = card_.locate(Card::Path{'/'}, path_.data(), resolved, info);
    if (error != Card::Error::none || info.directory) {
        message_ = error_message(error);
        return;
    }
    if (info.bytes > text_.size()) { message_ = error_message(Card::Error::too_large); return; }
    for (std::size_t offset = 0; offset < info.bytes;) {
        const auto request = static_cast<std::size_t>(std::min<std::uint64_t>(96, info.bytes - offset));
        std::size_t got = 0;
        const auto status = card_.read_block(resolved, offset, text_.data() + offset, request, got);
        if (status != Card::Error::none || got != request) {
            message_ = error_message(status);
            return;
        }
        offset += got;
    }
    bool regular_lf = false;
    for (std::size_t i = 0; i < info.bytes; ++i) {
        char ch = text_[i];
        if (ch == '\r' && i + 1 < info.bytes && text_[i + 1] == '\n') {
            crlf_ = true;
            ++i;
            ch = '\n';
        } else if (ch == '\n') regular_lf = true;
        if ((ch < 32 || ch > 126) && ch != '\n' && ch != '\t') {
            message_ = error_message(Card::Error::binary);
            return;
        }
        text_[length_++] = ch;
    }
    if (crlf_ && regular_lf) { message_ = "Saltos de linea mixtos"; return; }
    ready_ = true;
    message_ = "Texto de la SD";
    refresh();
}

void TextEditor::refresh() noexcept {
    int active_row = 0;
    layout([&](int i, int row, int col) {
        if (i == cursor_) { active_row = row; cursor_col_ = col; }
    });
    if (active_row < top_) top_ = active_row;
    if (active_row >= top_ + rows) top_ = active_row - rows + 1;
    cursor_row_ = active_row - top_;
    view_ = {};
    layout([&](int i, int row, int col) {
        if (i >= length_ || text_[i] == '\n' || row < top_ || row >= top_ + rows) return;
        view_[row - top_][col] = text_[i] == '\t' ? ' ' : text_[i];
    });
}

void TextEditor::changed() noexcept {
    dirty_ = true;
    confirming_exit_ = false;
    message_ = "Cambios sin guardar";
    refresh();
}

bool TextEditor::insert(char16_t ch) noexcept {
    if (!ready_ || ((ch < 32 || ch > 126) && ch != '\n')) return false;
    if (length_ == capacity) { message_ = error_message(Card::Error::too_large); return true; }
    if (cursor_ < length_) std::memmove(text_.data() + cursor_ + 1, text_.data() + cursor_, length_ - cursor_);
    text_[cursor_++] = static_cast<char>(ch);
    ++length_;
    changed();
    return true;
}

bool TextEditor::erase() noexcept {
    if (!ready_ || !cursor_) return false;
    std::memmove(text_.data() + cursor_ - 1, text_.data() + cursor_, length_ - cursor_);
    --cursor_;
    --length_;
    changed();
    return true;
}

bool TextEditor::horizontal(bool right) noexcept {
    if (!ready_ || (right ? cursor_ == length_ : cursor_ == 0)) return false;
    cursor_ += right ? 1 : -1;
    confirming_exit_ = false;
    message_ = dirty_ ? "Cambios sin guardar" : "Texto de la SD";
    refresh();
    return true;
}

bool TextEditor::vertical(bool down) noexcept {
    if (!ready_) return false;
    const int goal = top_ + cursor_row_ + (down ? 1 : -1);
    int target = -1, distance = columns + 1;
    layout([&](int i, int row, int col) {
        if (row != goal) return;
        const int delta = col > cursor_col_ ? col - cursor_col_ : cursor_col_ - col;
        if (delta < distance) { target = i; distance = delta; }
    });
    if (target < 0) return false;
    cursor_ = target;
    confirming_exit_ = false;
    message_ = dirty_ ? "Cambios sin guardar" : "Texto de la SD";
    refresh();
    return true;
}

bool TextEditor::save() noexcept {
    if (!ready_) return false;
    confirming_exit_ = false;
    if (!dirty_) { message_ = "Sin cambios"; return true; }
    std::array<char, capacity> encoded{};
    std::size_t n = 0;
    for (int i = 0; i < length_; ++i) {
        const bool cr = crlf_ && text_[i] == '\n';
        if (n + 1 + cr > encoded.size()) {
            message_ = error_message(Card::Error::too_large);
            return true;
        }
        if (cr) encoded[n++] = '\r';
        encoded[n++] = text_[i];
    }
    const auto result = card_.replace_text(path_, {encoded.data(), n});
    if (result != Card::Error::none) { message_ = error_message(result); return true; }
    dirty_ = false;
    message_ = "Guardado en la SD";
    return true;
}

bool TextEditor::request_exit() noexcept {
    if (!dirty_ || confirming_exit_) return true;
    confirming_exit_ = true;
    message_ = "Esc otra vez para descartar";
    return false;
}

} // namespace basalt
