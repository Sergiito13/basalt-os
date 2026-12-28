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

inline constexpr std::uint64_t diagnostic_flash_reserve = 32768;

struct FlashObservation {
    Bytes partition, image;
    bool read_failed = false;
};

enum class ConfigurationIntegrity : std::uint8_t { unknown, defaults, legacy, crc_valid, invalid, unreadable, recovered };

constexpr CheckState configuration_status(ConfigurationIntegrity value) noexcept {
    switch (value) {
    case ConfigurationIntegrity::unknown: return CheckState::unknown;
    case ConfigurationIntegrity::crc_valid: return CheckState::ok;
    case ConfigurationIntegrity::defaults: return CheckState::deferred;
    case ConfigurationIntegrity::legacy:
    case ConfigurationIntegrity::recovered: return CheckState::warning;
    case ConfigurationIntegrity::invalid:
    case ConfigurationIntegrity::unreadable: return CheckState::failed;
    }
    return CheckState::unknown;
}

enum class MediaDiagnostic : std::uint8_t { deferred, mount_unavailable, metadata_pending, ready, metadata_fault, simulated, ejected };
constexpr CheckState media_status(MediaDiagnostic value) noexcept {
    switch (value) {
    case MediaDiagnostic::deferred:
    case MediaDiagnostic::ejected:
    case MediaDiagnostic::metadata_pending: return CheckState::deferred;
    case MediaDiagnostic::mount_unavailable: return CheckState::warning;
    case MediaDiagnostic::ready: return CheckState::ok;
    case MediaDiagnostic::metadata_fault: return CheckState::failed;
    case MediaDiagnostic::simulated: return CheckState::simulated;
    }
    return CheckState::unknown;
}

// Compact copied observation for the monitor; no borrowed pointers or extra I/O.
struct DiagnosticSummary {
    std::uint32_t flash_kib = 0;
    bool flash_known = false;
    CheckState memory = CheckState::unknown, flash = CheckState::unknown,
        display = CheckState::unknown, keyboard = CheckState::unknown, nvs = CheckState::unknown;
    ConfigurationIntegrity configuration = ConfigurationIntegrity::unknown;
    MediaDiagnostic storage = MediaDiagnostic::deferred;
    constexpr bool operator==(const DiagnosticSummary &other) const noexcept {
        return flash_kib == other.flash_kib && flash_known == other.flash_known &&
            memory == other.memory && flash == other.flash && display == other.display &&
            keyboard == other.keyboard && nvs == other.nvs &&
            configuration == other.configuration && storage == other.storage;
    }
    constexpr bool operator!=(const DiagnosticSummary &other) const noexcept { return !(*this == other); }
};

struct BootDiagnostics {
    MediaDiagnostic storage = MediaDiagnostic::deferred;
    CheckState display = CheckState::unknown;
    CheckState keyboard = CheckState::unknown;
    CheckState nvs = CheckState::unknown;
    CheckState access = CheckState::deferred;
    // A successful LCD init alone is not evidence that a transfer succeeded.
    void display_opened(bool ok) noexcept { display = ok ? CheckState::deferred : CheckState::failed; }
    void display_transferred(bool ok) noexcept { display = ok ? CheckState::ok : CheckState::failed; }
    void keyboard_started(bool ok) noexcept { keyboard = ok ? CheckState::ok : CheckState::failed; }

    ConfigurationIntegrity configuration = ConfigurationIntegrity::unknown;
    CheckState flash = CheckState::unknown;
    Bytes flash_reserve{};
    void record_flash(const FlashObservation &sample) noexcept {
        flash_reserve.reset();
        if (sample.read_failed) { flash = CheckState::failed; return; }
        if (!sample.partition || !sample.image) { flash = CheckState::unknown; return; }
        if (!*sample.partition || !*sample.image || *sample.image > *sample.partition) {
            flash = CheckState::failed;
            return;
        }
        flash_reserve = *sample.partition - *sample.image;
        flash = *flash_reserve == 0 ? CheckState::failed :
            *flash_reserve < diagnostic_flash_reserve ? CheckState::warning : CheckState::ok;
    }
    CheckState memory = CheckState::unknown;
    void record_memory(const MemoryObservation &sample) noexcept {
        memory = memory_status(sample);
    }
    DiagnosticSummary summary() const noexcept {
        const bool known = flash_reserve && *flash_reserve / 1024 <= UINT32_MAX;
        return {known ? static_cast<std::uint32_t>(*flash_reserve / 1024) : 0u, known,
                memory, flash, display, keyboard, nvs, configuration, storage};
    }
};
} // namespace basalt
