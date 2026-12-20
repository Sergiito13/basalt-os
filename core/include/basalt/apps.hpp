#pragma once

#include "basalt/ipv4_subnet.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace basalt {

enum class AppId { calculator, stopwatch, converter, monitor, network, subnet };

struct InstalledApp {
    AppId id;
    const char *name;
    const char *category;
};

// Built-ins are installed with the firmware. No executable files are loaded.
inline constexpr std::array<InstalledApp, 6> installed_apps{{
    {AppId::calculator, "Calculadora", "UTILIDAD"},
    {AppId::stopwatch, "Cronometro", "TIEMPO"},
    {AppId::converter, "Conversor", "UNIDADES"},
    {AppId::monitor, "Caldera", "SISTEMA"},
    {AppId::network, "Red", "RED"},
    {AppId::subnet, "Subredes", "RED"},
}};

class Apps {
public:
    static constexpr int columns = 2, visible_rows = 2;
    static constexpr int count = static_cast<int>(installed_apps.size());
    static constexpr int rows = (count + columns - 1) / columns;
    static constexpr int capacity = 32;

    int selection() const noexcept { return selection_; }
    int first_row() const noexcept { return first_row_; }
    AppId selected() const noexcept { return installed_apps[static_cast<std::size_t>(selection_)].id; }
    void reset() noexcept { *this = Apps{}; }
    bool move(int dx, int dy) noexcept;
    void open() noexcept;
    bool type(char16_t ch) noexcept;
    bool erase() noexcept;
    bool activate(std::uint64_t now) noexcept;
    bool secondary() noexcept;
    bool poll(std::uint64_t now) noexcept;
    const char *input() const noexcept { return text_.data(); }
    const char *result() const noexcept { return result_.data(); }
    const std::optional<IPv4Subnet> &subnet() const noexcept { return subnet_; }
    bool result_error() const noexcept { return error_; }
    bool running() const noexcept { return running_; }
    bool to_fahrenheit() const noexcept { return to_fahrenheit_; }
    std::uint64_t seconds() const noexcept { return seconds_; }

private:
    int selection_ = 0, first_row_ = 0, length_ = 0;
    std::array<char, capacity + 1> text_{};
    std::array<char, 35> result_{};
    std::optional<IPv4Subnet> subnet_;
    bool error_ = false, running_ = false, to_fahrenheit_ = true;
    std::uint64_t started_ = 0, accumulated_ = 0, seconds_ = 0;
};

} // namespace basalt
