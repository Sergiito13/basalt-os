#pragma once

#include "basalt/boot_diagnostics.hpp"
#include "basalt/hardware_capabilities.hpp"
#include "basalt/event_log.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace basalt {

struct ResourceSample {
    enum class State { unknown, no, yes };
    std::optional<std::uint64_t> memory_total{}, memory_free{}, heap_min_free{}, largest_free_block{}, stack_min_free{},
                                 uptime_ms{}, sd_free{}, sd_total{};
    std::optional<int> battery_mv{}, battery_percent{}, temperature_tenths{};
    State sd_mounted = State::unknown, charging = State::unknown,
          display = State::unknown, keyboard = State::unknown;
    std::string_view firmware{};
    std::optional<DiagnosticSummary> diagnostics{};
};

enum class HardwareStep : std::uint8_t { off, overview, red, green, blue, white, black, keys, results };
enum class ManualResult : std::uint8_t { pending, passed, failed, unavailable };

class ResourceMonitor {
  public:
    enum class Source : std::uint8_t { unknown, windows, cardputer };
    using Probe = void (*)(void *, ResourceSample &) noexcept;
    using Mask = std::uint8_t;
    static constexpr int rows = 7, pages = 4, margin_rows = 4, value_columns = 23;
    // Conservative diagnostic review thresholds, not allocation guarantees.
    static constexpr std::uint64_t heap_warn = diagnostic_heap_warn, heap_critical = diagnostic_heap_critical;
    static constexpr std::uint64_t stack_warn = diagnostic_stack_warn, stack_critical = diagnostic_stack_critical;
    static constexpr std::uint32_t interval_ms = 2000;
    using Value = std::array<char, value_columns + 1>;
    static void format_bytes(Value &, std::optional<std::uint64_t>) noexcept;

    void open(Source, const EventLog *log = nullptr) noexcept;
    void close() noexcept { active_ = sampled_ = capabilities_open_ = false; close_report(); cancel_hardware(); }
    bool due(std::uint32_t now) const noexcept {
        return active_ && !report_open() && (!sampled_ || now - last_ >= interval_ms);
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

    // Report borrows only cached, allowlisted numeric and typed observations.
    // No provider calls, allocation, transport or persistent write.
    static constexpr int report_rows = 28, report_columns = 37;
    static constexpr int report_pages = (report_rows + rows - 1) / rows;
    static constexpr std::size_t report_capacity = report_rows * (report_columns + 1) + 1;
    using ReportLine = std::array<char, report_columns + 1>;
    bool open_report(bool simulated) noexcept;
    bool close_report() noexcept;
    bool select_report(bool next) noexcept;
    bool report_open() const noexcept { return report_page_ >= 0; }
    int report_page() const noexcept { return report_page_; }
    void report_line(int index, const HardwareCapabilities *, ReportLine &) const noexcept;
    // All-or-nothing explicit copy into caller-owned RAM, with final NUL.
    bool copy_report(char *out, std::size_t capacity, const HardwareCapabilities *) const noexcept;
    bool open_capabilities() noexcept {
        if (!active_ || report_open() || page_ != 3 || capabilities_open_ || hardware_step_ != HardwareStep::off) return false;
        capabilities_open_ = true;
        return true;
    }
    bool close_capabilities() noexcept { if (!capabilities_open_) return false; capabilities_open_ = false; return true; }
    bool capabilities_open() const noexcept { return capabilities_open_; }
    bool start_hardware() noexcept;
    bool cancel_hardware() noexcept;
    bool confirm_hardware(ManualResult result) noexcept;
    bool hardware_key(std::uint8_t bit) noexcept;
    HardwareStep hardware_step() const noexcept { return hardware_step_; }
    ManualResult pixel_result() const noexcept { return pixel_result_; }
    ManualResult key_result() const noexcept { return key_result_; }
    std::uint8_t hardware_keys() const noexcept { return hardware_keys_; }
    const char* hardware_value(int row) const noexcept;
    const char* hardware_result(ManualResult result) const noexcept;
    bool hardware_simulated() const noexcept { return source_ == Source::windows; }
    Source source() const noexcept { return source_; }

  private:
    std::array<std::array<Value, rows>, 2> lines_{};
    std::optional<DiagnosticSummary> diagnostics_{};
    std::array<Value, margin_rows> margins_{};
    const EventLog *events_ = nullptr;
    std::uint32_t event_revision_ = 0;
    std::uint32_t last_ = 0;
    int page_ = 0;
    Source source_ = Source::unknown;
    bool active_ = false, sampled_ = false, capabilities_open_ = false;
    HardwareStep hardware_step_ = HardwareStep::off;
    ManualResult pixel_result_ = ManualResult::pending, key_result_ = ManualResult::pending;
    std::uint8_t hardware_keys_ = 0, report_evidence_ = 0;
    std::int8_t report_page_ = -1;
    bool report_simulated_ = false;
};

} // namespace basalt
