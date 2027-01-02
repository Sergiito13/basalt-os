#pragma once
#include "application_watchdog.hpp"
#include "esp_task_wdt.h"
#include "esp_timer.h"

namespace basalt::device {
struct TaskWatchdogBackend {
    bool subscribe() noexcept { return esp_task_wdt_add(nullptr)==ESP_OK; }
    bool feed() noexcept { return esp_task_wdt_reset()==ESP_OK; }
    bool unsubscribe() noexcept { return esp_task_wdt_delete(nullptr)==ESP_OK; }
};
using RuntimeWatchdog=ApplicationWatchdog<TaskWatchdogBackend>;
// Main application task only; smoke has no subscribed application watchdog.
inline RuntimeWatchdog *runtime_watchdog=nullptr;
inline bool nvs_quarantined() noexcept { return runtime_watchdog && runtime_watchdog->nvs_blocked(); }
inline bool sd_quarantined() noexcept { return runtime_watchdog && runtime_watchdog->sd_blocked(); }

class WatchdogActivity {
    RuntimeWatchdog *owner_=runtime_watchdog;
    WatchdogPhase previous_;
  public:
    explicit WatchdogActivity(WatchdogPhase phase) noexcept:
        previous_(owner_ ? owner_->enter(phase) : WatchdogPhase::runtime) {}
    ~WatchdogActivity() { if (owner_) owner_->leave(previous_); }
    WatchdogActivity(const WatchdogActivity &)=delete;
    WatchdogActivity &operator=(const WatchdogActivity &)=delete;
};

class NvsOperation {
    WatchdogActivity activity_;
    NvsDeadline deadline_;
    static std::uint64_t now() noexcept { return static_cast<std::uint64_t>(esp_timer_get_time())/1000; }
  public:
    explicit NvsOperation(WatchdogPhase phase) noexcept:activity_(phase),deadline_(now()) {}
    bool allowed() const noexcept { return !nvs_quarantined() && deadline_.alive(now()); }
    // Never close/abandon a live write from another task. On return, report
    // uncertainty and quarantine subsequent NVS I/O if the deadline elapsed.
    bool completed() const noexcept {
        if (!deadline_.alive(now())) {
            if (runtime_watchdog) runtime_watchdog->quarantine_nvs();
            return false;
        }
        return !nvs_quarantined();
    }
};
} // namespace basalt::device
