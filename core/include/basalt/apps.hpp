#pragma once

#include "basalt/ipv4_subnet.hpp"
#include "basalt/app_requirements.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace basalt {

// These numeric IDs are part of the persisted favorites mask. Do not renumber.
enum class AppId : std::uint8_t { calculator = 0, stopwatch = 1, converter = 2, monitor = 3, network = 4, subnet = 5 };
enum class AppOrder : std::uint8_t { original, alphabetical, favorites, count };
using AppFavorites = std::uint16_t;
constexpr AppFavorites app_bit(AppId id) noexcept {
    return static_cast<AppFavorites>(1u << static_cast<unsigned>(id));
}

struct InstalledApp {
    AppId id;
    const char *name;
    const char *category;
    AppRequirement requirement = AppRequirement::none;
    // Shared fixed session buffers: zero additional heap reserve on launch.
    AppMemoryBudget memory = fixed_app_memory;
};

// Built-ins are installed with the firmware. No executable files are loaded.
inline constexpr std::array<InstalledApp, 6> installed_apps{{
    {AppId::calculator, "Calculadora", "UTILIDAD", AppRequirement::none},
    {AppId::stopwatch, "Cronometro", "TIEMPO", AppRequirement::clock},
    {AppId::converter, "Conversor", "UNIDADES", AppRequirement::none},
    {AppId::monitor, "Monitor", "SISTEMA", AppRequirement::none},
    {AppId::network, "Red", "RED", AppRequirement::optional_wifi},
    {AppId::subnet, "Subredes", "RED", AppRequirement::none},
}};

inline constexpr AppFavorites app_favorites_mask = [] {
    unsigned mask = 0;
    for (const auto &app : installed_apps) mask |= app_bit(app.id);
    return static_cast<AppFavorites>(mask);
}();
static_assert(installed_apps.size() <= 16);
static_assert([] {
    unsigned seen = 0;
    for (const auto &app : installed_apps) {
        if (static_cast<unsigned>(app.id) >= 16 || (seen & app_bit(app.id))) return false;
        seen |= app_bit(app.id);
    }
    return true;
}(), "Favorite IDs must be unique mask bits");

class Apps {
public:
    static constexpr int columns = 2, visible_rows = 2;
    static constexpr int count = static_cast<int>(installed_apps.size());
    static constexpr int rows = (count + columns - 1) / columns;
    static constexpr int capacity = 32;

    int selection() const noexcept { return selection_; }
    int first_row() const noexcept { return first_row_; }
    const InstalledApp &at(int index) const noexcept {
        return installed_apps[order_[static_cast<std::size_t>(index)]];
    }
    AppId selected() const noexcept { return at(selection_).id; }
    bool favorite(AppId app) const noexcept { return (favorites_ & app_bit(app)) != 0; }
    void configure(AppOrder order, AppFavorites favorites, bool keep_selection = false) noexcept;
    bool favorite_save_failed() const noexcept { return favorite_save_failed_; }
    void favorite_save_failed(bool failed) noexcept { favorite_save_failed_ = failed; }
    void reset() noexcept { *this = Apps{}; }
    bool move(int dx, int dy) noexcept;
    void open() noexcept;
    void clear_session() noexcept;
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
    std::array<std::uint8_t, installed_apps.size()> order_ = [] {
        std::array<std::uint8_t, installed_apps.size()> result{};
        for (std::size_t i = 0; i < result.size(); ++i) result[i] = static_cast<std::uint8_t>(i);
        return result;
    }();
    AppFavorites favorites_ = 0;
    bool favorite_save_failed_ = false;
    std::array<char, capacity + 1> text_{};
    std::array<char, 35> result_{};
    std::optional<IPv4Subnet> subnet_;
    bool error_ = false, running_ = false, to_fahrenheit_ = true;
    std::uint64_t started_ = 0, accumulated_ = 0, seconds_ = 0;
};

} // namespace basalt
