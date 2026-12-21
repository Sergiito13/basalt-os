#pragma once

#include "basalt/card.hpp"
#include "basalt/reading_font.hpp"

namespace basalt {

// Read-only byte windows over logical lines. No allocation proportional to the file.
class FileViewer {
  public:
    static constexpr int rows = 9, columns = 36, query_limit = 32;
    explicit FileViewer(Card card) noexcept : card_(card) {}
    static constexpr int page_rows(ReadingFont font) noexcept { return font == ReadingFont::large ? 6 : rows; }
    void open(const Card::Path &, ReadingFont = ReadingFont::compact) noexcept;
    int visible_rows() const noexcept { return page_rows(font_); }
    ReadingFont font() const noexcept { return font_; }
    void close() noexcept;
    bool poll() noexcept;
    bool busy() const noexcept { return task_ != Task::idle; }
    bool move(bool forward, bool page = false) noexcept;
    bool pan(bool right) noexcept;
    bool home() noexcept;
    bool type(char16_t) noexcept;
    bool erase() noexcept;
    bool find() noexcept;
    bool next() noexcept;
    bool cancel_input() noexcept;
    bool searching() const noexcept { return task_ == Task::search; }
    bool cancel_search() noexcept;
    void media_changed() noexcept;

    const char *path() const noexcept { return path_.data(); }
    const char *row(int i) const noexcept { return lines_[i].text.data(); }
    bool clipped(int i) const noexcept { return lines_[i].clipped; }
    bool marked(int i) const noexcept { return has_hit_ && i < count_ && offsets_[i] == hit_line_; }
    const char *query() const noexcept { return input_.data(); }
    const char *status() const noexcept { return status_; }
    bool finding() const noexcept { return finding_; }
    std::uint64_t offset() const noexcept { return top_; }
    std::uint64_t size() const noexcept { return size_; }
    Card::Error error() const noexcept { return error_; }

  private:
    enum class Task { idle, page, previous, search };
    struct Line { std::array<char, columns + 1> text{}; bool clipped = false; };
    void load(std::uint64_t) noexcept;
    void previous(std::uint64_t exclusive, unsigned count) noexcept;
    void start_search(std::uint64_t at, std::uint64_t line) noexcept;
    void finish_row() noexcept;
    bool read(std::uint64_t at, char *out, std::size_t n, std::size_t &got) noexcept;
    void fail(Card::Error) noexcept;

    Card card_;
    Card::Path path_{};
    std::array<Line, rows> lines_{};
    std::array<std::uint64_t, rows> offsets_{};
    std::array<char, query_limit + 1> input_{}, pattern_{};
    std::array<std::uint8_t, query_limit> prefix_{};
    std::uint64_t size_ = 0, top_ = 0, cursor_ = 0, next_page_ = 0, column_ = 0, longest_ = 0;
    std::uint64_t line_start_ = 0, line_bytes_ = 0, hit_at_ = 0, hit_line_ = 0;
    std::uint8_t count_ = 0, used_ = 0, backwards_ = 0, matched_ = 0, pattern_size_ = 0, input_size_ = 0;
    bool finding_ = false, has_hit_ = false;
    ReadingFont font_ = ReadingFont::compact;
    Task task_ = Task::idle;
    Card::Error error_ = Card::Error::none;
    const char *status_ = "";
};

} // namespace basalt
