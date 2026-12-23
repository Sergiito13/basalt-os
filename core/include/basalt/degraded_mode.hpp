#pragma once

#include "basalt/boot_diagnostics.hpp"

namespace basalt {

// A policy for nonessential capabilities, independent of PIN, storage ownership,
// radio operation and UI. Unknown/deferred observations are not failures.
enum class DegradedCause : std::uint8_t { sd = 1, ram = 2, wifi = 4 };
enum class DegradedChange : std::uint8_t { unchanged, entered, recovered };

class DegradedMode {
  public:
    bool active() const noexcept { return flags_ != 0; }
    std::uint8_t mask() const noexcept { return flags_; }
    bool has(DegradedCause cause) const noexcept {
        return (flags_ & static_cast<std::uint8_t>(cause)) != 0;
    }
    bool documents_allowed() const noexcept {
        return !has(DegradedCause::sd) && !has(DegradedCause::ram);
    }
    DegradedChange media(MediaDiagnostic state) noexcept {
        if (state == MediaDiagnostic::ready) return set(DegradedCause::sd, false);
        if (state == MediaDiagnostic::mount_unavailable || state == MediaDiagnostic::metadata_fault)
            return set(DegradedCause::sd, true);
        return DegradedChange::unchanged;
    }
    DegradedChange memory(Bytes largest) noexcept {
        if (!largest) return DegradedChange::unchanged;
        if (*largest <= diagnostic_heap_critical) return set(DegradedCause::ram, true);
        if (*largest >= diagnostic_heap_warn) return set(DegradedCause::ram, false);
        return DegradedChange::unchanged;
    }
    // Called only for an explicitly failed or successful existing provider sample.
    DegradedChange wifi(bool failed) noexcept { return set(DegradedCause::wifi, failed); }

  private:
    DegradedChange set(DegradedCause cause, bool failed) noexcept {
        if (has(cause) == failed) return DegradedChange::unchanged;
        const auto bit = static_cast<std::uint8_t>(cause);
        if (failed) flags_ |= bit;
        else flags_ &= static_cast<std::uint8_t>(~bit);
        return failed ? DegradedChange::entered : DegradedChange::recovered;
    }
    std::uint8_t flags_ = 0;
};

static_assert(sizeof(DegradedMode) == 1);

} // namespace basalt
