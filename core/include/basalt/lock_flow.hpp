#pragma once

#include "basalt/shell.hpp"

#include <array>
#include <cstddef>
#include <string_view>

namespace basalt {

class LockInput {
  public:
    static constexpr std::size_t capacity = 19;

    LockInput() = default;
    LockInput(const LockInput &) = delete;
    LockInput &operator=(const LockInput &) = delete;
    ~LockInput() { clear(); }

    bool append(char16_t character) noexcept;
    bool backspace() noexcept;
    void clear() noexcept;
    std::u16string_view value() const noexcept { return {data_.data(), length_}; }

  private:
    std::array<char16_t, capacity> data_{};
    std::size_t length_ = 0;
    char16_t pending_high_surrogate_ = 0;
};

enum class LockScreen { lock, menu, unavailable, terminal };
enum class LockKey { backspace, enter, escape, left, right, up, down, help, commands, clear, tab };

class LockFlow {
  public:
    using Verify = bool (*)(const void *, std::u16string_view) noexcept;

    LockFlow(Verify verify, const void *credential, Card card = {}) noexcept
        : verify_(verify), credential_(credential), shell_(card) {}

    bool type(char16_t character) noexcept;
    bool press(LockKey key) noexcept;

    LockScreen screen() const noexcept { return screen_; }
    int selection() const noexcept { return selection_; }
    int password_length() const noexcept { return static_cast<int>(input_.value().size()); }
    bool invalid() const noexcept { return invalid_; }
    const Shell &shell() const noexcept { return shell_; }

  private:
    Verify verify_;
    const void *credential_;
    LockInput input_;
    Shell shell_;
    LockScreen screen_ = LockScreen::lock;
    int selection_ = 0;
    bool invalid_ = false;
};

} // namespace basalt
