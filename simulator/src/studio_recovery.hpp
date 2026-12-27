#pragma once

#include "basalt/boot_progress.hpp"
#include "basalt/lock_flow.hpp"

namespace basalt::preview {

// All records and reset markers belong to a disposable process, never NVS.
class StudioRecovery final : public SettingsStore {
public:
    enum class Scenario { none, interrupted, corrupt, stable };

    explicit StudioRecovery(Scenario scenario) noexcept : scenario_(scenario) {
        SettingsValues values{};
        values.brightness = 40;
        values.auto_lock = AutoLock::minute1;
        record_ = encode(values);
        if (scenario_ == Scenario::corrupt) record_[9] ^= 1;
    }

    Read read(Record &out) noexcept override { out = record_; return Read::ready; }
    bool write(const Record &next) noexcept override { record_ = next; return true; }

    void start(LockFlow &flow, EventLog &journal, std::uint64_t now) noexcept {
        BootProgress marker{};
        marker.begin(false);
        if (scenario_ != Scenario::interrupted &&
            BootProgress::session_stable(BootProgress::stable_ms, true)) marker.ready();
        const bool interrupted = marker.begin(true);
        journal.record(EventCode::reset_watchdog, now);
        if (interrupted) journal.record(EventCode::boot_interrupted, now);
        flow.load_settings(*this, interrupted);
        if (flow.settings_integrity() == ConfigurationIntegrity::invalid)
            journal.record(EventCode::configuration_failed, now);
    }

private:
    Scenario scenario_;
    Record record_{};
};

} // namespace basalt::preview
