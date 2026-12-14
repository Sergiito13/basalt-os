#pragma once

#include "basalt/card.hpp"

namespace basalt {

// Bounded editor model: no allocations and no writes until Save is requested.
class TextEditor {
  public:
    static constexpr int rows = 6, columns = 34, capacity = 512;
    using View = std::array<std::array<char, columns + 1>, rows>;
    explicit constexpr TextEditor(Card card = {}) noexcept : card_(card) {}
    void open(const Card::Path &) noexcept;
    void close() noexcept { *this = TextEditor{card_}; }
    bool insert(char16_t ch) noexcept;
    bool erase() noexcept;
    bool horizontal(bool right) noexcept;
    bool vertical(bool down) noexcept;
    bool save() noexcept;
    bool request_exit() noexcept;
    const View &view() const noexcept { return view_; }
    const char *path() const noexcept { return path_.data(); }
    const char *status() const noexcept { return message_; }
    int cursor_row() const noexcept { return cursor_row_; }
    int cursor_col() const noexcept { return cursor_col_; }
    bool ready() const noexcept { return ready_; }
    bool dirty() const noexcept { return dirty_; }

  private:
    template <class Visit> void layout(Visit visit) const noexcept {
        int row = 0, col = 0;
        for (int i = 0; i <= length_; ++i) {
            if (col == columns && (i == length_ || text_[i] != '\n')) { ++row; col = 0; }
            visit(i, row, col);
            if (i == length_) break;
            if (text_[i] == '\n') { ++row; col = 0; }
            else ++col;
        }
    }
    void refresh() noexcept;
    void changed() noexcept;
    Card card_;
    Card::Path path_{};
    std::array<char, capacity> text_{};
    View view_{};
    int length_ = 0, cursor_ = 0, top_ = 0, cursor_row_ = 0, cursor_col_ = 0;
    bool ready_ = false, dirty_ = false, confirming_exit_ = false, crlf_ = false;
    const char *message_ = "";
};

} // namespace basalt
