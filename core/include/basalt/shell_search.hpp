#pragma once

#include "basalt/card.hpp"

namespace basalt {

// Searches advance in bounded work units only when the user requests a page.
class ShellSearch {
  public:
    static constexpr int rows = 5, columns = 34, pattern_limit = 48;
    static constexpr unsigned text_line_limit = 24;
    enum class TextTool { head, tail, count_newlines };
    using Page = std::array<std::array<char, columns + 1>, rows>;
    bool active() const noexcept { return mode_ != Mode::none; }
    bool matched() const noexcept { return matched_; }
    void cancel() noexcept { mode_ = Mode::none; }
    Card::Error begin(const Card &, const Card::Path &cwd, bool content,
                      std::string_view needle, std::string_view path, bool ignore_case = false) noexcept;
    Card::Error begin_text(const Card &, const Card::Path &, TextTool,
                           std::string_view path, unsigned limit = 0) noexcept;
    bool tail_limited() const noexcept { return tail_limited_; }
    bool counting() const noexcept { return mode_ == Mode::count_lines; }
    bool text_preview() const noexcept { return mode_ == Mode::text_preview; }
    Card::Error advance(const Card &, Page &) noexcept;

  private:
    void reset() noexcept;
    enum class Mode { none, names, contents, text_preview, count_lines };
    Card::Error find(const Card &, Page &) noexcept;
    Card::Error scan_text(const Card &, Page &) noexcept;
    static constexpr std::size_t depth_limit = (Card::path_limit - 1) / 2 + 1;
    Card::Path path_{};
    std::array<std::size_t, depth_limit> cursors_{};
    std::array<char, pattern_limit + 1> pattern_{};
    std::array<std::uint8_t, pattern_limit> prefix_{};
    std::array<char, columns + 1> current_line_{};
    Mode mode_ = Mode::none;
    std::uint8_t pattern_size_ = 0, depth_ = 0, prefix_match_ = 0, preview_size_ = 0;
    std::uint64_t offset_ = 0, size_ = 0, line_no_ = 1;
    unsigned remaining_lines_ = 0;
    bool matched_ = false, line_hit_ = false, line_open_ = false;
    bool ignore_case_ = false, tail_limited_ = false, line_clipped_ = false;
};

} // namespace basalt
