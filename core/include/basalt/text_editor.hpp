#pragma once

#include "basalt/card.hpp"

namespace basalt {

// Bounded UTF-8 editor. Cursor and edits are code-point based, not grapheme clusters.
class TextEditor {
  public:
    static constexpr int rows = 7, columns = 33, capacity = Card::editor_limit;
    static constexpr int clip_limit = 96, history_limit = 6, match_limit = 24, query_limit = 32;
    enum class Mode { edit, help, find, replace_find, replace_text, replace_choice, confirm_all,
                      go_to, confirm_save, confirm_exit };
    enum class Format { text, log, json, ini, csv, markdown };
    enum class Ink { text, comment, string, number, keyword, delimiter };
    struct Cell { char32_t ch = 0; Ink ink = Ink::text; bool selected = false; };
    using Cells = std::array<Cell, columns>;

    explicit constexpr TextEditor(Card card = {}) noexcept : card_(card) {}
    ~TextEditor();
    void open(const Card::Path &) noexcept;
    void close() noexcept;
    bool insert(char16_t ch) noexcept;
    bool erase(bool forward = false) noexcept;
    bool horizontal(bool right, bool extend = false) noexcept;
    bool vertical(bool down, bool extend = false, int lines = 1) noexcept;
    bool boundary(bool end, bool extend = false) noexcept;
    bool select() noexcept;
    bool copy(bool cut = false) noexcept;
    bool paste() noexcept;
    bool undo(bool redo = false) noexcept;
    bool dialog(Mode mode) noexcept;
    bool find_next() noexcept;
    bool enter() noexcept;
    bool save() noexcept;
    bool request_exit() noexcept;
    void cells(int row, Cells &) const noexcept;
    const char *path() const noexcept { return path_.data(); }
    const char *status() const noexcept { return message_; }
    const char *input() const noexcept { return query_.data(); }
    const char *pattern() const noexcept { return pattern_.data(); }
    std::string_view content() const noexcept { return {text_.data(), static_cast<std::size_t>(length_)}; }
    int cursor_row() const noexcept { return line_ - top_; }
    int cursor_col() const noexcept { return column_ - left_; }
    int line() const noexcept { return line_ + 1; }
    int column() const noexcept { return column_ + 1; }
    int first_line() const noexcept { return top_ + 1; }
    int first_column() const noexcept { return left_ + 1; }
    int line_count() const noexcept { return line_count_; }
    unsigned match_count() const noexcept { return match_count_; }
    Mode mode() const noexcept { return mode_; }
    Format format() const noexcept { return format_; }
    bool ready() const noexcept { return ready_; }
    void detach_storage() noexcept;
    bool copy_only() const noexcept { return card_.safe_write_supported(); }
    bool may_authorize_copy() const noexcept { return ready_ && dirty() && !storage_detached_ && copy_only(); }
    void cancel_save_confirmation() noexcept;
    bool writable() const noexcept { return !storage_detached_ && (copy_only() ? card_.safe_write_armed(Card::WriteScope::edit) : card_.writable_editor()); }
    bool dirty() const noexcept { return revision_ != saved_; }

  private:
    using Sites = std::array<std::uint16_t, match_limit>;
    struct Patch {
        Sites positions{};
        std::array<char, clip_limit> removed{}, added{};
        int before = 0, after = 0;
        std::uint32_t prev = 0, next = 0;
        std::uint8_t count = 0, old_size = 0, new_size = 0;
    };
    void refresh() noexcept;
    void move_to(int at, bool extend, bool sticky = false) noexcept;
    void change_bytes(int site, int remove, std::string_view added) noexcept;
    bool apply(const Sites &, unsigned count, int remove, std::string_view added) noexcept;
    bool edit(std::string_view added, bool erase_forward = false, bool erase_backward = false) noexcept;
    bool locate_next() noexcept;
    bool replace(bool global) noexcept;
    void reset_query() noexcept;
    bool write() noexcept;
    bool text_input() const noexcept;
    static bool continuation(char c) noexcept { return (static_cast<unsigned char>(c) & 0xc0) == 0x80; }
    int previous(int at) const noexcept;
    int next(int at) const noexcept;
    int line_start(int at) const noexcept;
    int line_end(int at) const noexcept;
    int at_column(int start, int want) const noexcept;
    Card card_;
    bool storage_detached_ = false;
    Card::Path path_{};
    std::array<char, capacity> text_{};
    std::array<Patch, history_limit> history_{};
    std::array<char, clip_limit> clipboard_{};
    std::array<char, query_limit + 1> query_{}, pattern_{}, replacement_{};
    std::array<std::uint16_t, rows> view_start_{};
    int length_ = 0, cursor_ = 0, anchor_ = -1, clip_size_ = 0;
    int top_ = 0, left_ = 0, line_ = 0, column_ = 0, wanted_ = -1, line_count_ = 1;
    unsigned match_count_ = 0, used_ = 0, applied_ = 0;
    std::uint32_t sequence_ = 0, revision_ = 0, saved_ = 0;
    int query_len_ = 0;
    char16_t surrogate_ = 0;
    Mode mode_ = Mode::edit;
    Format format_ = Format::text;
    bool ready_ = false, crlf_ = false, bom_ = false, mark_ = false;
    const char *message_ = "";
};

} // namespace basalt
