#pragma once

#include "basalt/card.hpp"

namespace basalt {

// Read-only view shared by the launcher's Archivos entry and the shell.
class FileBrowser {
  public:
    bool available() const noexcept { return card_.mounted(); }
    static constexpr int rows = 6;
    struct Line { std::array<char, Card::name_limit + 1> name{}; bool directory = false; };
    explicit constexpr FileBrowser(Card card = {}) noexcept : card_(card) {}
    void open() noexcept;
    void close() noexcept { *this = FileBrowser{card_}; }
    bool move(bool down) noexcept;
    bool enter() noexcept;
    bool back() noexcept;
    const auto &lines() const noexcept { return lines_; }
    const auto &preview() const noexcept { return preview_; }
    const char *path() const noexcept { return path_.data(); }
    const char *selected_name() const noexcept { return count_ ? lines_[selected_].name.data() : ""; }
    int selected() const noexcept { return selected_; }
    bool reading() const noexcept { return reading_; }
    bool empty() const noexcept { return count_ == 0; }
    Card::Error error() const noexcept { return error_; }

  private:
    void load() noexcept;
    Card card_;
    Card::Path path_{'/', 's', 'd'};
    std::array<Line, rows> lines_{};
    std::array<std::array<char, 35>, 4> preview_{};
    std::size_t offset_ = 0;
    int count_ = 0, selected_ = 0;
    Card::Error error_ = Card::Error::none;
    bool extra_ = false, reading_ = false;
};

} // namespace basalt
