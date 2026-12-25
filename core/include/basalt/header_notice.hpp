#pragma once

#include <cstdint>

namespace basalt {

// A notice is a semantic event, not a string owned by the caller. The UI owns
// labels and colors; apps can publish events without depending on the renderer.
enum class HeaderNotice : std::uint8_t { none, settings_saved, saver_enabled, saver_disabled, sessions_busy,
    degraded_sd, degraded_ram, degraded_wifi, degraded_multiple, safe_boot, power_low, power_save_failed, count };

class HeaderNotices {
  public:
    static constexpr std::uint64_t duration_ms = 2000;
    void post(HeaderNotice notice, std::uint64_t now) noexcept {
        if (notice == HeaderNotice::none || notice >= HeaderNotice::degraded_sd) return;
        notice_ = notice; // Latest event wins; no backlog or heap allocation.
        shown_at_ = now;
    }
    bool pending() const noexcept { return notice_ != HeaderNotice::none; }
    void expire(std::uint64_t now) noexcept { if (active(now) == HeaderNotice::none) clear(); }
    void clear() noexcept { notice_ = HeaderNotice::none; }
    HeaderNotice active(std::uint64_t now) const noexcept {
        return now >= shown_at_ && now - shown_at_ < duration_ms ? notice_ : HeaderNotice::none;
    }

  private:
    std::uint64_t shown_at_ = 0;
    HeaderNotice notice_ = HeaderNotice::none;
};

} // namespace basalt
