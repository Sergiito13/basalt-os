#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace basalt {

struct ResourceSample {
    enum class State { unknown, no, yes };
    std::optional<std::uint64_t> memory_total{}, memory_free{}, heap_min_free{}, stack_min_free{},
                                 uptime_ms{}, sd_free{};
    std::optional<int> battery_mv{}, battery_percent{}, temperature_tenths{};
    State sd_mounted = State::unknown, charging = State::unknown,
          display = State::unknown, keyboard = State::unknown;
    std::string_view firmware{};
};

class ResourceMonitor {
  public:
    enum class Source { unknown, windows, cardputer };
    using Probe = void (*)(void *, ResourceSample &) noexcept;
    using Mask = std::uint8_t;
    static constexpr int rows = 7, pages = 2, value_columns = 23;
    static constexpr std::uint32_t interval_ms = 2000;
    using Value = std::array<char, value_columns + 1>;

    void open(Source) noexcept;
    void close() noexcept { active_ = sampled_ = false; }
    bool due(std::uint32_t now) const noexcept {
        return active_ && (!sampled_ || now - last_ >= interval_ms);
    }
    Mask update(std::uint32_t now, const ResourceSample &) noexcept;
    bool select(bool next) noexcept;
    bool active() const noexcept { return active_; }
    int page() const noexcept { return page_; }
    const char* title() const noexcept;
    const char* label(int row) const noexcept;
    const char* value(int row) const noexcept { return lines_[page_][row].data(); }

  private:
    std::array<std::array<Value, rows>, pages> lines_{};
    std::uint32_t last_ = 0;
    int page_ = 0;
    Source source_ = Source::unknown;
    bool active_ = false, sampled_ = false;
};

} // namespace basalt
