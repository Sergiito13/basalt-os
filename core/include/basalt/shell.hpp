#pragma once

#include <array>
#include <string_view>

namespace basalt {

enum class ShellOutput { welcome, cleared, listing, help, commands, unknown };

class Shell {
  public:
    static constexpr int capacity = 32;
    const char *input() const noexcept { return input_.data(); }
    const char *submitted() const noexcept { return submitted_.data(); }
    int length() const noexcept { return length_; }
    ShellOutput output() const noexcept { return output_; }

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
        output_ = output;
    }

    void clear() noexcept {
        *this = Shell{};
        output_ = ShellOutput::cleared;
    }

    enum class Result { unchanged, redraw, exit };
    Result submit() noexcept {
        std::string_view command(input(), length_);
        while (!command.empty() && command.front() == ' ') command.remove_prefix(1);
        while (!command.empty() && command.back() == ' ') command.remove_suffix(1);
        if (!length_) return Result::unchanged;
        if (command == "exit") return Result::exit;
        if (command == "clear") {
            clear();
        } else {
            if (!command.empty()) {
                submitted_ = input_;
                output_ = command == "help" ? ShellOutput::help
                        : command == "ls" ? ShellOutput::listing : ShellOutput::unknown;
            }
            input_ = {};
            length_ = 0;
        }
        return Result::redraw;
    }

  private:
    std::array<char, capacity + 1> input_{}, submitted_{};
    int length_ = 0;
    ShellOutput output_ = ShellOutput::welcome;
};

} // namespace basalt
