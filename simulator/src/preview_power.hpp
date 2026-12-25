#pragma once
#include "basalt/power_store.hpp"
#include "basalt/settings_store.hpp"

namespace basalt::preview {

// Simulator-only configuration and checkpoint adapter. Keeps the v12 legacy
// settings record untouched and never restores an authenticated session from disk.
class PreviewPower {
public:
    explicit PreviewPower(PowerStore &store) noexcept : store_(store) {}
    void load(std::uint64_t now) noexcept {
        manager_.reset(now);
        PowerStore::Record record{};
        const auto result = store_.read(record);
        PowerSaved saved{};
        readable_ = result == PowerStore::Read::missing ||
            (result == PowerStore::Read::ready && PowerStore::decode(record, saved));
        if (readable_) profile_ = saved.profile;
        manager_.configure(profile_, now);
        begin_settings();
    }
    void begin_settings() noexcept {
        draft_ = profile_;
        selection_ = 0;
        status_ = readable_ ? SettingsStatus::current : SettingsStatus::failed;
    }
    int selection() const noexcept { return selection_; }
    const PowerProfile &draft() const noexcept { return draft_; }
    const PowerProfile &profile() const noexcept { return profile_; }
    SettingsStatus status() const noexcept { return status_; }
    void select(int direction) noexcept { selection_ = (selection_ + (direction > 0 ? 1 : 3)) % 4; }
    bool adjust(int direction) noexcept {
        auto next = draft_;
        if (selection_ == 1) next.idle_seconds = cycle(next.idle_seconds, short_options, direction);
        else if (selection_ == 2) next.sleep_seconds = cycle(next.sleep_seconds, long_options, direction);
        else if (selection_ == 3) next.idle_brightness = cycle(next.idle_brightness, brightness_options, direction);
        else return false;
        if (!next.valid()) return false;
        draft_ = next;
        status_ = draft_ == profile_ ? SettingsStatus::current : SettingsStatus::dirty;
        return true;
    }
    bool save(std::uint64_t now) noexcept {
        if (!draft_.valid() || !store_.write(PowerStore::encode({draft_, ResumeHint::lock, false}))) {
            status_ = SettingsStatus::failed;
            return false;
        }
        profile_ = draft_;
        readable_ = true;
        status_ = SettingsStatus::saved;
        manager_.configure(profile_, now);
        return true;
    }
    // Called only for a pending explicit or low-battery shutdown.
    bool checkpoint(ResumeHint resume, std::uint64_t now) noexcept {
        if (manager_.pending_shutdown() == ShutdownReason::none) return false;
        const bool ok = readable_ && store_.write(PowerStore::encode({profile_, resume, true}));
        return manager_.complete_checkpoint(ok, now);
    }
    PowerManager &manager() noexcept { return manager_; }
    const PowerManager &manager() const noexcept { return manager_; }

private:
    template <class T, std::size_t N>
    static T cycle(T value, const std::array<T, N> &options, int direction) noexcept {
        for (std::size_t i = 0; i < N; ++i) if (options[i] == value)
            return options[(i + (direction > 0 ? 1 : N - 1)) % N];
        return options[0];
    }
    static constexpr std::array<std::uint16_t, 3> short_options{15, 30, 60};
    static constexpr std::array<std::uint16_t, 4> long_options{120, 180, 300, 600};
    static constexpr std::array<std::uint8_t, 4> brightness_options{10, 20, 30, 40};
    PowerStore &store_;
    PowerManager manager_{};
    PowerProfile profile_{}, draft_{};
    SettingsStatus status_ = SettingsStatus::current;
    int selection_ = 0;
    bool readable_ = false;
};
} // namespace basalt::preview
