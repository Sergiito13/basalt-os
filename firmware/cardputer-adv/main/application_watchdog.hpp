#pragma once
#include <cstdint>

namespace basalt::device {
constexpr std::uint32_t watchdog_timeout_ms = 30000;
constexpr std::uint64_t nvs_budget_ms = 10000;
constexpr std::uint32_t watchdog_wait_slice(std::uint32_t remaining) noexcept {
    return remaining > 1000 ? 1000 : remaining;
}

enum class WatchdogPhase : std::uint8_t { runtime=1, nvs_init, nvs_read, nvs_write, sd_read, sd_write };
struct WatchdogRecovery {
    bool qualified=false, halt=false, nvs_blocked=false, sd_blocked=false;
    WatchdogPhase phase=WatchdogPhase::runtime;
};

// Best-effort warm-reset context, not proof which task triggered TWDT.
// A torn/unknown marker is never a reason to quarantine data or halt.
struct WatchdogMarker {
    static constexpr std::uint32_t magic=0x42574100u, recovery_bit=0x80, nvs_bit=0x10, sd_bit=0x20;
    std::uint32_t value, inverse;
    void set(WatchdogPhase phase,bool recovering,bool nvs=false,bool sd=false) volatile noexcept {
        const auto word=magic|static_cast<std::uint32_t>(phase)|(recovering ? recovery_bit : 0u)|
                        (nvs ? nvs_bit : 0u)|(sd ? sd_bit : 0u);
        value=0; inverse=~word; value=word;
    }
    void clear() volatile noexcept { value=0; inverse=0; }
    WatchdogRecovery recover(bool task_wdt) const volatile noexcept {
        const auto word=value;
        if (!task_wdt || (word&0xffffff00u)!=magic || inverse!=~word) return {};
        if (word&0x40u) return {}; // reject reserved flag
        const auto code=word&0x0fu;
        if (code<static_cast<unsigned>(WatchdogPhase::runtime) || code>static_cast<unsigned>(WatchdogPhase::sd_write)) return {};
        const auto phase=static_cast<WatchdogPhase>(code);
        return {true,(word&recovery_bit)!=0,(word&nvs_bit)!=0||phase==WatchdogPhase::nvs_init||phase==WatchdogPhase::nvs_read||phase==WatchdogPhase::nvs_write,
                (word&sd_bit)!=0||phase==WatchdogPhase::sd_read||phase==WatchdogPhase::sd_write,phase};
    }
};
static_assert(sizeof(WatchdogMarker)==8);

// Only the app task owns this object. SDK callbacks/other tasks never feed it.
template<class Backend>
class ApplicationWatchdog {
    Backend &backend_;
    volatile WatchdogMarker &marker_;
    bool active_=false, recovering_, nvs_blocked_, sd_blocked_;
    WatchdogPhase phase_=WatchdogPhase::runtime;
  public:
    ApplicationWatchdog(Backend &backend,volatile WatchdogMarker &marker,WatchdogRecovery recovery) noexcept:
        backend_(backend),marker_(marker),recovering_(recovery.qualified),
        nvs_blocked_(recovery.nvs_blocked),sd_blocked_(recovery.sd_blocked) {}
    bool start() noexcept {
        marker_.clear();
        if (!backend_.subscribe()) return false;
        active_=true;
        marker_.set(phase_,recovering_,nvs_blocked_,sd_blocked_);
        return true;
    }
    bool checkpoint() noexcept { return active_ && backend_.feed(); }
    bool finish() noexcept {
        if (!active_) return true;
        if (!backend_.unsubscribe()) return false;
        active_=false; marker_.clear(); return true;
    }
    bool nvs_blocked() const noexcept { return nvs_blocked_; }
    bool sd_blocked() const noexcept { return sd_blocked_; }
    void quarantine_nvs() noexcept {
        nvs_blocked_=true;
        if (active_) marker_.set(phase_,recovering_,nvs_blocked_,sd_blocked_);
    }
    WatchdogPhase enter(WatchdogPhase next) noexcept {
        const auto previous=phase_;
        // A nested read/status check during a write cannot hide the write.
        if (phase_!=WatchdogPhase::sd_write && phase_!=WatchdogPhase::nvs_write) phase_=next;
        if (active_) marker_.set(phase_,recovering_,nvs_blocked_,sd_blocked_);
        return previous;
    }
    void leave(WatchdogPhase previous) noexcept {
        phase_=previous;
        if (active_) marker_.set(phase_,recovering_,nvs_blocked_,sd_blocked_);
    }
};

struct NvsDeadline {
    std::uint64_t started;
    explicit constexpr NvsDeadline(std::uint64_t now) noexcept:started(now) {}
    constexpr bool alive(std::uint64_t now) const noexcept {
        return now>=started && now-started<nvs_budget_ms;
    }
};
} // namespace basalt::device
