#pragma once

#include "basalt/card.hpp"

#include <array>

namespace basalt {

enum class ShellOutput { welcome, cleared, listing, help, commands, unknown, text, error };

class Shell {
  public:
    static constexpr int capacity = 32, history_limit = 8, rows = 6, columns = 34;
    struct Line {
        std::array<char, columns + 1> value{};
        const Card::Entry *entry = nullptr;
    };
    constexpr Shell(Card card = {}) noexcept : card_(card) {}
    const char *input() const noexcept { return input_.data(); }
    const char *submitted() const noexcept { return submitted_.data(); }
    int length() const noexcept { return length_; }
    ShellOutput output() const noexcept { return output_; }
    const auto &lines() const noexcept { return lines_; }
    const Card::Entry &cwd() const noexcept { return cwd_ ? *cwd_ : card_.root(); }

    bool type(char16_t ch) noexcept {
        if (ch < 32 || ch > 126 || length_ == capacity) return false;
        input_[length_++] = static_cast<char>(ch);
        return true;
    }

    bool backspace() noexcept {
        if (!length_) return false;
        input_[--length_] = 0;
        return true;
    }

    void show(ShellOutput output) noexcept {
        submitted_ = {};
        lines_ = {};
        output_ = output;
    }

    void clear() noexcept;
    bool recall(bool older) noexcept;
    enum class Result { unchanged, redraw, exit };
    Result submit() noexcept;

  private:
    void print(std::string_view text) noexcept;
    void execute(std::string_view command) noexcept;
    using Input = std::array<char, capacity + 1>;
    Input input_{}, submitted_{}, draft_{};
    std::array<Input, history_limit> history_{};
    int length_ = 0, count_ = 0, offset_ = 0;
    ShellOutput output_ = ShellOutput::welcome;
    std::array<Line, rows> lines_{};
    Card card_;
    const Card::Entry *cwd_ = nullptr;
};

} // namespace basalt
