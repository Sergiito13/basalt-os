#pragma once

#include <cstdint>
#include <optional>

namespace basalt {

// Diagnostic results are observations, not promises of future allocations or hardware health.
enum class CheckState : std::uint8_t { unknown, ok, warning, failed, deferred, simulated };
using Bytes = std::optional<std::uint64_t>;

inline constexpr std::uint64_t diagnostic_heap_warn = 32 * 1024;
inline constexpr std::uint64_t diagnostic_heap_critical = 16 * 1024;
inline constexpr std::uint64_t diagnostic_stack_warn = 2 * 1024;
inline constexpr std::uint64_t diagnostic_stack_critical = 1024;

constexpr CheckState margin_status(Bytes bytes, std::uint64_t warn, std::uint64_t critical) noexcept {
    return !bytes ? CheckState::unknown : *bytes <= critical ? CheckState::failed :
        *bytes <= warn ? CheckState::warning : CheckState::ok;
}

struct MemoryObservation {
    Bytes total, free, largest, minimum, stack;
};

constexpr CheckState memory_status(const MemoryObservation &m) noexcept {
    if (!m.total || !*m.total || !m.free || !m.largest || !m.minimum ||
        *m.free > *m.total || *m.largest > *m.free || *m.minimum > *m.free)
        return CheckState::unknown;
    const auto heap = margin_status(m.largest, diagnostic_heap_warn, diagnostic_heap_critical);
    const auto low = margin_status(m.minimum, diagnostic_heap_warn, diagnostic_heap_critical);
    const auto stack = margin_status(m.stack, diagnostic_stack_warn, diagnostic_stack_critical);
    if (heap == CheckState::failed || low == CheckState::failed || stack == CheckState::failed)
        return CheckState::failed;
    if (heap == CheckState::warning || low == CheckState::warning || stack == CheckState::warning)
        return CheckState::warning;
    return stack == CheckState::unknown ? CheckState::unknown : CheckState::ok;
}

struct BootDiagnostics {
    CheckState memory = CheckState::unknown;
    void record_memory(const MemoryObservation &sample) noexcept {
        memory = memory_status(sample);
    }
};
} // namespace basalt
