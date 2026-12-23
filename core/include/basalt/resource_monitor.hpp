#pragma once

#include "basalt/boot_diagnostics.hpp"
#include "basalt/event_log.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace basalt {

struct ResourceSample {
    enum class State { unknown, no, yes };
    std::optional<std::uint64_t> memory_total{}, memory_free{}, heap_min_free{}, largest_free_block{}, stack_min_free{},
                                 uptime_ms{}, sd_free{};
    std::optional<int> battery_mv{}, battery_percent{}, temperature_tenths{};
    State sd_mounted = State::unknown, charging = State::unknown,
          display = State::unknown, keyboard = State::unknown;
    std::string_view firmware{};
    std::optional<DiagnosticSummary> diagnostics{};
};

class ResourceMonitor {
  public:
    enum class Source { unknown, windows, cardputer };
    using Probe = void (*)(void *, ResourceSample &) noexcept;
    using Mask = std::uint8_t;
    static constexpr int rows = 7, pages = 4, margin_rows = 4, value_columns = 23;
    // Conservative diagnostic review thresholds, not allocation guarantees.
    static constexpr std::uint64_t heap_warn = diagnostic_heap_warn, heap_critical = diagnostic_heap_critical;
    static constexpr std::uint64_t stack_warn = diagnostic_stack_warn, stack_critical = diagnostic_stack_critical;
    static constexpr std::uint32_t interval_ms = 2000;
    using Value = std::array<char, value_columns + 1>;

    void open(Source, const EventLog *log = nullptr) noexcept;
    void close() noexcept { active_ = sampled_ = false; }
    bool due(std::uint32_t now) const noexcept {
        return active_ && (!sampled_ || now - last_ >= interval_ms);
    }
    Mask update(std::uint32_t now, const ResourceSample &) noexcept;
    bool select(bool next) noexcept;
    bool active() const noexcept { return active_; }
    int page() const noexcept { return page_; }
    int page_count() const noexcept { return pages + (events_ ? 1 : 0); }
    const EventLog *events() const noexcept { return events_; }
    const char* title() const noexcept;
    const char* label(int row) const noexcept;
    int row_count() const noexcept { return page_ == 2 ? margin_rows : rows; }
    const char* value(int row) const noexcept;
    const std::optional<DiagnosticSummary> &diagnostics() const noexcept { return diagnostics_; }
    CheckState diagnostic_state(int row) const noexcept;

  private:
    std::array<std::array<Value, rows>, 2> lines_{};
    std::optional<DiagnosticSummary> diagnostics_{};
    std::array<Value, margin_rows> margins_{};
    const EventLog *events_ = nullptr;
    std::uint32_t event_revision_ = 0;
    std::uint32_t last_ = 0;
    int page_ = 0;
    Source source_ = Source::unknown;
    bool active_ = false, sampled_ = false;
};

} // namespace basalt
