#pragma once

#include "basalt/boot_diagnostics.hpp"

namespace basalt {

// Planning thresholds, not measurements or heap reservations. All built-in
// tools use preallocated/shared owners; opening documents can involve provider
// work, for which a conservative contiguous headroom is requested.
struct AppMemoryBudget {
    std::uint32_t additional_headroom_bytes = 0;
};
inline constexpr AppMemoryBudget fixed_app_memory{};
inline constexpr AppMemoryBudget document_app_memory{24 * 1024};
inline constexpr std::uint32_t admission_recovery_bytes = 32 * 1024;

enum class AppMemoryState : std::uint8_t { unknown, available, limited, unknown_limited };

class AppMemoryAdmission {
  public:
    AppMemoryState state() const noexcept { return state_; }
    bool observe(Bytes largest) noexcept {
        const auto previous = state_;
        if (!largest) state_ = limited() ? AppMemoryState::unknown_limited : AppMemoryState::unknown;
        else if (*largest < document_app_memory.additional_headroom_bytes)
            state_ = AppMemoryState::limited;
        else if (limited() && *largest < admission_recovery_bytes)
            state_ = AppMemoryState::limited;
        else state_ = AppMemoryState::available;
        return previous != state_;
    }
    bool allows(AppMemoryBudget budget) const noexcept {
        return !budget.additional_headroom_bytes || !limited();
    }
  private:
    bool limited() const noexcept {
        return state_ == AppMemoryState::limited || state_ == AppMemoryState::unknown_limited;
    }
    AppMemoryState state_ = AppMemoryState::unknown;
};

} // namespace basalt
